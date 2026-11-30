/**
  * @file    usb_log.c
  * @brief   Asynchronous debug logging over the USBX CDC ACM virtual COM port.
  *
  * Design (docs/usb-transmission-architecture.md):
  *  - Producers copy fixed-size messages into a static bounded queue with
  *    xQueueSend(..., 0): they never wait for queue space or for USB.
  *  - One low-priority TX task blocks on the queue and is the only caller of the
  *    blocking ux_device_class_cdc_acm_write(). That call suspends only this task
  *    (FreeRTOS semaphore inside the USBX FreeRTOS port); the CPU keeps running
  *    every other task.
  *  - Every write has a 100 ms timeout (IOCTL_SET_WRITE_TIMEOUT, re-applied before
  *    each write because USBX resets it to UX_WAIT_FOREVER on (re)configuration).
  *  - Writes happen only while the CDC ACM instance is active and the host has the
  *    port open (DTR = 1); otherwise the message is dropped and counted.
  *  - A write timeout latches a fault: the installed STM32 DCD does not abort the
  *    timed-out transfer and USBX later signals its semaphore with no waiter
  *    (upstream eclipse-threadx/usbx#165), so the endpoint cannot be resynchronized
  *    with the public API. No further USBX write is issued until MCU reset.
  */
#include "usb_log.h"
#include "usb_log_cdc_hooks.h"

#include <malloc.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

#include "ux_api.h"
#include "ux_device_class_cdc_acm.h"

/* Compile-time consistency checks ------------------------------------------*/
/* USBX converts milliseconds with UX_MS_TO_TICK() and hands the result to FreeRTOS
   as ticks: both rates must match (CubeMX2: USBX ux_periodic_rate). */
_Static_assert(UX_PERIODIC_RATE == configTICK_RATE_HZ,
               "USBX ux_periodic_rate must equal the FreeRTOS tick rate (set it in CubeMX2)");
_Static_assert(configSUPPORT_STATIC_ALLOCATION == 1,
               "usb_log uses static FreeRTOS objects (enable static allocation in CubeMX2)");

typedef struct
{
  uint8_t length;
  char    text[USB_LOG_TEXT_MAX];
} usb_log_msg_t;

_Static_assert(sizeof(usb_log_msg_t) == USB_LOG_MSG_SIZE, "unexpected message layout");
_Static_assert(USB_LOG_TEXT_MAX <= 255U, "length must fit in uint8_t");

#define STAT_INC(field)       ((void)__atomic_fetch_add(&s_stats.field, 1U, __ATOMIC_RELAXED))
#define STAT_ADD(field, val)  ((void)__atomic_fetch_add(&s_stats.field, (uint32_t)(val), __ATOMIC_RELAXED))

/* Static FreeRTOS objects ---------------------------------------------------*/
static StaticQueue_t     s_queue_ctrl;
static uint8_t           s_queue_storage[USB_LOG_QUEUE_LENGTH * sizeof(usb_log_msg_t)];
static QueueHandle_t     s_queue;

static StaticSemaphore_t s_fmt_mutex_ctrl;
static SemaphoreHandle_t s_fmt_mutex;

static StaticTask_t      s_tx_tcb;
static StackType_t       s_tx_stack[USB_LOG_TX_TASK_STACK];

/* Shared state --------------------------------------------------------------*/
/* Active CDC ACM instance, NULL while not configured. Written from the CDC hooks
   (USB ISR context), read by the TX task inside a critical section. */
static UX_SLAVE_CLASS_CDC_ACM *s_cdc;
static usb_log_stats_t         s_stats;

/* Critical section usable from task and ISR context. With FreeRTOS this masks all
   interrupts at or below configMAX_SYSCALL_INTERRUPT_PRIORITY, including USB (6). */
static UBaseType_t usb_log_lock(void)
{
  if (xPortIsInsideInterrupt() != pdFALSE)
  {
    return taskENTER_CRITICAL_FROM_ISR();
  }
  taskENTER_CRITICAL();
  return 0U;
}

static void usb_log_unlock(UBaseType_t saved)
{
  if (xPortIsInsideInterrupt() != pdFALSE)
  {
    taskEXIT_CRITICAL_FROM_ISR(saved);
  }
  else
  {
    taskEXIT_CRITICAL();
  }
}

static bool usb_log_fault_latched(void)
{
  return __atomic_load_n(&s_stats.fault, __ATOMIC_RELAXED);
}

static bool usb_log_submit(const usb_log_msg_t *p_msg)
{
  if (xQueueSend(s_queue, p_msg, 0) == pdPASS)
  {
    STAT_INC(submitted);
    return true;
  }
  STAT_INC(dropped_queue_full);
  return false;
}

/* TX task -------------------------------------------------------------------*/
static void usb_log_tx_task(void *argument)
{
  usb_log_msg_t msg;

  (void)argument;

  for (;;)
  {
    UX_SLAVE_CLASS_CDC_ACM *cdc;
    UX_SLAVE_CLASS_CDC_ACM_LINE_STATE_PARAMETER line_state = {0};
    ULONG actual_length = 0U;
    UINT  status = UX_SUCCESS;
    bool  host_ready = false;

    /* Blocks without consuming CPU until a message is available. */
    (void)xQueueReceive(s_queue, &msg, portMAX_DELAY);

    if (usb_log_fault_latched())
    {
      STAT_INC(dropped_fault);
      continue;
    }

    /* Snapshot the instance and prepare the transfer with the USB interrupt masked,
       so a concurrent deactivation cannot invalidate the instance during these
       non-blocking ioctl calls (plain field accesses inside USBX). */
    taskENTER_CRITICAL();
    cdc = s_cdc;
    if (cdc != UX_NULL)
    {
      status = ux_device_class_cdc_acm_ioctl(cdc, UX_SLAVE_CLASS_CDC_ACM_IOCTL_SET_WRITE_TIMEOUT,
                                             (VOID *)(ALIGN_TYPE)UX_MS_TO_TICK(USB_LOG_TX_TIMEOUT_MS));
      if (status == UX_SUCCESS)
      {
        status = ux_device_class_cdc_acm_ioctl(cdc, UX_SLAVE_CLASS_CDC_ACM_IOCTL_GET_LINE_STATE,
                                               &line_state);
      }
      host_ready = (status == UX_SUCCESS) && (line_state.ux_slave_class_cdc_acm_parameter_dtr != 0U);
    }
    taskEXIT_CRITICAL();

    if (status != UX_SUCCESS)
    {
      STAT_INC(tx_errors);
      __atomic_store_n(&s_stats.last_error, (uint32_t)status, __ATOMIC_RELAXED);
    }
    if (!host_ready)
    {
      STAT_INC(dropped_not_ready);
      continue;
    }

    /* Blocking write: suspends this task only, at most USB_LOG_TX_TIMEOUT_MS
       (plus the documented halted-endpoint case, see docs/KNOWN_ISSUES.md).
       The text is copied into the USBX endpoint buffer; msg may be reused afterwards. */
    status = ux_device_class_cdc_acm_write(cdc, (UCHAR *)msg.text, msg.length, &actual_length);

    if (status == UX_SUCCESS)
    {
      STAT_ADD(sent_bytes, actual_length);
      if (actual_length == msg.length)
      {
        STAT_INC(sent);
      }
      else
      {
        STAT_INC(partial);
      }
    }
    else if (status == UX_SEMAPHORE_ERROR)
    {
      /* Transfer timeout: the endpoint is no longer synchronized. Latch the fault. */
      STAT_INC(timeouts);
      __atomic_store_n(&s_stats.last_error, (uint32_t)status, __ATOMIC_RELAXED);
      __atomic_store_n(&s_stats.fault, true, __ATOMIC_RELAXED);
    }
    else
    {
      /* Disconnect / bus reset / not configured: USBX aborted the transfer while
         this task was waiting, so the endpoint stays synchronized. */
      STAT_INC(tx_errors);
      __atomic_store_n(&s_stats.last_error, (uint32_t)status, __ATOMIC_RELAXED);
    }
  }
}

/* Public API ----------------------------------------------------------------*/
bool usb_log_init(void)
{
  s_queue = xQueueCreateStatic(USB_LOG_QUEUE_LENGTH, sizeof(usb_log_msg_t),
                               s_queue_storage, &s_queue_ctrl);
  s_fmt_mutex = xSemaphoreCreateMutexStatic(&s_fmt_mutex_ctrl);

  TaskHandle_t task = xTaskCreateStatic(usb_log_tx_task, "usb_log_tx", USB_LOG_TX_TASK_STACK,
                                        NULL, USB_LOG_TX_TASK_PRIORITY, s_tx_stack, &s_tx_tcb);

  return (s_queue != NULL) && (s_fmt_mutex != NULL) && (task != NULL);
}

bool usb_log_write(const char *text, size_t length)
{
  usb_log_msg_t msg;

  if ((text == NULL) || (s_queue == NULL) || (xPortIsInsideInterrupt() != pdFALSE))
  {
    STAT_INC(dropped_invalid);
    return false;
  }
  if (usb_log_fault_latched())
  {
    STAT_INC(dropped_fault);
    return false;
  }
  if (length > USB_LOG_TEXT_MAX)
  {
    length = USB_LOG_TEXT_MAX;
    STAT_INC(truncated);
  }

  msg.length = (uint8_t)length;
  (void)memcpy(msg.text, text, length);
  return usb_log_submit(&msg);
}

bool usb_log_printf(const char *format, ...)
{
  usb_log_msg_t msg;
  va_list args;
  int length;

  if ((format == NULL) || (s_queue == NULL) || (xPortIsInsideInterrupt() != pdFALSE)
      || (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING))
  {
    STAT_INC(dropped_invalid);
    return false;
  }
  if (usb_log_fault_latched())
  {
    STAT_INC(dropped_fault);
    return false;
  }

  /* newlib-nano vsnprintf() formats into the caller's local buffer but uses the
     shared reentrancy structure (configUSE_NEWLIB_REENTRANT = 0) and, for %f/%e/%g
     (-u _printf_float), newlib malloc via _dtoa_r (heap: linker HEAP_SIZE): serialize it. */
  (void)xSemaphoreTake(s_fmt_mutex, portMAX_DELAY);
  va_start(args, format);
  length = vsnprintf(msg.text, sizeof(msg.text), format, args);
  va_end(args);
  (void)xSemaphoreGive(s_fmt_mutex);

  if (length < 0)
  {
    STAT_INC(dropped_invalid);
    return false;
  }
  if ((size_t)length >= sizeof(msg.text))
  {
    length = (int)sizeof(msg.text) - 1; /* vsnprintf() reserved one byte for NUL */
    STAT_INC(truncated);
  }

  msg.length = (uint8_t)length;
  return usb_log_submit(&msg);
}

void usb_log_get_stats(usb_log_stats_t *p_stats)
{
  if (p_stats != NULL)
  {
    UBaseType_t saved = usb_log_lock();
    *p_stats = s_stats;
    usb_log_unlock(saved);
  }
}

size_t usb_log_newlib_heap_used(void)
{
  struct mallinfo info;

  if ((s_fmt_mutex == NULL) || (xPortIsInsideInterrupt() != pdFALSE)
      || (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING))
  {
    return 0U;
  }

  (void)xSemaphoreTake(s_fmt_mutex, portMAX_DELAY);
  info = mallinfo();
  (void)xSemaphoreGive(s_fmt_mutex);

  return (size_t)info.arena;
}

/* Hooks forwarded from generated/middleware/mx_usbx_device_cdc_acm.c --------*/
void usb_log_cdc_activated(void *cdc_acm_instance)
{
  UBaseType_t saved = usb_log_lock();
  s_cdc = (UX_SLAVE_CLASS_CDC_ACM *)cdc_acm_instance;
  usb_log_unlock(saved);
  STAT_INC(activations);
}

void usb_log_cdc_deactivated(void *cdc_acm_instance)
{
  (void)cdc_acm_instance;
  UBaseType_t saved = usb_log_lock();
  s_cdc = UX_NULL;
  usb_log_unlock(saved);
  STAT_INC(deactivations);
}
