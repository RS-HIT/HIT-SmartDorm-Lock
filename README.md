# 🏫 HIT Smart Dorm Lock (智能宿舍门锁) - V5.2

![Platform](https://img.shields.io/badge/Platform-Espressif32-blue)
![Framework](https://img.shields.io/badge/Framework-Arduino-green)
![License](https://img.shields.io/badge/license-MIT-orange)

> 基于 ESP32 与 PN532 NFC 的高性能宿舍门禁系统。
> 结合了有限状态机 (FSM) 控制逻辑、NVS 掉电存储与响应式 Web 管理后台。
> 专为哈尔滨工业大学宿舍场景设计，解决机械钥匙携带不便的痛点。

## 📖 项目简介

本项目是一个基于 **PlatformIO** 构建的嵌入式工程。系统采用 **ESP32** 作为主控核心，通过 SPI 总线驱动 **PN532** NFC 模块进行身份识别，并利用 PWM 驱动舵机完成机械开锁动作。

软件架构上，采用**非阻塞式编程**思想，集成了 WebServer 用于内网管理，使用 NVS (Non-Volatile Storage) 实现动态白名单管理，确保系统在断电重启后数据不丢失。

## ✨ 核心功能 (Core Features)

* **双重鉴权机制 (Hybrid Authentication)**
    * **Static List (ROM)**: 针对核心宿舍成员（如室友）采用硬编码存储，拥有最高权限，系统崩溃重置亦不丢失。
    * **Dynamic List (NVS)**: 针对访客或临时人员，支持通过 Web 端动态录入，数据存储于 NVS 分区。

* **可靠的运动控制 (Kinematics & Control)**
    * 引入**有限状态机 (FSM)** 管理门锁状态 (`LOCKED` -> `OPENING` -> `WAITING` -> `CLOSING`)，消除抖动，确保机械结构运行的确定性。
    * 舵机控制采用精确的 PWM 脉宽映射，适配 MG996R/SG90 等常见执行器。

* **全栈式 Web 管理台**
    * 基于 HTML5/JS 的 SPA (单页应用) 风格管理界面。
    * **实时监控**: WebSocket/AJAX 轮询获取 NFC 在线状态、WiFi 信号强度及系统运行时间 (Uptime)。
    * **远程运维**: 支持网页端一键远程开门、系统软重启 (Soft Reboot)。

## 🛠️ 硬件参数 (Hardware Specification)

| Component | Model | Interface | Pin Definition | Note |
| :--- | :--- | :--- | :--- | :--- |
| **MCU** | ESP32 DevKit V1 | - | - | Dual-core, 240MHz |
| **NFC** | Adafruit PN532 | SPI | SCK:18, MISO:19, MOSI:23, SS:5 | 13.56MHz RFID |
| **Servo** | SG90 / MG996R | PWM | GPIO 15 | 需独立供电以保证扭矩 |
| **Buzzer** | Passive Buzzer | PWM (LEDC) | GPIO 25 | 无源蜂鸣器 |

## 🚀 快速开始 (Quick Start)

本项目使用 **PlatformIO** 进行开发，请确保你的 IDE (VSCode) 已安装 PlatformIO 插件。

### 1. 克隆仓库
    git clone https://github.com/YourUsername/HIT-SmartDorm-Lock.git
    cd HIT-SmartDorm-Lock

### 2. 配置敏感信息
为了保护隐私，WiFi 凭证与硬编码名单未包含在仓库中。请在 `include/` 目录下新建 `secrets.h` 文件，并填入以下内容：

    #ifndef SECRETS_H
    #define SECRETS_H

    // 网络配置
    const char* WIFI_SSID     = "YOUR_WIFI_SSID";
    const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

    // 可以在此定义静态白名单结构体等敏感数据
    #endif

### 3. 编译与烧录
连接 ESP32 开发板，在 PlatformIO 中点击左下角的 **Upload** (箭头图标) 即可自动下载依赖库并完成烧录。

    # 或者使用命令行
    pio run --target upload

## 📂 文件结构说明

    .
    ├── src/main.cpp       # 主程序入口 (包含 FSM 逻辑与 WebServer 实现)
    ├── include/secrets.h  # 敏感配置文件 (Git Ignored)
    ├── platformio.ini     # 项目依赖与板级配置
    └── docs/              # 设计文档与原理图

## 🔧 依赖库 (Dependencies)

本项目依赖以下开源库 (已配置在 `platformio.ini` 中，无需手动下载)：
* **Adafruit PN532**: 用于 NFC 驱动。
* **ESP32Servo**: 用于生成高精度的 PWM 信号控制舵机。

## 👨‍💻 作者 (Author)

**R.S**
* 哈尔滨工业大学 (HIT) | 机械设计制造及其自动化 (本科)
* 机器人工程 (硕士在读)
* 研究方向: 机器人结构设计、电机控制与通信、运动算法。

## 📜 许可证 (License)

MIT License