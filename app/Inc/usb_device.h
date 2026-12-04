/**
  * @file    usb_device.h
  * @brief   App-owned USBX device initialization: composite device with two CDC ACM
  *          functions (debug log port + data port).
  *
  * Replaces the generated app_usbx_init()/app_usbx_device_init() because CubeMX2 1.2.0
  * generates only one CDC ACM instance (docs/MANUAL_STEPS.md). CubeMX2 still owns the
  * USB peripheral (USB_DRD_FS.DEVICE, incl. the PMA table), the USBX configuration
  * (ux_user.h, memory pool size) and the first CDC ACM function's endpoints.
  */
#ifndef USB_DEVICE_H
#define USB_DEVICE_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Second CDC ACM function (data port). Must match CubeMX2 USB_DRD_FS.DEVICE
   basic/pma_settings entries 6..8 (EP3 IN, EP3 OUT, EP4 IN). */
#define USB_DEVICE_CDC2_EPNTF_ADDR   0x83U   /* interrupt IN, notification */
#define USB_DEVICE_CDC2_EPOUT_ADDR   0x03U   /* bulk OUT                   */
#define USB_DEVICE_CDC2_EPIN_ADDR    0x84U   /* bulk IN                    */

#define USB_DEVICE_START_TASK_STACK     256U /* words */
#define USB_DEVICE_START_TASK_PRIORITY  2U

/**
  * Check the PMA layout, initialize USBX (memory pool, descriptors of both CDC ACM
  * functions, device stack, two CDC ACM class instances) and create the start task that
  * starts the device controller once the scheduler runs. Call once before the scheduler
  * starts. Returns false on any error (nothing is started then).
  */
bool usb_device_init(void);

/** USBX status of the device controller start (ux_dcd_stm32_initialize), 0xFFFFFFFF before
  * it ran. Watch it with a debugger if no COM port appears. */
extern volatile uint32_t g_usb_device_start_status;

/** Minimum free stack of the start task in bytes, recorded just before it deletes itself
  * (0 before it ran). */
extern volatile uint32_t g_usb_device_start_stack_free;

#ifdef __cplusplus
}
#endif

#endif /* USB_DEVICE_H */
