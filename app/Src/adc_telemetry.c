/**
  * @file    adc_telemetry.c
  * @brief   Internal analog telemetry (ADC1 VREFINT / VSENSE / VDDCORE + DTS) as CSV on the
  *          USB data port. See adc_telemetry.h and docs/baseline-configuration.md section 15.
  *
  * Data flow, no busy-waiting and no per-conversion interrupt:
  *   TIM15 TRGO (1 kHz) -> ADC1 sequence of 3 conversions -> GPDMA1_CH0 (circular linked
  *   list) -> s_adc_buf[200][3]. DMA half/complete interrupt (every 100 sequences = 100 ms)
  *   -> task notification -> adc_tlm_task averages that half while the DMA fills the other.
  *   TIM26 TRGO (10 Hz) -> DTS measurement -> DTS interrupt -> counter/timestamp only; the
  *   task reads the latest DTS temperature when it builds the CSV line.
  *
  * Overrun handling:
  *   - ADC OVR (DMA did not read a result in time) and GPDMA transfer errors reach
  *     HAL_ADC_ErrorCallback(); both are counted and the task restarts the conversions and
  *     the DMA (the buffer channel order is only guaranteed from a fresh start).
  *   - A DMA event that finds the previous block still unprocessed is a processing overrun
  *     (the task was more than one block late; data of that block may be overwritten).
  *   - No DMA event within ADC_TLM_BLOCK_TIMEOUT_MS restarts the acquisition as well.
  *
  * Concurrency: every counter has a single writer (one ISR or the task); 32-bit accesses
  * are atomic on Cortex-M33; adc_telemetry_get_stats() copies under a critical section.
  */
#include "adc_telemetry.h"

#include <math.h>

#include "FreeRTOS.h"
#include "task.h"

#include "stm32_hal.h"
#include "mx_adc1.h"
#include "mx_dts.h"
#include "mx_tim15.h"
#include "mx_tim26.h"
#include "usb_log.h"

/* Task notification bits. */
#define EVT_BLOCK_0   (1UL << 0)   /* DMA half transfer: sequences 0..99 complete       */
#define EVT_BLOCK_1   (1UL << 1)   /* DMA transfer complete: sequences 100..199 complete */
#define EVT_ERROR     (1UL << 2)   /* ADC overrun or DMA error                          */
#define EVT_STOPPED   (1UL << 3)   /* DMA stop (abort) completed                        */
#define EVT_BLOCKS    (EVT_BLOCK_0 | EVT_BLOCK_1)

#define ADC_TLM_STOP_TIMEOUT_MS  20U   /* wait for the DMA abort callback on restart */
#define ADC_TLM_RETRY_DELAY_MS   1000U /* delay between failed start attempts        */

/* Start-up steps, reported as last_failed_step. */
#define STEP_VREFBUF_CHECK  1U   /* VREFBUF internal reference enabled and ready */
#define STEP_ADC_START      2U
#define STEP_ADC_CALIBRATE  3U
#define STEP_ADC_DMA_START  4U
#define STEP_TIM15_START    5U
#define STEP_DTS_START      6U
#define STEP_TIM26_START    7U
#define STEP_DONE           8U

/* Sequencer ranks (CubeMX2 ADC12.ADC1 reg_sequencer 0..2). */
#define RANK_VREFINT  0U
#define RANK_VSENSE   1U
#define RANK_VDDCORE  2U

/* 12-bit full-scale code (LL_ADC_CALC_DATA_TO_VOLTAGE uses the same digital scale). */
#define ADC_TLM_FULL_SCALE  4095.0f

/* Temperature-sensor calibration points. DS14920 Rev 1 (STM32G564xx datasheet), Table 77
   "Temperature sensor calibration values": TS_CAL1 acquired at 30 C, TS_CAL2 at 140 C, both
   at VDDA = VREF+ = 3.3 V. The installed stm32g5xx_ll_adc.h (HAL2 2.0.0) defines
   LL_ADC_TEMPSENSOR_CAL2_TEMP as 110 C, which contradicts the datasheet; the datasheet value
   is used here (docs/KNOWN_ISSUES.md). The vendor header is not modified. */
#define ADC_TLM_TS_CAL1_TEMP_C  30U
#define ADC_TLM_TS_CAL2_TEMP_C  140U

/* Circular DMA buffer: 200 sequences x 3 halfwords = 1200 bytes, in .bss (SRAM, reachable
   by GPDMA1). The data cache (DCACHE) is not enabled in this project, so no cache
   maintenance is needed; 8-byte alignment as in ST example 12940. The DMA writes it for
   the whole firmware lifetime: the task only reads the half the DMA is not writing. */
static uint16_t s_adc_buf[ADC_TLM_SEQ_IN_BUFFER * ADC_TLM_CHANNELS] __attribute__((aligned(8)));

static StaticTask_t s_task_tcb;
static StackType_t  s_task_stack[ADC_TLM_TASK_STACK];
static TaskHandle_t s_task;

static adc_telemetry_stats_t s_stats;

/* Written by the DMA ISR, read by the task (per half buffer). */
static volatile TickType_t s_block_tick[2];   /* tick of the DMA event that completed the half */
static volatile uint32_t   s_block_event[2];  /* dma_events value of that event                */
static volatile bool       s_dma_tick_valid;  /* false until the first event after a (re)start */
static volatile TickType_t s_last_dma_tick;
static volatile TickType_t s_last_dts_tick;

/* Factory calibration values (read once from system memory). */
static uint16_t s_vrefint_cal;
static uint16_t s_ts_cal1;
static uint16_t s_ts_cal2;

/* ADC reference: VREF+ is driven by VREFBUF (CubeMX2 VREFBUF INT_VOLTAGE_REF; board
   modification: SB21 removed so that VREF+ is no longer tied to VDD). The conversions use the
   configured VREFBUF voltage; VREFINT is still converted as a plausibility check only. */
static uint32_t s_vref_mv;     /* nominal VREFBUF output, from the configured voltage scale */
static uint32_t s_vref_trim;   /* VREFBUF trimming value (factory value for that scale)     */

static uint32_t s_start_step = STEP_VREFBUF_CHECK;  /* next start-up step to run */
static bool     s_header_pending = true;        /* send the CSV header before the next line */
static uint32_t s_data_port_drops;              /* data-port drop counters at the last line */

/* Notification usable from ISRs and, for the synchronous DMA stop path, from the task. */
static void adc_tlm_notify(uint32_t bits, uint32_t *p_previous)
{
  if (xPortIsInsideInterrupt() == pdTRUE)
  {
    BaseType_t woken = pdFALSE;
    (void)xTaskNotifyAndQueryFromISR(s_task, bits, eSetBits, p_previous, &woken);
    portYIELD_FROM_ISR(woken);
  }
  else
  {
    (void)xTaskNotifyAndQuery(s_task, bits, eSetBits, p_previous);
  }
}

static void adc_tlm_update_period(TickType_t now, TickType_t last, uint32_t *p_min, uint32_t *p_max)
{
  uint32_t period_ms = (uint32_t)((now - last) * portTICK_PERIOD_MS);

  if (period_ms < *p_min)
  {
    *p_min = period_ms;
  }
  if (period_ms > *p_max)
  {
    *p_max = period_ms;
  }
}

/* DMA ISR context: one half of the buffer is complete. */
static void adc_tlm_block_event(uint32_t half)
{
  TickType_t now = xTaskGetTickCountFromISR();
  uint32_t previous = 0U;

  if (s_dma_tick_valid)
  {
    adc_tlm_update_period(now, s_last_dma_tick, &s_stats.block_period_min_ms, &s_stats.block_period_max_ms);
  }
  s_last_dma_tick  = now;
  s_dma_tick_valid = true;

  s_stats.dma_events++;
  s_block_tick[half]  = now;
  s_block_event[half] = s_stats.dma_events;

  adc_tlm_notify((half == 0U) ? EVT_BLOCK_0 : EVT_BLOCK_1, &previous);
  if ((previous & EVT_BLOCKS) != 0U)
  {
    s_stats.proc_overruns++;
  }
}

/* HAL ADC weak callbacks (USE_HAL_ADC_REGISTER_CALLBACKS = 0). ------------------------*/
void HAL_ADC_REG_DataTransferHalfCallback(hal_adc_handle_t *hadc)
{
  (void)hadc;
  adc_tlm_block_event(0U);
}

void HAL_ADC_REG_DataTransferCpltCallback(hal_adc_handle_t *hadc)
{
  (void)hadc;
  adc_tlm_block_event(1U);
}

/* Called from ADC1_IRQHandler for an overrun (OVR) and from GPDMA1_CH0_IRQHandler for a
   DMA transfer error (HAL ADC driver, adc_reg_dma_data_transfer_error_callback()). The
   active exception number tells the two apart: HAL_ADC_GetLastErrorCodes() accumulates
   since HAL_ADC_Init() and cannot count repeated events. */
void HAL_ADC_ErrorCallback(hal_adc_handle_t *hadc)
{
  (void)hadc;

  if (__get_IPSR() == ((uint32_t)ADC1_IRQn + 16U))
  {
    s_stats.adc_overruns++;
  }
  else
  {
    s_stats.dma_errors++;
  }
  adc_tlm_notify(EVT_ERROR, NULL);
}

/* End of HAL_ADC_REG_StopConv_DMA(): DMA abort complete (ISR) or abort refused (task). */
void HAL_ADC_REG_DataTransferStopCallback(hal_adc_handle_t *hadc)
{
  (void)hadc;
  adc_tlm_notify(EVT_STOPPED, NULL);
}

/* HAL DTS weak callback (USE_HAL_DTS_REGISTER_CALLBACKS = 0), DTS ISR context. */
void HAL_DTS_CpltCallback(hal_dts_handle_t *hdts, hal_dts_sensor_t sensor)
{
  TickType_t now = xTaskGetTickCountFromISR();

  (void)hdts;
  (void)sensor;

  if (s_stats.dts_events != 0U)
  {
    adc_tlm_update_period(now, s_last_dts_tick, &s_stats.dts_period_min_ms, &s_stats.dts_period_max_ms);
  }
  s_last_dts_tick = now;
  s_stats.dts_events++;
}

/* Task side ---------------------------------------------------------------------------*/
static void adc_tlm_read_calibration(void)
{
  /* Engineering area 0x08FFF8xx: covered by the generated MPU region 0 (0x08FFE000..
     0x08FFFFFF, read-only, normal memory non-cacheable), as in ST example 12939. */
  s_vrefint_cal = *LL_ADC_VREFINT_CAL_ADDR;
  s_ts_cal1     = *LL_ADC_TEMPSENSOR_CAL1_ADDR;
  s_ts_cal2     = *LL_ADC_TEMPSENSOR_CAL2_ADDR;

  /* Plausibility only (erased/blank values, inverted slope): 12-bit codes, TS_CAL2 > TS_CAL1. */
  s_stats.cal_valid = (s_vrefint_cal > 0U) && (s_vrefint_cal < 4095U)
                      && (s_ts_cal1 > 0U) && (s_ts_cal2 < 4095U) && (s_ts_cal2 > s_ts_cal1);
}

/* The generated mx_vrefbuf_init() ignores the result of HAL_VREFBUF_SetConfig() (VRR wait
   with a 1 ms timeout), so the reference is checked here before the ADC is started: internal
   mode, output ready (VRR) and a known voltage scale. No ADC data without a valid VREF+. */
static hal_status_t adc_tlm_check_vrefbuf(void)
{
  if ((HAL_VREFBUF_GetMode(HAL_VREFBUF) != HAL_VREFBUF_MODE_INT_VOLTAGE_REF)
      || (LL_VREFBUF_IsVREFReady(HAL_VREFBUF_GetLLInstance(HAL_VREFBUF)) == 0UL))
  {
    return HAL_ERROR;
  }

  switch (HAL_VREFBUF_GetVoltageScale(HAL_VREFBUF))
  {
    case HAL_VREFBUF_VOLTAGE_2_9V:   s_vref_mv = 2900U; break;
    case HAL_VREFBUF_VOLTAGE_2_5V:   s_vref_mv = 2500U; break;
    case HAL_VREFBUF_VOLTAGE_2_048V: s_vref_mv = 2048U; break;
    case HAL_VREFBUF_VOLTAGE_1_8V:   s_vref_mv = 1800U; break;
    default:                         return HAL_ERROR;
  }
  s_vref_trim = HAL_VREFBUF_GetTrimming(HAL_VREFBUF);
  return HAL_OK;
}

/* Bounded start-up (HAL waits of microseconds to ~1 ms on HAL_GetTick()), resumable: a
   failed step is retried on the next call, completed steps are not repeated. */
static bool adc_tlm_start(void)
{
  hal_adc_handle_t *hadc = mx_adc1_gethandle();
  hal_status_t status = HAL_OK;

  while ((s_start_step != STEP_DONE) && (status == HAL_OK))
  {
    switch (s_start_step)
    {
      case STEP_VREFBUF_CHECK: status = adc_tlm_check_vrefbuf(); break;
      case STEP_ADC_START:     status = HAL_ADC_Start(hadc); break;
      case STEP_ADC_CALIBRATE: status = HAL_ADC_Calibrate(hadc); break;
      case STEP_ADC_DMA_START:
        s_dma_tick_valid = false;
        status = HAL_ADC_REG_StartConv_DMA(hadc, (uint8_t *)s_adc_buf, sizeof(s_adc_buf));
        break;
      case STEP_TIM15_START:   status = HAL_TIM_Start(mx_tim15_gethandle()); break;
      case STEP_DTS_START:     status = HAL_DTS_StartSensor_IT(mx_dts_gethandle(), HAL_DTS_SENSOR_1); break;
      case STEP_TIM26_START:   status = HAL_TIM_Start(mx_tim26_gethandle()); break;
      default:                 status = HAL_ERROR; break;
    }

    if (status == HAL_OK)
    {
      s_start_step++;
    }
    else
    {
      s_stats.start_failures++;
      s_stats.last_failed_step = s_start_step;
    }
  }

  s_stats.running = (s_start_step == STEP_DONE);
  return s_stats.running;
}

/* Stop conversions and DMA, then restart them from the beginning of the buffer. TIM15
   keeps running: triggers while the conversions are stopped are ignored by the ADC. */
static void adc_tlm_restart(void)
{
  hal_adc_handle_t *hadc = mx_adc1_gethandle();
  uint32_t events = 0U;

  s_stats.restarts++;
  s_stats.running = false;

  (void)HAL_ADC_REG_StopConv_DMA(hadc);
  (void)xTaskNotifyWait(0U, EVT_STOPPED, &events, pdMS_TO_TICKS(ADC_TLM_STOP_TIMEOUT_MS));

  /* Drop block/error events of the stopped acquisition. */
  (void)ulTaskNotifyValueClear(NULL, EVT_BLOCKS | EVT_ERROR | EVT_STOPPED);

  /* Only the conversions and the DMA are restarted (TIM15, DTS and TIM26 keep running).
     If this fails, the next block timeout tries again. */
  s_dma_tick_valid = false;
  if (HAL_ADC_REG_StartConv_DMA(hadc, (uint8_t *)s_adc_buf, sizeof(s_adc_buf)) == HAL_OK)
  {
    s_stats.running = true;
  }
  else
  {
    s_stats.start_failures++;
    s_stats.last_failed_step = STEP_ADC_DMA_START;
  }
}

static bool adc_tlm_send_header(void)
{
  if (!usb_log_port_printf(USB_LOG_PORT_DATA,
                           "# adc_telemetry: ADC1 12-bit, TIM15 1000 seq/s, mean of %u seq per line; "
                           "VREF+=VREFBUF %umV trim=%u; VREFINT_CAL=%u@%umV (check only) "
                           "TS_CAL1=%u@%uC TS_CAL2=%u@%uC cal_valid=%u; DTS TIM26 10 Hz\r\n",
                           (unsigned int)ADC_TLM_SEQ_PER_BLOCK,
                           (unsigned int)s_vref_mv, (unsigned int)s_vref_trim,
                           (unsigned int)s_vrefint_cal, (unsigned int)LL_ADC_VREFINT_CAL_VREF,
                           (unsigned int)s_ts_cal1, (unsigned int)ADC_TLM_TS_CAL1_TEMP_C,
                           (unsigned int)s_ts_cal2, (unsigned int)ADC_TLM_TS_CAL2_TEMP_C,
                           (unsigned int)s_stats.cal_valid))
  {
    return false;
  }
  return usb_log_port_printf(USB_LOG_PORT_DATA,
                             "t_ms,block,seq,vrefint_raw,vsense_raw,vddcore_raw,vref_mv,vref_chk_mv,vddcore_mv,"
                             "t_adc_c,t_dts_c,dts_n,adc_ovr,dma_err,proc_ovr,restarts\r\n");
}

static void adc_tlm_process_block(uint32_t half)
{
  const uint16_t *p_seq = &s_adc_buf[half * ADC_TLM_SEQ_PER_BLOCK * ADC_TLM_CHANNELS];
  uint32_t sum[ADC_TLM_CHANNELS] = {0U, 0U, 0U};

  for (uint32_t i = 0U; i < ADC_TLM_SEQ_PER_BLOCK; i++)
  {
    for (uint32_t ch = 0U; ch < ADC_TLM_CHANNELS; ch++)
    {
      sum[ch] += p_seq[ch];
    }
    p_seq += ADC_TLM_CHANNELS;
  }

  const TickType_t block_tick  = s_block_tick[half];
  const uint32_t   block_event = s_block_event[half];

  const float vrefint_raw = (float)sum[RANK_VREFINT] / (float)ADC_TLM_SEQ_PER_BLOCK;
  const float vsense_raw  = (float)sum[RANK_VSENSE] / (float)ADC_TLM_SEQ_PER_BLOCK;
  const float vddcore_raw = (float)sum[RANK_VDDCORE] / (float)ADC_TLM_SEQ_PER_BLOCK;

  /* VREF+ = configured VREFBUF voltage (checked at start-up, step STEP_VREFBUF_CHECK). */
  const float vref_mv = (float)s_vref_mv;

  /* VDDCORE (ADC1 channel 17): RM0514 and DS14920 document no internal divider for this
     channel, so V = DATA x VREF+ / full scale (plausibility checked on hardware). */
  const float vddcore_mv = (vddcore_raw * vref_mv) / ADC_TLM_FULL_SCALE;

  float vref_chk_mv = NAN;
  float t_adc_c     = NAN;

  if (s_stats.cal_valid && (vrefint_raw > 0.0f))
  {
    /* Plausibility check only: VREF+ estimated from VREFINT and its factory calibration,
       VREFINT_CAL x VREFINT_CAL_VREF / VREFINT_DATA (LL_ADC_CALC_VREFANALOG_VOLTAGE).
       Not used for any conversion; compare with vref_mv. */
    vref_chk_mv = ((float)s_vrefint_cal * (float)LL_ADC_VREFINT_CAL_VREF) / vrefint_raw;

    /* Two-point formula of LL_ADC_CALC_TEMPERATURE(), in floating point: data rescaled to
       the calibration VREF+, then the line through (TS_CAL1, 30 C) and (TS_CAL2, 140 C). */
    const float ts_data = (vsense_raw * vref_mv) / (float)LL_ADC_TEMPSENSOR_CAL_VREF;
    t_adc_c = (((ts_data - (float)s_ts_cal1)
                * (float)(ADC_TLM_TS_CAL2_TEMP_C - ADC_TLM_TS_CAL1_TEMP_C))
               / (float)(s_ts_cal2 - s_ts_cal1))
              + (float)ADC_TLM_TS_CAL1_TEMP_C;
  }

  /* Latest DTS measurement; re-read if a new one completed meanwhile. HAL result: whole
     degrees Celsius (integer arithmetic in the HAL DTS driver). */
  float    t_dts_c = NAN;
  uint32_t dts_n;
  uint32_t dts_n_after;
  int32_t  dts_degc = 0;
  hal_status_t dts_status;
  do
  {
    dts_n      = s_stats.dts_events;
    dts_status = (dts_n != 0U) ? HAL_DTS_GetSensorTemperature(mx_dts_gethandle(), HAL_DTS_SENSOR_1, &dts_degc)
                               : HAL_ERROR;
    dts_n_after = s_stats.dts_events;
  } while (dts_n != dts_n_after);

  if (dts_status == HAL_OK)
  {
    t_dts_c = (float)dts_degc;
  }
  else if (dts_n != 0U)
  {
    s_stats.dts_errors++;
  }

  s_stats.blocks++;

  /* usb_log drops a queued message later in its TX task (DTR low, port fault), so a
     successful submission does not prove delivery. Any new drop on the data port since the
     previous line (possibly the header itself) makes the header go out again: a terminal
     opened at any time receives the header right before its first data line. */
  usb_log_stats_t port;
  usb_log_port_get_stats(USB_LOG_PORT_DATA, &port);
  const uint32_t drops = port.dropped_queue_full + port.dropped_not_ready + port.dropped_fault
                         + port.dropped_invalid;
  if (drops != s_data_port_drops)
  {
    s_data_port_drops = drops;
    s_header_pending  = true;
  }

  if (s_header_pending)
  {
    s_header_pending = !adc_tlm_send_header();
  }

  bool sent = !s_header_pending
              && usb_log_port_printf(USB_LOG_PORT_DATA,
                                     "%lu,%lu,%lu,%.2f,%.2f,%.2f,%.0f,%.1f,%.1f,%.2f,%.0f,%lu,%lu,%lu,%lu,%lu\r\n",
                                     (unsigned long)(block_tick * portTICK_PERIOD_MS),
                                     (unsigned long)s_stats.blocks,
                                     (unsigned long)(block_event * ADC_TLM_SEQ_PER_BLOCK),
                                     (double)vrefint_raw, (double)vsense_raw, (double)vddcore_raw,
                                     (double)vref_mv, (double)vref_chk_mv, (double)vddcore_mv, (double)t_adc_c, (double)t_dts_c,
                                     (unsigned long)dts_n,
                                     (unsigned long)s_stats.adc_overruns, (unsigned long)s_stats.dma_errors,
                                     (unsigned long)s_stats.proc_overruns, (unsigned long)s_stats.restarts);
  if (!sent)
  {
    s_stats.lines_dropped++;
    s_header_pending = true;  /* port closed or queue full: repeat the header once it works */
  }

  uint32_t latency_ms = (uint32_t)((xTaskGetTickCount() - block_tick) * portTICK_PERIOD_MS);
  if (latency_ms > s_stats.latency_max_ms)
  {
    s_stats.latency_max_ms = latency_ms;
  }
}

static void adc_tlm_task(void *argument)
{
  (void)argument;

  adc_tlm_read_calibration();

  while (!adc_tlm_start())
  {
    vTaskDelay(pdMS_TO_TICKS(ADC_TLM_RETRY_DELAY_MS));
  }

  for (;;)
  {
    uint32_t events = 0U;

    if (xTaskNotifyWait(0U, EVT_BLOCKS | EVT_ERROR | EVT_STOPPED, &events,
                        pdMS_TO_TICKS(ADC_TLM_BLOCK_TIMEOUT_MS)) == pdFALSE)
    {
      s_stats.timeouts++;
      adc_tlm_restart();
      continue;
    }

    if ((events & EVT_ERROR) != 0U)
    {
      adc_tlm_restart();
      continue;
    }

    uint32_t blocks = events & EVT_BLOCKS;
    if (blocks == EVT_BLOCKS)
    {
      /* More than one block late (already counted as processing overrun): report only
         the most recent block, the older one is being overwritten. */
      adc_tlm_process_block((s_block_event[1] > s_block_event[0]) ? 1U : 0U);
    }
    else if (blocks != 0U)
    {
      adc_tlm_process_block((blocks == EVT_BLOCK_1) ? 1U : 0U);
    }
    else
    {
      /* EVT_STOPPED outside a restart: nothing to do. */
    }
  }
}

bool adc_telemetry_init(void)
{
  s_stats.block_period_min_ms = UINT32_MAX;
  s_stats.dts_period_min_ms   = UINT32_MAX;

  s_task = xTaskCreateStatic(adc_tlm_task, "adc_tlm", ADC_TLM_TASK_STACK, NULL,
                             ADC_TLM_TASK_PRIORITY, s_task_stack, &s_task_tcb);
  return s_task != NULL;
}

void adc_telemetry_get_stats(adc_telemetry_stats_t *p_stats)
{
  if (p_stats != NULL)
  {
    taskENTER_CRITICAL();
    *p_stats = s_stats;
    taskEXIT_CRITICAL();
  }
}

uint32_t adc_telemetry_stack_free(void)
{
  if (s_task == NULL)
  {
    return 0U;
  }
  return (uint32_t)uxTaskGetStackHighWaterMark(s_task) * (uint32_t)sizeof(StackType_t);
}
