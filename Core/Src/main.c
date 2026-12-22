/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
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
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "ssd1306.h"
#include "ssd1306_fonts.h"
#include "sx1509.h"
#include <stdio.h>
#include <string.h>
#include "oled_ui.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define FLASH_SCORE_ADDR        0x0807F800U
#define FLASH_SCORE_BANK        FLASH_BANK_1
#define FLASH_SCORE_PAGE        255U
#define SCOREBOARD_MAGIC        0x4B4F5431U  /* "KOT1" */

#define DEBOUNCE_MS             50U
#define START_MIN_DT_MS         220U
#define START_MAX_DT_MS         1100U
#define MIN_POSSIBLE_DT_MS      100U
#define MIN_WINDOW_WIDTH_MS     260U
#define TEMPO_STEP_INTERVAL     3000U
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
I2C_HandleTypeDef hi2c1;

RTC_HandleTypeDef hrtc;

SPI_HandleTypeDef hspi1;

TIM_HandleTypeDef htim2;

UART_HandleTypeDef huart2;

/* USER CODE BEGIN PV */
extern UART_HandleTypeDef huart2;

static GameState_t current_state = STATE_MENU;
static uint8_t menu_selection = 0;

static volatile uint8_t btn_event_flag = 0;
static volatile uint32_t btn_last_irq_tick = 0;

static uint8_t uart_rx_byte = 0;
static volatile uint8_t uart_cmd_ready = 0;
static volatile char uart_last_cmd = 0;

static Scoreboard_t scoreboard;
static uint32_t score = 0;
static uint32_t game_start_tick = 0;
static uint32_t last_pet_tick = 0;
static uint32_t last_dt_ms = 0;
static uint8_t first_pet_done = 0;

static uint32_t target_min_ms = START_MIN_DT_MS;
static uint32_t target_max_ms = START_MAX_DT_MS;
static uint32_t last_tempo_change_tick = 0;
static int8_t tempo_dir = 1;
static const char *explode_reason = "";
static uint8_t new_record_flag = 0;
static uint8_t need_redraw = 1;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART2_UART_Init(void);
static void MX_I2C1_Init(void);
static void MX_SPI1_Init(void);
static void MX_RTC_Init(void);
static void MX_TIM2_Init(void);
/* USER CODE BEGIN PFP */
static uint32_t calc_checksum(const Scoreboard_t *b);
static void scoreboard_init_defaults(Scoreboard_t *b);
static void scoreboard_load_from_flash(Scoreboard_t *b);
static HAL_StatusTypeDef scoreboard_save_to_flash(Scoreboard_t *b);
static uint8_t scoreboard_insert(Scoreboard_t *b, uint32_t new_score);

static void start_new_game(void);
static void trigger_explosion(const char *reason);
static void update_tempo_window(uint32_t now);
static void handle_pet_action(uint32_t now);
static void handle_menu_command(char cmd);
static void process_game_tick(uint32_t now);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_USART2_UART_Init();
  MX_I2C1_Init();
  MX_SPI1_Init();
  MX_RTC_Init();
  MX_TIM2_Init();
  /* USER CODE BEGIN 2 */
    OLED_UI_Init();
    scoreboard_load_from_flash(&scoreboard);
    HAL_UART_Receive_IT(&huart2, &uart_rx_byte, 1);
    need_redraw = 1;
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
    while (1)
    {
      uint32_t now = HAL_GetTick();

      uint8_t pressed = 0;
      if (btn_event_flag)
      {
        btn_event_flag = 0;
        pressed = 1;
      }

      char cmd = 0;
      if (uart_cmd_ready)
      {
        uart_cmd_ready = 0;
        cmd = uart_last_cmd;
      }

      if (current_state == STATE_MENU)
      {
        if (cmd != 0)
        {
          handle_menu_command(cmd);
        }
        if (pressed)
        {
          /* Pojedynczy przycisk w menu: wejście w wybraną opcję */
          handle_menu_command((char)('1' + menu_selection));
        }
      }
      else if (current_state == STATE_PLAYING)
      {
        if (pressed || cmd == ' ')
        {
          handle_pet_action(now);
        }
        process_game_tick(now);
      }
      else if (current_state == STATE_EXPLODED)
      {
        if (pressed || cmd != 0)
        {
          current_state = STATE_MENU;
          need_redraw = 1;
        }
      }
      else
      {
        /* STATE_SCORES, STATE_AUTHORS, STATE_ABOUT */
        if (pressed || cmd == 'b' || cmd == 'B' || cmd == 27 /* ESC */)
        {
          current_state = STATE_MENU;
          need_redraw = 1;
        }
      }

      if (need_redraw)
      {
        need_redraw = 0;
        switch (current_state)
        {
          case STATE_MENU:
            OLED_UI_DrawMenu(menu_selection);
            break;
          case STATE_PLAYING:
            OLED_UI_DrawPlaying(score, target_min_ms, target_max_ms, last_dt_ms,
                                first_pet_done ? "Glaszcz w oknie!" : "Zacznij glaskac!");
            break;
          case STATE_EXPLODED:
            OLED_UI_DrawExploded(score, explode_reason, new_record_flag);
            break;
          case STATE_SCORES:
            OLED_UI_DrawScores(&scoreboard);
            break;
          case STATE_AUTHORS:
            OLED_UI_DrawAuthors();
            break;
          case STATE_ABOUT:
            OLED_UI_DrawAbout();
            break;
        }
      }

    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  if (HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI|RCC_OSCILLATORTYPE_LSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.LSIState = RCC_LSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 1;
  RCC_OscInitStruct.PLL.PLLN = 10;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV7;
  RCC_OscInitStruct.PLL.PLLQ = RCC_PLLQ_DIV2;
  RCC_OscInitStruct.PLL.PLLR = RCC_PLLR_DIV2;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_4) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief I2C1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_I2C1_Init(void)
{

  /* USER CODE BEGIN I2C1_Init 0 */

  /* USER CODE END I2C1_Init 0 */

  /* USER CODE BEGIN I2C1_Init 1 */

  /* USER CODE END I2C1_Init 1 */
  hi2c1.Instance = I2C1;
  hi2c1.Init.Timing = 0x10909CEC;
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0;
  hi2c1.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Analogue filter
  */
  if (HAL_I2CEx_ConfigAnalogFilter(&hi2c1, I2C_ANALOGFILTER_ENABLE) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Digital filter
  */
  if (HAL_I2CEx_ConfigDigitalFilter(&hi2c1, 0) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C1_Init 2 */

  /* USER CODE END I2C1_Init 2 */

}

/**
  * @brief RTC Initialization Function
  * @param None
  * @retval None
  */
static void MX_RTC_Init(void)
{

  /* USER CODE BEGIN RTC_Init 0 */

  /* USER CODE END RTC_Init 0 */

  RTC_TimeTypeDef sTime = {0};
  RTC_DateTypeDef sDate = {0};

  /* USER CODE BEGIN RTC_Init 1 */

  /* USER CODE END RTC_Init 1 */

  /** Initialize RTC Only
  */
  hrtc.Instance = RTC;
  hrtc.Init.HourFormat = RTC_HOURFORMAT_24;
  hrtc.Init.AsynchPrediv = 127;
  hrtc.Init.SynchPrediv = 255;
  hrtc.Init.OutPut = RTC_OUTPUT_DISABLE;
  hrtc.Init.OutPutRemap = RTC_OUTPUT_REMAP_NONE;
  hrtc.Init.OutPutPolarity = RTC_OUTPUT_POLARITY_HIGH;
  hrtc.Init.OutPutType = RTC_OUTPUT_TYPE_OPENDRAIN;
  if (HAL_RTC_Init(&hrtc) != HAL_OK)
  {
    Error_Handler();
  }

  /* USER CODE BEGIN Check_RTC_BKUP */

  /* USER CODE END Check_RTC_BKUP */

  /** Initialize RTC and set the Time and Date
  */
  sTime.Hours = 0x0;
  sTime.Minutes = 0x0;
  sTime.Seconds = 0x0;
  sTime.DayLightSaving = RTC_DAYLIGHTSAVING_NONE;
  sTime.StoreOperation = RTC_STOREOPERATION_RESET;
  if (HAL_RTC_SetTime(&hrtc, &sTime, RTC_FORMAT_BCD) != HAL_OK)
  {
    Error_Handler();
  }
  sDate.WeekDay = RTC_WEEKDAY_MONDAY;
  sDate.Month = RTC_MONTH_JANUARY;
  sDate.Date = 0x1;
  sDate.Year = 0x0;

  if (HAL_RTC_SetDate(&hrtc, &sDate, RTC_FORMAT_BCD) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN RTC_Init 2 */

  /* USER CODE END RTC_Init 2 */

}

/**
  * @brief SPI1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SPI1_Init(void)
{

  /* USER CODE BEGIN SPI1_Init 0 */

  /* USER CODE END SPI1_Init 0 */

  /* USER CODE BEGIN SPI1_Init 1 */

  /* USER CODE END SPI1_Init 1 */
  /* SPI1 parameter configuration*/
  hspi1.Instance = SPI1;
  hspi1.Init.Mode = SPI_MODE_MASTER;
  hspi1.Init.Direction = SPI_DIRECTION_2LINES;
  hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi1.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi1.Init.NSS = SPI_NSS_SOFT;
  hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_8;
  hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi1.Init.CRCPolynomial = 7;
  hspi1.Init.CRCLength = SPI_CRC_LENGTH_DATASIZE;
  hspi1.Init.NSSPMode = SPI_NSS_PULSE_ENABLE;
  if (HAL_SPI_Init(&hspi1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI1_Init 2 */

  /* USER CODE END SPI1_Init 2 */

}

/**
  * @brief TIM2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM2_Init(void)
{

  /* USER CODE BEGIN TIM2_Init 0 */

  /* USER CODE END TIM2_Init 0 */

  TIM_ClockConfigTypeDef sClockSourceConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig = {0};

  /* USER CODE BEGIN TIM2_Init 1 */

  /* USER CODE END TIM2_Init 1 */
  htim2.Instance = TIM2;
  htim2.Init.Prescaler = 0;
  htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim2.Init.Period = 4294967295;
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
  /* USER CODE BEGIN TIM2_Init 2 */

  /* USER CODE END TIM2_Init 2 */

}

/**
  * @brief USART2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART2_UART_Init(void)
{

  /* USER CODE BEGIN USART2_Init 0 */

  /* USER CODE END USART2_Init 0 */

  /* USER CODE BEGIN USART2_Init 1 */

  /* USER CODE END USART2_Init 1 */
  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  huart2.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
  huart2.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART2_Init 2 */

  /* USER CODE END USART2_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
/* USER CODE BEGIN MX_GPIO_Init_1 */

/* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_7, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_9, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_6, GPIO_PIN_RESET);

  /*Configure GPIO pin : B1_Pin */
  GPIO_InitStruct.Pin = B1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(B1_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : PC7 */
  GPIO_InitStruct.Pin = GPIO_PIN_7;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pin : PA9 */
  GPIO_InitStruct.Pin = GPIO_PIN_9;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pin : PB6 */
  GPIO_InitStruct.Pin = GPIO_PIN_6;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /* EXTI interrupt init*/
  HAL_NVIC_SetPriority(EXTI15_10_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);

/* USER CODE BEGIN MX_GPIO_Init_2 */

/* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */
static uint32_t calc_checksum(const Scoreboard_t *b)
{
    uint32_t sum = b->magic ^ 0xA5A5A5A5U;
    for (uint8_t i = 0; i < SCOREBOARD_SIZE; i++)
    {
        sum += b->scores[i] * (i + 1U);
    }
    return sum;
}

static void scoreboard_init_defaults(Scoreboard_t *b)
{
    memset(b, 0, sizeof(*b));
    b->magic = SCOREBOARD_MAGIC;
    b->scores[0] = 250;
    b->scores[1] = 150;
    b->scores[2] = 100;
    b->scores[3] = 50;
    b->scores[4] = 25;
    b->checksum = calc_checksum(b);
}

static void scoreboard_load_from_flash(Scoreboard_t *b)
{
    const Scoreboard_t *stored = (const Scoreboard_t *)FLASH_SCORE_ADDR;
    if (stored->magic == SCOREBOARD_MAGIC && stored->checksum == calc_checksum(stored))
    {
        memcpy(b, stored, sizeof(*b));
    }
    else
    {
        scoreboard_init_defaults(b);
        (void)scoreboard_save_to_flash(b);
    }
}

static HAL_StatusTypeDef scoreboard_save_to_flash(Scoreboard_t *b)
{
    b->magic = SCOREBOARD_MAGIC;
    b->checksum = calc_checksum(b);

    HAL_StatusTypeDef status = HAL_FLASH_Unlock();
    if (status != HAL_OK)
    {
        return status;
    }

    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);

    FLASH_EraseInitTypeDef erase_init = {0};
    uint32_t page_error = 0;

    erase_init.TypeErase = FLASH_TYPEERASE_PAGES;
    erase_init.Banks     = FLASH_SCORE_BANK;
    erase_init.Page      = FLASH_SCORE_PAGE;
    erase_init.NbPages   = 1;

    status = HAL_FLASHEx_Erase(&erase_init, &page_error);
    if (status == HAL_OK)
    {
        /* STM32L4 programuje paczkami po 8 bajtów (uint64_t / DOUBLEWORD) */
        uint8_t raw[sizeof(Scoreboard_t)];
        memset(raw, 0xFF, sizeof(raw));
        memcpy(raw, b, sizeof(*b));

        size_t doublewords = (sizeof(raw) + 7U) / 8U;
        for (size_t i = 0; i < doublewords; i++)
        {
            uint64_t dw = 0;
            memcpy(&dw, &raw[i * 8U], sizeof(dw));

            status = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD,
                                       FLASH_SCORE_ADDR + (uint32_t)(i * 8U),
                                       dw);
            if (status != HAL_OK)
            {
                break;
            }
        }
    }

    HAL_FLASH_Lock();
    return status;
}

static uint8_t scoreboard_insert(Scoreboard_t *b, uint32_t new_score)
{
    if (new_score == 0U)
    {
        return 0U;
    }

    int8_t pos = -1;
    for (int8_t i = 0; i < (int8_t)SCOREBOARD_SIZE; i++)
    {
        if (new_score > b->scores[i])
        {
            pos = i;
            break;
        }
    }

    if (pos < 0)
    {
        return 0U;
    }

    for (int8_t j = (int8_t)SCOREBOARD_SIZE - 1; j > pos; j--)
    {
        b->scores[j] = b->scores[j - 1];
    }
    b->scores[pos] = new_score;

    if (scoreboard_save_to_flash(b) != HAL_OK)
    {
        const char *err = "Blad zapisu do Flash!\r\n";
        HAL_UART_Transmit(&huart2, (uint8_t *)err, (uint16_t)strlen(err), 50);
    }

    return 1U;
}

static void start_new_game(void)
{
    uint32_t now = HAL_GetTick();
    score = 0;
    game_start_tick = now;
    last_pet_tick = now;
    last_dt_ms = 0;
    first_pet_done = 0;

    target_min_ms = START_MIN_DT_MS;
    target_max_ms = START_MAX_DT_MS;
    last_tempo_change_tick = now;
    tempo_dir = 1;

    explode_reason = "";
    new_record_flag = 0;
    current_state = STATE_PLAYING;
    need_redraw = 1;
}

static void trigger_explosion(const char *reason)
{
    explode_reason = reason;
    new_record_flag = scoreboard_insert(&scoreboard, score);
    current_state = STATE_EXPLODED;
    need_redraw = 1;
}

static void update_tempo_window(uint32_t now)
{
    if ((now - last_tempo_change_tick) >= TEMPO_STEP_INTERVAL)
    {
        last_tempo_change_tick = now;

        /* Zmieniamy kierunek tempa co kilka kroków, żeby gra nie była monotonna */
        if (tempo_dir > 0)
        {
            if (target_min_ms > (MIN_POSSIBLE_DT_MS + 40U))
            {
                target_min_ms -= 40U;
                target_max_ms -= 60U;
            }
            else
            {
                tempo_dir = -1;
            }
        }
        else
        {
            if (target_max_ms < 1200U)
            {
                target_min_ms += 40U;
                target_max_ms += 60U;
            }
            else
            {
                tempo_dir = 1;
            }
        }

        if (target_max_ms < (target_min_ms + MIN_WINDOW_WIDTH_MS))
        {
            target_max_ms = target_min_ms + MIN_WINDOW_WIDTH_MS;
        }
    }
}

static void handle_pet_action(uint32_t now)
{
    if (!first_pet_done)
    {
        first_pet_done = 1;
        last_pet_tick = now;
        score += 10U;
        need_redraw = 1;
        return;
    }

    uint32_t dt = now - last_pet_tick;
    last_pet_tick = now;
    last_dt_ms = dt;

    if (dt < target_min_ms)
    {
        trigger_explosion("ZA SZYBKO!");
        return;
    }

    if (dt > target_max_ms)
    {
        trigger_explosion("ZA WOLNO!");
        return;
    }

    /* Trafienie w okno tempa: im bliżej środka przedziału, tym więcej punktów */
    uint32_t mid = (target_min_ms + target_max_ms) / 2U;
    uint32_t diff = (dt > mid) ? (dt - mid) : (mid - dt);
    uint32_t bonus = (diff < 80U) ? 25U : 10U;

    score += bonus;
    need_redraw = 1;
}

static void handle_menu_command(char cmd)
{
    if (cmd == '1')
    {
        start_new_game();
    }
    else if (cmd == '2')
    {
        current_state = STATE_AUTHORS;
        need_redraw = 1;
    }
    else if (cmd == '3')
    {
        current_state = STATE_ABOUT;
        need_redraw = 1;
    }
    else if (cmd == '4')
    {
        current_state = STATE_SCORES;
        need_redraw = 1;
    }
    else if (cmd == 'w' || cmd == 'W')
    {
        menu_selection = (menu_selection == 0U) ? 3U : (uint8_t)(menu_selection - 1U);
        need_redraw = 1;
    }
    else if (cmd == 's' || cmd == 'S')
    {
        menu_selection = (uint8_t)((menu_selection + 1U) % 4U);
        need_redraw = 1;
    }
    else if (cmd == '\r' || cmd == '\n' || cmd == ' ')
    {
        handle_menu_command((char)('1' + menu_selection));
    }
    else if (cmd == 'x' || cmd == 'X')
    {
        /* Reset tabeli rekordów komendą 'x' z terminala */
        scoreboard_init_defaults(&scoreboard);
        (void)scoreboard_save_to_flash(&scoreboard);
        need_redraw = 1;
    }
}

static void process_game_tick(uint32_t now)
{
    if (current_state != STATE_PLAYING)
    {
        return;
    }

    update_tempo_window(now);

    /* Jeśli gracz przestał głaskać dłużej niż target_max_ms -> wybuch za wolno */
    if (first_pet_done && ((now - last_pet_tick) > target_max_ms))
    {
        trigger_explosion("ZA WOLNO!");
    }
}

/* Przerwanie od przycisku (nazwa pinu BTN zgodna z etykietą w CubeMX) */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    if (GPIO_Pin == B1_Pin)
    {
        uint32_t now = HAL_GetTick();
        if ((now - btn_last_irq_tick) >= DEBOUNCE_MS)
        {
            btn_last_irq_tick = now;
            btn_event_flag = 1;
        }
    }
}

/* Przerwanie odbioru 1 znaku po UART */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == huart2.Instance)
    {
        uart_last_cmd = (char)uart_rx_byte;
        uart_cmd_ready = 1;
        HAL_UART_Receive_IT(&huart2, &uart_rx_byte, 1);
    }
}
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}

#ifdef  USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
