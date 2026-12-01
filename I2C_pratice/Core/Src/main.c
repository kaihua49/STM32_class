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
#include "mpu6050.h"          /* 提供的 MPU6050 驅動（I2C 中斷版） */
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
typedef enum {
  POS_LEFT,                   /* 亮左 LED_L */
  POS_MID,                    /* 亮中 LED_M */
  POS_RIGHT                   /* 亮右 LED_R */
} led_pos_t;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define TILT_ENTER_DEG   3.0f   /* 超過 ±3° 才離開中間，亮左或右 */
#define TILT_EXIT_DEG    2.0f   /* 回到 ±2° 以內才回中間 */
#define BLINK_MS         250    /* 讀不到感測器時，三顆 LED 每 250 ms 切換一次 */
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
I2C_HandleTypeDef hi2c1;

/* USER CODE BEGIN PV */
static led_pos_t led_pos    = POS_MID;  /* 開機先亮中間 */
static float     roll       = 0.0f;     /* 目前左右傾斜角度（度），Debug 時可加進 Live Expressions */
static uint32_t  blink_tick = 0;        /* 錯誤閃爍用的計時起點 */
static uint8_t   was_error  = 0;        /* 上一圈是不是錯誤狀態（用來判斷「剛恢復」） */
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_I2C1_Init(void);
/* USER CODE BEGIN PFP */
static void      LED_Show(led_pos_t pos);
static void      LED_AllToggle(void);
static led_pos_t Tilt_Update(led_pos_t now, float angle);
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
  MX_I2C1_Init();
  /* USER CODE BEGIN 2 */
  MPU6050_Start(&hi2c1);      /* 告訴驅動用 I2C1，狀態機從「喚醒」開始 */
  LED_Show(led_pos);          /* 開機先亮中間 */
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */
	  /* USER CODE BEGIN 3 */
	  MPU6050_Process();        /* 每圈都要呼叫：驅動的狀態機靠它往前走 */

	      if (MPU6050_IsError())
	      {
	        /* 讀不到感測器：三顆 LED 一起閃，用 HAL_GetTick 計時，不卡住迴圈 */
	        if (!was_error)
	        {
	          was_error  = 1;
	          blink_tick = HAL_GetTick();
	          HAL_GPIO_WritePin(LED_L_GPIO_Port, LED_L_Pin, GPIO_PIN_SET);   /* 從全亮開始閃 */
	          HAL_GPIO_WritePin(LED_M_GPIO_Port, LED_M_Pin, GPIO_PIN_SET);
	          HAL_GPIO_WritePin(LED_R_GPIO_Port, LED_R_Pin, GPIO_PIN_SET);
	        }
	        else if (HAL_GetTick() - blink_tick >= BLINK_MS)
	        {
	          blink_tick = HAL_GetTick();
	          LED_AllToggle();
	        }
	      }
	      else
	      {
	        /* 剛從錯誤恢復：馬上把 LED 改回該亮的那一顆，不要停在閃一半 */
	        if (was_error)
	        {
	          was_error = 0;
	          LED_Show(led_pos);
	        }

	        /* 有新角度才判斷（驅動每 50 ms 更新一次） */
	        if (MPU6050_GetRoll(&roll))
	        {
	          led_pos_t next = Tilt_Update(led_pos, roll);
	          if (next != led_pos)  /* 狀態有變才改 LED，減少不必要的 GPIO 寫入 */
	          {
	            led_pos = next;
	            LED_Show(led_pos);
	          }
	        }
	      }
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
  hi2c1.Init.Timing = 0x40B285C2;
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

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOC, LED_R_Pin|LED_M_Pin|LED_L_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pins : LPUART1_TX_Pin LPUART1_RX_Pin */
  GPIO_InitStruct.Pin = LPUART1_TX_Pin|LPUART1_RX_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  GPIO_InitStruct.Alternate = GPIO_AF12_LPUART1;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pins : LED_R_Pin LED_M_Pin LED_L_Pin */
  GPIO_InitStruct.Pin = LED_R_Pin|LED_M_Pin|LED_L_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

/* 只亮指定的那一顆，另外兩顆關掉 */
static void LED_Show(led_pos_t pos)
{
  HAL_GPIO_WritePin(LED_L_GPIO_Port, LED_L_Pin, (pos == POS_LEFT)  ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LED_M_GPIO_Port, LED_M_Pin, (pos == POS_MID)   ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LED_R_GPIO_Port, LED_R_Pin, (pos == POS_RIGHT) ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

/* 三顆 LED 一起切換亮暗（錯誤閃爍用） */
static void LED_AllToggle(void)
{
  HAL_GPIO_TogglePin(LED_L_GPIO_Port, LED_L_Pin);
  HAL_GPIO_TogglePin(LED_M_GPIO_Port, LED_M_Pin);
  HAL_GPIO_TogglePin(LED_R_GPIO_Port, LED_R_Pin);
}

/*
 * 遲滯判斷：輸入「現在亮哪顆」和「新角度」，回傳「下一步該亮哪顆」
 *
 *   中 → 左：roll >  +3°      左 → 中：roll <  +2°
 *   中 → 右：roll <  -3°      右 → 中：roll >  -2°
 *
 * 進去要超過 3°、回來要小於 2°，中間 1° 是緩衝，雜訊跳不過去，燈就不會閃
 * （正角度亮左；如果實際左右相反，是模組貼法不同造成的）
 */
static led_pos_t Tilt_Update(led_pos_t now, float angle)
{
  switch (now)
  {
  case POS_MID:
    if (angle >  TILT_ENTER_DEG) return POS_LEFT;
    if (angle < -TILT_ENTER_DEG) return POS_RIGHT;
    return POS_MID;

  case POS_LEFT:
    if (angle < -TILT_ENTER_DEG) return POS_RIGHT;  /* 一下子甩到另一邊：直接換邊 */
    if (angle <  TILT_EXIT_DEG)  return POS_MID;
    return POS_LEFT;

  case POS_RIGHT:
    if (angle >  TILT_ENTER_DEG) return POS_LEFT;   /* 一下子甩到另一邊：直接換邊 */
    if (angle > -TILT_EXIT_DEG)  return POS_MID;
    return POS_RIGHT;

  default:
    return POS_MID;
  }
}

/* 注意：HAL_I2C_MemTxCpltCallback / MemRxCpltCallback / ErrorCallback
 * 已經寫在 mpu6050.c 裡，這裡不要再定義，否則會 multiple definition */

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
