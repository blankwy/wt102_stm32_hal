#ifndef M_WT102_H
#define M_WT102_H

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include "wit_c_sdk.h"
#include "usart.h"

#define WT102_OK    0U
#define WT102_ERROR 1U

typedef void (*UserPrintf)(const char *format, ...);

typedef struct WT102_Data {
    float acc[3];
    float gyroY, gyroZ;
    float yaw;
} WT102_Data;

uint8_t WT102_Init(UART_HandleTypeDef *handle);

WT102_Data *WT102_Read(void);

bool WT102_HasNewData(void);

void WT102_UartSend(uint8_t *msg, uint32_t len);

void WT102_delay_ms(uint16_t ms);

void WT102_PrintfRegister(UserPrintf userPrintf);

void WT102_Printf(const char *format, ...);

#endif /* M_WT102_H */
