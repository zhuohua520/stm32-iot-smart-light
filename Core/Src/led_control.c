/**
  ******************************************************************************
  * @file    led_control.c
  * @brief   GPIO LED control implementation
  ******************************************************************************
  */

/* Includes ------------------------------------------------------------------*/
#include "led_control.h"
#include "gpio.h"      /* For MX_GPIO_Init (already called in main) */

/* Private variables --------------------------------------------------------*/
static LED_t g_leds[LED_COUNT] = {
    { LED_RED,   LED_R_GPIO_Port, LED_R_Pin, 0, 0, 0 },
    { LED_GREEN, LED_G_GPIO_Port, LED_G_Pin, 0, 0, 0 },
    { LED_BLUE,  LED_B_GPIO_Port, LED_B_Pin, 0, 0, 1 },  /* PC13 is active low */
};

/* ---------------------------------------------------------------------------*/
void LED_Init(void)
{
    /* GPIO is already initialized by MX_GPIO_Init() in main */
    /* Ensure all LEDs start OFF */
    for (int i = 0; i < LED_COUNT; i++) {
        LED_SetState((LED_ID_t)i, 0);
    }
}

/* ---------------------------------------------------------------------------*/
void LED_SetState(LED_ID_t led, uint8_t state)
{
    if (led >= LED_COUNT) return;

    g_leds[led].state = (state != 0) ? 1 : 0;

    if (g_leds[led].active_low) {
        /* Active low: pin = 0 means ON, pin = 1 means OFF */
        HAL_GPIO_WritePin(g_leds[led].port, g_leds[led].pin,
                          (GPIO_PinState)(g_leds[led].state ? GPIO_PIN_RESET : GPIO_PIN_SET));
    } else {
        HAL_GPIO_WritePin(g_leds[led].port, g_leds[led].pin,
                          (GPIO_PinState)(g_leds[led].state ? GPIO_PIN_SET : GPIO_PIN_RESET));
    }
}

/* ---------------------------------------------------------------------------*/
uint8_t LED_GetState(LED_ID_t led)
{
    if (led >= LED_COUNT) return 0;
    return g_leds[led].state;
}

/* ---------------------------------------------------------------------------*/
void LED_Toggle(LED_ID_t led)
{
    if (led >= LED_COUNT) return;
    LED_SetState(led, !g_leds[led].state);
}

/* ---------------------------------------------------------------------------*/
void LED_SetAll(uint8_t state)
{
    for (int i = 0; i < LED_COUNT; i++) {
        LED_SetState((LED_ID_t)i, state);
    }
}

/* ---------------------------------------------------------------------------*/
void LED_Process(void)
{
    /* Placeholder for future PWM/timer-based brightness control */
    /* Called periodically from main loop */
}

/* ---------------------------------------------------------------------------*/
LED_t* LED_GetArray(void)
{
    return g_leds;
}
