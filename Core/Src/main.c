#include "main.h"

ADC_HandleTypeDef hadc1;

TIM_HandleTypeDef htim2;

UART_HandleTypeDef huart2;

void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_ADC1_Init(void);
static void MX_TIM2_Init(void);
static void MX_USART2_UART_Init(void);

#include <stdbool.h>
#include <stdio.h>

#define SMOKE_LIMIT       2500U
#define TEMP_LIMIT        1800U
#define SENSOR_MIN         100U
#define SENSOR_MAX        4000U
#define REQUIRED_SAMPLES     3U
#define BUTTON_DEBOUNCE_MS  30U

static volatile uint32_t timer_ticks;
static uint32_t last_sample_tick;

static unsigned smoke_count;
static unsigned temp_count;
static bool alarm_latched;
static bool sensor_fault;
static bool reset_allowed;
static bool reset_requested;

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM2) {
        ++timer_ticks;
    }
}

static bool read_sensors(uint16_t *smoke, uint16_t *temp)
{
    bool ok = HAL_ADC_Start(&hadc1) == HAL_OK;

    if (ok) {
        ok = HAL_ADC_PollForConversion(&hadc1, 5U) == HAL_OK;
    }
    if (ok) {
        *smoke = (uint16_t)HAL_ADC_GetValue(&hadc1);
        ok = HAL_ADC_PollForConversion(&hadc1, 5U) == HAL_OK;
    }
    if (ok) {
        *temp = (uint16_t)HAL_ADC_GetValue(&hadc1);
    }
    if (__HAL_ADC_GET_FLAG(&hadc1, ADC_FLAG_OVR)) {
        ok = false;
    }
    if (HAL_ADC_Stop(&hadc1) != HAL_OK) {
        ok = false;
    }
    return ok;
}

static bool sensor_valid(uint16_t value)
{
    return value >= SENSOR_MIN && value <= SENSOR_MAX;
}

static unsigned update_count(unsigned count, bool above_limit)
{
    if (!above_limit) {
        return 0U;
    }
    if (count < REQUIRED_SAMPLES) {
        ++count;
    }
    return count;
}

static void poll_reset_button(void)
{
    static bool previous_raw;
    static bool stable_pressed;
    static uint32_t last_change_ms;

    uint32_t now = HAL_GetTick();
    bool pressed = HAL_GPIO_ReadPin(RESET_BTN_GPIO_Port, RESET_BTN_Pin)
                   == GPIO_PIN_RESET;

    if (pressed != previous_raw) {
        previous_raw = pressed;
        last_change_ms = now;
    }

    if (pressed != stable_pressed &&
        now - last_change_ms >= BUTTON_DEBOUNCE_MS) {
        stable_pressed = pressed;

        if (stable_pressed && alarm_latched && reset_allowed) {
            reset_requested = true;
        }
    }
}

static void update_system(uint32_t tick)
{
    uint16_t smoke = 0U;
    uint16_t temp = 0U;
    bool adc_ok = read_sensors(&smoke, &temp);
    bool smoke_ok = adc_ok && sensor_valid(smoke);
    bool temp_ok = adc_ok && sensor_valid(temp);
    bool missed_sample = (tick - last_sample_tick != 1U);
    last_sample_tick = tick;

    if (missed_sample) {
        smoke_count = 0U;
        temp_count = 0U;
    }

    smoke_count = update_count(smoke_count, smoke_ok && smoke > SMOKE_LIMIT);
    temp_count = update_count(temp_count, temp_ok && temp > TEMP_LIMIT);

    if (smoke_count >= REQUIRED_SAMPLES || temp_count >= REQUIRED_SAMPLES) {
        alarm_latched = true;
    }

    sensor_fault = !smoke_ok || !temp_ok || missed_sample;
    reset_allowed = !sensor_fault &&
                    smoke <= SMOKE_LIMIT && temp <= TEMP_LIMIT;

    if (reset_requested) {
        if (reset_allowed) {
            alarm_latched = false;
        }
        reset_requested = false;
    }

    GPIO_PinState output = alarm_latched ? GPIO_PIN_SET : GPIO_PIN_RESET;
    HAL_GPIO_WritePin(ALARM_LED_GPIO_Port, ALARM_LED_Pin, output);
    HAL_GPIO_WritePin(ALARM_BUZZER_GPIO_Port, ALARM_BUZZER_Pin, output);

    const char *state = "NORMAL";
    if (sensor_fault) {
        state = "FAULT";
    } else if (alarm_latched) {
        state = "ALARM";
    }

    char message[128];
    int length = snprintf(message, sizeof message,
        "t=%lu smoke_raw=%u temp_raw=%u adc_ok=%u state=%s alarm_out=%u\r\n",
        (unsigned long)tick, (unsigned)smoke, (unsigned)temp,
        (unsigned)adc_ok, state, (unsigned)alarm_latched);

    if (length > 0 && length < (int)sizeof message) {
        HAL_UART_Transmit(&huart2, (uint8_t *)message, (uint16_t)length, 50U);
    }
}

int main(void)
{

  HAL_Init();

  SystemClock_Config();

  MX_GPIO_Init();
  MX_ADC1_Init();
  MX_TIM2_Init();
  MX_USART2_UART_Init();

  __HAL_TIM_CLEAR_FLAG(&htim2, TIM_FLAG_UPDATE);

  if (HAL_TIM_Base_Start_IT(&htim2) != HAL_OK) {
      Error_Handler();
  }

  while (1)
  {

	    poll_reset_button();

	    uint32_t tick = timer_ticks;
	    if (tick != last_sample_tick) {
	        update_system(tick);
	    }
  }

}

void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE2);

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_NONE;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0) != HAL_OK)
  {
    Error_Handler();
  }
}

static void MX_ADC1_Init(void)
{

  ADC_ChannelConfTypeDef sConfig = {0};

  hadc1.Instance = ADC1;
  hadc1.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV2;
  hadc1.Init.Resolution = ADC_RESOLUTION_12B;
  hadc1.Init.ScanConvMode = ENABLE;
  hadc1.Init.ContinuousConvMode = DISABLE;
  hadc1.Init.DiscontinuousConvMode = DISABLE;
  hadc1.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
  hadc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;
  hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
  hadc1.Init.NbrOfConversion = 2;
  hadc1.Init.DMAContinuousRequests = DISABLE;
  hadc1.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
  if (HAL_ADC_Init(&hadc1) != HAL_OK)
  {
    Error_Handler();
  }

  sConfig.Channel = ADC_CHANNEL_0;
  sConfig.Rank = 1;
  sConfig.SamplingTime = ADC_SAMPLETIME_84CYCLES;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }

  sConfig.Channel = ADC_CHANNEL_1;
  sConfig.Rank = 2;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }

}

static void MX_TIM2_Init(void)
{

  TIM_ClockConfigTypeDef sClockSourceConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig = {0};

  htim2.Instance = TIM2;
  htim2.Init.Prescaler = 15999;
  htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim2.Init.Period = 999;
  htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_Base_Init(&htim2) != HAL_OK)
  {
    Error_Handler();
  }
  sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
  if (HAL_TIM_ConfigClockSource(&htim2, &sClockSourceConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim2, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }

}

static void MX_USART2_UART_Init(void)
{

  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }

}

static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  HAL_GPIO_WritePin(ALARM_LED_GPIO_Port, ALARM_LED_Pin, GPIO_PIN_RESET);

  HAL_GPIO_WritePin(ALARM_BUZZER_GPIO_Port, ALARM_BUZZER_Pin, GPIO_PIN_RESET);

  GPIO_InitStruct.Pin = RESET_BTN_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(RESET_BTN_GPIO_Port, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = ALARM_LED_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(ALARM_LED_GPIO_Port, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = ALARM_BUZZER_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(ALARM_BUZZER_GPIO_Port, &GPIO_InitStruct);

}

void Error_Handler(void)
{

  __disable_irq();
  while (1)
  {
  }

}
#ifdef USE_FULL_ASSERT

void assert_failed(uint8_t *file, uint32_t line)
{

}
#endif
