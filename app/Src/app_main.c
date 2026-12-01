/**
  * @file    app_main.c
  * @brief   Application start-up: tasks, USBX, FreeRTOS scheduler.
  *
  * Sequence (as in ST example usbx_device_cdc_acm_uart_freertos):
  *   main() -> mx_system_init() [generated] -> post_system_init_hook() [clock_recovery.c]
  *   -> app_main(): usb_log + heartbeat tasks, app_usbx_init() [generated: USBX memory,
  *      device stack, CDC ACM class, device thread], vTaskStartScheduler().
  * The USB peripheral is started (HAL_PCD_Start) by the generated USBX device thread
  * once the scheduler runs.
  */
#include "app_main.h"

#include "FreeRTOS.h"
#include "task.h"

#include "mx_gpio_default.h"
#include "mx_usbx_app.h"
#include "heartbeat.h"
#include "usb_log.h"

extern bool stall_test_init(void); /* THROWAWAY: scratch branch only */

/* Start-up failure before or instead of the scheduler: fast LED blink forever.
   HAL_Delay() busy-waits on the TIM6 time base; acceptable only in this terminal
   error path, where no other task can run. */
static void app_startup_failed(void) __attribute__((noreturn));
static void app_startup_failed(void)
{
  for (;;)
  {
    HAL_GPIO_TogglePin(USER_LED_PORT, USER_LED_PIN);
    HAL_Delay(100U);
  }
}

void app_main(void)
{
  if (!usb_log_init() || !heartbeat_init() || !stall_test_init())
  {
    app_startup_failed();
  }

  if (app_usbx_init() != UX_SUCCESS)
  {
    app_startup_failed();
  }

  vTaskStartScheduler();

  /* Only reached if the scheduler could not start. */
  app_startup_failed();
}
