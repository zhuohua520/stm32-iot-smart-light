/**
  ******************************************************************************
  * @file    app_config.c
  * @brief   Application configuration implementation
  ******************************************************************************
  */

/* Includes ------------------------------------------------------------------*/
#include "app_config.h"

/* ---------------------------------------------------------------------------*/
const char* AppConfig_GetWiFiSSID(void)
{
    return WIFI_SSID;
}

/* ---------------------------------------------------------------------------*/
const char* AppConfig_GetWiFiPassword(void)
{
    return WIFI_PASSWORD;
}

/* ---------------------------------------------------------------------------*/
const char* AppConfig_GetServerHost(void)
{
    return SERVER_HOST;
}

/* ---------------------------------------------------------------------------*/
uint16_t AppConfig_GetServerPort(void)
{
    return SERVER_PORT;
}
