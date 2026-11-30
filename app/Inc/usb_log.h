/**
  * @file    usb_log.h
  * @brief   Asynchronous debug logging over the USBX CDC ACM virtual COM port.
  *
  * Producers (FreeRTOS tasks) submit fixed-size messages into a bounded queue
  * without waiting. A dedicated low-priority TX task is the only caller of the
  * blocking USBX write API. See docs/usb-transmission-architecture.md.
  */
#ifndef USB_LOG_H
#define USB_LOG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define USB_LOG_QUEUE_LENGTH       32U    /* messages                                  */
#define USB_LOG_MSG_SIZE           128U   /* bytes per queue element (length + text)   */
#define USB_LOG_TEXT_MAX           (USB_LOG_MSG_SIZE - 1U)
#define USB_LOG_TX_TIMEOUT_MS      100U   /* finite USBX write timeout                 */
#define USB_LOG_TX_TASK_PRIORITY   1U     /* lowest application priority (idle = 0)    */
#define USB_LOG_TX_TASK_STACK      512U   /* words                                     */

/** Counters, readable at any time (snapshot copy). */
typedef struct
{
  uint32_t submitted;          /* messages accepted into the queue                     */
  uint32_t dropped_queue_full; /* queue full at submission                             */
  uint32_t dropped_not_ready;  /* not configured or host port closed (DTR = 0)         */
  uint32_t dropped_fault;      /* logging suspended by the latched fault               */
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
  bool     fault;              /* latched: no USBX write until MCU reset               */
} usb_log_stats_t;

/** Create the queue, the format mutex and the TX task. Call once before the scheduler starts. */
bool usb_log_init(void);

/** Submit raw text (task context). Never waits. Returns false if the message was dropped. */
bool usb_log_write(const char *text, size_t length);

/** Format with vsnprintf() and submit (task context, scheduler running). Never waits for
  * queue space or USB; may wait briefly for the format mutex. %f/%e/%g are supported
  * (-u _printf_float) and use the newlib heap (linker HEAP_SIZE, docs/KNOWN_ISSUES.md #6). */
bool usb_log_printf(const char *format, ...) __attribute__((format(printf, 1, 2)));

/** Copy the current counters. */
void usb_log_get_stats(usb_log_stats_t *p_stats);

/** Bytes obtained by newlib malloc from _sbrk (high-water mark; newlib-nano never returns
  * memory). Used by vsnprintf() float formatting (_dtoa_r). Task context, scheduler running;
  * returns 0 otherwise. Serialized with formatting by the same mutex. */
size_t usb_log_newlib_heap_used(void);

#ifdef __cplusplus
}
#endif

#endif /* USB_LOG_H */
