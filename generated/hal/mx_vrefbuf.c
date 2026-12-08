/**
  ******************************************************************************
  * @file           : mx_vrefbuf.c
  * @brief          : VREFBUF Peripheral initialization
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the mx_stm32g5xx_hal_drivers_license.md file
  * in the same directory as the generated code.
  * If no mx_stm32g5xx_hal_drivers_license.md file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */

/* Includes ------------------------------------------------------------------*/
#include "mx_vrefbuf.h"

/* Private typedef -----------------------------------------------------------*/
/* Private define ------------------------------------------------------------*/
/* Private macro -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private functions prototype------------------------------------------------*/
/* Exported variables by reference--------------------------------------------*/

  /******************************************************************************/
/* Exported functions for VREFBUF in HAL layer */
/******************************************************************************/
hal_vrefbuf_t mx_vrefbuf_init(void)
{
  HAL_RCC_VREFBUF_EnableClock();

  /****************************************************************************/
  /* Configuration of basic features (mandatory)                              */
  /****************************************************************************/
  hal_vrefbuf_config_t vrefbuf_config;

  vrefbuf_config.mode          = HAL_VREFBUF_MODE_INT_VOLTAGE_REF;
  vrefbuf_config.voltage_scale = HAL_VREFBUF_VOLTAGE_2_9V;
  HAL_VREFBUF_SetConfig(HAL_VREFBUF, &vrefbuf_config);

  return HAL_VREFBUF;
}

void mx_vrefbuf_deinit(void)
{
  HAL_VREFBUF_SetMode(HAL_VREFBUF, HAL_VREFBUF_MODE_EXT_VOLTAGE_REF);

  HAL_RCC_VREFBUF_DisableClock();
}
