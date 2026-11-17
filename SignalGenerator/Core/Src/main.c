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

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* ---------- 常數定義 ---------- */
#define WAVE_POINTS   100     /* 一個週期切成 100 點
                                 TIM6 每秒中斷 5000 次 → 5000 / 100 = 50 Hz */
#define WAVE_MIN      248     /* 波形最低值，248/4095 × 3.3 V ≈ 0.20 V
                                 不用 0 是為了留空間，避免波谷被削平 */
#define WAVE_MAX      3848    /* 波形最高值，3848/4095 × 3.3 V ≈ 3.10 V
                                 不用 4095 是為了避免波峰被削平 */
#define DEBOUNCE_MS   50      /* 按鍵去彈跳時間（毫秒）
                                 按鍵按下時接點會抖動，50 ms 內的變化都忽略 */
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
DAC_HandleTypeDef hdac1;

TIM_HandleTypeDef htim6;

/* USER CODE BEGIN PV */
/* ---------- 波形表 ---------- */

/* 正弦波表（簡報第 7 頁）：中心 2048（約 1.65 V），振幅 1800
   加 const 表示內容固定不變，會放在 Flash，省 RAM */
const uint16_t sine_table[WAVE_POINTS] = {
  2048, 2161, 2274, 2385, 2496, 2604, 2711, 2814, 2915, 3012,
  3106, 3195, 3280, 3360, 3435, 3504, 3568, 3625, 3677, 3722,
  3760, 3791, 3816, 3834, 3844, 3848, 3844, 3834, 3816, 3791,
  3760, 3722, 3677, 3625, 3568, 3504, 3435, 3360, 3280, 3195,
  3106, 3012, 2915, 2814, 2711, 2604, 2496, 2385, 2274, 2161,
  2048, 1935, 1822, 1711, 1600, 1492, 1385, 1282, 1181, 1084,
   990,  901,  816,  736,  661,  592,  528,  471,  419,  374,
   336,  305,  280,  262,  252,  248,  252,  262,  280,  305,
   336,  374,  419,  471,  528,  592,  661,  736,  816,  901,
   990, 1084, 1181, 1282, 1385, 1492, 1600, 1711, 1822, 1935
};

uint16_t tri_table[WAVE_POINTS];     /* 三角波表：開機後在 USER CODE 2 用迴圈算出來 */
uint16_t square_table[WAVE_POINTS];  /* 方波表：開機後在 USER CODE 2 用迴圈算出來 */

/* 指標陣列：把三張表排成一排，用 wave_mode 當編號直接挑表
   wave_tables[0] = 正弦、[1] = 三角、[2] = 方波 */
const uint16_t *wave_tables[3] = { sine_table, tri_table, square_table };

/* ---------- 波形狀態 ---------- */
/* volatile：這兩個變數主迴圈和中斷都會用到
   加了 volatile，編譯器每次都會重新從記憶體讀，不會用舊值 */
volatile uint8_t wave_mode = 0;      /* 目前的波形：0 正弦、1 三角、2 方波 */
volatile uint8_t wave_idx  = 0;      /* 目前送到表裡的第幾點（0 ~ 99） */

/* ---------- 按鍵狀態 ---------- */
GPIO_PinState btn_idle;              /* 沒按時 PC13 讀到的電位（開機時記錄） */
GPIO_PinState btn_last;              /* 上一次讀到的電位，用來判斷有沒有變化 */
uint32_t      btn_tick = 0;          /* 上一次電位改變的時間（ms），去彈跳用 */
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_DAC1_Init(void);
static void MX_TIM6_Init(void);
/* USER CODE BEGIN PFP */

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
  MX_DAC1_Init();
  MX_TIM6_Init();
  /* USER CODE BEGIN 2 */
  /* ---------- 1. 算出三角波表和方波表 ---------- */
  for (int i = 0; i < WAVE_POINTS; i++)
  {
    if (i < WAVE_POINTS / 2)          /* 前半週期：第 0 ~ 49 點 */
    {
      /* 三角波往上爬：從 248 開始，每點加 (3848-248)/50 = 72 */
      tri_table[i] = WAVE_MIN + (WAVE_MAX - WAVE_MIN) * i / (WAVE_POINTS / 2);
      /* 方波前半段：固定最高值 */
      square_table[i] = WAVE_MAX;
    }
    else                              /* 後半週期：第 50 ~ 99 點 */
    {
      /* 三角波往下降：從 3848 開始，每點減 72 */
      tri_table[i] = WAVE_MAX - (WAVE_MAX - WAVE_MIN) * (i - WAVE_POINTS / 2) / (WAVE_POINTS / 2);
      /* 方波後半段：固定最低值 */
      square_table[i] = WAVE_MIN;
    }
  }

  /* ---------- 2. 記錄按鍵「沒按」時的電位 ---------- */
  /* 開機時還沒人按，讀到的就是平常狀態
     之後只要讀到跟它不一樣，就代表按下了
     這樣不用管板子是「按下 = High」還是「按下 = Low」 */
  btn_idle = HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_13);
  btn_last = btn_idle;

  /* ---------- 3. 啟動 DAC ---------- */
  /* 先放中間值 2048（約 1.65 V），避免一開機電壓亂跳 */
  HAL_DAC_SetValue(&hdac1, DAC_CHANNEL_1, DAC_ALIGN_12B_R, 2048);
  HAL_DAC_Start(&hdac1, DAC_CHANNEL_1);   /* 打開 DAC，PA4 開始輸出 */

  /* ---------- 4. 啟動 TIM6 中斷 ---------- */
  /* 要用 _IT 版本，計時器數完一輪才會呼叫 Callback
     沒加 _IT 的話計時器照樣在數，但不會進中斷 */
  HAL_TIM_Base_Start_IT(&htim6);
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */
	    /* ---------- 輪詢 USER 鍵（PC13） ---------- */
	    /* 不用 HAL_Delay，CPU 才不會卡住，TIM6 中斷才能準時進來 */
	    GPIO_PinState now = HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_13);   /* 讀現在的電位 */

	    /* 條件 1：電位跟上次不一樣（有變化）
	       條件 2：距離上次變化已經超過 50 ms（不是接點在抖） */
	    if (now != btn_last && (HAL_GetTick() - btn_tick) > DEBOUNCE_MS)
	    {
	      btn_tick = HAL_GetTick();   /* 記下這次變化的時間 */
	      btn_last = now;             /* 更新「上一次的電位」 */

	      /* 只在「按下」的那一刻切換，放開時不動作 */
	      if (now != btn_idle)
	      {
	        /* 0 → 1 → 2 → 0 ... 輪流切換
	           % 3 讓數字超過 2 時回到 0 */
	        wave_mode = (wave_mode + 1) % 3;   /* 正弦 → 三角 → 方波 → 正弦 */
	      }
	    }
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
  HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1_BOOST);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = RCC_PLLM_DIV4;
  RCC_OscInitStruct.PLL.PLLN = 85;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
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
  * @brief DAC1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_DAC1_Init(void)
{

  /* USER CODE BEGIN DAC1_Init 0 */

  /* USER CODE END DAC1_Init 0 */

  DAC_ChannelConfTypeDef sConfig = {0};

  /* USER CODE BEGIN DAC1_Init 1 */

  /* USER CODE END DAC1_Init 1 */

  /** DAC Initialization
  */
  hdac1.Instance = DAC1;
  if (HAL_DAC_Init(&hdac1) != HAL_OK)
  {
    Error_Handler();
  }

  /** DAC channel OUT1 config
  */
  sConfig.DAC_HighFrequency = DAC_HIGH_FREQUENCY_INTERFACE_MODE_AUTOMATIC;
  sConfig.DAC_DMADoubleDataMode = DISABLE;
  sConfig.DAC_SignedFormat = DISABLE;
  sConfig.DAC_SampleAndHold = DAC_SAMPLEANDHOLD_DISABLE;
  sConfig.DAC_Trigger = DAC_TRIGGER_NONE;
  sConfig.DAC_Trigger2 = DAC_TRIGGER_NONE;
  sConfig.DAC_OutputBuffer = DAC_OUTPUTBUFFER_ENABLE;
  sConfig.DAC_ConnectOnChipPeripheral = DAC_CHIPCONNECT_EXTERNAL;
  sConfig.DAC_UserTrimming = DAC_TRIMMING_FACTORY;
  if (HAL_DAC_ConfigChannel(&hdac1, &sConfig, DAC_CHANNEL_1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN DAC1_Init 2 */

  /* USER CODE END DAC1_Init 2 */

}

/**
  * @brief TIM6 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM6_Init(void)
{

  /* USER CODE BEGIN TIM6_Init 0 */

  /* USER CODE END TIM6_Init 0 */

  TIM_MasterConfigTypeDef sMasterConfig = {0};

  /* USER CODE BEGIN TIM6_Init 1 */

  /* USER CODE END TIM6_Init 1 */
  htim6.Instance = TIM6;
  htim6.Init.Prescaler = 169;
  htim6.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim6.Init.Period = 199;
  htim6.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_Base_Init(&htim6) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim6, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM6_Init 2 */

  /* USER CODE END TIM6_Init 2 */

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
  __HAL_RCC_GPIOF_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin : PC13 */
  GPIO_InitStruct.Pin = GPIO_PIN_13;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pins : LPUART1_TX_Pin LPUART1_RX_Pin */
  GPIO_InitStruct.Pin = LPUART1_TX_Pin|LPUART1_RX_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  GPIO_InitStruct.Alternate = GPIO_AF12_LPUART1;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */
/**
  * @brief  TIM6 計時器中斷 Callback
  *         TIM6 每 0.2 ms 數完一輪（170 MHz ÷ 170 ÷ 200 = 5 kHz）就會呼叫一次
  *         每次把「目前波形表」的下一點送給 DAC，PA4 的電壓跟著改變
  * @param  htim：是哪個計時器觸發的
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  /* 確認是 TIM6 觸發的（之後加別的計時器也不會搞混） */
  if (htim->Instance == TIM6)
  {
    /* wave_tables[wave_mode] 挑出目前那張表
       [wave_idx] 取出要送的那一點
       DAC_ALIGN_12B_R：12 位元、靠右對齊（0 ~ 4095） */
    HAL_DAC_SetValue(&hdac1, DAC_CHANNEL_1, DAC_ALIGN_12B_R,
                     wave_tables[wave_mode][wave_idx]);

    wave_idx++;                       /* 下一次送下一點 */
    if (wave_idx >= WAVE_POINTS)      /* 100 點送完 = 一個週期結束 */
    {
      wave_idx = 0;                   /* 回到第 0 點，下一個週期重新開始 */
    }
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
#ifdef USE_FULL_ASSERT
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
