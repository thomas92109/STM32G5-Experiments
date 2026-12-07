/**
  * @file    adc_telemetry.h
  * @brief   Internal analog telemetry: ADC1 (VREFINT, VSENSE, VDDCORE) and the digital
  *          temperature sensor (DTS), reported as CSV on the second CDC ACM port (data).
  *
  * Acquisition (configured in CubeMX2, docs/baseline-configuration.md section 15):
  *   TIM15 TRGO 1 kHz -> ADC1 regular sequence (3 ranks, 12 bit) -> GPDMA1_CH0 circular
  *   (linked list) into a 200-sequence buffer. Half-transfer / transfer-complete interrupts
  *   notify the ADC telemetry task every 100 sequences (100 ms); no per-conversion interrupt.
  *   TIM26 TRGO 10 Hz -> DTS measurement -> DTS end-of-measure interrupt.
  *
  * The task averages 100 samples per channel, computes VREF+, VDDCORE and the analog die
  * temperature from the factory calibration values, reads the latest DTS temperature and
  * submits one CSV line per block (10 Hz) to usb_log (USB_LOG_PORT_DATA) without waiting.
  */
#ifndef ADC_TELEMETRY_H
#define ADC_TELEMETRY_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ADC_TLM_CHANNELS        3U     /* ranks 1..3: VREFINT, VSENSE, VDDCORE (CubeMX2)   */
#define ADC_TLM_SEQ_PER_BLOCK   100U   /* sequences averaged per report (half buffer)      */
#define ADC_TLM_SEQ_IN_BUFFER   (2U * ADC_TLM_SEQ_PER_BLOCK)  /* circular DMA buffer      */
#define ADC_TLM_TASK_PRIORITY   2U
#define ADC_TLM_TASK_STACK      512U   /* words                                            */
#define ADC_TLM_BLOCK_TIMEOUT_MS 500U  /* no DMA event for this long: restart acquisition  */

/** Counters and timing, readable at any time (snapshot copy). */
typedef struct
{
  uint32_t dma_events;          /* half/complete DMA events since start (x100 = sequences) */
  uint32_t blocks;              /* blocks processed and reported                          */
  uint32_t adc_overruns;        /* ADC OVR: a conversion result was not read by the DMA   */
  uint32_t dma_errors;          /* GPDMA transfer errors                                  */
  uint32_t proc_overruns;       /* DMA event while the previous block was still pending   */
  uint32_t timeouts;            /* no DMA event within ADC_TLM_BLOCK_TIMEOUT_MS           */
  uint32_t restarts;            /* acquisition restarted after an error or timeout        */
  uint32_t start_failures;      /* failed start attempts (last failed step below)         */
  uint32_t last_failed_step;
  uint32_t block_period_min_ms; /* interval between DMA events (expected 100 ms)          */
  uint32_t block_period_max_ms;
  uint32_t latency_max_ms;      /* DMA event to end of block processing                   */
  uint32_t dts_events;          /* DTS measurements completed                             */
  uint32_t dts_period_min_ms;   /* interval between DTS measurements (expected 100 ms)    */
  uint32_t dts_period_max_ms;
  uint32_t dts_errors;          /* HAL_DTS_GetSensorTemperature() failures                */
  uint32_t lines_dropped;       /* CSV lines refused by usb_log (port closed, queue full) */
  bool     running;             /* acquisition started                                    */
  bool     cal_valid;           /* factory calibration values passed the range check      */
} adc_telemetry_stats_t;

/** Create the ADC telemetry task (static). Call once before the scheduler starts; the
  * peripherals (ADC1, GPDMA1_CH0, TIM15, TIM26, DTS) must be initialized by mx_system_init().
  * The task starts the acquisition once the scheduler runs. */
bool adc_telemetry_init(void);

/** Copy the current counters. */
void adc_telemetry_get_stats(adc_telemetry_stats_t *p_stats);

/** Minimum free stack ever of the telemetry task, in bytes (0 if not created). */
uint32_t adc_telemetry_stack_free(void);

#ifdef __cplusplus
}
#endif

#endif /* ADC_TELEMETRY_H */
