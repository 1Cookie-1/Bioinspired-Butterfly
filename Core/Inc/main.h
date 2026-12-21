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
#define LED_Pin GPIO_PIN_13
#define LED_GPIO_Port GPIOC
#define BLUE_TEETH_TX_Pin GPIO_PIN_2
#define BLUE_TEETH_TX_GPIO_Port GPIOA
#define BULE_TEETH_RX_Pin GPIO_PIN_3
#define BULE_TEETH_RX_GPIO_Port GPIOA
#define SERVO_LEFT_Pin GPIO_PIN_6
#define SERVO_LEFT_GPIO_Port GPIOA
#define SERVO_RIGHT_Pin GPIO_PIN_7
#define SERVO_RIGHT_GPIO_Port GPIOA
#define IMU_TX_Pin GPIO_PIN_10
#define IMU_TX_GPIO_Port GPIOB
#define IMU_RX_Pin GPIO_PIN_11
#define IMU_RX_GPIO_Port GPIOB
#define USB_TTL_TX_Pin GPIO_PIN_9
#define USB_TTL_TX_GPIO_Port GPIOA
#define USB_TTL_RX_Pin GPIO_PIN_10
#define USB_TTL_RX_GPIO_Port GPIOA

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
