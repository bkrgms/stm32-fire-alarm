#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f4xx_hal.h"

void Error_Handler(void);

#define RESET_BTN_Pin GPIO_PIN_13
#define RESET_BTN_GPIO_Port GPIOC
#define ALARM_LED_Pin GPIO_PIN_5
#define ALARM_LED_GPIO_Port GPIOA
#define ALARM_BUZZER_Pin GPIO_PIN_0
#define ALARM_BUZZER_GPIO_Port GPIOB

#ifdef __cplusplus
}
#endif

#endif
