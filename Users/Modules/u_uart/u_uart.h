#ifndef M_UART_H
#define M_UART_H

#include "usart.h"
#include <stdarg.h>

#define PRINT_UART_HANDLE huart2

HAL_StatusTypeDef u_uart_send(
    UART_HandleTypeDef *handle, const uint8_t *data, uint16_t len);

HAL_StatusTypeDef u_uart_sendString(
    UART_HandleTypeDef *handle, const char *format, ...);

void uprint(const char *format, ...);

#endif /* M_UART_H */
