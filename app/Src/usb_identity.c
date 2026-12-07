/**
  * @file    usb_identity.c
  * @brief   USB serial number from the 96-bit MCU UID and the USBX string framework.
  *          See usb_identity.h and docs/usb-device-identity.md.
  *
  * The ST descriptor library builds the device and configuration descriptors (VID, PID,
  * string indices 1..3, iInterface from the interface handles), but takes the serial
  * number from a compile-time macro. This module therefore supplies the string framework
  * passed to ux_device_stack_initialize(): manufacturer and product from the CubeMX2
  * macros, the UID serial number and the two interface strings.
  *
  * USBX string framework layout (ux_device_stack_descriptor_send.c): per string
  * [language ID, 2 bytes little endian][index][length][ASCII characters]; USBX expands the
  * characters to UTF-16 when the host requests the descriptor.
  */
#include "usb_identity.h"

#include <string.h>

#include "stm32_hal.h"
#include "mx_usbx_device.h"   /* USBD_MANUFACTURER_STRING, USBD_PRODUCT_STRING, USBD_LANG_ID_STRING,
                                 USBD_IDX_*_STR (CubeMX2 + ST descriptor library) */

#define STR_LEN(s)  (sizeof(s) - 1U)

_Static_assert(STR_LEN(USBD_MANUFACTURER_STRING) <= USB_IDENTITY_STRING_MAX, "manufacturer string too long");
_Static_assert(STR_LEN(USBD_PRODUCT_STRING) <= USB_IDENTITY_STRING_MAX, "product string too long");
_Static_assert(STR_LEN(USB_IDENTITY_IF_STR_DEBUG) <= USB_IDENTITY_STRING_MAX, "debug interface string too long");
_Static_assert(STR_LEN(USB_IDENTITY_IF_STR_DATA) <= USB_IDENTITY_STRING_MAX, "data interface string too long");
_Static_assert((USBD_IDX_MANUFACTURE_STR == 1U) && (USBD_IDX_PRODUCT_STR == 2U) && (USBD_IDX_SERIAL_STR == 3U),
               "device descriptor string indices changed in the ST descriptor library");

#define ENTRY_HEADER  4U  /* language ID (2) + index (1) + length (1) */
#define FRAMEWORK_SIZE ((5U * ENTRY_HEADER) + STR_LEN(USBD_MANUFACTURER_STRING) + STR_LEN(USBD_PRODUCT_STRING) \
                        + USB_IDENTITY_SERIAL_LEN + STR_LEN(USB_IDENTITY_IF_STR_DEBUG)                        \
                        + STR_LEN(USB_IDENTITY_IF_STR_DATA))

static uint8_t  s_framework[FRAMEWORK_SIZE];
static uint32_t s_framework_length;
static char     s_serial[USB_IDENTITY_SERIAL_LEN + 1U];

static void usb_identity_append(uint8_t index, const char *text, uint32_t length)
{
  uint8_t *p = &s_framework[s_framework_length];

  p[0] = (uint8_t)((uint32_t)USBD_LANG_ID_STRING & 0xFFU);
  p[1] = (uint8_t)(((uint32_t)USBD_LANG_ID_STRING >> 8) & 0xFFU);
  p[2] = index;
  p[3] = (uint8_t)length;
  (void)memcpy(&p[ENTRY_HEADER], text, length);
  s_framework_length += ENTRY_HEADER + length;
}

/* Eight uppercase hex digits, most significant first. */
static void usb_identity_hex32(uint32_t value, char *p_out)
{
  static const char digits[] = "0123456789ABCDEF";

  for (uint32_t i = 0U; i < 8U; i++)
  {
    p_out[i] = digits[(value >> (28U - (4U * i))) & 0xFU];
  }
}

bool usb_identity_init(void)
{
  hal_device_uid_t uid;

  /* UID at 0x08FFF800 (word reads; covered by the generated read-only MPU region 0). */
  if (HAL_GetDeviceUniqueID(&uid) != HAL_OK)
  {
    return false;
  }

  /* Serial = the 96-bit UID as one hexadecimal number, UID[95:64] first:
     word 2 (lot number, ASCII), word 1 (wafer number, lot number), word 0 (X/Y). */
  usb_identity_hex32(uid.uid_2, &s_serial[0]);
  usb_identity_hex32(uid.uid_1, &s_serial[8]);
  usb_identity_hex32(uid.uid_0, &s_serial[16]);
  s_serial[USB_IDENTITY_SERIAL_LEN] = '\0';

  s_framework_length = 0U;
  usb_identity_append((uint8_t)USBD_IDX_MANUFACTURE_STR, USBD_MANUFACTURER_STRING, STR_LEN(USBD_MANUFACTURER_STRING));
  usb_identity_append((uint8_t)USBD_IDX_PRODUCT_STR, USBD_PRODUCT_STRING, STR_LEN(USBD_PRODUCT_STRING));
  usb_identity_append((uint8_t)USBD_IDX_SERIAL_STR, s_serial, USB_IDENTITY_SERIAL_LEN);
  usb_identity_append((uint8_t)USB_IDENTITY_IDX_IF_DEBUG, USB_IDENTITY_IF_STR_DEBUG, STR_LEN(USB_IDENTITY_IF_STR_DEBUG));
  usb_identity_append((uint8_t)USB_IDENTITY_IDX_IF_DATA, USB_IDENTITY_IF_STR_DATA, STR_LEN(USB_IDENTITY_IF_STR_DATA));

  return s_framework_length == FRAMEWORK_SIZE;
}

const uint8_t *usb_identity_string_framework(void)
{
  return s_framework;
}

uint32_t usb_identity_string_framework_length(void)
{
  return s_framework_length;
}

const char *usb_identity_serial(void)
{
  return s_serial;
}
