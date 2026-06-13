/**
  ******************************************************************************
  * @file    tcp_client.c
  * @brief   Direct TCP client for local server communication
  *          Manages ESP8266 AT+CIPSTART connection with auto-reconnect.
  *          Receives data via +IPD, sends via AT+CIPSEND.
  ******************************************************************************
  */

/* Includes ------------------------------------------------------------------*/
#include "tcp_client.h"
#include "at_engine.h"
#include "wifi_manager.h"
#include "debug_log.h"
#include "app_config.h"
#include "iwdg.h"
#include <string.h>
#include <stdio.h>

/* External AT engine instance (defined in main.c) */
extern ATEngine_t g_at_engine;

/* Private variables --------------------------------------------------------*/
static TCPState_t       g_tcp_state = TCP_STATE_IDLE;
static uint8_t          g_tcp_connected = 0;
static uint32_t         g_last_activity = 0;
static uint16_t         g_reconnect_count = 0;
static TCP_DataCallback_t g_data_callback = NULL;

/* Receive buffer for assembling +IPD data */
static char             g_rx_buf[TCP_RX_BUF_SIZE];
static uint16_t         g_rx_len = 0;

/* Private function prototypes ----------------------------------------------*/
static int  TCP_CmdCallback(const char* resp);
static int  TCP_UnsolicitedCallback(const char* line);
static void TCP_ParseIPD(const char* line);
static void TCP_SetState(TCPState_t state);

/* ---------------------------------------------------------------------------*/
static void TCP_SetState(TCPState_t state)
{
    if (g_tcp_state != state) {
        DEBUG_PRINT("[TCP] State: %u -> %u", (unsigned)g_tcp_state, (unsigned)state);
        g_tcp_state = state;
    }
}

/* ============= AT Callbacks ============= */

/* ---------------------------------------------------------------------------*/
static int TCP_CmdCallback(const char* resp)
{
    if (resp == NULL) return 0;

    if (strcmp(resp, "__AT_OK__") == 0) {
        if (g_tcp_state == TCP_STATE_CONNECTING) {
            DEBUG_PRINT("[TCP] Connected to server");
            g_reconnect_count = 0;
            g_tcp_connected = 1;
            g_last_activity = HAL_GetTick();
            TCP_SetState(TCP_STATE_CONNECTED);
        }
    } else if (strcmp(resp, "__AT_ERROR__") == 0 ||
               strcmp(resp, "__AT_TIMEOUT__") == 0) {
        if (g_tcp_state == TCP_STATE_CONNECTING) {
            g_reconnect_count++;
            DEBUG_PRINT("[TCP] Connect failed (attempt %u)", (unsigned)g_reconnect_count);
            TCP_SetState(TCP_STATE_ERROR);
        }
    }
    return 0;
}

/* ---------------------------------------------------------------------------*/
static int TCP_UnsolicitedCallback(const char* line)
{
    if (line == NULL) return 0;

    /* Handle +IPD data (incoming commands from server) */
    if (strstr(line, "+IPD,") != NULL) {
        TCP_ParseIPD(line);
    }
    return 0;
}

/* ============= +IPD Parser ============= */

/* ---------------------------------------------------------------------------*/
static void TCP_ParseIPD(const char* line)
{
    /* Format: +IPD,<len>:<data> */
    const char* p = line + 5;
    uint16_t ipd_len = 0;
    while (*p >= '0' && *p <= '9') {
        ipd_len = (uint16_t)(ipd_len * 10 + (*p - '0'));
        p++;
    }
    if (*p != ':') return;
    p++;  /* Skip ':' - p points to command data */

    if (ipd_len == 0 || p[0] == '\0') return;

    /* Data is plain text command, find actual length (up to \n or end) */
    uint16_t cmd_len = 0;
    while (cmd_len < ipd_len && p[cmd_len] != '\0' && cmd_len < TCP_RX_BUF_SIZE - 1) {
        g_rx_buf[cmd_len] = p[cmd_len];
        cmd_len++;
    }
    g_rx_buf[cmd_len] = '\0';

    DEBUG_PRINT("[TCP] Received: %s", g_rx_buf);

    /* Notify callback */
    if (g_data_callback) {
        g_data_callback(g_rx_buf, cmd_len);
    }

    g_last_activity = HAL_GetTick();
}

/* ============= Public API ============= */

/* ---------------------------------------------------------------------------*/
void TCP_Init(void)
{
    g_tcp_state = TCP_STATE_IDLE;
    g_tcp_connected = 0;
    g_last_activity = 0;
    g_reconnect_count = 0;
    g_data_callback = NULL;
    g_rx_len = 0;

    /* Register persistent callback for +IPD data */
    AT_SetUnsolicitedCallback(&g_at_engine, TCP_UnsolicitedCallback);

    DEBUG_PRINT("[TCP] TCP client initialized");
}

/* ---------------------------------------------------------------------------*/
void TCP_Process(void)
{
    uint32_t now = HAL_GetTick();

    switch (g_tcp_state) {
        case TCP_STATE_IDLE:
            if (WiFiManager_IsReady()) {
                DEBUG_PRINT("[TCP] WiFi ready, connecting to %s:%u",
                            AppConfig_GetServerHost(), AppConfig_GetServerPort());
                TCP_SetState(TCP_STATE_CONNECTING);
            }
            break;

        case TCP_STATE_CONNECTING: {
            if (!AT_Engine_IsBusy(&g_at_engine)) {
                char cmd[256];
                snprintf(cmd, sizeof(cmd), "AT+CIPSTART=\"TCP\",\"%s\",%u\r\n",
                         AppConfig_GetServerHost(), AppConfig_GetServerPort());
                int ret = AT_SendCmd(&g_at_engine, cmd,
                                     TCP_CmdCallback, AT_CMD_TIMEOUT_LONG);
                if (ret != 0) {
                    TCP_SetState(TCP_STATE_ERROR);
                }
            }
            break;
        }

        case TCP_STATE_CONNECTED:
            /* TCP connected, move to READY immediately */
            TCP_SetState(TCP_STATE_READY);
            DEBUG_PRINT("[TCP] Ready to send/receive");
            break;

        case TCP_STATE_READY:
            /* Check for keepalive timeout */
            if (now - g_last_activity > 30000) {  /* 30s keepalive */
                /* Send PING as keepalive */
                if (TCP_Send("PING\n") == 0) {
                    g_last_activity = now;
                }
            }
            break;

        case TCP_STATE_DISCONNECTED: {
            uint32_t delay_ms = (g_reconnect_count < 5) ? 5000 : 30000;
            if (now - g_last_activity > delay_ms) {
                g_last_activity = now;
                g_reconnect_count++;
                DEBUG_PRINT("[TCP] Reconnecting (attempt %u)...", (unsigned)g_reconnect_count);
                TCP_SetState(TCP_STATE_CONNECTING);
            }
            break;
        }

        case TCP_STATE_ERROR: {
            g_tcp_connected = 0;
            uint32_t delay_ms = (g_reconnect_count < 5) ? 3000 : 15000;
            if (now - g_last_activity > delay_ms) {
                g_last_activity = now;
                DEBUG_PRINT("[TCP] Error state, retrying...");
                AT_TCPClose(&g_at_engine, 3000);
                TCP_SetState(TCP_STATE_DISCONNECTED);
            }
            break;
        }
    }
}

/* ---------------------------------------------------------------------------*/
int TCP_Send(const char* data)
{
    if (data == NULL) return -1;
    return TCP_SendBin((const uint8_t*)data, (uint16_t)strlen(data));
}

/* ---------------------------------------------------------------------------*/
int TCP_SendBin(const uint8_t* data, uint16_t len)
{
    if (!g_tcp_connected || data == NULL || len == 0) return -1;

    int ret = AT_SendTCPData(&g_at_engine, data, len, AT_CMD_TIMEOUT_DEFAULT);
    if (ret == 0) {
        g_last_activity = HAL_GetTick();
    } else {
        DEBUG_PRINT("[TCP] Send failed");
        g_tcp_connected = 0;
        TCP_SetState(TCP_STATE_ERROR);
    }
    return ret;
}

/* ---------------------------------------------------------------------------*/
int TCP_IsConnected(void)
{
    return (g_tcp_state == TCP_STATE_READY) ? 1 : 0;
}

/* ---------------------------------------------------------------------------*/
TCPState_t TCP_GetState(void)
{
    return g_tcp_state;
}

/* ---------------------------------------------------------------------------*/
void TCP_SetDataCallback(TCP_DataCallback_t callback)
{
    g_data_callback = callback;
}
