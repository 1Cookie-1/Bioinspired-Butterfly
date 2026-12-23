#ifndef TEST_USART_H
#define TEST_USART_H
#include "stm32f1xx_hal.h"

extern UART_HandleTypeDef huart1;
extern UART_HandleTypeDef huart2;
extern UART_HandleTypeDef huart3;
HAL_StatusTypeDef MX_USART1_UART_Init(void);
HAL_StatusTypeDef MX_USART2_UART_Init(void);
HAL_StatusTypeDef MX_USART3_UART_Init(void);
#endif
