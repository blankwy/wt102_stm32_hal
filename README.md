# WT102_STM32_HAL
[WT102姿态传感器](https://wit-motion.yuque.com/wumwnr/ltst03/ga5l6o0tenxoaqkv)驱动的HAL库实现，示例基于STM32F407

底层协议解析使用 WitMotion 官方 C SDK，适配层基于 STM32 HAL 的 UART 空闲中断与 DMA 接收。
![img.png](img.png)

## 当前功能

- 使用 `HAL_UARTEx_ReceiveToIdle_DMA` 按空闲帧批量接收传感器数据。
- 支持标准协议 `0x55` 帧头、11 字节数据帧校验和解析。
- 在 UART/DMA 接收错误后自动重新启动接收。
- 在临界区内同时读取更新标志与寄存器，避免主循环和中断之间出现半个样本。
- 配置/校准命令使用阻塞发送，避免 DMA 引用 SDK 栈上临时缓冲区。
- 示例程序通过 USART2 按新数据到达情况输出 `yaw,gyroY,gyroZ`。

## 文件说明

| 文件 | 说明 |
| --- | --- |
| [wt102.c](Users/Modules/wt102/wt102.c) | STM32 HAL 适配层、数据转换、DMA 接收回调 |
| [wt102.h](Users/Modules/wt102/wt102.h) | 对外数据结构和 API |
| [wit_c_sdk.c](Users/Modules/wt102/wit_c_sdk.c) | WitMotion 官方协议与寄存器 SDK |
| [wit_c_sdk.h](Users/Modules/wt102/wit_c_sdk.h) | 官方 SDK 接口声明 |
| [REG.h](Users/Modules/wt102/REG.h) | 传感器寄存器与输出类型定义 |
| [u_uart.c](Users/Modules/u_uart/u_uart.c) | 示例使用的阻塞串口输出工具 |
| [main.c](Core/Src/main.c) | STM32F407 初始化与数据转发示例 |

## 迁徙使用
只需拷贝 [/Users/Modules/wt102](/Users/Modules/wt102)下的文件，主要是 `wt102.c/.h` ，并保留官方c sdk（`wit_c_sdk.c/.h` `REG.h`） 

配置UART后将句柄传入`WT102_Init()`参数即可适配

## 硬件连接

示例工程使用 UART5 连接 WT102，使用 USART2 向上位机输出数据。

| WT102 | STM32F407 | 说明 |
| --- | --- | --- |
| TX | PD2 / UART5_RX | 传感器发送，MCU 接收 |
| RX | PC12 / UART5_TX | MCU 发送，传感器接收 |
| GND | GND | 必须共地 |
| VCC | 按模块规格 | 注意 TTL 电平与供电电压 |

USART2 的 PA2、PA3 在该示例中作为调试输出口。

## CubeMX 配置要求

1. 使能 UART5，配置为 `Asynchronous`、`115200 8N1`、无硬件流控。
2. 为 UART5_RX 配置 DMA，方向为 `Peripheral To Memory`，模式必须为 `Normal`，数据宽度为 `Byte`。当前工程对应 `DMA1_Stream0 / Channel 4`。
3. 使能 UART5 全局中断和对应 DMA 中断。
4. `huart5.Init.BaudRate` 必须与 WT102 实际通信波特率一致。示例固定为 `115200`，没有移植官方旧例程中的自动波特率扫描。如果模块当前仍为 `9600` 或其他波特率，请修改 CubeMX 中的 UART5 波特率，或先把模块配置为 `115200`。
5. 保持 `USE_HAL_UART_REGISTER_CALLBACKS` 为 `0`。当前驱动通过覆盖 HAL 弱回调 `HAL_UARTEx_RxEventCallback` 和 `HAL_UART_ErrorCallback` 接入。

## 快速使用

```c
#include "wt102.h"

static void WT102Log(const char *format, ...)
{
  (void)format;
}

int main(void)
{
  HAL_Init();
  SystemClock_Config();
  MX_GPIO_Init();
  MX_DMA_Init();
  MX_UART5_Init();
  MX_USART2_UART_Init();

  WT102_PrintfRegister(WT102Log);
  if (WT102_Init(&huart5) != WT102_OK) {
    Error_Handler();
  }

  while (1) {
    if (WT102_HasNewData()) {
      WT102_Data *data = WT102_Read();
      /* 使用 data->acc、data->gyroY、data->gyroZ、data->yaw */
    }
  }
}
```

`WT102_Init()` 返回 `WT102_OK` 表示初始化成功。返回 `WT102_ERROR` 时，请检查以下条件：

- 传入的 UART 句柄不为 `NULL`。
- UART5 已配置 DMA 接收，并且 `huart5.hdmarx` 不为 `NULL`。
- DMA 接收模式为 `DMA_NORMAL`。
- 对应 DMA 和 UART 中断已经在 CubeMX 中使能。

## 数据接口

`WT102_HasNewData()` 返回当前是否有尚未读取的新数据。`WT102_Read()` 会取走更新标志并返回驱动内部静态结构体指针，适合单线程主循环使用：

```c
typedef struct WT102_Data {
  float acc[3];   /* g */
  float gyroY;    /* deg/s */
  float gyroZ;    /* deg/s */
  float yaw;      /* deg */
} WT102_Data;
```

原始数据到物理量的换算与官方示例一致：

| 数据 | 换算 | 单位 |
| --- | --- | --- |
| 加速度 | `raw / 32768.0f * 16.0f` | g |
| 角速度 | `raw / 32768.0f * 2000.0f` | deg/s |
| 姿态角 | `raw / 32768.0f * 180.0f` | deg |

上述量程系数对应默认的 `±16 g`、`±2000 deg/s` 和 `±180 deg`。如果修改了传感器量程寄存器，需要同步修改 `wt102.c` 中的换算系数。

当前对外结构体只暴露 `acc[3]`、`gyroY`、`gyroZ` 和 `yaw`。驱动内部已经解析完整的 `fGyro[3]` 与 `fAngle[3]`，需要横滚角、俯仰角或 X 轴角速度时，可以直接在 `wt102.c` 的 `WT102_Read()` 中扩展结构体字段。

## 日志与 SDK 命令

如果不调用 `WT102_PrintfRegister()`，`WT102_Printf()` 会回退到标准 C `printf`。是否真正有输出取决于工程的 `syscalls.c` 是否实现 `__io_putchar`。

官方 SDK 中的读取、校准和参数配置接口可以直接配合本驱动使用：

```c
if (WitReadReg(AX, 3) != WIT_HAL_OK) {
  /* 命令发送失败 */
}
```

标准串口协议下，`WitInit()` 的地址参数不会编码到普通协议命令中，仅 Modbus 等协议会使用。`WitReadReg()` 和配置接口会通过 `WT102_UartSend()` 阻塞发送短命令并立即返回，传感器响应仍由 DMA 接收和协议解析器异步处理。

不要在中断上下文中调用 `Wit*Cali()`、`WitSet*()` 等需要阻塞发送或延时的 SDK 接口。

## 约束

- 驱动目前是单实例实现，`HAL_UARTEx_RxEventCallback` 与 `HAL_UART_ErrorCallback` 会按句柄过滤后处理对应 UART。
- 驱动要求 DMA 接收使用普通模式。每次空闲事件或错误恢复后，都会重新启动一次 `HAL_UARTEx_ReceiveToIdle_DMA`。
- DMA 半传输中断会在启动接收后关闭，避免同一批数据在 64 字节和空闲事件时被重复解析。
- 空闲事件处理在中断上下文中完成，`WT102_Read()` 和日志输出应放在主循环。日志回调应尽量简短，避免拖慢串口中断处理。
- `WT102_Read()` 返回的指针指向驱动内部静态对象。后续调用会覆盖该对象，需要保存数据时请自行拷贝。

## 常见问题

### 没有任何数据

1. 确认传感器 TX 接 PD2，STM32 PC12 接传感器 RX，并且双方共地。
2. 确认传感器实际波特率与 CubeMX 中 UART5 的 `115200` 一致。
3. 确认 UART5_RX 使用 DMA，模式为 `DMA_NORMAL`，DMA 中断和 UART5 中断均已使能。
4. 确认调用 `WT102_Init(&huart5)` 后返回 `WT102_OK`。
5. 使用逻辑分析仪或串口监听确认传感器输出帧以 `0x55` 开头，且第 11 个字节为前 10 个字节的累加和。

### 数值明显偏大或偏小

检查传感器当前的加速度量程和陀螺仪量程。驱动默认按 `±16 g` 与 `±2000 deg/s` 换算，修改量程后必须同步修改 `wt102.c`。

### 只有部分字段变化

传感器会按配置分别输出加速度、角速度和姿态角帧。`WT102_Read()` 只在相应帧到达时更新对应字段，其余字段保留上一次有效值。

## 构建

示例工程为clion（cmake）项目

需要 CMake、Ninja 和 `arm-none-eabi-gcc`：

```bash
cmake --preset Debug
cmake --build --preset Debug
```

构建结果位于 `build/Debug/wt102.elf`，同时生成 `wt102.map`。


