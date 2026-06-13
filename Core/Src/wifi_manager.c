/**
  ******************************************************************************
  * @file    wifi_manager.c
  * @brief   WiFi connection state machine with exponential backoff
  ******************************************************************************
  */

/* Includes ------------------------------------------------------------------*/
#include "wifi_manager.h"
#include "at_engine.h"
#include "debug_log.h"
#include "app_config.h"
#include <string.h>
#include <stdio.h>

/* External AT engine instance */
extern ATEngine_t g_at_engine;

/* Private variables --------------------------------------------------------*/
static WiFiState_t g_wifi_state = WIFI_STATE_INIT;
static uint8_t g_connect_retries = 0;
static uint32_t g_reconnect_delay = 0;
static uint32_t g_last_attempt = 0;
static uint8_t g_connected = 0;
static uint8_t g_ready = 0;

/* Forward declarations */
static void WiFi_SendNextCmd(void);
static int WiFi_CmdCallback(const char* resp);

/* ---------------------------------------------------------------------------*/
static void WiFi_SetState(WiFiState_t state)
{
    if (g_wifi_state != state) {
        DEBUG_PRINT("[WiFi] State: %d -> %d", (int)g_wifi_state, (int)state);
        g_wifi_state = state;
    }
}

/* ---------------------------------------------------------------------------*/
static void WiFi_ResetSequence(void)
{
    g_connect_retries = 0;
    g_reconnect_delay = 0;
    g_connected = 0;
    g_ready = 0;
    WiFi_SetState(WIFI_STATE_INIT);
}

/* ---------------------------------------------------------------------------*/
static int WiFi_CmdCallback(const char* resp)
{
    if (resp == NULL) return 0;

    if (strcmp(resp, "__AT_OK__") == 0) {
        switch (g_wifi_state) {
            case WIFI_STATE_INIT:
                DEBUG_PRINT("[WiFi] AT test OK, proceeding to reset");
                WiFi_SetState(WIFI_STATE_RESET);
                break;

            case WIFI_STATE_RESET:
                DEBUG_PRINT("[WiFi] Module reset OK");
                WiFi_SetState(WIFI_STATE_SET_MODE);
                break;

            case WIFI_STATE_SET_MODE:
                DEBUG_PRINT("[WiFi] Mode set OK, connecting to WiFi");
                WiFi_SetState(WIFI_STATE_CONNECTING);
                break;

            case WIFI_STATE_CONNECTING:
                DEBUG_PRINT("[WiFi] Connected to AP!");
                g_connected = 1;
                g_connect_retries = 0;
                WiFi_SetState(WIFI_STATE_CONNECTED);
                break;

            case WIFI_STATE_CONNECTED:
                WiFi_SetState(WIFI_STATE_GOT_IP);
                break;

            case WIFI_STATE_GOT_IP:
                /* Already got IP, nothing more to do */
                g_ready = 1;
                break;

            default:
                break;
        }
    } else if (strcmp(resp, "__AT_ERROR__") == 0 ||
               strcmp(resp, "__AT_TIMEOUT__") == 0) {
        switch (g_wifi_state) {
            case WIFI_STATE_INIT:
                DEBUG_PRINT("[WiFi] AT test failed, resetting module");
                WiFi_SetState(WIFI_STATE_RESET);
                break;

            case WIFI_STATE_RESET:
                DEBUG_PRINT("[WiFi] Reset failed, trying hardware reset");
                WiFi_ResetSequence();
                break;

            case WIFI_STATE_SET_MODE:
                DEBUG_PRINT("[WiFi] Mode set failed, retrying");
                WiFi_SetState(WIFI_STATE_RESET);
                break;

            case WIFI_STATE_CONNECTING:
                g_connect_retries++;
                DEBUG_PRINT("[WiFi] Connect failed (attempt %u)",
                           (unsigned)g_connect_retries);
                WiFi_SetState(WIFI_STATE_DISCONNECTED);
                break;

            default:
                break;
        }
    }

    /* Check response content for specific WiFi events */
    if (resp != NULL) {
        if (strstr(resp, "WIFI CONNECTED") != NULL) {
            g_connected = 1;
        }
        if (strstr(resp, "WIFI GOT IP") != NULL) {
            DEBUG_PRINT("[WiFi] Got IP address");
            g_connected = 1;
            g_ready = 1;
            WiFi_SetState(WIFI_STATE_GOT_IP);
        }
        if (strstr(resp, "+CWSTATE:1") != NULL ||
            strstr(resp, "+CWSTATE:3") != NULL) {
            g_connected = 1;
        }
        if (strstr(resp, "+CWSTATE:0") != NULL ||
            strstr(resp, "WIFI DISCONNECT") != NULL) {
            g_connected = 0;
            g_ready = 0;
            if (g_wifi_state >= WIFI_STATE_CONNECTED) {
                DEBUG_PRINT("[WiFi] Connection lost!");
                WiFi_SetState(WIFI_STATE_DISCONNECTED);
            }
        }
    }

    return 0;
}

/* ---------------------------------------------------------------------------*/
static void WiFi_SendNextCmd(void)
{
    char cmd[128];
    int ret;

    switch (g_wifi_state) {
        case WIFI_STATE_INIT:
            ret = AT_SendCmd(&g_at_engine, "AT\r\n",
                            WiFi_CmdCallback, AT_CMD_TIMEOUT_DEFAULT);
            if (ret != 0) {
                WiFi_SetState(WIFI_STATE_ERROR);
            }
            break;

        case WIFI_STATE_RESET:
            /* Hardware reset: pulse RST pin */
            HAL_GPIO_WritePin(ESP8266_RST_GPIO_Port, ESP8266_RST_Pin, GPIO_PIN_RESET);
            HAL_Delay(100);
            HAL_GPIO_WritePin(ESP8266_RST_GPIO_Port, ESP8266_RST_Pin, GPIO_PIN_SET);
            HAL_Delay(1000);

            /* Send AT test after reset */
            ret = AT_SendCmd(&g_at_engine, "AT\r\n",
                            WiFi_CmdCallback, AT_CMD_TIMEOUT_DEFAULT);
            if (ret != 0) {
                WiFi_SetState(WIFI_STATE_ERROR);
            }
            break;

        case WIFI_STATE_SET_MODE:
            snprintf(cmd, sizeof(cmd), "AT+CWMODE=1\r\n");
            ret = AT_SendCmd(&g_at_engine, cmd,
                            WiFi_CmdCallback, AT_CMD_TIMEOUT_DEFAULT);
            if (ret != 0) {
                WiFi_SetState(WIFI_STATE_ERROR);
            }
            break;

        case WIFI_STATE_CONNECTING:
            snprintf(cmd, sizeof(cmd), "AT+CWJAP=\"%s\",\"%s\"\r\n",
                     AppConfig_GetWiFiSSID(), AppConfig_GetWiFiPassword());
            ret = AT_SendCmd(&g_at_engine, cmd,
                            WiFi_CmdCallback, AT_CMD_TIMEOUT_LONG);
            if (ret != 0) {
                WiFi_SetState(WIFI_STATE_ERROR);
            }
            break;

        case WIFI_STATE_CONNECTED:
            /* Query connection status */
            ret = AT_SendCmd(&g_at_engine, "AT+CWSTATE?\r\n",
                            WiFi_CmdCallback, AT_CMD_TIMEOUT_DEFAULT);
            if (ret != 0) {
                WiFi_SetState(WIFI_STATE_ERROR);
            }
            break;

        default:
            break;
    }
}

/* ---------------------------------------------------------------------------*/
void WiFiManager_Init(void)
{
    g_wifi_state = WIFI_STATE_INIT;
    g_connect_retries = 0;
    g_reconnect_delay = 0;
    g_connected = 0;
    g_ready = 0;
    g_last_attempt = 0;

    /* Enable ESP8266 */
    HAL_GPIO_WritePin(ESP8266_EN_GPIO_Port, ESP8266_EN_Pin, GPIO_PIN_SET);

    DEBUG_PRINT("[WiFi] Manager initialized");
}

/* ---------------------------------------------------------------------------*/
void WiFiManager_Process(void)
{
    uint32_t now = HAL_GetTick();

    switch (g_wifi_state) {
        case WIFI_STATE_INIT:
        case WIFI_STATE_RESET:
        case WIFI_STATE_SET_MODE:
        case WIFI_STATE_CONNECTING:
            /* If engine is idle, send next command */
            if (!AT_Engine_IsBusy(&g_at_engine)) {
                WiFi_SendNextCmd();
            }
            break;

        case WIFI_STATE_CONNECTED:
        case WIFI_STATE_GOT_IP:
            /* Everything OK, periodic check via AT+CWSTATE? */
            if (now - g_last_attempt > 30000) {  /* Check every 30s */
                g_last_attempt = now;
                if (!AT_Engine_IsBusy(&g_at_engine)) {
                    WiFi_SendNextCmd();
                }
            }
            break;

        case WIFI_STATE_DISCONNECTED:
            g_connected = 0;
            g_ready = 0;

            /* Exponential backoff reconnect */
            if (now >= g_last_attempt + g_reconnect_delay) {
                DEBUG_PRINT("[WiFi] Reconnecting (retry %u, delay %lu ms)",
                          (unsigned)g_connect_retries,
                          (unsigned long)g_reconnect_delay);

                /* Calculate next delay: 1s, 2s, 4s, 8s, ... max 60s */
                if (g_reconnect_delay == 0) {
                    g_reconnect_delay = WIFI_RECONNECT_BASE_MS;
                } else {
                    g_reconnect_delay *= 2;
                    if (g_reconnect_delay > WIFI_RECONNECT_MAX_MS) {
                        g_reconnect_delay = WIFI_RECONNECT_MAX_MS;
                    }
                }

                g_last_attempt = now;

                if (g_connect_retries >= WIFI_RECONNECT_MAX_RETRIES) {
                    DEBUG_PRINT("[WiFi] Max retries reached, resetting module");
                    WiFi_SetState(WIFI_STATE_ERROR);
                } else {
                    WiFi_SetState(WIFI_STATE_CONNECTING);
                }
            }
            break;

        case WIFI_STATE_ERROR:
            /* Hardware reset ESP8266 */
            DEBUG_PRINT("[WiFi] Error state, resetting module...");

            /* Reset ESP8266 via RST pin */
            HAL_GPIO_WritePin(ESP8266_RST_GPIO_Port, ESP8266_RST_Pin, GPIO_PIN_RESET);
            HAL_Delay(200);
            HAL_GPIO_WritePin(ESP8266_RST_GPIO_Port, ESP8266_RST_Pin, GPIO_PIN_SET);
            HAL_Delay(2000);

            WiFi_ResetSequence();
            break;
    }
}

/* ---------------------------------------------------------------------------*/
int WiFiManager_IsConnected(void)
{
    return g_connected;
}

/* ---------------------------------------------------------------------------*/
int WiFiManager_IsReady(void)
{
    return g_ready && g_connected;
}

/* ---------------------------------------------------------------------------*/
WiFiState_t WiFiManager_GetState(void)
{
    return g_wifi_state;
}

/* ---------------------------------------------------------------------------*/
void WiFiManager_ForceReconnect(void)
{
    DEBUG_PRINT("[WiFi] Force reconnect requested");
    g_connected = 0;
    g_ready = 0;
    WiFi_SetState(WIFI_STATE_DISCONNECTED);
}

/* ---------------------------------------------------------------------------*/
void WiFiManager_ResetModule(void)
{
    DEBUG_PRINT("[WiFi] Module reset requested");
    WiFi_ResetSequence();
}

/* ---------------------------------------------------------------------------*/
int WiFiManager_WaitForReady(uint32_t timeout_ms)
{
    uint32_t start = HAL_GetTick();
    while (HAL_GetTick() - start < timeout_ms) {
        WiFiManager_Process();
        AT_Engine_Process(&g_at_engine);
        if (WiFiManager_IsReady()) {
            return 1;
        }
        HAL_Delay(10);
    }
    return 0;
}
