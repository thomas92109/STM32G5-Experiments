/**
  * @file    heartbeat.c
  * @brief   USB-independent heartbeat: toggles USER_LED every HEARTBEAT_PERIOD_MS with
  *          xTaskDelayUntil() and submits a diagnostic line every HEARTBEAT_DIAG_EVERY
  *          periods. Logging never blocks this task (usb_log submissions do not wait).
  *          Hardware stall test: the LED rate and max_late_ms must stay unchanged while
  *          USB is stalled, disconnected or in the latched fault state.
  */
#include "heartbeat.h"

#include "FreeRTOS.h"
#include "task.h"

#include "mx_gpio_default.h"
#include "adc_telemetry.h"
#include "usb_device.h"
#include "usb_identity.h"
#include "usb_log.h"

static StaticTask_t s_hb_tcb;
static StackType_t  s_hb_stack[HEARTBEAT_TASK_STACK];

/* Non-static so it can be watched with a debugger during hardware tests. */
heartbeat_stats_t g_heartbeat_stats;

static void heartbeat_log_diagnostics(void)
{
  usb_log_stats_t log;
  heartbeat_stats_t hb;

  usb_log_get_stats(&log);
  heartbeat_get_stats(&hb);

  /* rtos = FreeRTOS heap free/min-ever-free; libc = newlib heap used (linker HEAP_SIZE). */
  (void)usb_log_printf("hb t=%lums n=%lu miss=%lu late=%lums rtos=%u/%u libc=%u\r\n",
                       (unsigned long)(xTaskGetTickCount() * portTICK_PERIOD_MS),
                       (unsigned long)hb.ticks, (unsigned long)hb.missed,
                       (unsigned long)hb.max_late_ms,
                       (unsigned int)xPortGetFreeHeapSize(),
                       (unsigned int)xPortGetMinimumEverFreeHeapSize(),
                       (unsigned int)usb_log_newlib_heap_used());

  (void)usb_log_printf("log sub=%lu sent=%lu part=%lu to=%lu err=%lu last=0x%lx fault=%u rec=%lu\r\n",
                       (unsigned long)log.submitted, (unsigned long)log.sent,
                       (unsigned long)log.partial, (unsigned long)log.timeouts,
                       (unsigned long)log.tx_errors, (unsigned long)log.last_error,
                       (unsigned int)log.fault, (unsigned long)log.recoveries);

  (void)usb_log_printf("drop q=%lu nr=%lu flt=%lu inv=%lu trunc=%lu act=%lu deact=%lu\r\n",
                       (unsigned long)log.dropped_queue_full, (unsigned long)log.dropped_not_ready,
                       (unsigned long)log.dropped_fault, (unsigned long)log.dropped_invalid,
                       (unsigned long)log.truncated, (unsigned long)log.activations,
                       (unsigned long)log.deactivations);

  /* Minimum free stack ever per application task, bytes (uxTaskGetStackHighWaterMark).
     configCHECK_FOR_STACK_OVERFLOW = 2 halts in app_stack_overflow_hook() on overflow. */
  (void)usb_log_printf("stk hb=%lu log_tx=%lu data_tx=%lu usb_mgr=%lu adc=%lu\r\n",
                       (unsigned long)((uint32_t)uxTaskGetStackHighWaterMark(NULL) * sizeof(StackType_t)),
                       (unsigned long)usb_log_port_tx_stack_free(USB_LOG_PORT_DEBUG),
                       (unsigned long)usb_log_port_tx_stack_free(USB_LOG_PORT_DATA),
                       (unsigned long)usb_device_mgr_stack_free(),
                       (unsigned long)adc_telemetry_stack_free());

  /* USB subsystem recovery (usb_device.c). */
  usb_device_stats_t usb;
  usb_device_get_stats(&usb);
  (void)usb_log_printf("usb inc=%lu rec=%lu rfail=%lu step=%lu last=0x%lx gaveup=%u sn=%s\r\n",
                       (unsigned long)usb.incidents, (unsigned long)usb.recoveries,
                       (unsigned long)usb.recovery_failures, (unsigned long)usb.last_failed_step,
                       (unsigned long)usb.last_status, (unsigned int)usb.given_up, usb_identity_serial());

  /* Second CDC ACM port (data), reported on the debug port. */
  usb_log_port_get_stats(USB_LOG_PORT_DATA, &log);
  (void)usb_log_printf("data sub=%lu sent=%lu to=%lu err=%lu last=0x%lx fault=%u q=%lu nr=%lu "
                       "flt=%lu act=%lu deact=%lu rec=%lu\r\n",
                       (unsigned long)log.submitted, (unsigned long)log.sent,
                       (unsigned long)log.timeouts, (unsigned long)log.tx_errors,
                       (unsigned long)log.last_error, (unsigned int)log.fault,
                       (unsigned long)log.dropped_queue_full, (unsigned long)log.dropped_not_ready,
                       (unsigned long)log.dropped_fault, (unsigned long)log.activations,
                       (unsigned long)log.deactivations, (unsigned long)log.recoveries);

  /* ADC1/DTS telemetry acquisition (adc_telemetry.c); the measurements themselves are the
     CSV lines on the data port. Periods in ms, expected 100 (min..max since start). */
  adc_telemetry_stats_t adc;
  adc_telemetry_get_stats(&adc);
  (void)usb_log_printf("adc run=%u cal=%u ev=%lu blk=%lu ovr=%lu dmaerr=%lu povr=%lu to=%lu rst=%lu "
                       "sfail=%lu/%lu per=%lu..%lu lat=%lu dts=%lu per=%lu..%lu derr=%lu drop=%lu\r\n",
                       (unsigned int)adc.running, (unsigned int)adc.cal_valid,
                       (unsigned long)adc.dma_events, (unsigned long)adc.blocks,
                       (unsigned long)adc.adc_overruns, (unsigned long)adc.dma_errors,
                       (unsigned long)adc.proc_overruns, (unsigned long)adc.timeouts,
                       (unsigned long)adc.restarts, (unsigned long)adc.start_failures,
                       (unsigned long)adc.last_failed_step,
                       (unsigned long)adc.block_period_min_ms, (unsigned long)adc.block_period_max_ms,
                       (unsigned long)adc.latency_max_ms, (unsigned long)adc.dts_events,
                       (unsigned long)adc.dts_period_min_ms, (unsigned long)adc.dts_period_max_ms,
                       (unsigned long)adc.dts_errors, (unsigned long)adc.lines_dropped);
}

static void heartbeat_task(void *argument)
{
  TickType_t wake_time = xTaskGetTickCount();
  const TickType_t period = pdMS_TO_TICKS(HEARTBEAT_PERIOD_MS);

  (void)argument;

  for (;;)
  {
    /* pdFALSE: the task was already late and did not block (missed period). */
    if (xTaskDelayUntil(&wake_time, period) == pdFALSE)
    {
      g_heartbeat_stats.missed++;
    }

    TickType_t late_ticks = xTaskGetTickCount() - wake_time;
    uint32_t late_ms = (uint32_t)(late_ticks * portTICK_PERIOD_MS);
    if (late_ms > g_heartbeat_stats.max_late_ms)
    {
      g_heartbeat_stats.max_late_ms = late_ms;
    }

    HAL_GPIO_TogglePin(USER_LED_PORT, USER_LED_PIN);
    g_heartbeat_stats.ticks++;

    if ((g_heartbeat_stats.ticks % HEARTBEAT_DIAG_EVERY) == 0U)
    {
      heartbeat_log_diagnostics();
    }
  }
}

bool heartbeat_init(void)
{
  TaskHandle_t task = xTaskCreateStatic(heartbeat_task, "heartbeat", HEARTBEAT_TASK_STACK, NULL,
                                        HEARTBEAT_TASK_PRIORITY, s_hb_stack, &s_hb_tcb);
  return task != NULL;
}

void heartbeat_get_stats(heartbeat_stats_t *p_stats)
{
  if (p_stats != NULL)
  {
    taskENTER_CRITICAL();
    *p_stats = g_heartbeat_stats;
    taskEXIT_CRITICAL();
  }
}
