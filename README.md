# Modbus TCP-RTU Proxy for ESP32

## Project Description

This project is a **proxy between Modbus TCP and Modbus RTU** (TCP→RTU→TCP) designed for **ESP32** series microcontrollers. It enables communication between Modbus TCP clients (e.g., SCADA, PLC) and Modbus RTU devices (e.g., controllers, sensors) via RS232/RS485.

## Technologies

- **ESP32** (ESP-IDF)
- **FreeRTOS** – multitasking, queues, semaphores
- **UART** – Modbus RTU support
- **TCP/IP** – Modbus TCP support

## Purpose

The project was created **out of necessity** for Modbus system integration and **for educational purposes** to better understand FreeRTOS mechanisms, network communication, and UART handling on ESP32.

## Features

- Proxy Modbus TCP ↔ RTU ↔ TCP
- Multiple TCP client support
- FreeRTOS queues and semaphores for synchronization
- Configurable UART port
- Example error handling and logging

## Frontend

Part of the frontend in this project is based on the [ESP8266-React](https://github.com/rjwats/esp8266-react) project, with minor modifications.

### Font

The frontend uses the [Chakra Petch](https://font.download/font/chakra-petch) font.

## Requirements

- ESP32 (any version)
- ESP-IDF 4.x/5.x
- UART connection to Modbus RTU device

## Getting Started

1. Configure the project in ESP-IDF (`idf.py menuconfig`)
2. Flash to ESP32 (`idf.py flash`)
3. Connect your Modbus RTU device to UART
4. Connect to ESP32 via Modbus TCP

## License

Open-source project for educational and hobby use.

---
