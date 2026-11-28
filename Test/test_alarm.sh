#!/bin/sh
set -eu
src=${1:-Core/Src/main.c}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cat > "$tmp/check.c" <<'C'
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
typedef struct {int Instance;} TIM_HandleTypeDef;
enum {TIM2=2, HAL_OK=0, GPIO_PIN_SET=1, GPIO_PIN_RESET=0,
      ALARM_LED_Pin=0, ALARM_BUZZER_Pin=1};
typedef int GPIO_PinState;
static uint32_t ms;
static unsigned adc[2], rank, adc_failure, mock_pressed, pins[2];
static char uart[128];
#define HAL_GetTick() ms
#define HAL_GPIO_ReadPin(port,pin) (!mock_pressed)
#define HAL_GPIO_WritePin(port,pin,value) (pins[pin]=(value))
#define HAL_ADC_Start(handle) (rank=0,HAL_OK)
#define HAL_ADC_Stop(handle) HAL_OK
#define HAL_ADC_PollForConversion(handle,timeout) adc_failure
#define HAL_ADC_GetValue(handle) adc[rank++]
#define __HAL_ADC_GET_FLAG(handle,flag) 0
#define HAL_UART_Transmit(handle,data,length,timeout) memcpy(uart,data,(length)+1)
C
awk '/\/\* USER CODE BEGIN 0 \*\//{on=1;next} /\/\* USER CODE END 0 \*\//{on=0} on' "$src" >> "$tmp/check.c"
cat >> "$tmp/check.c" <<'C'
static void button(unsigned down, unsigned duration)
{
    mock_pressed=down;
    poll_reset_button();
    ms+=duration;
    poll_reset_button();
}
static void sample(unsigned smoke, unsigned temp, const char *state, unsigned output)
{
    TIM_HandleTypeDef tim={TIM2};
    adc[0]=smoke; adc[1]=temp;
    ms+=1000;
    HAL_TIM_PeriodElapsedCallback(&tim);
    uart[0]=0;
    update_system(timer_ticks);
    printf("%s",uart);
    char expected[128];
    snprintf(expected,sizeof expected,
        "t=%lu smoke_raw=%u temp_raw=%u adc_ok=%u state=%s alarm_out=%u\r\n",
        (unsigned long)timer_ticks,adc_failure?0:smoke,adc_failure?0:temp,
        !adc_failure,state,output);
    assert(strcmp(uart,expected)==0 && pins[0]==output && pins[1]==output);
}
int main(void)
{
    sample(2500,1800,"NORMAL",0);
    sample(2600,1000,"NORMAL",0);
    sample(2600,1000,"NORMAL",0);
    sample(2400,1900,"NORMAL",0);
    sample(2600,1000,"NORMAL",0);
    sample(2600,1000,"NORMAL",0);
    sample(2600,1000,"ALARM",1);
    button(1,35);
    sample(2600,1000,"ALARM",1);
    sample(1000,1000,"ALARM",1);
    button(0,35);
    button(1,10); button(0,35);
    sample(1000,1000,"ALARM",1);
    button(1,35);
    sample(1000,1000,"NORMAL",0);
    button(0,35);
    sample(0,1000,"FAULT",0);
    sample(1000,1900,"NORMAL",0);
    sample(1000,1900,"NORMAL",0);
    sample(1000,1900,"ALARM",1);
    sample(1000,4095,"FAULT",1);
    sample(1000,1000,"ALARM",1);
    button(1,35);
    adc_failure=1;
    sample(1000,1000,"FAULT",1);
    adc_failure=0;
    sample(1000,1000,"ALARM",1);
    button(0,35); button(1,35);
    sample(1000,1000,"NORMAL",0);
    puts("PASS - 20/20");
}
C
cc -std=c11 -Wall -Wextra -Werror "$tmp/check.c" -o "$tmp/check"
"$tmp/check"
