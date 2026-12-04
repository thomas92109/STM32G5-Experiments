/**
  * @file    usb_log.c
  * @brief   Asynchronous text output over the two USBX CDC ACM virtual COM ports.
  *
  * Design (docs/usb-transmission-architecture.md), applied independently per port:
  *  - Producers copy fixed-size messages into a static bounded queue with
  *    xQueueSend(..., 0): they never wait for queue space or for USB.
  *  - One low-priority TX task per port blocks on its queue and is the only caller of
  *    the blocking ux_device_class_cdc_acm_write() for that port's CDC ACM instance.
  *    That call suspends only this task (FreeRTOS semaphore inside the USBX FreeRTOS
  *    port); the CPU keeps running every other task.
  *  - Every write has a 100 ms timeout (IOCTL_SET_WRITE_TIMEOUT, re-applied before
  *    each write because USBX resets it to UX_WAIT_FOREVER on (re)configuration).
  *  - Writes happen only while the port's CDC ACM instance is active and the host has
  *    the port open (DTR = 1); otherwise the message is dropped and counted.
  *  - A write timeout latches a fault for that port only: the installed STM32 DCD does
  *    not abort the timed-out transfer and USBX later signals its semaphore with no
  *    waiter (upstream eclipse-threadx/usbx#165), so the endpoint cannot be
  *    resynchronized with the public API. No further USBX call is made on that port
  *    until usb_device restarts the whole USB subsystem (only when both ports are
  *    latched, see usb_device.c) and calls usb_log_port_recovered(). Transfer semaphores
  *    are per endpoint and the write mutex per CDC instance, so the other port keeps
  *    working meanwhile.
  *  - Formatting (newlib vsnprintf) is shared by both ports and serialized by one mutex.
  */
#include "usb_log.h"
#include "usb_log_cdc_hooks.h"

#include <malloc.h>
#include <stdio.h>
#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

#include "ux_api.h"
#include "ux_device_class_cdc_acm.h"

/* Compile-time consistency checks ------------------------------------------*/
/* USBX converts milliseconds with UX_MS_TO_TICK() and hands the result to FreeRTOS
   as ticks: both rates must match (CubeMX2: USBX ux_periodic_rate). */
_Static_assert(UX_PERIODIC_RATE == configTICK_RATE_HZ,
               "USBX ux_periodic_rate must equal the FreeRTOS tick rate (set it in CubeMX2)");
_Static_assert(configSUPPORT_STATIC_ALLOCATION == 1,
               "usb_log uses static FreeRTOS objects (enable static allocation in CubeMX2)");
/* A message is written with a single USBX transfer request. */
_Static_assert(USB_LOG_TEXT_MAX <= UX_SLAVE_REQUEST_DATA_MAX_LENGTH,
               "a log message must fit in one USBX endpoint buffer");

typedef struct
{
  uint8_t length;
  char    text[USB_LOG_TEXT_MAX];
} usb_log_msg_t;

_Static_assert(sizeof(usb_log_msg_t) == USB_LOG_MSG_SIZE, "unexpected message layout");
_Static_assert(USB_LOG_TEXT_MAX <= 255U, "length must fit in uint8_t");

/* Per-port configuration (flash) and context (zero-initialized RAM) ----------*/
typedef struct
{
  const char *task_name;
  uint32_t    queue_length;
  uint8_t    *queue_storage;
} usb_log_port_cfg_t;

typedef struct
{
  StaticQueue_t           queue_ctrl;
  QueueHandle_t           queue;
  StaticTask_t            tx_tcb;
  StackType_t             tx_stack[USB_LOG_TX_TASK_STACK];
  TaskHandle_t            tx_task;
  /* True while the TX task is inside a USBX call (instance ioctls or write). Set only
     after the fault check, cleared before the fault is latched (atomic accesses), so a
     port with a latched fault is outside USBX and never enters it again. */
  bool                    in_usbx;
  /* Active CDC ACM instance, NULL while not configured. Written from the CDC hooks
     (USB ISR context), read by the TX task inside a critical section. */
  UX_SLAVE_CLASS_CDC_ACM *cdc;
  usb_log_stats_t         stats;
} usb_log_port_ctx_t;

static uint8_t s_debug_queue_storage[USB_LOG_DEBUG_QUEUE_LENGTH * sizeof(usb_log_msg_t)];
static uint8_t s_data_queue_storage[USB_LOG_DATA_QUEUE_LENGTH * sizeof(usb_log_msg_t)];

static const usb_log_port_cfg_t s_port_cfg[USB_LOG_PORT_COUNT] =
{
  [USB_LOG_PORT_DEBUG] = { "usb_log_tx",  USB_LOG_DEBUG_QUEUE_LENGTH, s_debug_queue_storage },
  [USB_LOG_PORT_DATA]  = { "usb_data_tx", USB_LOG_DATA_QUEUE_LENGTH,  s_data_queue_storage  },
};

static usb_log_port_ctx_t s_ports[USB_LOG_PORT_COUNT];

/* Told about every latched fault (usb_device recovery manager). */
static volatile usb_log_fault_listener_t s_fault_listener;

/* Shared newlib formatting lock. */
static StaticSemaphore_t s_fmt_mutex_ctrl;
static SemaphoreHandle_t s_fmt_mutex;

#define STAT_INC(p, field)       ((void)__atomic_fetch_add(&(p)->stats.field, 1U, __ATOMIC_RELAXED))
#define STAT_ADD(p, field, val)  ((void)__atomic_fetch_add(&(p)->stats.field, (uint32_t)(val), __ATOMIC_RELAXED))

static usb_log_port_ctx_t *usb_log_ctx(usb_log_port_t port)
{
  return ((uint32_t)port < (uint32_t)USB_LOG_PORT_COUNT) ? &s_ports[port] : NULL;
}

/* Critical section usable from task and ISR context. With FreeRTOS this masks all
   interrupts at or below configMAX_SYSCALL_INTERRUPT_PRIORITY, including USB (6). */
static UBaseType_t usb_log_lock(void)
{
  if (xPortIsInsideInterrupt() != pdFALSE)
  {
    return taskENTER_CRITICAL_FROM_ISR();
  }
  taskENTER_CRITICAL();
  return 0U;
}

static void usb_log_unlock(UBaseType_t saved)
{
  if (xPortIsInsideInterrupt() != pdFALSE)
  {
    taskEXIT_CRITICAL_FROM_ISR(saved);
  }
  else
  {
    taskEXIT_CRITICAL();
  }
}

static bool usb_log_fault_latched(const usb_log_port_ctx_t *p)
{
  return __atomic_load_n(&p->stats.fault, __ATOMIC_RELAXED);
}

static bool usb_log_submit(usb_log_port_ctx_t *p, const usb_log_msg_t *p_msg)
{
  if (xQueueSend(p->queue, p_msg, 0) == pdPASS)
  {
    STAT_INC(p, submitted);
    return true;
  }
  STAT_INC(p, dropped_queue_full);
  return false;
}

/* TX task (one instance per port) -------------------------------------------*/
static void usb_log_tx_task(void *argument)
{
  usb_log_port_ctx_t *p = (usb_log_port_ctx_t *)argument;
  usb_log_msg_t msg;

  for (;;)
  {
    UX_SLAVE_CLASS_CDC_ACM *cdc;
    UX_SLAVE_CLASS_CDC_ACM_LINE_STATE_PARAMETER line_state = {0};
    ULONG actual_length = 0U;
    UINT  status = UX_SUCCESS;
    bool  host_ready = false;

    /* Blocks without consuming CPU until a message is available. */
    (void)xQueueReceive(p->queue, &msg, portMAX_DELAY);

    if (usb_log_fault_latched(p))
    {
      STAT_INC(p, dropped_fault);
      continue;
    }

    __atomic_store_n(&p->in_usbx, true, __ATOMIC_SEQ_CST);

    /* Snapshot the instance and prepare the transfer with the USB interrupt masked,
       so a concurrent deactivation cannot invalidate the instance during these
       non-blocking ioctl calls (plain field accesses inside USBX). */
    taskENTER_CRITICAL();
    cdc = p->cdc;
    if (cdc != UX_NULL)
    {
      status = ux_device_class_cdc_acm_ioctl(cdc, UX_SLAVE_CLASS_CDC_ACM_IOCTL_SET_WRITE_TIMEOUT,
                                             (VOID *)(ALIGN_TYPE)UX_MS_TO_TICK(USB_LOG_TX_TIMEOUT_MS));
      if (status == UX_SUCCESS)
      {
        status = ux_device_class_cdc_acm_ioctl(cdc, UX_SLAVE_CLASS_CDC_ACM_IOCTL_GET_LINE_STATE,
                                               &line_state);
      }
      host_ready = (status == UX_SUCCESS) && (line_state.ux_slave_class_cdc_acm_parameter_dtr != 0U);
    }
    taskEXIT_CRITICAL();

    if (status != UX_SUCCESS)
    {
      STAT_INC(p, tx_errors);
      __atomic_store_n(&p->stats.last_error, (uint32_t)status, __ATOMIC_RELAXED);
    }
    if (!host_ready)
    {
      __atomic_store_n(&p->in_usbx, false, __ATOMIC_SEQ_CST);
      STAT_INC(p, dropped_not_ready);
      continue;
    }

    /* Blocking write: suspends this task only, at most USB_LOG_TX_TIMEOUT_MS
       (plus the documented halted-endpoint case, see docs/KNOWN_ISSUES.md).
       The text is copied into the USBX endpoint buffer; msg may be reused afterwards. */
    status = ux_device_class_cdc_acm_write(cdc, (UCHAR *)msg.text, msg.length, &actual_length);
    __atomic_store_n(&p->in_usbx, false, __ATOMIC_SEQ_CST);

    if (status == UX_SUCCESS)
    {
      STAT_ADD(p, sent_bytes, actual_length);
      if (actual_length == msg.length)
      {
        STAT_INC(p, sent);
      }
      else
      {
        STAT_INC(p, partial);
      }
    }
    else if (status == UX_SEMAPHORE_ERROR)
    {
      /* Transfer timeout: the endpoint is no longer synchronized. Latch the fault (this
         task is already outside USBX) and tell the recovery manager. */
      usb_log_fault_listener_t listener;

      STAT_INC(p, timeouts);
      __atomic_store_n(&p->stats.last_error, (uint32_t)status, __ATOMIC_RELAXED);
      __atomic_store_n(&p->stats.fault, true, __ATOMIC_SEQ_CST);

      listener = s_fault_listener;
      if (listener != NULL)
      {
        listener((usb_log_port_t)(p - s_ports));
      }
    }
    else
    {
      /* Disconnect / bus reset / not configured: USBX aborted the transfer while
         this task was waiting, so the endpoint stays synchronized. */
      STAT_INC(p, tx_errors);
      __atomic_store_n(&p->stats.last_error, (uint32_t)status, __ATOMIC_RELAXED);
    }
  }
}

/* Public API ----------------------------------------------------------------*/
bool usb_log_init(void)
{
  bool ok;

  s_fmt_mutex = xSemaphoreCreateMutexStatic(&s_fmt_mutex_ctrl);
  ok = (s_fmt_mutex != NULL);

  for (uint32_t i = 0U; i < (uint32_t)USB_LOG_PORT_COUNT; i++)
  {
    usb_log_port_ctx_t *p = &s_ports[i];
    const usb_log_port_cfg_t *cfg = &s_port_cfg[i];

    p->queue = xQueueCreateStatic(cfg->queue_length, sizeof(usb_log_msg_t), cfg->queue_storage,
                                  &p->queue_ctrl);
    p->tx_task = xTaskCreateStatic(usb_log_tx_task, cfg->task_name, USB_LOG_TX_TASK_STACK, p,
                                   USB_LOG_TX_TASK_PRIORITY, p->tx_stack, &p->tx_tcb);
    ok = ok && (p->queue != NULL) && (p->tx_task != NULL);
  }
  return ok;
}

bool usb_log_port_write(usb_log_port_t port, const char *text, size_t length)
{
  usb_log_port_ctx_t *p = usb_log_ctx(port);
  usb_log_msg_t msg;

  if (p == NULL)
  {
    return false;
  }
  if ((text == NULL) || (p->queue == NULL) || (xPortIsInsideInterrupt() != pdFALSE))
  {
    STAT_INC(p, dropped_invalid);
    return false;
  }
  if (usb_log_fault_latched(p))
  {
    STAT_INC(p, dropped_fault);
    return false;
  }
  if (length > USB_LOG_TEXT_MAX)
  {
    length = USB_LOG_TEXT_MAX;
    STAT_INC(p, truncated);
  }

  msg.length = (uint8_t)length;
  (void)memcpy(msg.text, text, length);
  return usb_log_submit(p, &msg);
}

bool usb_log_port_vprintf(usb_log_port_t port, const char *format, va_list args)
{
  usb_log_port_ctx_t *p = usb_log_ctx(port);
  usb_log_msg_t msg;
  int length;

  if (p == NULL)
  {
    return false;
  }
  if ((format == NULL) || (p->queue == NULL) || (xPortIsInsideInterrupt() != pdFALSE)
      || (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING))
  {
    STAT_INC(p, dropped_invalid);
    return false;
  }
  if (usb_log_fault_latched(p))
  {
    STAT_INC(p, dropped_fault);
    return false;
  }

  /* newlib-nano vsnprintf() formats into the caller's local buffer but uses the
     shared reentrancy structure (configUSE_NEWLIB_REENTRANT = 0) and, for %f/%e/%g
     (-u _printf_float), newlib malloc via _dtoa_r (heap: linker HEAP_SIZE): serialize it. */
  (void)xSemaphoreTake(s_fmt_mutex, portMAX_DELAY);
  length = vsnprintf(msg.text, sizeof(msg.text), format, args);
  (void)xSemaphoreGive(s_fmt_mutex);

  if (length < 0)
  {
    STAT_INC(p, dropped_invalid);
    return false;
  }
  if ((size_t)length >= sizeof(msg.text))
  {
    /* Cut message: vsnprintf() kept sizeof(msg.text) - 1 characters (one byte went to the
       NUL). If the format ends with CR LF, put CR LF back at the end of the cut text so
       the line does not run into the next one. Other formats are cut plainly. */
    const size_t fmt_len = strlen(format);
    const size_t cap = sizeof(msg.text) - 1U;

    length = (int)cap;
    if ((fmt_len >= 2U) && (strcmp(&format[fmt_len - 2U], "\r\n") == 0))
    {
      (void)memcpy(&msg.text[cap - 2U], "\r\n", 2U);
    }
    STAT_INC(p, truncated);
  }

  msg.length = (uint8_t)length;
  return usb_log_submit(p, &msg);
}

bool usb_log_port_printf(usb_log_port_t port, const char *format, ...)
{
  va_list args;
  bool ok;

  va_start(args, format);
  ok = usb_log_port_vprintf(port, format, args);
  va_end(args);
  return ok;
}

void usb_log_port_get_stats(usb_log_port_t port, usb_log_stats_t *p_stats)
{
  usb_log_port_ctx_t *p = usb_log_ctx(port);

  if ((p != NULL) && (p_stats != NULL))
  {
    UBaseType_t saved = usb_log_lock();
    *p_stats = p->stats;
    usb_log_unlock(saved);
  }
}

uint32_t usb_log_port_tx_stack_free(usb_log_port_t port)
{
  usb_log_port_ctx_t *p = usb_log_ctx(port);

  if ((p == NULL) || (p->tx_task == NULL))
  {
    return 0U;
  }
  return (uint32_t)uxTaskGetStackHighWaterMark(p->tx_task) * (uint32_t)sizeof(StackType_t);
}

/* USB subsystem recovery interface ------------------------------------------------*/
void usb_log_set_fault_listener(usb_log_fault_listener_t listener)
{
  s_fault_listener = listener;
}

bool usb_log_port_usbx_quiescent(usb_log_port_t port)
{
  usb_log_port_ctx_t *p = usb_log_ctx(port);

  /* Fault first: the TX task clears in_usbx before it latches the fault. */
  return (p != NULL) && __atomic_load_n(&p->stats.fault, __ATOMIC_SEQ_CST)
         && !__atomic_load_n(&p->in_usbx, __ATOMIC_SEQ_CST);
}

void usb_log_port_detach_instance(usb_log_port_t port)
{
  usb_log_port_ctx_t *p = usb_log_ctx(port);

  if (p != NULL)
  {
    UBaseType_t saved = usb_log_lock();
    p->cdc = UX_NULL;   /* the old instance was freed by the USBX teardown */
    usb_log_unlock(saved);
  }
}

void usb_log_port_recovered(usb_log_port_t port)
{
  usb_log_port_ctx_t *p = usb_log_ctx(port);

  if (p != NULL)
  {
    UBaseType_t saved = usb_log_lock();
    __atomic_store_n(&p->stats.fault, false, __ATOMIC_SEQ_CST);
    p->stats.recoveries++;
    usb_log_unlock(saved);
  }
}

/* Debug port API (unchanged) --------------------------------------------------*/
bool usb_log_write(const char *text, size_t length)
{
  return usb_log_port_write(USB_LOG_PORT_DEBUG, text, length);
}

bool usb_log_printf(const char *format, ...)
{
  va_list args;
  bool ok;

  va_start(args, format);
  ok = usb_log_port_vprintf(USB_LOG_PORT_DEBUG, format, args);
  va_end(args);
  return ok;
}

void usb_log_get_stats(usb_log_stats_t *p_stats)
{
  usb_log_port_get_stats(USB_LOG_PORT_DEBUG, p_stats);
}

size_t usb_log_newlib_heap_used(void)
{
  struct mallinfo info;

  if ((s_fmt_mutex == NULL) || (xPortIsInsideInterrupt() != pdFALSE)
      || (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING))
  {
    return 0U;
  }

  (void)xSemaphoreTake(s_fmt_mutex, portMAX_DELAY);
  info = mallinfo();
  (void)xSemaphoreGive(s_fmt_mutex);

  return (size_t)info.arena;
}

/* CDC ACM hooks (called by the class callbacks in app/Src/usb_device.c) -----------*/
void usb_log_port_cdc_activated(usb_log_port_t port, void *cdc_acm_instance)
{
  usb_log_port_ctx_t *p = usb_log_ctx(port);

  if (p != NULL)
  {
    UBaseType_t saved = usb_log_lock();
    p->cdc = (UX_SLAVE_CLASS_CDC_ACM *)cdc_acm_instance;
    usb_log_unlock(saved);
    STAT_INC(p, activations);
  }
}

void usb_log_port_cdc_deactivated(usb_log_port_t port, void *cdc_acm_instance)
{
  usb_log_port_ctx_t *p = usb_log_ctx(port);

  (void)cdc_acm_instance;
  if (p != NULL)
  {
    UBaseType_t saved = usb_log_lock();
    p->cdc = UX_NULL;
    usb_log_unlock(saved);
    STAT_INC(p, deactivations);
  }
}
