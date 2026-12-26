#include "wt102.h"

#include <stdio.h>
#include <string.h>

#define WT102_RX_BUFFER_SIZE 128U
#define WT102_TX_TIMEOUT_MS  100U

#define ACC_UPDATE   0x01U
#define GYRO_UPDATE  0x02U
#define ANGLE_UPDATE 0x04U
#define MAG_UPDATE   0x08U
#define READ_UPDATE  0x80U

static UART_HandleTypeDef *wt102_uart_handle = NULL;
static UserPrintf uPrintf = NULL;
static volatile uint8_t s_cDataUpdate = 0U;
static float fAcc[3], fGyro[3], fAngle[3];
static uint8_t rx_data[WT102_RX_BUFFER_SIZE];
static WT102_Data imu_data;

static void WT102_SensorDataUpdate(uint32_t uiReg, uint32_t uiRegNum);

static HAL_StatusTypeDef WT102_StartReceive(void)
{
    HAL_StatusTypeDef status;

    if ((wt102_uart_handle == NULL) || (wt102_uart_handle->hdmarx == NULL)) {
        return HAL_ERROR;
    }

    status = HAL_UARTEx_ReceiveToIdle_DMA(
        wt102_uart_handle, rx_data, WT102_RX_BUFFER_SIZE);
    if (status == HAL_OK) {
        /*
         * The driver consumes complete idle-delimited bursts. Ignore the
         * DMA half-transfer interrupt so a burst is not parsed twice.
         */
        __HAL_DMA_DISABLE_IT(wt102_uart_handle->hdmarx, DMA_IT_HT);
    }
    return status;
}

uint8_t WT102_Init(UART_HandleTypeDef *handle)
{
    if ((handle == NULL) || (handle->hdmarx == NULL)) {
        return WT102_ERROR;
    }
    if ((wt102_uart_handle != NULL) ||
        (handle->RxState != HAL_UART_STATE_READY)) {
        return WT102_ERROR;
    }
    if (handle->hdmarx->Init.Mode != DMA_NORMAL) {
        return WT102_ERROR;
    }

    wt102_uart_handle = handle;
    memset(fAcc, 0, sizeof(fAcc));
    memset(fGyro, 0, sizeof(fGyro));
    memset(fAngle, 0, sizeof(fAngle));
    memset(&imu_data, 0, sizeof(imu_data));
    s_cDataUpdate = 0U;

    if (WitInit(WIT_PROTOCOL_NORMAL, 0x50U) != WIT_HAL_OK ||
        WitSerialWriteRegister(WT102_UartSend) != WIT_HAL_OK ||
        WitRegisterCallBack(WT102_SensorDataUpdate) != WIT_HAL_OK ||
        WitDelayMsRegister(WT102_delay_ms) != WIT_HAL_OK) {
        WitDeInit();
        wt102_uart_handle = NULL;
        return WT102_ERROR;
    }

    if (WT102_StartReceive() != HAL_OK) {
        WitDeInit();
        wt102_uart_handle = NULL;
        return WT102_ERROR;
    }

    return WT102_OK;
}

bool WT102_HasNewData(void)
{
    return s_cDataUpdate != 0U;
}

WT102_Data *WT102_Read(void)
{
    int16_t raw_acc[3];
    int16_t raw_gyro[3];
    int16_t raw_angle[3];
    uint8_t update;
    uint32_t primask;

    /*
     * Snapshot the flags and register values together. This prevents the
     * UART interrupt from changing sReg while the main loop converts it.
     */
    primask = __get_PRIMASK();
    __disable_irq();
    update = s_cDataUpdate;
    s_cDataUpdate = 0U;
    memcpy(raw_acc, &sReg[AX], sizeof(raw_acc));
    memcpy(raw_gyro, &sReg[GX], sizeof(raw_gyro));
    memcpy(raw_angle, &sReg[Roll], sizeof(raw_angle));
    __set_PRIMASK(primask);

    if (update != 0U) {
        for (uint32_t i = 0U; i < 3U; i++) {
            fAcc[i] = raw_acc[i] / 32768.0f * 16.0f;
            fGyro[i] = raw_gyro[i] / 32768.0f * 2000.0f;
            fAngle[i] = raw_angle[i] / 32768.0f * 180.0f;
        }

        if ((update & ACC_UPDATE) != 0U) {
            WT102_Printf("acc:%f %f %f\r\n", fAcc[0], fAcc[1], fAcc[2]);
        }
        if ((update & GYRO_UPDATE) != 0U) {
            WT102_Printf("gyro:%f\r\n", fGyro[2]);
        }
        if ((update & ANGLE_UPDATE) != 0U) {
            WT102_Printf("angle:%f\r\n", fAngle[2]);
        }
    }

    memcpy(imu_data.acc, fAcc, sizeof(imu_data.acc));
    imu_data.gyroY = fGyro[1];
    imu_data.gyroZ = fGyro[2];
    imu_data.yaw = fAngle[2];
    return &imu_data;
}

void WT102_UartSend(uint8_t *msg, uint32_t len)
{
    uint16_t transfer_len;

    if ((wt102_uart_handle == NULL) || (msg == NULL) || (len == 0U)) {
        return;
    }

    transfer_len = (len > UINT16_MAX) ? UINT16_MAX : (uint16_t)len;
    /*
     * SDK command buffers live on the caller's stack. Use blocking transmit
     * so the buffer remains valid until the UART has finished reading it.
     */
    (void)HAL_UART_Transmit(
        wt102_uart_handle, msg, transfer_len, WT102_TX_TIMEOUT_MS);
}

static void WT102_SensorDataUpdate(uint32_t uiReg, uint32_t uiRegNum)
{
    for (uint32_t i = 0U; i < uiRegNum; i++) {
        switch (uiReg + i) {
            case AZ:
                s_cDataUpdate |= ACC_UPDATE;
                break;
            case GZ:
                s_cDataUpdate |= GYRO_UPDATE;
                break;
            case HZ:
                s_cDataUpdate |= MAG_UPDATE;
                break;
            case Yaw:
                s_cDataUpdate |= ANGLE_UPDATE;
                break;
            default:
                s_cDataUpdate |= READ_UPDATE;
                break;
        }
    }
}

void WT102_delay_ms(uint16_t ms)
{
    HAL_Delay(ms);
}

void WT102_PrintfRegister(UserPrintf userPrintf)
{
    uPrintf = userPrintf;
}

void WT102_Printf(const char *format, ...)
{
    char str[128];
    va_list args;
    int length;

    va_start(args, format);
    length = vsnprintf(str, sizeof(str), format, args);
    va_end(args);

    if (length <= 0) {
        return;
    }
    if (uPrintf == NULL) {
        printf("%s", str);
    } else {
        uPrintf("%s", str);
    }
}

void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    uint16_t length;

    if ((huart != wt102_uart_handle) ||
        (HAL_UARTEx_GetRxEventType(huart) == HAL_UART_RXEVENT_HT)) {
        return;
    }

    length = (Size > WT102_RX_BUFFER_SIZE)
        ? WT102_RX_BUFFER_SIZE
        : Size;
    for (uint16_t i = 0U; i < length; i++) {
        WitSerialDataIn(rx_data[i]);
    }

    (void)WT102_StartReceive();
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart == wt102_uart_handle) {
        huart->ErrorCode = HAL_UART_ERROR_NONE;
        (void)WT102_StartReceive();
    }
}
