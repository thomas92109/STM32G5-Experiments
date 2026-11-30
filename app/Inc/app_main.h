/**
  * @file    app_main.h
  * @brief   Application start-up, called from main() after mx_system_init().
  */
#ifndef APP_MAIN_H
#define APP_MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/** Create the application tasks, initialize USBX and start the FreeRTOS scheduler. Never returns. */
void app_main(void) __attribute__((noreturn));

#ifdef __cplusplus
}
#endif

#endif /* APP_MAIN_H */
