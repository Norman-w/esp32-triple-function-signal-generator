| 支持目标 | ESP32 |
| -------- | ----- |

# ESP32 三功能信号发生器

基于 ESP32 的三功能信号发生器项目，支持 DAC 波形输出、UART 数据采集和双 DAC 电压控制。

> **项目来源**：本项目基于 ESP-IDF v5.0.1 的 `wave_gen` 示例进行深度改造和功能扩展。

## 项目功能

本项目实现以下三个主要功能：

1. **DAC1 信号发生器**：生成固定波形（正弦波、三角波、锯齿波、方波）供其他示波器采集和分析
2. **UART 数据采集**：通过 UART 接口接收其他示波器发来的 20fps 波形数据（0~255范围）
3. **DAC2 电压复现**：将接收到的 UART 数据实时转换为 DAC2 上的电压输出，驱动 LED 显示波形复现效果

所有波形都通过软件控制生成，使用 ESP32 的 DAC 和 Timer Group 驱动器实现高精度信号输出。

## 改造说明

本项目在原 `wave_gen` 示例基础上进行了以下主要改造：

1. **扩展DAC功能**：从单通道扩展为双通道同时工作
2. **添加UART通信**：集成UART接收功能，支持实时数据采集
3. **实现三功能集成**：将DAC波形输出、UART数据接收和DAC电压复现有机结合
4. **增强配置选项**：添加UART配置和多重调试日志选项

## 功能详述

### DAC1 信号发生器
- **用途**：生成固定波形供外部示波器采集
- **输出引脚**：GPIO25 (DAC_CHANNEL_1)
- **支持波形**：正弦波、三角波、锯齿波、方波
- **频率范围**：2Hz（每秒2个周期的正弦波）(原项目支持1kHz ~ 17kHz)
- **电压范围**：0 ~ 3.3V (8位DAC分辨率)

### UART 数据采集
- **用途**：接收其他示波器发来的波形数据
- **接口**：UART_NUM_1 (默认 GPIO4-TX, GPIO5-RX)
- **波特率**：115200bps
- **数据格式**：20fps 的 0~255 数字值，表示波形高低
- **数据处理**：实时接收并转换为DAC2输出电压

### DAC2 电压复现
- **用途**：将UART接收的数据转换为电压驱动LED
- **输出引脚**：GPIO26 (DAC_CHANNEL_2)
- **响应速度**：实时跟随UART数据更新
- **电压映射**：0~255数字值映射到0~3.3V电压

## 如何使用本项目

### 硬件需求

* ESP32 开发板 (例如: ESP32-DevKitC, ESP-WROVER-KIT 等)
* USB 线缆用于供电和编程
* 外部示波器或示波器适配器 (用于数据采集)
* LED 指示灯 (连接到GPIO26观察电压复现效果)
* UART 连接线 (连接到其他示波器设备)

### 项目配置

运行 `idf.py menuconfig` 打开项目配置菜单。

在 `Example Configuration` 菜单中：

* **DAC1 波形配置**：
  * `Waveform` - 选择 DAC1 输出波形类型
    * `Sine` (正弦波，默认), `Triangle` (三角波), `Sawtooth` (锯齿波), `Square` (方波)
  * `Wave frequency` - 选择波形频率 (默认2Hz，每秒2个周期的正弦波)

* **UART 配置**：
  * `UART Baud Rate` - UART 波特率 (默认115200)
  * `UART TX GPIO` - UART 发送引脚 (默认GPIO4)
  * `UART RX GPIO` - UART 接收引脚 (默认GPIO5)

* **调试选项**：
  * `Enable DAC1 voltage log` - 启用 DAC1 输出电压日志
  * `Enable UART data log` - 启用 UART 接收数据日志
  * `Enable DAC2 voltage log` - 启用 DAC2 输出电压日志

#### 波形频率

本项目的频率固定为 2Hz（每秒2个周期的正弦波）。

修改频率将改变每个周期的 DAC 输出点数，这会影响曲线的平滑度。
每个输出点的值由 8 位 DAC 分辨率 (0~255) 计算得出。所有原始值都存储在数组中。

基于给定频率，每个周期的 DAC 输出点数可以通过以下公式计算：
```num_of_output_points = 1000000(us)/(7 us * frequency)```

例如，高频率 20kHz 将只生成 10 个输出点，曲线会显得棱角分明。

另一方面，相对较低的频率如 500Hz 会产生很多 DAC 输出点，数组可能无法存储所有生成的数据。

因此，高频率下每个周期的输出点数较少，低频率下较多。

计算出原始值后，实际输出电压可以通过以下公式转换 (VDD 为 3.3V)：

```points_voltage = (VDD * DAC_OUTPUT / 255)```

电压范围为 0~3300 mV。

#### 输出电压日志

**默认禁用。**

启用后，每个点的期望电压值将打印到终端。

### 构建和烧录

#### 环境设置

项目已配置ESP-IDF路径为 `/Volumes/NormanData/sdk/esp-idf-v5.0.1`。

如需修改ESP-IDF路径，请编辑 `config.sh` 文件：

```bash
nano config.sh
# 修改IDF_PATH为你的ESP-IDF安装路径
```

激活开发环境：
```bash
./dev.sh
```
这个脚本会自动设置ESP-IDF环境并启动新的开发shell。

#### 构建和烧录

激活环境后，构建项目并烧录到开发板：

```bash
# 构建项目
idf.py build

# 烧录固件 (PORT为你的ESP32串口设备，如 /dev/ttyUSB0 或 COM3)
idf.py -p PORT flash

# 烧录并启动串口监视器
idf.py -p PORT flash monitor

# 仅启动串口监视器
idf.py -p PORT monitor
```

(要退出串口监视器，请输入 ``Ctrl-]``。)

#### 其他常用命令

```bash
# 配置项目参数
idf.py menuconfig

# 清理构建文件
idf.py clean

# 完全重新构建
idf.py fullclean && idf.py build
```

有关配置和使用 ESP-IDF 构建项目的完整步骤，请参考入门指南。

* [ESP32 ESP-IDF 入门指南](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/get-started/index.html)

## Example Output

运行本项目后，ESP32 将同时执行三个功能：

1. **DAC1 波形输出**：在 GPIO25 输出配置的波形，供外部示波器采集
2. **UART 数据接收**：通过 GPIO5 接收外部示波器发来的 20fps 数据
3. **DAC2 电压复现**：在 GPIO26 输出相应电压，驱动 LED 显示波形

### 波形示例

#### 正弦波 (DAC1 输出):
![Sine](image/sine.png)

#### 三角波:
![Triangle](image/triangle.png)

#### 锯齿波:
![Sawtooth](image/sawtooth.png)

#### 方波:
![Square](image/square.png)

### 串口输出日志示例

启用所有日志选项后的输出示例：

```
I (318) ESP32 三功能信号发生器已启动
I (318) DAC1 信号发生器: 通道1, GPIO:25, 波形:正弦波, 频率:2Hz
I (328) UART 接收器: UART1, RX:GPIO5, TX:GPIO4, 波特率:115200
I (338) DAC2 电压复现: 通道2, GPIO:26

I (438) DAC1 输出电压(mV): 1656
I (538) DAC1 输出电压(mV): 1863
I (638) UART 接收: 数据值=128, DAC2电压=1650mV
I (738) UART 接收: 数据值=200, DAC2电压=2580mV
I (838) UART 接收: 数据值=50, DAC2电压=645mV
....

```

## 硬件连接说明

### ESP32 引脚连接：

| 功能 | ESP32 引脚 | 连接目标 | 说明 |
|------|-----------|---------|------|
| DAC1 输出 | GPIO25 | 外部示波器 | 固定波形输出 |
| DAC2 输出 | GPIO26 | LED 阳极 | 电压复现显示 |
| UART RX | GPIO5 | 外部示波器 TX | 数据接收 |
| UART TX | GPIO4 | 外部示波器 RX | (可选，用于调试) |
| GND | GND | 公共地 | 所有设备的参考地 |

### 外部示波器连接要求：

1. **UART 接口**：需支持 UART 通信，波特率115200，数据格式：每50ms发送一个字节(0~255)
2. **信号同步**：确保与 ESP32 的时钟同步，保持20fps数据发送频率

## Troubleshooting

### 常见问题：

* **DAC 输出无信号**：检查 GPIO25/GPIO26 是否正确连接，确认 DAC 通道使能
* **UART 接收不到数据**：检查 UART 引脚连接和波特率设置，确认外部设备发送格式
* **LED 不亮**：检查 GPIO26 与 LED 的连接，确认 DAC2 输出电压是否在 LED 工作范围内
* **波形失真**：检查电源稳定性，确认 ESP32 工作电压在 3.3V 左右

### 调试建议：

1. 启用相应日志选项观察数据流
2. 使用示波器监控 DAC 输出波形
3. 使用串口调试工具验证 UART 通信
