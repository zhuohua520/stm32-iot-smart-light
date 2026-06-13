/**
  ******************************************************************************
  * @file    tcp_client.h
  * @brief   Direct TCP client for local server communication
  ******************************************************************************
  */
#ifndef __TCP_CLIENT_H
#define __TCP_CLIENT_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include <stdint.h>

/* Exported defines ---------------------------------------------------------*/
#define TCP_RX_BUF_SIZE     256

/* Exported types ------------------------------------------------------------*/
typedef enum {
    TCP_STATE_IDLE,             /* Waiting for WiFi */
    TCP_STATE_CONNECTING,       /* AT+CIPSTART sent */
    TCP_STATE_CONNECTED,        /* TCP established */
    TCP_STATE_READY,            /* Operational */
    TCP_STATE_DISCONNECTED,     /* Lost connection, will retry */
    TCP_STATE_ERROR,
} TCPState_t;

/** TCP data received callback */
typedef void (*TCP_DataCallback_t)(const char* data, uint16_t len);

/* Exported functions -------------------------------------------------------*/
void        TCP_Init(void);
void        TCP_Process(void);
int         TCP_Send(const char* data);
int         TCP_SendBin(const uint8_t* data, uint16_t len);
int         TCP_IsConnected(void);
TCPState_t  TCP_GetState(void);
void        TCP_SetDataCallback(TCP_DataCallback_t callback);

#ifdef __cplusplus
}
#endif

#endif /* __TCP_CLIENT_H */
