#include "u_uart.h"

#include <string.h>
#include <stdio.h>

#define U_UART_BUFFER_SIZE  128U
#define U_UART_TX_TIMEOUT   100U

void uprint(const char *format, ...)
{
    char str[U_UART_BUFFER_SIZE];
    va_list ap;
    int length;

    va_start(ap, format);
    length = vsnprintf(str, sizeof(str), format, ap);
    va_end(ap);

    if (length > 0) {
        (void)u_uart_send(
            &PRINT_UART_HANDLE, (const uint8_t *)str, (uint16_t)strlen(str));
    }
}

HAL_StatusTypeDef u_uart_send(
    UART_HandleTypeDef *handle, const uint8_t *data, uint16_t len)
{
    if ((handle == NULL) || ((data == NULL) && (len > 0U))) {
        return HAL_ERROR;
    }
    return HAL_UART_Transmit(
        handle, (uint8_t *)data, len, U_UART_TX_TIMEOUT);
}

HAL_StatusTypeDef u_uart_sendString(
    UART_HandleTypeDef *handle, const char *format, ...)
{
    char str[U_UART_BUFFER_SIZE];
    va_list ap;
    int length;

    if ((handle == NULL) || (format == NULL)) {
        return HAL_ERROR;
    }

    va_start(ap, format);
    length = vsnprintf(str, sizeof(str), format, ap);
    va_end(ap);

    if (length <= 0) {
        return HAL_ERROR;
    }
    return HAL_UART_Transmit(
        handle, (uint8_t *)str, (uint16_t)strlen(str), U_UART_TX_TIMEOUT);
}
