/**
  * @file    usb_log.h
  * @brief   Asynchronous text output over the two USBX CDC ACM virtual COM ports.
  *
  * Two independent ports (docs/usb-transmission-architecture.md):
  *   USB_LOG_PORT_DEBUG  first CDC ACM function: debug log (usb_log_* API, unchanged)
  *   USB_LOG_PORT_DATA   second CDC ACM function: measurement data (usb_log_port_* API)
  *
  * Per port: a bounded static queue, a dedicated low-priority TX task (the only caller
  * of the blocking USBX write API for that port), the active CDC ACM instance, the DTR
  * gate, the counters and the latched write-timeout fault. Producers submit fixed-size
  * messages without waiting. Text formatting is shared and serialized (newlib).
  */
#ifndef USB_LOG_H
#define USB_LOG_H

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define USB_LOG_MSG_SIZE           256U   /* bytes per queue element (length + text)   */
#define USB_LOG_TEXT_MAX           (USB_LOG_MSG_SIZE - 1U)
#define USB_LOG_DEBUG_QUEUE_LENGTH 16U    /* messages (16 x 256 B = 4 KiB)             */
#define USB_LOG_DATA_QUEUE_LENGTH  8U     /* messages (8 x 256 B = 2 KiB)              */
#define USB_LOG_TX_TIMEOUT_MS      100U   /* finite USBX write timeout                 */
#define USB_LOG_TX_TASK_PRIORITY   1U     /* lowest application priority (idle = 0)    */
#define USB_LOG_TX_TASK_STACK      512U   /* words, per port                           */

/** CDC ACM ports, in USB interface order (port 0 = interfaces 0/1, port 1 = 2/3). */
typedef enum
{
  USB_LOG_PORT_DEBUG = 0,
  USB_LOG_PORT_DATA  = 1,
  USB_LOG_PORT_COUNT
} usb_log_port_t;

/** Counters of one port, readable at any time (snapshot copy). */
typedef struct
{
  uint32_t submitted;          /* messages accepted into the queue                     */
  uint32_t dropped_queue_full; /* queue full at submission                             */
  uint32_t dropped_not_ready;  /* not configured or host port closed (DTR = 0)         */
  uint32_t dropped_fault;      /* port suspended by its latched fault                  */
  uint32_t dropped_invalid;    /* ISR context, formatting error or scheduler state     */
  uint32_t truncated;          /* messages shortened to USB_LOG_TEXT_MAX               */
  uint32_t sent;               /* messages fully written                               */
  uint32_t sent_bytes;
  uint32_t partial;            /* write succeeded with fewer bytes than requested      */
  uint32_t timeouts;           /* write timed out (latches the fault)                  */
  uint32_t tx_errors;          /* other write/ioctl errors (disconnect, bus reset ...) */
  uint32_t activations;        /* CDC ACM activate events                              */
  uint32_t deactivations;      /* CDC ACM deactivate events                            */
  uint32_t last_error;         /* last USBX status code other than UX_SUCCESS          */
  uint32_t recoveries;         /* fault cleared by a USB subsystem restart             */
  bool     fault;              /* latched: no USBX write on this port until the USB
                                  subsystem is restarted (usb_device) or MCU reset    */
} usb_log_stats_t;

/** Called from a TX task (task context) right after it latched its port's fault. */
typedef void (*usb_log_fault_listener_t)(usb_log_port_t port);

/** Create the queues, the format mutex and both TX tasks. Call once before the scheduler starts. */
bool usb_log_init(void);

/* Any port ------------------------------------------------------------------*/
/** Submit raw text (task context). Never waits. Returns false if the message was dropped. */
bool usb_log_port_write(usb_log_port_t port, const char *text, size_t length);

/** Format with vsnprintf() and submit (task context, scheduler running). Never waits for
  * queue space or USB; may wait briefly for the shared format mutex. %f/%e/%g are supported
  * (-u _printf_float) and use the newlib heap (linker HEAP_SIZE, docs/KNOWN_ISSUES.md #6).
  * A message longer than USB_LOG_TEXT_MAX is cut; when the format ends with CR LF the cut
  * message keeps its CR LF. */
bool usb_log_port_printf(usb_log_port_t port, const char *format, ...)
  __attribute__((format(printf, 2, 3)));
bool usb_log_port_vprintf(usb_log_port_t port, const char *format, va_list args);

/** Copy the current counters of one port. */
void usb_log_port_get_stats(usb_log_port_t port, usb_log_stats_t *p_stats);

/** Minimum free stack ever of the port's TX task, in bytes (0 if not created). */
uint32_t usb_log_port_tx_stack_free(usb_log_port_t port);

/* USB subsystem recovery interface (used by usb_device) ---------------------*/
/** Register the function told about every latched fault (one listener). */
void usb_log_set_fault_listener(usb_log_fault_listener_t listener);

/** True if the port has latched its timeout fault and its TX task is outside every USBX
  * call. Once true it stays true until usb_log_port_recovered(): a TX task with a latched
  * fault never calls USBX again. */
bool usb_log_port_usbx_quiescent(usb_log_port_t port);

/** USB subsystem restart, step 1: forget the old CDC ACM instance (freed by the teardown).
  * Call while the USB interrupt is masked, before the device controller is restarted, so a
  * new activation cannot be overwritten. The fault stays latched. */
void usb_log_port_detach_instance(usb_log_port_t port);

/** USB subsystem restart, step 2 (after the device controller restarted): clear the latched
  * fault, so the TX task uses the port again once the host re-activates it. */
void usb_log_port_recovered(usb_log_port_t port);

/* Debug port (USB_LOG_PORT_DEBUG), unchanged API -----------------------------*/
bool usb_log_write(const char *text, size_t length);
bool usb_log_printf(const char *format, ...) __attribute__((format(printf, 1, 2)));
void usb_log_get_stats(usb_log_stats_t *p_stats);

/** Bytes obtained by newlib malloc from _sbrk (high-water mark; newlib-nano never returns
  * memory). Used by vsnprintf() float formatting (_dtoa_r). Task context, scheduler running;
  * returns 0 otherwise. Serialized with formatting by the same mutex. */
size_t usb_log_newlib_heap_used(void);

#ifdef __cplusplus
}
#endif

#endif /* USB_LOG_H */
