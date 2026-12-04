/**
  * @file    heartbeat.h
  * @brief   USB-independent heartbeat task: blinks USER_LED and emits periodic diagnostics.
  */
#ifndef HEARTBEAT_H
#define HEARTBEAT_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HEARTBEAT_PERIOD_MS        500U   /* LED toggle period (1 Hz blink)        */
#define HEARTBEAT_DIAG_EVERY       10U    /* diagnostic message every 10 periods   */
#define HEARTBEAT_DATA_TEST_EVERY  2U     /* data-port test line every 2 periods   */
#define HEARTBEAT_TASK_PRIORITY    3U
#define HEARTBEAT_TASK_STACK       384U   /* words                                 */

typedef struct
{
  uint32_t ticks;         /* completed periods                                    */
  uint32_t missed;        /* periods where xTaskDelayUntil() did not block         */
  uint32_t max_late_ms;   /* worst wake-up lateness versus the scheduled time      */
} heartbeat_stats_t;

/** Create the heartbeat task. Call once before the scheduler starts. */
bool heartbeat_init(void);

/** Copy the current counters (also visible to a debugger as g_heartbeat_stats). */
void heartbeat_get_stats(heartbeat_stats_t *p_stats);

#ifdef __cplusplus
}
#endif

#endif /* HEARTBEAT_H */
