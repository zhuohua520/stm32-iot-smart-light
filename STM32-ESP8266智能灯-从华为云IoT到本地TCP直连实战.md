# STM32 + ESP8266 智能灯：从华为云 IoT 到本地 TCP 直连实战

> 一篇完整的嵌入式 IoT 项目开发记录，涵盖硬件、固件、服务器全链路

---

## 一、项目背景

最初的设计是使用 **STM32F103C8T6 + ESP8266** 通过 **华为云 IoT** 平台控制 LED 灯。但在实际调试中发现一个致命问题：华为云 IoT 的 CONNACK 响应延迟高达 15~30 秒，且连接极不稳定，频繁断连。

**这种体验根本无法接受。**

于是决定：
- **砍掉云平台**，不再依赖任何第三方 MQTT 服务
- **改为本地 TCP 直连**——STM32 通过 ESP8266 的 AT 指令直接建立 TCP 连接到 PC 上的 Node.js 服务器
- Web 页面通过 HTTP 请求发给 PC 服务器，服务器通过 TCP 透传指令到设备

最终效果：**点按网页按钮，LED 几乎瞬时响应，零云延迟。**


---

## 二、硬件清单

| 组件 | 型号 | 用途 |
|------|------|------|
| 主控 MCU | STM32F103C8T6 (Blue Pill) | 核心控制 |
| WiFi 模块 | ESP8266-01S | TCP 网络通信 |
| USB 转串口 | CH340 (板载) | 调试日志输出 |
| 调试器 | CMSIS-DAP | 烧录固件 |
| LED（红） | 5mm LED + 220Ω 电阻 → PB0 | 指示灯 1 |
| LED（绿） | 5mm LED + 220Ω 电阻 → PB1 | 指示灯 2 |

### 引脚连接

| STM32 引脚 | 连接设备 | 说明 |
|-----------|---------|------|
| PA9 (USART1_TX) | CH340 RX | 调试串口（115200） |
| PA10 (USART1_RX) | CH340 TX | 调试串口 |
| PA2 (USART2_TX) | ESP8266 RX | AT 指令通信（115200） |
| PA3 (USART2_RX) | ESP8266 TX | AT 指令通信 |
| PB0 | LED 红色（阳极） | 高电平点亮，串 220Ω |
| PB1 | LED 绿色（阳极） | 高电平点亮，串 220Ω |
> **注意**：ESP8266 需要 3.3V 供电，且启动时 RST 拉高、CH_PD 拉高。若使用STM32直接给ESP8266供电，可能导致 WiFi 连接不稳定，此时需要用稳压器单独为ESP8266进行供电。

---

## 三、软件架构

### 3.1 整体数据流

```
[浏览器] --HTTP--> [PC Node.js 服务器 :3001]
                         |
                    TCP 端口 :12345
                         |
                    WiFi 热点
                         |
                   ESP8266 (AT+CIPSTART)
                         |
                    UART2 (+IPD 透传)
                         |
                   STM32F103C8T6
                   ┌─────────────────────┐
                   │  command_handler    │ ← 解析 LED:PING 文本协议
                   │  tcp_client         │ ← TCP 状态机 + 自动重连
                   │  wifi_manager       │ ← WiFi 连接管理
                   │  at_engine          │ ← AT 指令引擎
                   │  led_control        │ ← GPIO 控制 2 路 LED（红/绿）
                   └─────────────────────┘
```

### 3.2 固件模块分层

```
main.c 主循环（10ms 周期轮询）
  │
  ├─ AT_Engine_Process()    ─ 处理 UART 接收的 AT 响应
  ├─ WiFiManager_Process()  ─ WiFi 连接状态机
  ├─ TCP_Process()          ─ TCP 连接/重连状态机
  └─ LED_Process()          ─ LED 处理（预留 PWM 扩展）
```

每个模块都是**非阻塞状态机**，主循环每 10ms 轮询一次，没有任何 `while(1)` 死等，配合 **IWDG 独立看门狗**（~3.28 秒超时），确保系统永不卡死。

### 3.3 通信协议

自定义纯文本协议，以 `\n` 分隔：

| 指令 | 方向 | 说明 |
|------|------|------|
| `LED:<id>:<state>` | 服务器 → 设备 | 设置单个 LED：id=0(红),1(绿)；state=0/1 |
| `LED_ALL:<state>` | 服务器 → 设备 | 设置全部 LED |
| `PING` | 服务器/设备 | 心跳检测 |
| `OK` | 设备 → 服务器 | 命令成功 |
| `ERR:<msg>` | 设备 → 服务器 | 命令失败 |
| `PONG` | 设备 → 服务器 | PING 响应 |

**为什么不用 JSON/MQTT？**
- ESP8266 AT 固件 v1.7.4 不支持 MQTT AT 命令
- 纯文本协议解析最简单，嵌入式端不用引入 JSON 库
- 每帧数据极短，TCP 传输可靠

---

## 四、固件核心代码解析

### 4.1 主循环（main.c）

```c
while (1)
{
    AT_Engine_Process(&g_at_engine);    // 处理 AT 响应
    WiFiManager_Process();               // WiFi 连接状态机
    TCP_Process();                       // TCP 状态机
    LED_Process();                       // LED 处理
    HAL_IWDG_Refresh(&hiwdg);            // 喂狗
    HAL_Delay(10);                       // 10ms 调度周期
}
```

四个模块依次执行，互不阻塞。每个模块内部也是状态机，每次只做一小步。

### 4.2 TCP 状态机（tcp_client.c）

```c
typedef enum {
    TCP_STATE_IDLE,          // 等待 WiFi 就绪
    TCP_STATE_CONNECTING,    // 发送 AT+CIPSTART
    TCP_STATE_CONNECTED,     // TCP 已建立
    TCP_STATE_READY,         // 正常运行
    TCP_STATE_DISCONNECTED,  // 断线等待重连
    TCP_STATE_ERROR,         // 错误
} TCPState_t;
```

状态转换：`IDLE → CONNECTING → CONNECTED → READY → DISCONNECTED → IDLE → ...`

重连策略：指数退避，前 5 次每 5 秒重试，之后每 30 秒。每 30 秒发送 PING 保活。

### 4.3 命令解析（command_handler.c）

```c
void CommandHandler_Process(const char* data, uint16_t len)
{
    // 先匹配 LED_ALL:（必须在前，因为 "LED_ALL:" 也以 "LED:" 开头）
    if (strncmp(buf, "LED_ALL:", 8) == 0) {
        int state = atoi(&buf[8]);
        LED_SetAll((uint8_t)state);
        TCP_Send("OK\n");
        return;
    }
    // 再匹配 LED:<id>:<state>
    if (strncmp(buf, "LED:", 4) == 0) {
        // ...
    }
    // 匹配 PING
    if (strcmp(buf, "PING") == 0) {
        TCP_Send("PONG\n");
        return;
    }
}
```

> **血泪教训**：`LED_ALL:` 必须在 `LED:` **之前**匹配，否则 `"LED_ALL:0"` 会被 `strncmp("LED:",4)` 抢先匹配，导致 `atoi("ALL:0")` 返回 0，结果只控制了 LED 0（红灯）。

---

## 五、服务器（Node.js）

服务器承担两个角色：

- **TCP 服务器（端口 12345）**：接收 ESP8266 的连接，收发文本指令
- **Web 服务器（端口 3001）**：提供浏览器控制面板

### 5.1 关键技术点

```javascript
const net = require('net');
const express = require('express');

// TCP 服务器 — 接收设备连接
const tcpServer = net.createServer((socket) => {
    // 设备连接成功
    deviceSocket = socket;
    
    socket.on('data', (data) => {
        // 处理设备发来的 OK/ERR/PING 响应
        const text = data.toString();
        // 按 \n 分割处理每行
    });
});

// 命令队列 — 避免快速点击冲突
let cmdQueue = [];

function sendCommand(cmd) {
    return new Promise((resolve, reject) => {
        cmdQueue.push({ cmd, resolve, reject });
        processQueue();  // 串行执行
    });
}
```

**路由顺序 Bug 同样存在：** Express 中 `/api/led/all/:state` 必须定义在 `/api/led/:id/:state` **之前**，否则 `all` 会被当作 `:id` 捕获，导致 `parseInt("all")` 返回 `NaN`，服务器发出 `LED:NaN:1` 这样的无效命令。

### 5.2 Web 前端

前端纯原生 JavaScript + CSS，无框架依赖。关键功能：
- 每 3 秒轮询 `/api/status` 获取 LED 状态和设备连接状态
- 点击按钮时禁用所有按钮防止重复提交
- 使用 Toast 提示操作结果

---

## 六、环境搭建与开发

### 6.1 平台

- **IDE**: Visual Studio Code + PlatformIO 插件
- **固件框架**: STM32Cube HAL（STM32F1）
- **编译器**: ARM GCC 7.2.1
- **调试器**: CMSIS-DAP（需用 Zadig 将驱动替换为 WinUSB）

### 6.2 编译与烧录

```bash
# 编译
platformio run

# 烧录（连接 CMSIS-DAP）
platformio run --target upload

# 清理
platformio run --target clean
```


### 6.3 串口调试

使用 CH340（USART1，115200 波特率）输出调试日志。日志格式示例：

```
[DBG] Debug logger initialized
[MAIN] System starting...
[AT] Engine initialized
[CMD] Handler initialized (local TCP mode)
[WiFi] Connecting to "abc"...
[WiFi] Connected, IP: 192.168.x.x
[TCP] Connecting to 10.188.168.86:12345...
[TCP] Connected to server
[TCP] Ready to send/receive
[TCP] Received: LED:0:1
[CMD] LED 0 -> ON
```

### 6.4 启动服务器

```bash
cd server/tools/web-control
node server.js
```

输出：
```
[TCP] Server listening on port 12345
============================================
  STM32 IoT Smart Light - Web + TCP Control
  Web UI: http://localhost:3001
  TCP:    port 12345 (device connection)
  Mode:   Direct TCP (no cloud)
============================================
```

浏览器打开 `http://localhost:3001` 即可看到控制面板。


---

## 七、WiFi 连接说明

设备通过 ESP8266 的 `AT+CWJAP` 连接热点。配置在 `Core/Inc/app_config.h`：

```c
#define WIFI_SSID           "abc"
#define WIFI_PASSWORD       "asdfghjkl"
#define SERVER_HOST         "10.188.168.86"    // PC 在热点下的 IP
#define SERVER_PORT         12345
```

**关键：** PC 必须连接在**同一个手机热点**上（不能连别的 WiFi），然后查看 PC 的 IP：

```powershell
ipconfig
# 找到热点对应的无线网卡，看 IPv4 地址
```

> **注意**：手机热点必须开启**2.4GHz 频段**，ESP8266 不支持 5GHz WiFi。

---

## 八、遇到的坑与解决方案

### 坑 1：华为云 IoT 连接极其不稳定

**表现**：CONNACK 延迟 15~30 秒，频繁断连，AT+MQTTCONN 经常超时。
**解决**：放弃 MQTT，改用 TCP 直连。数据包更小，延迟消失，连接稳定。

### 坑 2：字符串匹配顺序问题（出现两次！）

**表现**：`LED_ALL:0` 命令只关了红灯。
**根因**：`strncmp("LED:", 4)` 在 `strncmp("LED_ALL:", 8)` 之前匹配，`"LED_ALL:0"` 被解析为 `LED:ALL:0` → 控制 LED ID 0（红）。
**教训**：Express 路由 `/api/led/:id/:state` 和 `/api/led/all/:state` 也**完全一样**的问题。更具体的匹配必须放在前面。

### 坑 3：ESP8266 AT 固件版本坑

v1.7.4（2020 年）不支持 MQTT AT 命令。如果你的 ESP8266 版本较新可能支持，但建议直接用 TCP 更可靠。

### 坑 4：CMSIS-DAP 驱动

Windows 不原生支持 CMSIS-DAP 的 HID 模式，需要用 Zadig 工具把驱动从 HID 替换为 WinUSB，否则 OpenOCD 无法识别。


### 坑 5：命令队列防冲突

**表现**：快速点击网页按钮时，第二个命令报 "Command already in progress"。
**解决**：在 Node.js 服务器中实现命令队列，串行处理 TCP 指令。

```javascript
let cmdQueue = [];
let cmdInProgress = false;

function sendCommand(cmd) {
    return new Promise((resolve, reject) => {
        cmdQueue.push({ cmd, resolve, reject });
        processQueue();
    });
}
```

---

## 九、固件资源占用

| 项目 | 数值 |
|------|------|
| MCU | STM32F103C8T6 |
| Flash 占用 | 15,340 字节（23.4%） |
| RAM 占用 | 2,460 字节（12.0%） |
| AT 指令缓冲区 | 256 字节 |
| TCP 接收缓冲区 | 256 字节 |
| IWDG 超时 | ~3.28 秒 |
| 主循环周期 | 10ms |

资源非常充裕，还有 76% 的 Flash 空间可用于扩展功能（如 PWM 调光、传感器接入等）。

---

## 十、项目文件结构

```
stm32-iot-smart-light/
├── platformio.ini                  # PlatformIO 配置
├── Core/
│   ├── Inc/                        # 头文件
│   │   ├── main.h                  # 引脚定义（PB0=LED_R, PB1=LED_G）
│   │   ├── app_config.h            # WiFi SSID/密码、服务器 IP/端口
│   │   ├── at_engine.h             # AT 指令引擎接口
│   │   ├── wifi_manager.h          # WiFi 管理器接口
│   │   ├── tcp_client.h            # TCP 客户端接口
│   │   ├── command_handler.h       # 命令解析器接口
│   │   ├── led_control.h           # LED 控制接口
│   │   ├── ring_buffer.h           # 环形缓冲区（UART ISR 用）
│   │   ├── debug_log.h             # 调试日志接口
│   │   └── iwdg.h / gpio.h / usart.h  # HAL 外设配置
│   └── Src/                        # 源代码
│       ├── main.c                  # 主函数 + 主循环
│       ├── app_config.c            # 配置参数读取
│       ├── at_engine.c             # AT 命令引擎实现
│       ├── wifi_manager.c          # WiFi 状态机
│       ├── tcp_client.c            # TCP 连接状态机
│       ├── command_handler.c       # 命令解析实现
│       ├── led_control.c           # LED GPIO 控制
│       ├── ring_buffer.c           # 环形缓冲区实现
│       └── debug_log.c             # 串口日志输出
└── server/
    └── tools/web-control/
        ├── server.js               # Node.js 服务器（TCP + HTTP）
        ├── package.json            # 依赖：express
        └── public/index.html       # Web 控制面板
```

---

## 十一、快速开始

### 给想复刻的读者

1. **硬件连接**：按上面的引脚表接好 STM32、ESP8266、LED
2. **安装环境**：VS Code + PlatformIO 插件，用 Zadig 装 CMSIS-DAP 驱动
3. **配置 WiFi**：修改 `Core/Inc/app_config.h` 中的 SSID、密码、服务器 IP
4. **编译烧录**：`platformio run --target upload`
5. **启动服务器**：`cd server/tools/web-control && node server.js`
6. **测试**：浏览器打开 `http://localhost:3001`

### 排查 checklist

- [ ] 串口能看到启动日志？
- [ ] ESP8266 成功连上 WiFi？（日志显示 `WIFI GOT IP`）
- [ ] 服务器已启动？（终端显示 `[TCP] Server listening on port 12345`）
- [ ] ESP8266 成功连接服务器？（日志显示 `[TCP] Connected to server`）
- [ ] 网页显示"设备已连接"？
- [ ] 点击按钮 LED 响应？

---

## 十二、总结

从华为云 IoT 到本地 TCP 直连，不仅是架构上的简化，更是**心态上的转变**——不是所有 IoT 项目都需要上云。当控制范围只是一个局域网时，TCP 直连就是最简单、最可靠的方案。

### 收获

- **状态机思维**：每个模块都是状态机，主循环轮询，没有死等
- **非阻塞设计**：UART 中断 + 环形缓冲区 + 状态机 = 永不阻塞
- **看门狗兜底**：IWDG 确保系统崩溃后自动恢复
- **字符串匹配顺序**：这个坑踩了两次，以后不会再犯了

### 可扩展方向

- 添加 PWM 调光支持（`led_control.c` 已预留 `brightness` 字段）
- 添加 DHT11 温湿度传感器
- 添加定时/场景联动功能
- 用 WebSocket 替代 HTTP 轮询，实现实时推送

---

> 作者：[Der．灼华]
>
> 日期：2026.06

*如果本文对你有帮助，欢迎点赞、收藏、转发！*
