/**
  ******************************************************************************
  * @file    command_handler.c
  * @brief   Simple text command parser for TCP control
  *          Protocol (newline-delimited ASCII):
  *            "LED:<id>:<state>"  - Set single LED
  *            "LED_ALL:<state>"   - Set all LEDs
  *            "PING"              - Keep-alive response
  *          Responses:
  *            "OK\n" or "ERR:<msg>\n"
  ******************************************************************************
  */

/* Includes ------------------------------------------------------------------*/
#include "command_handler.h"
#include "led_control.h"
#include "tcp_client.h"
#include "debug_log.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

/* ---------------------------------------------------------------------------*/
void CommandHandler_Init(void)
{
    DEBUG_PRINT("[CMD] Handler initialized (local TCP mode)");
}

/* ---------------------------------------------------------------------------*/
void CommandHandler_Process(const char* data, uint16_t len)
{
    if (data == NULL || len == 0) return;

    DEBUG_PRINT("[CMD] Received: %s", data);

    /* Strip trailing \r\n */
    char buf[64];
    uint16_t copy_len = len < sizeof(buf) - 1 ? len : (uint16_t)(sizeof(buf) - 1);
    for (uint16_t i = 0; i < copy_len; i++) {
        char c = data[i];
        if (c == '\r' || c == '\n') {
            copy_len = (uint16_t)(i + 1);
            break;
        }
    }
    if (copy_len > 0 && (data[copy_len - 1] == '\r' || data[copy_len - 1] == '\n')) {
        copy_len--;
    }
    if (copy_len > sizeof(buf) - 1) copy_len = (uint16_t)(sizeof(buf) - 1);
    memcpy(buf, data, copy_len);
    buf[copy_len] = '\0';

    /* Parse "LED_ALL:<state>" — MUST check BEFORE "LED:" */
    if (strncmp(buf, "LED_ALL:", 8) == 0) {
        int state = atoi(&buf[8]);
        LED_SetAll((uint8_t)state);
        DEBUG_PRINT("[CMD] All LEDs -> %s", state ? "ON" : "OFF");
        TCP_Send("OK\n");
        return;
    }

    /* Parse "LED:<id>:<state>" */
    if (strncmp(buf, "LED:", 4) == 0) {
        int led_id = atoi(&buf[4]);
        const char* colon = strchr(&buf[4], ':');
        if (colon) {
            int state = atoi(colon + 1);
            if (led_id >= 0 && led_id < LED_COUNT) {
                LED_SetState((LED_ID_t)led_id, (uint8_t)state);
                DEBUG_PRINT("[CMD] LED %d -> %s", led_id, state ? "ON" : "OFF");
                TCP_Send("OK\n");
            } else {
                TCP_Send("ERR:invalid_id\n");
            }
        } else {
            TCP_Send("ERR:bad_format\n");
        }
        return;
    }

    /* Parse "PING" */
    if (strcmp(buf, "PING") == 0) {
        TCP_Send("PONG\n");
        return;
    }

    /* Unknown command */
    DEBUG_PRINT("[CMD] Unknown: %s", buf);
    TCP_Send("ERR:unknown\n");
}
