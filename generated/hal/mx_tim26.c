/**
  ******************************************************************************
  * @file           : mx_tim26.c
  * @brief          : Peripheral initialization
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
#include "mx_tim26.h"

/* Private typedef -----------------------------------------------------------*/
/* Private define ------------------------------------------------------------*/
/* Private macro -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private functions prototype------------------------------------------------*/
/* Exported variables by reference--------------------------------------------*/
static hal_tim_handle_t hTIM26;

/* Exported function definition ----------------------------------------------*/
/******************************************************************************/
/* Exported functions for TIM26 in HAL layer */
/******************************************************************************/
hal_tim_handle_t *mx_tim26_init(void)
{
  if (HAL_TIM_Init(&hTIM26, HAL_TIM26) != HAL_OK)
  {
    return NULL;
  }

  HAL_RCC_TIM26_EnableClock();

  /* Timer configuration to reach the output frequency at 10 Hz */
  hal_tim_config_t config;
  config.clock_sel.clock_source = HAL_TIM_CLK_INTERNAL;
  config.prescaler              = 27999;
  config.counter_mode           = HAL_TIM_COUNTER_UP;
  config.period                 = 0x3E7;
  config.repetition_counter     = 0;
  if (HAL_TIM_SetConfig(&hTIM26, &config) != HAL_OK)
  {
    return NULL;
  }

  /* Update Event Management */
  if (HAL_TIM_SetUpdateSource(&hTIM26, HAL_TIM_UPDATE_REGULAR) != HAL_OK)
  {
    return NULL;
  }
  if (HAL_TIM_EnableUpdateGeneration(&hTIM26) != HAL_OK)
  {
    return NULL;
  }

  /* Master Mode Configuration */
  if (HAL_TIM_SetTriggerOutput(&hTIM26, HAL_TIM_TRGO_UPDATE) != HAL_OK)
  {
    return NULL;
  }

  /* No GPIO configuration required for TIM26 */

  return &hTIM26;
}

void mx_tim26_deinit(void)
{
  (void)HAL_TIM_DeInit(&hTIM26);

  HAL_RCC_TIM26_DisableClock();

  HAL_RCC_TIM26_Reset();

  /* No GPIO de-initialization required for TIM26 */
}

hal_tim_handle_t *mx_tim26_gethandle(void)
{
  return &hTIM26;
}
