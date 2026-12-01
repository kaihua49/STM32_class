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
#include <stdio.h>
#include <string.h>
#include "ssd1306.h"
#include "ssd1306_fonts.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define KEY_LOCKOUT_MS   300    /* 按鍵鎖定時間 */
#define PC_TIMEOUT_MS    1500   /* 1.5 秒沒收到 ACK → No PC */
#define RUN_TIMEOUT_MS   5000   /* 收到 ACK 但 5 秒沒 OK/ERR → Timeout */
#define SHOW_MS          2000   /* 結果顯示 2 秒後回 Ready */
#define NUM_BTN          4
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
I2C_HandleTypeDef hi2c2;

UART_HandleTypeDef hlpuart1;

/* USER CODE BEGIN PV */
typedef struct { GPIO_TypeDef *port; uint16_t pin; } Btn_t;

static const Btn_t btns[NUM_BTN] = {
    {GPIOA, GPIO_PIN_4},   /* BTN1 */
    {GPIOB, GPIO_PIN_0},   /* BTN2 */
    {GPIOC, GPIO_PIN_1},   /* BTN3 */
    {GPIOC, GPIO_PIN_0},   /* BTN4 */
};

/* OLED 顯示的名稱（OLED 字型沒有中文，記事本用 Notepad） */
static const char *btnNames[NUM_BTN] = { "Claude", "Discord", "YouTube", "Notepad" };

typedef enum { ST_IDLE, ST_WAIT, ST_SHOW } State_t;

static State_t  state = ST_IDLE;
static uint8_t  prevLvl[NUM_BTN] = {1, 1, 1, 1};  /* 上拉：沒按 = 1 */
static uint32_t lastPressTick = 0;
static uint32_t stateTick = 0;
static uint8_t  curBtn = 0;      /* 1~4 */
static uint8_t  gotAck = 0;

static char    rxBuf[32];
static uint8_t rxLen = 0;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_LPUART1_UART_Init(void);
static void MX_I2C2_Init(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
extern int oled_fail;
extern uint32_t oled_err;
/* 送一行文字到電腦 */
static void UART_SendLine(const char *s)
{
    HAL_UART_Transmit(&hlpuart1, (uint8_t *)s, strlen(s), 50);
    HAL_UART_Transmit(&hlpuart1, (uint8_t *)"\r\n", 2, 50);
}

/* 不阻塞地收字元，收到完整一行回傳 1，內容放在 out */
/* 不阻塞地收字元（直接讀暫存器），收到完整一行回傳 1 */
static int UART_PollLine(char *out, int outSize)
{
    if (__HAL_UART_GET_FLAG(&hlpuart1, UART_FLAG_ORE))
        __HAL_UART_CLEAR_OREFLAG(&hlpuart1);          /* 避免 overrun 卡住接收 */
    while (__HAL_UART_GET_FLAG(&hlpuart1, UART_FLAG_RXNE)) {
        uint8_t c = (uint8_t)(hlpuart1.Instance->RDR & 0xFF);
        if (c == '\n') {
            rxBuf[rxLen] = '\0';
            strncpy(out, rxBuf, outSize - 1);
            out[outSize - 1] = '\0';
            rxLen = 0;
            return 1;
        } else if (c != '\r' && rxLen < sizeof(rxBuf) - 1) {
            rxBuf[rxLen++] = c;
        }
    }
    return 0;
}

/* 清掉 UART 裡殘留的舊資料 */
static void UART_Flush(void)
{
    if (__HAL_UART_GET_FLAG(&hlpuart1, UART_FLAG_ORE))
        __HAL_UART_CLEAR_OREFLAG(&hlpuart1);
    while (__HAL_UART_GET_FLAG(&hlpuart1, UART_FLAG_RXNE))
        (void)hlpuart1.Instance->RDR;
    rxLen = 0;
}

/* OLED：兩行字 */
static void UI_Text(const char *line1, const char *line2)
{
    ssd1306_Fill(Black);
    ssd1306_SetCursor(0, 8);
    ssd1306_WriteString((char *)line1, Font_11x18, White);
    ssd1306_SetCursor(0, 40);
    ssd1306_WriteString((char *)line2, Font_7x10, White);
    ssd1306_UpdateScreen();
}
static void SH1106_Fix(void)
{
    const uint8_t cmds[] = { 0xAE, 0xAD, 0x8B, 0xA4, 0xA6 };
    for (int i = 0; i < sizeof(cmds); i++)
        HAL_I2C_Mem_Write(&hi2c2, 0x3C << 1, 0x00, 1, (uint8_t *)&cmds[i], 1, 100);
    HAL_Delay(100);
    uint8_t on = 0xAF;                               /* 開螢幕 */
    HAL_I2C_Mem_Write(&hi2c2, 0x3C << 1, 0x00, 1, &on, 1, 100);
}
static void OLED_Debug(void)
{
    char m[32];
    uint8_t zero[128] = {0};
    int fail = 0;
    for (uint8_t p = 0; p < 8; p++) {
        uint8_t c[3] = { 0xB0 + p, 0x02, 0x10 };   /* 第 p 頁、從第 2 欄開始 */
        for (int k = 0; k < 3; k++)
            if (HAL_I2C_Mem_Write(&hi2c2, 0x3C << 1, 0x00, 1, &c[k], 1, 100) != HAL_OK) fail++;
        if (HAL_I2C_Mem_Write(&hi2c2, 0x3C << 1, 0x40, 1, zero, 128, 100) != HAL_OK) fail++;
    }
    sprintf(m, "raw clear fail=%d", fail);
    UART_SendLine(m);
    HAL_Delay(1500);
}
static void UI_Ready(void)
{
    UI_Text("MacroPad", "Press a key");
}
static void ShowResult(const char *msg);
/* 按下第 n 顆（1~4） */
static void OnButton(uint8_t n)
{
    char cmd[12];
    curBtn = n;
    UI_Text(btnNames[n - 1], "Sending..");
    UART_Flush();
    sprintf(cmd, "BTN %d", n);
    UART_SendLine(cmd);
    ShowResult("Sent");
}

static void ShowResult(const char *msg)
{
    UI_Text(btnNames[curBtn - 1], msg);
    stateTick = HAL_GetTick();
    state = ST_SHOW;
}

/* 主迴圈每次呼叫一次 */
static void MacroPad_Task(void)
{
    uint32_t now = HAL_GetTick();

    /* 1. 掃按鍵：抓「剛按下」 prev==1 && now==0 */
    for (int i = 0; i < NUM_BTN; i++) {
        uint8_t lvl = HAL_GPIO_ReadPin(btns[i].port, btns[i].pin);
        if (prevLvl[i] == 1 && lvl == 0 &&
            state != ST_WAIT &&
            (now - lastPressTick) >= KEY_LOCKOUT_MS) {
            lastPressTick = now;
            OnButton(i + 1);
        }
        prevLvl[i] = lvl;
    }

    /* 2. 狀態機 */
    switch (state) {
    case ST_WAIT: {
        char line[32];
        if (UART_PollLine(line, sizeof(line))) {
            if (strncmp(line, "ACK", 3) == 0)      gotAck = 1;
            else if (strncmp(line, "OK", 2) == 0)  ShowResult("OK");
            else if (strncmp(line, "ERR", 3) == 0) ShowResult("ERR");
        }
        if (state == ST_WAIT) {
            if (!gotAck && (now - stateTick) > PC_TIMEOUT_MS)      ShowResult("No PC");
            else if (gotAck && (now - stateTick) > RUN_TIMEOUT_MS) ShowResult("Timeout");
        }
        break;
    }
    case ST_SHOW:
        if ((now - stateTick) >= SHOW_MS) {
            UI_Ready();
            state = ST_IDLE;
        }
        break;
    default:
        break;
    }
}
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
  MX_LPUART1_UART_Init();
  MX_I2C2_Init();
  /* USER CODE BEGIN 2 */
  HAL_Delay(200);
  ssd1306_Init();
  SH1106_Fix();
  UI_Ready();
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
	    MacroPad_Task();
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
  * @brief I2C2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_I2C2_Init(void)
{

  /* USER CODE BEGIN I2C2_Init 0 */

  /* USER CODE END I2C2_Init 0 */

  /* USER CODE BEGIN I2C2_Init 1 */

  /* USER CODE END I2C2_Init 1 */
  hi2c2.Instance = I2C2;
  hi2c2.Init.Timing = 0x40B285C2;
  hi2c2.Init.OwnAddress1 = 0;
  hi2c2.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c2.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c2.Init.OwnAddress2 = 0;
  hi2c2.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
  hi2c2.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c2.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c2) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Analogue filter
  */
  if (HAL_I2CEx_ConfigAnalogFilter(&hi2c2, I2C_ANALOGFILTER_ENABLE) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Digital filter
  */
  if (HAL_I2CEx_ConfigDigitalFilter(&hi2c2, 0) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C2_Init 2 */

  /* USER CODE END I2C2_Init 2 */

}

/**
  * @brief LPUART1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_LPUART1_UART_Init(void)
{

  /* USER CODE BEGIN LPUART1_Init 0 */

  /* USER CODE END LPUART1_Init 0 */

  /* USER CODE BEGIN LPUART1_Init 1 */

  /* USER CODE END LPUART1_Init 1 */
  hlpuart1.Instance = LPUART1;
  hlpuart1.Init.BaudRate = 115200;
  hlpuart1.Init.WordLength = UART_WORDLENGTH_8B;
  hlpuart1.Init.StopBits = UART_STOPBITS_1;
  hlpuart1.Init.Parity = UART_PARITY_NONE;
  hlpuart1.Init.Mode = UART_MODE_TX_RX;
  hlpuart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  hlpuart1.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
  hlpuart1.Init.ClockPrescaler = UART_PRESCALER_DIV1;
  hlpuart1.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  if (HAL_UART_Init(&hlpuart1) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_UARTEx_SetTxFifoThreshold(&hlpuart1, UART_TXFIFO_THRESHOLD_1_8) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_UARTEx_SetRxFifoThreshold(&hlpuart1, UART_RXFIFO_THRESHOLD_1_8) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_UARTEx_DisableFifoMode(&hlpuart1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN LPUART1_Init 2 */

  /* USER CODE END LPUART1_Init 2 */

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

  /*Configure GPIO pins : PC0 PC1 */
  GPIO_InitStruct.Pin = GPIO_PIN_0|GPIO_PIN_1;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pin : PA4 */
  GPIO_InitStruct.Pin = GPIO_PIN_4;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pin : PB0 */
  GPIO_InitStruct.Pin = GPIO_PIN_0;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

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
