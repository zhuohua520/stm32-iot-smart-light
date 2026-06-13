/**
  ******************************************************************************
  * @file    command_handler.h
  * @brief   Simple text command parser for TCP control
  *          Commands: "LED:<id>:<state>", "LED_ALL:<state>", "PING"
  ******************************************************************************
  */
#ifndef __COMMAND_HANDLER_H
#define __COMMAND_HANDLER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* Exported functions -------------------------------------------------------*/
void CommandHandler_Init(void);
void CommandHandler_Process(const char* data, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif /* __COMMAND_HANDLER_H */
