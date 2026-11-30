/**
  * @file    clock_recovery.c
  * @brief   Starts the clock recovery system (CRS) so that HSI48, the USB kernel
  *          clock, is trimmed against the host USB start-of-frame (1 kHz).
  *
  * CubeMX2 1.2.0 generates mx_crs_init() (HAL_CRS_Init only) but exposes no
  * setting to start synchronization (docs/baseline-configuration.md). This file
  * implements the documented weak hook post_system_init_hook() of
  * generated/hal/mx_system.c, which runs after all peripheral initialization.
  * The CRS keeps its reset configuration, equal to the HAL2 default: sync source
  * USB SOF, rising edge, divider 1, RELOAD 0xBB7F (47999), FELIM 0x22.
  * HAL2 sequence (eSW "CRS in Polling mode"): Init -> StartSync -> EnableAutoTrimming.
  */
#include "mx_system.h"
#include "mx_crs.h"

system_status_t post_system_init_hook(void)
{
  hal_crs_handle_t *p_crs = mx_crs_gethandle();

  if (HAL_CRS_StartSync(p_crs) != HAL_OK)
  {
    return SYSTEM_PERIPHERAL_ERROR;
  }

  if (HAL_CRS_EnableAutoTrimming(p_crs) != HAL_OK)
  {
    return SYSTEM_PERIPHERAL_ERROR;
  }

  return SYSTEM_OK;
}
