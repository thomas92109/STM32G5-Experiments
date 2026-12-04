/**
  * @file    usb_log_cdc_hooks.h
  * @brief   CDC ACM activate/deactivate entry points of usb_log.
  *
  * Called from the CDC ACM class callbacks registered by app/Src/usb_device.c (one
  * parameter set per port). They may run in USB interrupt context (bus reset /
  * disconnect / SET_CONFIGURATION).
  */
#ifndef USB_LOG_CDC_HOOKS_H
#define USB_LOG_CDC_HOOKS_H

#include "usb_log.h"

#ifdef __cplusplus
extern "C" {
#endif

void usb_log_port_cdc_activated(usb_log_port_t port, void *cdc_acm_instance);
void usb_log_port_cdc_deactivated(usb_log_port_t port, void *cdc_acm_instance);

#ifdef __cplusplus
}
#endif

#endif /* USB_LOG_CDC_HOOKS_H */
