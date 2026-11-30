/**
  * @file    usb_log_cdc_hooks.h
  * @brief   Entry points called from the generated USBX CDC ACM callbacks.
  *
  * generated/middleware/mx_usbx_device_cdc_acm.c is patched by
  * tools/apply_generated_patches.py to forward usbd_cdc_acm_activate() and
  * usbd_cdc_acm_deactivate() here (approved exception, AGENTS.md section 2).
  * Both may run in USB interrupt context (bus reset / disconnect / SET_CONFIGURATION).
  */
#ifndef USB_LOG_CDC_HOOKS_H
#define USB_LOG_CDC_HOOKS_H

#ifdef __cplusplus
extern "C" {
#endif

void usb_log_cdc_activated(void *cdc_acm_instance);
void usb_log_cdc_deactivated(void *cdc_acm_instance);

#ifdef __cplusplus
}
#endif

#endif /* USB_LOG_CDC_HOOKS_H */
