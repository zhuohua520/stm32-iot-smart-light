/**
  ******************************************************************************
  * @file    wifi_manager.h
  * @brief   WiFi connection state machine with exponential backoff reconnection
  ******************************************************************************
  */
#ifndef __WIFI_MANAGER_H
#define __WIFI_MANAGER_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include <stdint.h>

/* Exported types ------------------------------------------------------------*/
typedef enum {
    WIFI_STATE_INIT,            /* Initial: send AT test */
    WIFI_STATE_RESET,           /* Reset ESP8266 module */
    WIFI_STATE_SET_MODE,        /* Set Station mode */
    WIFI_STATE_CONNECTING,      /* Connecting to WiFi */
    WIFI_STATE_CONNECTED,       /* WiFi connected */
    WIFI_STATE_GOT_IP,          /* Got IP address */
    WIFI_STATE_DISCONNECTED,    /* WiFi disconnected (auto-reconnect) */
    WIFI_STATE_ERROR,           /* Error (needs hardware reset) */
} WiFiState_t;

/* Exported functions -------------------------------------------------------*/
void    WiFiManager_Init(void);
void    WiFiManager_Process(void);
int     WiFiManager_IsConnected(void);
int     WiFiManager_IsReady(void);
WiFiState_t WiFiManager_GetState(void);
void    WiFiManager_ForceReconnect(void);
void    WiFiManager_ResetModule(void);
int     WiFiManager_WaitForReady(uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif

#endif /* __WIFI_MANAGER_H */
