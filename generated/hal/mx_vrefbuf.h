/**
  ******************************************************************************
  * @file           : mx_vrefbuf.h
  * @brief          : Header for mx_vrefbuf.c file.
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

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef MX_VREFBUF_H
#define MX_VREFBUF_H

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* Includes ------------------------------------------------------------------*/
#include "stm32_hal.h"

/* Exported types ------------------------------------------------------------*/
/* Exported constants --------------------------------------------------------*/
/* Exported macros -----------------------------------------------------------*/
/* Exported variables --------------------------------------------------------*/
/* Exported functions ------------------------------------------------------- */
  /******************************************************************************/
/* Exported functions for VREFBUF in HAL layer */
/******************************************************************************/
/**
  * @brief mx_vrefbuf init function
  * This function configures the hardware resources used in this example
  * @retval pointer to handle or NULL in case of failure
  */

hal_vrefbuf_t mx_vrefbuf_init(void);

/**
  * @brief  De-initialize vrefbuf instance and return it.
  */
void mx_vrefbuf_deinit(void);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* MX_VREFBUF_H */
