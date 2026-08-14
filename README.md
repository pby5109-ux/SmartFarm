# SmartFarm 智慧农场环境监测与控制系统

基于 **STM32F103C8T6 + FreeRTOS** 的农业环境监测与自动控制系统。系统每秒采集空气温湿度、土壤温湿度、光照强度和降雨量，根据可配置的安全阈值自动控制水泵灌溉与通风风扇，并通过 OLED 提供本地人机界面、通过蓝牙向手机推送 JSON 报警消息。

## 功能特性

- **多参数采集**：空气温湿度（AHT20，I2C）、光照强度（BH1750/GY-30，软件 I2C）、土壤湿度（YL-69，ADC）、土壤温度（NTC 热敏电阻，ADC-DMA）、降雨量（YL-83，ADC-DMA）
- **自动控制**：土壤湿度低于下限自动开启水泵（PA12 + 外接 MOS 驱动模块）；空气温度高于上限自动开启通风风扇（TIM2 PWM，10 kHz/85% 占空比）
- **本地人机界面**：OLED 128×64 显示实时数据（KEY2 切换双屏）与阈值设置页；EC11 编码器 + 三按键完成页面切换、阈值浏览与编辑（共 11 项阈值：温度/湿度/光照/土壤湿度上下限、降雨上限、土壤温度上下限；浮点项 0.1 步进）
- **无线报警**：异常时生成 JSON 消息（类型/原因/数值），经 FreeRTOS 消息队列交给 BLETask，通过 USART3 DMA 发送至蓝牙透传模块
- **蜂鸣器接口**：TIM4 PWM + FreeRTOS 软件定时器驱动接口已实现，默认未启用（报警统一走蓝牙），按需取消注释即可恢复本地声光报警

## 硬件组成

| 器件 | 接口 | MCU 引脚 |
|---|---|---|
| OLED 128×64（CH1116） | I2C1 | PB6 (SCL) / PB7 (SDA) |
| AHT20 温湿度传感器 | I2C1 | PB6 / PB7（与 OLED 共总线） |
| GY-30 光照传感器（BH1750） | 软件 I2C | PA10 (SDA) / PA11 (SCL) |
| YL-69 土壤湿度模块 | ADC2_IN0 | PA0 |
| NTC 土壤温度（B=3950，10K 分压） | ADC1_IN4 | PA4 |
| YL-83 雨滴模块 | ADC1_IN9 | PB1 |
| 外部 MOS 水泵驱动模块 | GPIO | PA12 |
| 通风直流风扇 | TIM2_CH1 PWM（重映射） | PA15 |
| 无源蜂鸣器（QMB-09B-03） | TIM4_CH4 PWM | PB9 |
| EC11 旋转编码器 | TIM1 编码器模式 | PA8 (A) / PA9 (B) |
| KEY1 / KEY2 / KEY3 | GPIO 输入（低有效） | PB12 / PB13 / PB15 |
| 蓝牙模块（DX-BT24） | USART3（9600/8N1，TX DMA） | PB10 (TX) / PB11 (RX) |

硬件接线参考：[img/SmartFarm/硬件连线.png](img/SmartFarm/硬件连线.png)

## 软件架构

工程采用三层结构：**BSP 驱动层**（与器件对话）、**应用任务层**（业务逻辑）、**共享状态**（`farmState` / `farmSafeRange`）。

```
Core/
├─ Src/                  CubeMX 生成的外设初始化与 FreeRTOS 资源创建
├─ BSP/                  板级驱动（aht20/oled/light/rain/soil_moisture/NTC/key/knob/pump/Motor）
└─ App/                  应用层
   ├─ Tasks/             SensorTask / InputTask / ScreenTask / BLETask / BeepTimer
   └─ global/            farmState（环境状态）与 screen（页面/编辑状态机）
```

### FreeRTOS 任务划分

| 任务 | 优先级 | 周期/触发 | 职责 |
|---|---:|---|---|
| SensorTask | Normal | 1000 ms | 采集传感器、更新 `farmState`、自动控制水泵/风扇、阈值判断、生成报警 |
| InputTask | High | 10 ms | 按键/编码器输入，页面切换与阈值编辑 |
| ScreenTask | BelowNormal5 | 10 ms | OLED 帧缓冲渲染与整帧发送 |
| BLETask | Low | 队列消息驱动 | 阻塞等待报警队列，USART3 DMA 发送后释放内存 |

### 同步与通信机制

- **`i2c1Mutex`**：OLED 与 AHT20 共用 I2C1 总线，互斥锁保护整段 I2C 事务（含触发、等待、读取），防止任务切换导致总线字节流交错
- **`BLEQueue`**：容量 16，元素为 `char*` 指针。SensorTask 分配消息（`pvPortMalloc`）、BLETask 在 DMA 发送完成后释放（`vPortFree`），生产者—消费者解耦
- **ADC1 扫描 + DMA**：雨滴（CH9）与 NTC（CH4）双通道，DMA1_Channel1 循环传输，CPU 零搬运，`Rain_Get()`/NTC 从 DMA 缓冲读取

## 构建与烧录

工具链：`arm-none-eabi-gcc`（STM32CubeCLT 或 GNU Arm Embedded Toolchain）+ CMake ≥ 3.22 + Ninja。

```bash
cmake --preset Debug
cmake --build --preset Debug
```

烧录：使用 STM32CubeProgrammer（CLI）或 ST-LINK 工具将 `build/Debug/SmartFarm.elf` 写入芯片。

也可直接用 STM32CubeMX 打开 `SmartFarm.ioc` 生成 STM32CubeIDE / Keil 工程。

## 目录结构

```
SmartFarm/
├─ Core/
│  ├─ Src/            # main.c、freertos.c、外设初始化（CubeMX 生成）
│  ├─ Inc/            # 头文件
│  ├─ BSP/            # 板级驱动：aht20、oled、light、rain、soil_moisture、NTC、key、knob、pump、Motor
│  └─ App/            # 应用层：Tasks（5 个任务/定时器）+ global（状态）+ utils
├─ Drivers/           # STM32F1 HAL 驱动库
├─ Middlewares/       # FreeRTOS 内核
├─ cmake/             # CubeMX CMake 工程模块与工具链文件
├─ img/               # 硬件接线图
├─ SmartFarm.ioc      # CubeMX 工程配置
└─ CMakeLists.txt / CMakePresets.json
```

## 已知限制与改进方向

- 土壤/雨滴的 0~100 数值为 ADC 经验映射（`100 - adc/40`），未做干湿点标定；产品化需标定 + 滤波
- 报警为周期判断（每秒），异常持续时重复发送；应改为边沿触发 + 恢复通知
- 报警消息队列满时未检查返回值，存在内存泄漏风险；UART DMA 完成采用轮询而非完成中断
- 水泵/风扇为单阈值开关控制，可加滞回避免阈值附近频繁动作
