/**
  ******************************************************************************
  * @file    at_engine.c
  * @brief   Non-blocking AT command state machine for ESP8266
  ******************************************************************************
  */

/* Includes ------------------------------------------------------------------*/
#include "at_engine.h"
#include "ring_buffer.h"
#include "debug_log.h"
#include "app_config.h"
#include "iwdg.h"
#include <string.h>
#include <stdio.h>

/* External USART2 handle (ESP8266) */
extern UART_HandleTypeDef huart2;

/* External ring buffer for USART2 (ESP8266) */
extern RingBuffer_t g_usart2_rb;

/* ---------------------------------------------------------------------------*/
void AT_Engine_Init(ATEngine_t* engine)
{
    engine->state = AT_IDLE;
    engine->resp_len = 0;
    engine->timeout_ms = AT_CMD_TIMEOUT_DEFAULT;
    engine->start_tick = 0;
    engine->callback = NULL;
    engine->retry_count = 0;
    engine->max_retries = AT_MAX_RETRIES;
    engine->waiting_ok = 1;
    engine->waiting_ready = 0;
    engine->line_pos = 0;
    engine->data_available = 0;
    engine->uart_error = 0;
    engine->paused = 0;
    engine->unsolicited_callback = NULL;

    memset(engine->cmd_buf, 0, sizeof(engine->cmd_buf));
    memset(engine->resp_buf, 0, sizeof(engine->resp_buf));
    memset(engine->line_buf, 0, sizeof(engine->line_buf));

    RingBuffer_Flush(&g_usart2_rb);

    DEBUG_PRINT("[AT] Engine initialized");
}

/* ---------------------------------------------------------------------------*/
void AT_Engine_UART_ISR(ATEngine_t* engine, uint8_t byte)
{
    /* Store byte in ring buffer (from ISR context) */
    if (!RingBuffer_Put(&g_usart2_rb, byte)) {
        engine->uart_error = 1;  /* Buffer overflow */
    }
    engine->data_available = 1;
    /* NOTE: Line parsing happens in AT_Engine_Process (main loop).
     * The ISR must NOT touch engine->line_buf/line_pos/state to
     * avoid race conditions with the main loop. */
}

/* ---------------------------------------------------------------------------*/
static ATParseResult_t AT_ParseResponseLine(const char* line)
{
    if (line == NULL || line[0] == '\0') return AT_PARSE_NONE;

    /* Check for "OK" (exact match or at start of line) */
    if (strcmp(line, "OK") == 0) {
        return AT_PARSE_OK;
    }

    /* Check for "ERROR" or "FAIL" */
    if (strcmp(line, "ERROR") == 0 || strcmp(line, "FAIL") == 0) {
        return AT_PARSE_ERROR;
    }

    /* Check for "ready" (after AT+RST) */
    if (strstr(line, "ready") != NULL) {
        return AT_PARSE_READY;
    }

    /* Check for MQTT data push */
    if (strstr(line, "+MQTTSUBRECV:") != NULL) {
        return AT_PARSE_DATA;
    }

    /* Check for IPD (old TCP data format) */
    if (strstr(line, "+IPD,") != NULL) {
        return AT_PARSE_DATA;
    }

    return AT_PARSE_LINE;
}

/* ---------------------------------------------------------------------------*/
static void AT_ProcessLine(ATEngine_t* engine, const char* line)
{
    if (engine->callback) {
        /* Call the callback with this line */
        int stop = engine->callback(line);
        if (stop) {
            /* Callback wants to stop processing */
            engine->state = AT_IDLE;
            DEBUG_PRINT("[AT] Callback stopped processing");
        }
    }

    /* Append to response buffer */
    size_t line_len = strlen(line);
    if (engine->resp_len + line_len + 2 < AT_RESP_BUF_SIZE) {
        engine->resp_buf[engine->resp_len] = '\n';
        engine->resp_len++;
        memcpy(engine->resp_buf + engine->resp_len, line, line_len);
        engine->resp_len += (uint16_t)line_len;
        engine->resp_buf[engine->resp_len] = '\0';
    }
}

/* ---------------------------------------------------------------------------*/
static void AT_CommandCompleted(ATEngine_t* engine, ATParseResult_t result)
{
    if (engine->callback && engine->state != AT_IDLE) {
        /* Final call with result indication */
        if (result == AT_PARSE_OK) {
            engine->callback("__AT_OK__");
        } else if (result == AT_PARSE_ERROR) {
            engine->callback("__AT_ERROR__");
        } else if (result == AT_PARSE_TIMEOUT) {
            engine->callback("__AT_TIMEOUT__");
        }
    }

    engine->state = AT_IDLE;
    engine->callback = NULL;
    engine->retry_count = 0;
    engine->resp_len = 0;
}

/* ---------------------------------------------------------------------------*/
static void AT_HandleTimeout(ATEngine_t* engine)
{
    engine->retry_count++;

    if (engine->retry_count < engine->max_retries) {
        DEBUG_PRINT("[AT] Timeout, retry %u/%u",
                    (unsigned)engine->retry_count, (unsigned)engine->max_retries);
        /* Resend the command */
        engine->state = AT_WAITING_CMD;
        engine->start_tick = HAL_GetTick();
        engine->resp_len = 0;

        /* Send command via USART1 */
        HAL_UART_Transmit(&huart2, (uint8_t*)engine->cmd_buf,
                          strlen(engine->cmd_buf), HAL_MAX_DELAY);
    } else {
        DEBUG_PRINT("[AT] Max retries reached, giving up");
        AT_CommandCompleted(engine, AT_PARSE_TIMEOUT);
    }
}

/* ---------------------------------------------------------------------------*/
void AT_Engine_Process(ATEngine_t* engine)
{
    uint8_t byte;
    char* line;
    ATParseResult_t parse_result;

    /* Skip processing when paused (external blocking operation) */
    if (engine->paused) return;

    /* Process bytes from ring buffer */
    while (RingBuffer_Get(&g_usart2_rb, &byte)) {
        if (engine->state == AT_IDLE) {
            /* Unsolicited data (e.g., MQTT push while idle) */
            if (byte == '\n') {
                engine->line_buf[engine->line_pos] = '\0';
                if (engine->line_pos > 0) {
                    line = (char*)engine->line_buf;
                    parse_result = AT_ParseResponseLine(line);

                    if (parse_result == AT_PARSE_DATA) {
                        /* MQTT data received while idle - notify callback */
                        DEBUG_PRINT("[AT] Unsolicited data: %s", line);
                        AT_ProcessLine(engine, line);
                        /* Also notify persistent unsolicited callback if set */
                        if (engine->unsolicited_callback) {
                            engine->unsolicited_callback((const char*)engine->line_buf);
                        }
                        /* Reset to IDLE */
                        engine->state = AT_IDLE;
                    }
                }
                engine->line_pos = 0;
            } else if (byte != '\r') {
                if (engine->line_pos < AT_LINE_BUF_SIZE - 1) {
                    engine->line_buf[engine->line_pos++] = byte;
                }
            }
            continue;
        }

        /* Handle buffered data during command processing */
        if (byte == '\n') {
            engine->line_buf[engine->line_pos] = '\0';

            if (engine->line_pos > 0) {
                line = (char*)engine->line_buf;
                parse_result = AT_ParseResponseLine(line);

                DEBUG_PRINT("[AT] < %s", line);

                switch (parse_result) {
                    case AT_PARSE_OK:
                        AT_ProcessLine(engine, line);
                        if (engine->waiting_ready) {
                            /* Still waiting for "ready" after OK? */
                            engine->waiting_ready = 0;
                        }
                        AT_CommandCompleted(engine, AT_PARSE_OK);
                        break;

                    case AT_PARSE_ERROR:
                        DEBUG_PRINT("[AT] Command error");
                        AT_ProcessLine(engine, line);
                        AT_CommandCompleted(engine, AT_PARSE_ERROR);
                        break;

                    case AT_PARSE_READY:
                        DEBUG_PRINT("[AT] Module ready");
                        AT_ProcessLine(engine, line);
                        if (engine->waiting_ready) {
                            AT_CommandCompleted(engine, AT_PARSE_OK);
                        }
                        break;

                    case AT_PARSE_DATA:
                        DEBUG_PRINT("[AT] Data received");
                        AT_ProcessLine(engine, line);
                        if (engine->unsolicited_callback) {
                            engine->unsolicited_callback((const char*)line);
                        }
                        break;

                    case AT_PARSE_LINE:
                        AT_ProcessLine(engine, line);
                        break;

                    default:
                        break;
                }
            }
            engine->line_pos = 0;
        } else if (byte != '\r') {
            if (engine->line_pos < AT_LINE_BUF_SIZE - 1) {
                engine->line_buf[engine->line_pos++] = byte;
            }
        }
    }

    /* Check for command timeout */
    if (engine->state != AT_IDLE && engine->state != AT_ERROR) {
        uint32_t elapsed = HAL_GetTick() - engine->start_tick;
        if (elapsed >= engine->timeout_ms) {
            DEBUG_PRINT("[AT] Command timeout (%lu ms)", (unsigned long)engine->timeout_ms);
            AT_HandleTimeout(engine);
        }
    }

    engine->data_available = 0;
}

/* ---------------------------------------------------------------------------*/
int AT_SendCmd(ATEngine_t* engine, const char* cmd,
               AT_Callback_t callback, uint32_t timeout_ms)
{
    if (engine->state != AT_IDLE) {
        DEBUG_PRINT("[AT] Busy, cannot send command");
        return -1;  /* Busy */
    }

    /* Prepare command */
    size_t cmd_len = strlen(cmd);
    if (cmd_len >= AT_CMD_BUF_SIZE) {
        DEBUG_PRINT("[AT] Command too long (%u chars)", (unsigned)cmd_len);
        return -2;  /* Too long */
    }

    strncpy(engine->cmd_buf, cmd, AT_CMD_BUF_SIZE - 1);
    engine->cmd_buf[AT_CMD_BUF_SIZE - 1] = '\0';

    /* Initialize state */
    engine->state = AT_WAITING_CMD;
    engine->callback = callback;
    engine->timeout_ms = timeout_ms;
    engine->start_tick = HAL_GetTick();
    engine->resp_len = 0;
    engine->retry_count = 0;

    /* Determine if we're waiting for "ready" */
    engine->waiting_ready = (strstr(cmd, "AT+RST") != NULL) ? 1 : 0;

    memset(engine->resp_buf, 0, AT_RESP_BUF_SIZE);
    RingBuffer_Flush(&g_usart2_rb);

    DEBUG_PRINT("[AT] > %s", cmd);

    /* Send command via USART1 */
    HAL_UART_Transmit(&huart2, (uint8_t*)cmd, cmd_len, HAL_MAX_DELAY);

    return 0;  /* Success */
}

/* ---------------------------------------------------------------------------*/
int AT_Engine_IsBusy(const ATEngine_t* engine)
{
    return (engine->state != AT_IDLE) ? 1 : 0;
}

/* ---------------------------------------------------------------------------*/
void AT_Engine_Abort(ATEngine_t* engine)
{
    if (engine->state != AT_IDLE) {
        DEBUG_PRINT("[AT] Command aborted");
        engine->state = AT_IDLE;
        engine->callback = NULL;
        engine->retry_count = 0;
        engine->resp_len = 0;
        RingBuffer_Flush(&g_usart2_rb);
    }
}

/* ---------------------------------------------------------------------------*/
void AT_SetMaxRetries(ATEngine_t* engine, uint8_t max_retries)
{
    if (max_retries > 10) max_retries = 10;
    engine->max_retries = max_retries;
}

/* ---------------------------------------------------------------------------*/
ATState_t AT_GetState(const ATEngine_t* engine)
{
    return engine->state;
}

/* ---------------------------------------------------------------------------*/
bool AT_ResponseContains(const char* resp, const char* substr)
{
    if (resp == NULL || substr == NULL) return false;
    return (strstr(resp, substr) != NULL);
}

/* ---------------------------------------------------------------------------*/
int AT_ExtractData(const char* line, const char* start_marker,
                   uint8_t* out_data, uint16_t max_len)
{
    if (line == NULL || start_marker == NULL || out_data == NULL) return -1;

    const char* start = strstr(line, start_marker);
    if (start == NULL) return -1;

    start += strlen(start_marker);

    /* Skip any separator */
    while (*start == ':' || *start == ',' || *start == ' ') start++;

    /* Copy remaining data */
    uint16_t copied = 0;
    while (*start && copied < max_len) {
        out_data[copied++] = (uint8_t)(*start++);
    }

    return copied;
}

/* ---------------------------------------------------------------------------*/
void AT_SetUnsolicitedCallback(ATEngine_t* engine, AT_Callback_t callback)
{
    if (engine) engine->unsolicited_callback = callback;
}

/* ---------------------------------------------------------------------------*/
int AT_SendTCPData(ATEngine_t* engine, const uint8_t* data, uint16_t len, uint32_t timeout_ms)
{
    if (engine == NULL || data == NULL || len == 0) return -1;
    if (engine->state != AT_IDLE || engine->paused) return -1;

    /* Block AT engine processing during this operation */
    engine->paused = 1;

    /* Send AT+CIPSEND=<len>\r\n */
    char cmd[32];
    int n = snprintf(cmd, sizeof(cmd), "AT+CIPSEND=%u\r\n", (unsigned)len);
    HAL_UART_Transmit(&huart2, (uint8_t*)cmd, n, HAL_MAX_DELAY);

    /* Wait for ">" prompt (also detect CLOSED/ERROR to exit early) */
    uint32_t start = HAL_GetTick();
    uint8_t got_prompt = 0;
    uint8_t byte;
    char prompt_line[16];
    uint8_t ppos = 0;
    memset(prompt_line, 0, sizeof(prompt_line));
    while (HAL_GetTick() - start < timeout_ms) {
        while (RingBuffer_Get(&g_usart2_rb, &byte)) {
            if (byte == '>') { got_prompt = 1; break; }
            if (byte == '\n') { ppos = 0; }
            else if (byte != '\r' && ppos < sizeof(prompt_line) - 1) {
                prompt_line[ppos++] = (char)byte;
            }
            if (strstr(prompt_line, "CLOSED") || strstr(prompt_line, "ERROR") || strstr(prompt_line, "FAIL")) {
                DEBUG_PRINT("[AT] CIPSEND rejected: %s", prompt_line);
                engine->paused = 0;
                return -1;
            }
        }
        if (got_prompt) break;
        HAL_IWDG_Refresh(&hiwdg);
        HAL_Delay(1);
    }
    if (!got_prompt) {
        engine->paused = 0;
        return -1;
    }

    /* Send raw data bytes */
    HAL_UART_Transmit(&huart2, (uint8_t*)data, len, HAL_MAX_DELAY);

    /* Wait for "SEND OK" or "SEND FAIL" or "ERROR" */
    char line[32];
    uint8_t pos = 0;
    int result = -1;
    memset(line, 0, sizeof(line));
    while (HAL_GetTick() - start < timeout_ms) {
        while (RingBuffer_Get(&g_usart2_rb, &byte)) {
            if (byte == '\n') {
                line[pos] = '\0';
                if (strstr(line, "SEND OK") != NULL) { result = 0; goto tcp_done; }
                if (strstr(line, "SEND FAIL") != NULL || strstr(line, "ERROR") != NULL) { goto tcp_done; }
                pos = 0;
            } else if (byte != '\r') {
                if (pos < sizeof(line) - 1) line[pos++] = (char)byte;
            }
        }
        HAL_IWDG_Refresh(&hiwdg);
        HAL_Delay(1);
    }

tcp_done:
    engine->paused = 0;
    return result;
}

/* ---------------------------------------------------------------------------*/
int AT_TCPClose(ATEngine_t* engine, uint32_t timeout_ms)
{
    if (engine == NULL) return -1;

    engine->paused = 1;
    RingBuffer_Flush(&g_usart2_rb);

    HAL_UART_Transmit(&huart2, (uint8_t*)"AT+CIPCLOSE\r\n", 13, HAL_MAX_DELAY);

    uint32_t start = HAL_GetTick();
    char line[16];
    uint8_t pos = 0;
    uint8_t byte;
    int result = -1;
    memset(line, 0, sizeof(line));

    while (HAL_GetTick() - start < timeout_ms) {
        while (RingBuffer_Get(&g_usart2_rb, &byte)) {
            if (byte == '\n') {
                line[pos] = '\0';
                if (strcmp(line, "OK") == 0 || strstr(line, "CLOSED") != NULL) { result = 0; goto close_done; }
                if (strcmp(line, "ERROR") == 0 || strcmp(line, "FAIL") == 0) { goto close_done; }
                pos = 0;
            } else if (byte != '\r') {
                if (pos < sizeof(line) - 1) line[pos++] = (char)byte;
            }
        }
        HAL_IWDG_Refresh(&hiwdg);
        HAL_Delay(1);
    }

close_done:
    engine->paused = 0;
    return result;
}
