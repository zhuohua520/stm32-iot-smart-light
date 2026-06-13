/**
  ******************************************************************************
  * @file    ring_buffer.c
  * @brief   Thread-safe ring buffer implementation
  ******************************************************************************
  */

/* Includes ------------------------------------------------------------------*/
#include "ring_buffer.h"

/* ---------------------------------------------------------------------------*/
void RingBuffer_Init(RingBuffer_t* rb)
{
    rb->head = 0;
    rb->tail = 0;
}

/* ---------------------------------------------------------------------------*/
bool RingBuffer_IsEmpty(const RingBuffer_t* rb)
{
    return rb->head == rb->tail;
}

/* ---------------------------------------------------------------------------*/
bool RingBuffer_IsFull(const RingBuffer_t* rb)
{
    uint16_t next = (rb->head + 1) % RING_BUFFER_SIZE;
    return next == rb->tail;
}

/* ---------------------------------------------------------------------------*/
bool RingBuffer_Put(RingBuffer_t* rb, uint8_t data)
{
    uint16_t next = (rb->head + 1) % RING_BUFFER_SIZE;

    if (next == rb->tail) {
        return false;   /* Buffer full */
    }

    rb->buffer[rb->head] = data;
    rb->head = next;

    return true;
}

/* ---------------------------------------------------------------------------*/
bool RingBuffer_Get(RingBuffer_t* rb, uint8_t* data)
{
    if (rb->head == rb->tail) {
        return false;   /* Buffer empty */
    }

    *data = rb->buffer[rb->tail];
    rb->tail = (rb->tail + 1) % RING_BUFFER_SIZE;

    return true;
}

/* ---------------------------------------------------------------------------*/
uint16_t RingBuffer_Count(const RingBuffer_t* rb)
{
    if (rb->head >= rb->tail) {
        return rb->head - rb->tail;
    } else {
        return RING_BUFFER_SIZE - (rb->tail - rb->head);
    }
}

/* ---------------------------------------------------------------------------*/
void RingBuffer_Flush(RingBuffer_t* rb)
{
    rb->tail = rb->head;
}
