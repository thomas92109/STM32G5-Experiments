/**
  * @file    stall_test.c
  * @brief   THROWAWAY test task for the USB stall test (scratch branch only, never on main).
  *
  * Submits one long log line every STALL_TEST_PERIOD_MS (about 12 KB/s), so that a host that
  * stops reading fills its buffers within seconds. Priority 2: below the heartbeat (3), above
  * the USB TX task (1). While USB is stalled the queue fills (dropped_queue_full rises) and the
  * latched fault eventually stops logging; this task and the heartbeat must keep their rates.
  */
#include "FreeRTOS.h"
#include "task.h"

#include "usb_log.h"

#define STALL_TEST_PERIOD_MS   10U
#define STALL_TEST_PRIORITY    2U
#define STALL_TEST_STACK       384U /* words */

static StaticTask_t s_tcb;
static StackType_t  s_stack[STALL_TEST_STACK];

/* Read with the debugger: number of submit attempts and how many were rejected. */
volatile uint32_t g_stall_test_attempts;
volatile uint32_t g_stall_test_rejected;

static void stall_test_task(void *argument)
{
  TickType_t wake = xTaskGetTickCount();

  (void)argument;

  for (;;)
  {
    (void)xTaskDelayUntil(&wake, pdMS_TO_TICKS(STALL_TEST_PERIOD_MS));

    g_stall_test_attempts++;
    if (!usb_log_printf("T%07lu 0123456789012345678901234567890123456789"
                        "0123456789012345678901234567890123456789"
                        "0123456789012345678901234567890123456789\r\n",
                        (unsigned long)g_stall_test_attempts))
    {
      g_stall_test_rejected++;
    }
  }
}

bool stall_test_init(void)
{
  return xTaskCreateStatic(stall_test_task, "stall_test", STALL_TEST_STACK, NULL,
                           STALL_TEST_PRIORITY, s_stack, &s_tcb) != NULL;
}
