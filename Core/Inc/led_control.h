/**
  ******************************************************************************
  * @file    led_control.h
  * @brief   GPIO LED control for IoT smart light
  ******************************************************************************
  */
#ifndef __LED_CONTROL_H
#define __LED_CONTROL_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include <stdint.h>

/* Exported defines ---------------------------------------------------------*/
#define LED_COUNT           3

/* Exported types ------------------------------------------------------------*/
typedef enum {
    LED_RED = 0,        /* PB0 */
    LED_GREEN = 1,      /* PB1 */
    LED_BLUE = 2        /* PC13 (built-in, active low) */
} LED_ID_t;

typedef struct {
    LED_ID_t    id;
    GPIO_TypeDef* port;
    uint16_t    pin;
    uint8_t     state;          /* 0=off, 1=on */
    uint8_t     brightness;     /* 0-100 (reserved for PWM extension) */
    uint8_t     active_low;     /* 1 if pin is active low */
} LED_t;

/* Exported functions -------------------------------------------------------*/
void    LED_Init(void);
void    LED_SetState(LED_ID_t led, uint8_t state);
uint8_t LED_GetState(LED_ID_t led);
void    LED_Toggle(LED_ID_t led);
void    LED_SetAll(uint8_t state);
void    LED_Process(void);
LED_t*  LED_GetArray(void);

#ifdef __cplusplus
}
#endif

#endif /* __LED_CONTROL_H */
