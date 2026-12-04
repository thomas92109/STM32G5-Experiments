/**
  * @file    app_rtos_hooks.h
  * @brief   FreeRTOS application hooks (user-owned implementations).
  *
  * CubeMX2 1.2.0 generates vApplicationStackOverflowHook() as a non-weak function in
  * generated/middleware/mx_freertos_app.c; the approved patch
  * "freertos-stack-overflow-forward" (tools/apply_generated_patches.py) makes it forward
  * to app_stack_overflow_hook() below.
  */
#ifndef APP_RTOS_HOOKS_H
#define APP_RTOS_HOOKS_H

#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Overflow record for debugger inspection. Zeroed at reset (.bss); written once by the
  * hook, which then halts, so it stays valid until the next reset. */
typedef struct
{
  uint32_t     count;                          /* overflows reported (1 at most: the hook halts) */
  TaskHandle_t task;                           /* offending task handle (its TCB)                */
  char         name[configMAX_TASK_NAME_LEN];  /* offending task name, NUL terminated            */
} app_stack_overflow_info_t;

extern volatile app_stack_overflow_info_t g_stack_overflow;

/**
  * Called by the kernel (via the generated vApplicationStackOverflowHook()) when
  * configCHECK_FOR_STACK_OVERFLOW = 2 detects a task stack overflow at a context switch.
  * Records the task, masks interrupts, breaks into an attached debugger and halts.
  * No USB logging: the system state is no longer trustworthy.
  */
void app_stack_overflow_hook(TaskHandle_t task, char *task_name) __attribute__((noreturn));

#ifdef __cplusplus
}
#endif

#endif /* APP_RTOS_HOOKS_H */
