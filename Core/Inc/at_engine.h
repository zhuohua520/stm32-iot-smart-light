/**
  ******************************************************************************
  * @file    at_engine.h
  * @brief   Non-blocking AT command engine for ESP8266 communication
  ******************************************************************************
  */
#ifndef __AT_ENGINE_H
#define __AT_ENGINE_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include <stdint.h>
#include <stdbool.h>

/* Exported defines ---------------------------------------------------------*/
#define AT_CMD_BUF_SIZE     256
#define AT_RESP_BUF_SIZE    512
#define AT_MAX_RETRIES      3
#define AT_LINE_BUF_SIZE    128

/* Exported types ------------------------------------------------------------*/
typedef enum {
    AT_IDLE,                /* Idle, ready to send new command */
    AT_WAITING_CMD,         /* Command sent, waiting response */
    AT_WAITING_DATA,        /* Waiting for +CIPSEND data confirmation */
    AT_WAITING_MQTT,        /* Waiting for MQTT data push */
    AT_ERROR                /* Engine error state */
} ATState_t;

/* Callback type: return 0 to continue, non-zero to stop processing */
typedef int (*AT_Callback_t)(const char* resp_line);

/* Engine structure */
typedef struct {
    ATState_t   state;
    char        cmd_buf[AT_CMD_BUF_SIZE];
    char        resp_buf[AT_RESP_BUF_SIZE];
    uint16_t    resp_len;
    uint32_t    timeout_ms;
    uint32_t    start_tick;
    AT_Callback_t callback;
    uint8_t     retry_count;
    uint8_t     max_retries;
    uint8_t     waiting_ok;         /* Expecting "OK" in response */
    uint8_t     waiting_ready;      /* Expecting "ready" (after reset) */
    uint8_t     line_buf[AT_LINE_BUF_SIZE];
    uint8_t     line_pos;
    volatile uint8_t  data_available;  /* Set by ISR, cleared by engine */
    volatile uint8_t  uart_error;
    volatile uint8_t  paused;              /* If 1, AT_Engine_Process skips ring buffer */
    AT_Callback_t unsolicited_callback;   /* Called for unsolicited +IPD/+MQTTSUBRECV data */
} ATEngine_t;

/* AT response parse result */
typedef enum {
    AT_PARSE_NONE,          /* No complete response yet */
    AT_PARSE_OK,            /* Received "OK" */
    AT_PARSE_ERROR,         /* Received "ERROR" */
    AT_PARSE_DATA,          /* Received "+MQTTSUBRECV:" or data push */
    AT_PARSE_TIMEOUT,       /* Command timeout */
    AT_PARSE_READY,         /* Received "ready" (after reset) */
    AT_PARSE_LINE,          /* Received a complete line (for custom parsing) */
} ATParseResult_t;

/* Exported functions -------------------------------------------------------*/
void            AT_Engine_Init(ATEngine_t* engine);
void            AT_Engine_Process(ATEngine_t* engine);
int             AT_SendCmd(ATEngine_t* engine, const char* cmd,
                           AT_Callback_t callback, uint32_t timeout_ms);
void            AT_Engine_UART_ISR(ATEngine_t* engine, uint8_t byte);
int             AT_Engine_IsBusy(const ATEngine_t* engine);
void            AT_Engine_Abort(ATEngine_t* engine);
void            AT_SetMaxRetries(ATEngine_t* engine, uint8_t max_retries);
ATState_t       AT_GetState(const ATEngine_t* engine);

/* Blocking: send raw data via AT+CIPSEND flow */
int             AT_SendTCPData(ATEngine_t* engine, const uint8_t* data, uint16_t len, uint32_t timeout_ms);
/* Blocking: close TCP connection via AT+CIPCLOSE */
int             AT_TCPClose(ATEngine_t* engine, uint32_t timeout_ms);
/* Set callback for unsolicited data (+IPD/+MQTTSUBRECV) */
void            AT_SetUnsolicitedCallback(ATEngine_t* engine, AT_Callback_t callback);

/* Utility: check if response contains a string */
bool            AT_ResponseContains(const char* resp, const char* substr);

/* Utility: extract string between markers (e.g., +MQTTSUBRECV:0,"topic",len,data) */
int             AT_ExtractData(const char* line, const char* start_marker,
                               uint8_t* out_data, uint16_t max_len);

#ifdef __cplusplus
}
#endif

#endif /* __AT_ENGINE_H */
