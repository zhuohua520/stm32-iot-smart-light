/**
  ******************************************************************************
  * @file    app_config.h
  * @brief   Application configuration - Direct TCP to local server
  ******************************************************************************
  */
#ifndef __APP_CONFIG_H
#define __APP_CONFIG_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include <stdint.h>

/* Exported defines ---------------------------------------------------------*/

/* --- WiFi Configuration --- */
#define WIFI_SSID           "abc"
#define WIFI_PASSWORD       "asdfghjkl"

/* --- Local TCP Server Configuration --- */
#define SERVER_HOST         "10.188.168.86"    /* Your PC IP address */
#define SERVER_PORT         12345              /* TCP server port */

/* --- Timing (ms) --- */
#define WIFI_RECONNECT_BASE_MS      1000
#define WIFI_RECONNECT_MAX_MS       60000
#define WIFI_RECONNECT_MAX_RETRIES  10

/* --- AT Command Timeouts (ms) --- */
#define AT_CMD_TIMEOUT_DEFAULT      5000
#define AT_CMD_TIMEOUT_LONG         30000
#define AT_CMD_MAX_RETRIES          3

/* Exported functions -------------------------------------------------------*/
const char* AppConfig_GetWiFiSSID(void);
const char* AppConfig_GetWiFiPassword(void);
const char* AppConfig_GetServerHost(void);
uint16_t    AppConfig_GetServerPort(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_CONFIG_H */
