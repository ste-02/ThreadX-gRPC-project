/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    app_threadx.c
  * @author  MCD Application Team
  * @brief   ThreadX applicative file
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2021 STMicroelectronics.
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
#include "app_threadx.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "main.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

// 'packed' garantisce che la struct sia 8 byte
typedef struct __attribute__((packed)) accell_data {
	uint8_t start;
	int16_t x;
	int16_t y;
	int16_t z;
	uint8_t checksum;
} accell_data_t;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define PRODUCER_STACK_SIZE 1024
#define CONSUMER_STACK_SIZE 1024
#define REGISTER_ADDRESS ((uint16_t) 59)
#define MEMORY_ADDRESS_SIZE ((uint16_t) 1)
#define N_REGISTERS ((uint16_t) 6)
#define I2C_DEVICE_ADDRESS ((uint16_t) 0b11010000)
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN PV */
extern I2C_HandleTypeDef hi2c1;
extern UART_HandleTypeDef huart2;

// Control block e stack per il producer
TX_THREAD producer_control_block;
UINT producer_stack[PRODUCER_STACK_SIZE];
accell_data_t producer_buffer;

// Control block e stack per il consumer
TX_THREAD consumer_control_block;
UINT consumer_stack[PRODUCER_STACK_SIZE];

// Coda
TX_QUEUE queue;
ULONG queue_storage[16];

// Semafori
TX_SEMAPHORE producer_semaphore;
TX_SEMAPHORE consumer_semaphore;

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN PFP */
HAL_StatusTypeDef sensor_read(uint8_t *buffer);
HAL_StatusTypeDef data_send(uint8_t *buffer);

void producer_start(ULONG _);
void consumer_start(ULONG _);
/* USER CODE END PFP */

/**
  * @brief  Application ThreadX Initialization.
  * @param memory_ptr: memory pointer
  * @retval int
  */
UINT App_ThreadX_Init(VOID *memory_ptr)
{
  UINT ret = TX_SUCCESS;
  TX_BYTE_POOL *byte_pool = (TX_BYTE_POOL*)memory_ptr;

  /* USER CODE BEGIN App_ThreadX_Init */
  (void)byte_pool;

  // Creazione del thread producer

  tx_thread_create(
		  &producer_control_block,
		  "Producer",
		  producer_start,
		  0,
		  producer_stack,
		  sizeof(producer_stack),
		  10,
		  0,
		  TX_NO_TIME_SLICE,
		  TX_AUTO_START
  );

  // Creazione del thread consumer
  tx_thread_create(
		  &consumer_control_block,
		  "Consumer",
		  consumer_start,
		  0,
		  consumer_stack,
		  sizeof(consumer_stack),
		  10,
		  0,
		  TX_NO_TIME_SLICE,
		  TX_AUTO_START
  );

  // Creazione della coda
  tx_queue_create(
		  &queue,
		  "Queue",
		  TX_2_ULONG,
		  queue_storage,
		  sizeof(queue_storage)
  );

  tx_semaphore_create(&producer_semaphore, "ProducerSemaphore", 0);
  tx_semaphore_create(&consumer_semaphore, "ConsumerSemaphore", 0);

  /* USER CODE END App_ThreadX_Init */

  return ret;
}

/**
  * @brief  MX_ThreadX_Init
  * @param  None
  * @retval None
  */
void MX_ThreadX_Init(void)
{
  /* USER CODE BEGIN  Before_Kernel_Start */

  /* USER CODE END  Before_Kernel_Start */

  tx_kernel_enter();

  /* USER CODE BEGIN  Kernel_Start_Error */

  /* USER CODE END  Kernel_Start_Error */
}

/* USER CODE BEGIN 1 */
HAL_StatusTypeDef sensor_read(uint8_t *buffer) {
	return HAL_I2C_Mem_Read_DMA(
			&hi2c1,
			I2C_DEVICE_ADDRESS,
			REGISTER_ADDRESS,
			MEMORY_ADDRESS_SIZE,
			buffer,
			N_REGISTERS
	);
}

// Callback per sensor_read
void HAL_I2C_MemRxCpltCallback(I2C_HandleTypeDef *hi2c) {
	if (hi2c->Instance == I2C1) {
		tx_semaphore_put(&producer_semaphore);
	}
}

HAL_StatusTypeDef data_send(uint8_t *buffer) {
	return HAL_UART_Transmit_DMA(
			&huart2,
			buffer,
			sizeof(accell_data_t)
	);
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart) {
	if (huart->Instance == USART2) {
		tx_semaphore_put(&consumer_semaphore);
	}
}
HAL_StatusTypeDef status_i2c;
void producer_start(ULONG _) {
	tx_thread_sleep(100); // aspetta 1 secondo all'avvio
	producer_buffer.start = 'S';
	while (1) {
		// Legge il valore con DMA
		status_i2c  = sensor_read((uint8_t *)&producer_buffer.x);

		// Attende fino a quando la callback DMA incrementa il semaforo
		tx_semaphore_get(&producer_semaphore, TX_WAIT_FOREVER);

		// Copia il valore letto nella coda
		tx_queue_send(&queue, &producer_buffer, TX_WAIT_FOREVER);

		// Il valore è al sicuro nella coda,
		// può riusare producer_buffer per
		// leggere altri dati
	}
}

HAL_StatusTypeDef status_uart;
void consumer_start(ULONG _) {
	static accell_data_t consumer_buffer;
	while (1) {
		// Legge dalla coda
		tx_queue_receive(&queue, &consumer_buffer, TX_WAIT_FOREVER);

		//calcola checksum
		consumer_buffer.checksum = consumer_buffer.x + consumer_buffer.y + consumer_buffer.z;

		// invia in seriale
		status_uart  = data_send((uint8_t *)&consumer_buffer);

		// Attende che il DMA termini
		tx_semaphore_get(&consumer_semaphore, TX_WAIT_FOREVER);
	}
}
/* USER CODE END 1 */
