# ESP32-S3 多模态桌面 AI 语音交互机器人

基于 **ESP32-S3 (N8R8)** 与 **ESP-IDF + FreeRTOS** 开发的桌面 AI 语音交互机器人，集成离线语音唤醒、流式云端语音对话、LVGL 双目拟人表情以及二自由度云台动作反馈。

## 📸 实物与运行效果

### 硬件实物连接图
![硬件实物图](docs/images/hardware_demo.jpg)

### 上位机联动运行截图
![项目运行截图](docs/images/runtime_log.jpg)

## ✨ 核心特性

- **双核任务架构**：Core 0 负责音频采集/唤醒检测与 HTTP 网络通信；Core 1 负责有限状态机（FSM）、LVGL 界面渲染与舵机插补控制。
- **离线语音唤醒与 VAD 录音**：基于 `esp-sr`（AFE + WakeNet + VAD）实现本地唤醒词检测、1.2s 静音自动断句及最长 8s PSRAM 录音缓存。
- **流式云端语音链路**：通过 HTTP POST 分块上传 16kHz PCM 至语音网关（串联 ASR / LLM / TTS），支持 TTS 16kHz PCM 流式边收边播。
- **拟人化表情 UI**：基于 LVGL 8.3 驱动 240×296 SPI LCD，支持 `IDLE / LISTENING / THINKING / SPEAKING / HAPPY` 五种状态切换与自然眨眼动画。
- **二自由度云台控制与视觉追踪**：基于 LEDC（50Hz, 14-bit PWM）实现 Smoothstep S 型缓动插补、多段拟人动作编排，并通过 `vision_track` 组件监听 UDP `8888` 端口接收上位机人脸偏移量，在待机状态下驱动云台 PD 闭环追踪。

## 🔌 硬件引脚定义

| 外设模块 | 接口 / 参数 | 引脚定义 |
| :--- | :--- | :--- |
| **INMP441 麦克风** | `I2S_NUM_0` (16kHz) | BCLK: `GPIO4`, WS: `GPIO5`, DIN: `GPIO6` |
| **MAX98357A 功放** | `I2S_NUM_1` (16kHz) | BCLK: `GPIO15`, WS: `GPIO16`, DOUT: `GPIO7` |
| **SPI LCD 显示屏** | `SPI2_HOST` (40MHz, 240×296) | SCLK: `GPIO12`, MOSI: `GPIO11`, CS: `GPIO10`, DC: `GPIO9` |
| **双轴舵机云台** | `LEDC` (50Hz, 14-bit PWM) | Yaw: `GPIO1`, Pitch: `GPIO2` |

## 📁 目录结构

```text
├── main/
│   ├── main.c              # 系统入口与各模块初始化
│   ├── app_fsm.c           # 事件驱动有限状态机（联动表情与舵机）
│   ├── app_config.h        # Wi-Fi 基础配置
│   └── idf_component.yml   # ESP-IDF 托管组件依赖 (lvgl, esp_lvgl_port, esp-sr)
├── components/
│   ├── BSP/                # 底层硬件驱动 (bsp_audio, bsp_lcd, bsp_servo)
│   ├── audio_sr/           # ESP-SR 唤醒词检测与 VAD 录音状态机
│   ├── cloud_ai/           # HTTP 流式音频上传与 TTS 边收边播
│   ├── app_ui/             # LVGL 双目拟人表情与动画
│   ├── vision_track/       # UDP 视觉追踪接收任务（监听 8888 端口联动云台）
│   └── wifi_manager/       # Wi-Fi 连接管理
├── esp32_cam/              # ESP32-CAM (OV2640) MJPEG 视频推流固件
│   ├── main/               # 摄像头初始化、Wi-Fi 管理与 /video HTTP 流服务
│   ├── CMakeLists.txt
│   └── sdkconfig
├── python_gateway/         # Python 上位机网关（OpenCV 人脸追踪 + STT/LLM/TTS）
│   ├── bot_gateway.py      # FastAPI 语音网关 (/chat/audio) 与 UDP 视觉追踪服务
│   ├── requirements.txt    # Python 依赖列表
│   └── .env.example        # API Key 环境变量示例
├── partitions.csv          # ESP32-S3 自定义分区表
└── sdkconfig               # ESP32-S3 (8MB PSRAM) 工程配置
```

## 🚀 快速开始

1. **配置 Wi-Fi 与上位机地址**：
   - 编辑 `main/app_config.h`，填入你的 `WiFi_CONFIG_SSID` 与 `WiFi_CONFIG_PASSWORD`。
   - 编辑 `main/main.c`，将 `CLOUD_AI_SERVER_URL` 修改为上位机实际局域网地址（例如 `http://192.168.1.100:8000/chat/audio`）。
2. **编译与烧录**（需 ESP-IDF 环境）：
   ```bash
   idf.py set-target esp32s3
   idf.py build
   idf.py -p COMx flash monitor
   ```
