/**
  ******************************************************************************
  * @file    ring_buffer.h
  * @brief   Thread-safe ring buffer for UART interrupt reception
  ******************************************************************************
  */
#ifndef __RING_BUFFER_H
#define __RING_BUFFER_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include <stdbool.h>
#include <stdint.h>

/* Exported defines ---------------------------------------------------------*/
#define RING_BUFFER_SIZE    256

/* Exported types ------------------------------------------------------------*/
typedef struct {
    uint8_t buffer[RING_BUFFER_SIZE];
    volatile uint16_t head;     /* Modified in ISR (producer) */
    volatile uint16_t tail;     /* Modified in main (consumer) */
} RingBuffer_t;

/* Exported functions -------------------------------------------------------*/
void        RingBuffer_Init(RingBuffer_t* rb);
bool        RingBuffer_IsEmpty(const RingBuffer_t* rb);
bool        RingBuffer_IsFull(const RingBuffer_t* rb);
bool        RingBuffer_Put(RingBuffer_t* rb, uint8_t data);
bool        RingBuffer_Get(RingBuffer_t* rb, uint8_t* data);
uint16_t    RingBuffer_Count(const RingBuffer_t* rb);
void        RingBuffer_Flush(RingBuffer_t* rb);

#ifdef __cplusplus
}
#endif

#endif /* __RING_BUFFER_H */
