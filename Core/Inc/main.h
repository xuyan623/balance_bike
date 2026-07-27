/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32f1xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define BIN1_Pin GPIO_PIN_0
#define BIN1_GPIO_Port GPIOA
#define BIN1_EXTI_IRQn EXTI0_IRQn
#define LCD_BL_Pin GPIO_PIN_1
#define LCD_BL_GPIO_Port GPIOA
#define LCD_RST_Pin GPIO_PIN_2
#define LCD_RST_GPIO_Port GPIOA
#define LCD_DC_Pin GPIO_PIN_3
#define LCD_DC_GPIO_Port GPIOA
#define LCD_CS_Pin GPIO_PIN_4
#define LCD_CS_GPIO_Port GPIOA
#define JOY1_PRESS_Pin GPIO_PIN_6
#define JOY1_PRESS_GPIO_Port GPIOA
#define JOY_X_Pin GPIO_PIN_0
#define JOY_X_GPIO_Port GPIOB
#define JOY_Y_Pin GPIO_PIN_1
#define JOY_Y_GPIO_Port GPIOB
#define MP3_TX_Pin GPIO_PIN_10
#define MP3_TX_GPIO_Port GPIOB
#define MP3_RX_Pin GPIO_PIN_11
#define MP3_RX_GPIO_Port GPIOB
#define MP3_BUSY_Pin GPIO_PIN_12
#define MP3_BUSY_GPIO_Port GPIOB
#define JOY2_PRESS_Pin GPIO_PIN_13
#define JOY2_PRESS_GPIO_Port GPIOB
#define BIN3_Pin GPIO_PIN_14
#define BIN3_GPIO_Port GPIOB
#define BIN3_EXTI_IRQn EXTI15_10_IRQn
#define BIN4_Pin GPIO_PIN_15
#define BIN4_GPIO_Port GPIOB
#define BIN4_EXTI_IRQn EXTI15_10_IRQn
#define MPU_INT_Pin GPIO_PIN_8
#define MPU_INT_GPIO_Port GPIOA
#define MPU_INT_EXTI_IRQn EXTI9_5_IRQn
#define SW1_H_Pin GPIO_PIN_11
#define SW1_H_GPIO_Port GPIOA
#define SW1_L_Pin GPIO_PIN_12
#define SW1_L_GPIO_Port GPIOA
#define SW2_H_Pin GPIO_PIN_15
#define SW2_H_GPIO_Port GPIOA
#define SW2_L_Pin GPIO_PIN_3
#define SW2_L_GPIO_Port GPIOB
#define BIN2_Pin GPIO_PIN_9
#define BIN2_GPIO_Port GPIOB
#define BIN2_EXTI_IRQn EXTI9_5_IRQn

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
