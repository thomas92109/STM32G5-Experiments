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

/* USB manager task: starts the device controller, then handles recovery (same stack as the
   former one-shot start task). */
#define USB_DEVICE_MGR_TASK_STACK          256U  /* words */
#define USB_DEVICE_MGR_TASK_PRIORITY       2U

/* Recovery policy: a complete USBX device-subsystem restart when every CDC ACM port has
   latched its write-timeout fault. */
#define USB_DEVICE_RECOVERY_DETACH_MS      500U  /* pull-up off before the restart          */
#define USB_DEVICE_RECOVERY_MAX_ATTEMPTS   3U    /* restart attempts per incident           */
#define USB_DEVICE_RECOVERY_RETRY_MS       1000U /* wait after a failed attempt             */

/* Step of a failed restart attempt (usb_device_stats_t.last_failed_step). */
#define USB_DEVICE_STEP_NONE               0U
#define USB_DEVICE_STEP_TEARDOWN           1U    /* disconnect, DCD/class/stack uninit      */
#define USB_DEVICE_STEP_STACK_START        2U    /* stack init, class registration          */
#define USB_DEVICE_STEP_DCD_START          3U    /* ux_dcd_stm32_initialize (HAL_PCD_Start) */

/** Recovery counters (snapshot copy). */
typedef struct
{
  uint32_t incidents;          /* every port latched -> recovery started                */
  uint32_t recoveries;         /* successful complete restarts                          */
  uint32_t recovery_failures;  /* failed restart attempts                               */
  uint32_t last_status;        /* USBX status of the last failed attempt                */
  uint32_t last_failed_step;   /* USB_DEVICE_STEP_* of the last failed attempt          */
  uint32_t last_recovery_tick; /* FreeRTOS tick of the last successful restart          */
  bool     given_up;           /* retry policy exhausted: no more recovery until reset   */
} usb_device_stats_t;

/**
  * Check the PMA layout, initialize USBX (memory pool, descriptors of both CDC ACM
  * functions, device stack, two CDC ACM class instances) and create the manager task that
  * starts the device controller once the scheduler runs and later handles recovery. Call
  * once before the scheduler starts. Returns false on any error (nothing is started then).
  */
bool usb_device_init(void);

/** Copy the recovery counters. */
void usb_device_get_stats(usb_device_stats_t *p_stats);

/** Minimum free stack ever of the manager task, in bytes (0 if not created). */
uint32_t usb_device_mgr_stack_free(void);

/** USBX status of the first device controller start (ux_dcd_stm32_initialize), 0xFFFFFFFF
  * before it ran. Watch it with a debugger if no COM port appears. */
extern volatile uint32_t g_usb_device_start_status;

#ifdef __cplusplus
}
#endif

#endif /* USB_DEVICE_H */
