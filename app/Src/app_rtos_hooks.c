/**
  * @file    app_rtos_hooks.c
  * @brief   FreeRTOS application hooks (user-owned implementations).
  */
#include "app_rtos_hooks.h"

#include "stm32_hal.h"   /* CMSIS core: __disable_irq(), __BKPT(), DCB */

volatile app_stack_overflow_info_t g_stack_overflow;

void app_stack_overflow_hook(TaskHandle_t task, char *task_name)
{
  /* Stop everything first: interrupts and the scheduler must not run on a corrupted stack. */
  __disable_irq();

  g_stack_overflow.count++;
  g_stack_overflow.task = task;
  for (uint32_t i = 0U; i < (uint32_t)configMAX_TASK_NAME_LEN; i++)
  {
    const char c = (task_name != NULL) ? task_name[i] : '\0';

    g_stack_overflow.name[i] = c;
    if (c == '\0')
    {
      break;
    }
  }
  g_stack_overflow.name[configMAX_TASK_NAME_LEN - 1U] = '\0';

  /* Halt in the debugger if one is attached (a BKPT without debugger would escalate to
     HardFault). Inspect g_stack_overflow, then the task's TCB/stack. */
  if ((DCB->DHCSR & DCB_DHCSR_C_DEBUGEN_Msk) != 0U)
  {
    __BKPT(0);
  }

  /* Terminal state: the heartbeat LED stops toggling, USB stops responding. */
  for (;;)
  {
  }
}
