/**
  * @file    usb_identity.h
  * @brief   USB device identity: serial number from the 96-bit MCU UID and the USBX string
  *          framework (manufacturer, product, serial, one string per CDC ACM function).
  *
  * Where each identity item is configured (docs/usb-device-identity.md):
  *   VID, PID, manufacturer, product, language ID: CubeMX2 USBX
  *     core/basic/device_class/device_descriptor_config/more/usbd_* (generated into
  *     ux_stm32_device_descriptors_config.h; device descriptor built by the ST library).
  *   Serial number: HAL_GetDeviceUniqueID(), 24 uppercase hex digits, never truncated.
  *     The CubeMX2 usbd_serial_number value is a placeholder and is not sent.
  *   Interface strings: below (CubeMX2 1.2.0 has no per-interface string setting and
  *     generates one CDC ACM function only).
  *
  * DEVELOPMENT ONLY: the VID/PID configured in CubeMX2 is 0x1209:0x0001, the pid.codes
  * "Test PID". It is not unique and MUST NOT be used on a device that is redistributed,
  * sold or manufactured (https://pid.codes/1209/0001/).
  */
#ifndef USB_IDENTITY_H
#define USB_IDENTITY_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Interface strings (iInterface of both interfaces of each CDC ACM function). Windows
   reports the first one as the function's bus-reported description; ASCII, at most
   USB_IDENTITY_STRING_MAX characters. */
#define USB_IDENTITY_IF_STR_DEBUG   "NUCLEO-G564RE Debug Log"
#define USB_IDENTITY_IF_STR_DATA    "NUCLEO-G564RE ADC Telemetry"

/* String indices: 1..3 are fixed by the ST descriptor library device descriptor
   (USBD_IDX_MANUFACTURE_STR, USBD_IDX_PRODUCT_STR, USBD_IDX_SERIAL_STR). */
#define USB_IDENTITY_IDX_IF_DEBUG   4U
#define USB_IDENTITY_IDX_IF_DATA    5U

#define USB_IDENTITY_SERIAL_LEN     24U   /* 96-bit UID as hexadecimal digits */
#define USB_IDENTITY_STRING_MAX     126U  /* USB string descriptor: 2 + 2 x 126 <= 255 B */

/** Read the UID and build the string framework. Call once before the USBX device stack
  * is initialized (task or start-up context). Returns false if the UID cannot be read. */
bool usb_identity_init(void);

/** USBX string framework (valid after usb_identity_init(), constant afterwards: the same
  * framework is used for every USBX initialization, including subsystem recovery). */
const uint8_t *usb_identity_string_framework(void);
uint32_t usb_identity_string_framework_length(void);

/** Serial number string, NUL-terminated (empty before usb_identity_init()). */
const char *usb_identity_serial(void);

#ifdef __cplusplus
}
#endif

#endif /* USB_IDENTITY_H */
