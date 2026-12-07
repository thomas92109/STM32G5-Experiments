/**
  * @file    app_main.c
  * @brief   Application start-up: tasks, USBX, FreeRTOS scheduler.
  *
  * Sequence:
  *   main() -> mx_system_init() [generated, incl. USB_DRD_FS PCD + PMA table]
  *   -> post_system_init_hook() [clock_recovery.c]
  *   -> app_main(): usb_log (two ports) + heartbeat + ADC telemetry tasks,
  *      usb_device_init() [app-owned: USBX memory, descriptors, device stack, two CDC ACM
  *      classes, start task], vTaskStartScheduler().
  * ADC1/GPDMA/TIM15/TIM26/DTS are initialized by mx_system_init(); the ADC telemetry task
  * starts the acquisition once the scheduler runs (HAL timeouts need the TIM6 tick).
  * The USB peripheral is started (HAL_PCD_Start) by the usb_device start task once the
  * scheduler runs. The generated app_usbx_init() is not used (docs/MANUAL_STEPS.md).
  */
#include "app_main.h"

#include "FreeRTOS.h"
#include "task.h"

#include "stm32_hal.h"
#include "mx_gpio_default.h"
#include "adc_telemetry.h"
#include "heartbeat.h"
#include "usb_device.h"
#include "usb_log.h"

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
  if (!usb_log_init() || !heartbeat_init() || !adc_telemetry_init())
  {
    app_startup_failed();
  }

  if (!usb_device_init())
  {
    app_startup_failed();
  }

  vTaskStartScheduler();

  /* Only reached if the scheduler could not start. */
  app_startup_failed();
}
