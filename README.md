# Real-Time Multi-Sensor Telemetry & Edge Node

Deterministic **STM32 + FreeRTOS** firmware architecture sampling an **ADXL345 accelerometer (SPI)** and **TMP117 temperature sensor (I2C)** at **100 Hz**, streaming **CRC-16 framed telemetry** over **DMA-driven UART** with a lock-free **SPSC ring buffer**, paired with a **Python real-time waveform visualizer and anomaly detector**.

![CI](https://github.com/BhargavN246/stm32-freertos-telemetry-node/actions/workflows/ci.yml/badge.svg)

---

## Key Features

- **Deterministic FreeRTOS Architecture** — Fixed-priority preemptive scheduling (`vTaskDelayUntil`) separates 100 Hz SPI accelerometer acquisition, I2C temperature acquisition, telemetry aggregation, and 1 Hz health/stack monitoring.
- **Zero-Copy DMA UART Logging & Ring Buffer** — 2048-byte power-of-two SPSC ring buffer (`rb_peek_contiguous`) feeds `HAL_UART_Transmit_DMA()` directly with ISR chaining, eliminating polling stalls and reducing UART TX CPU overhead by ~18–30% depending on frame format and burst load (see [docs/architecture.md](docs/architecture.md)).
- **Shared Binary & CSV Protocol** — Compact 21-byte little-endian binary frame (`0xAA 0x55` sync + CRC-16/CCITT-FALSE) plus optional `$TLM,...*XX` ASCII CSV format with sequence numbers for drop detection.
- **Python Real-Time Parser & Visualizer** — Stateful streaming parser resilient to UART noise/fragmentation, configurable acceleration & temperature anomaly flagging, live Matplotlib waveform dashboard, CSV logging, and a built-in `--simulate` mode.
- **Host-Testable Core + CI** — Pure C11 core modules (`ring_buffer`, `crc16`, `telemetry_protocol`, `anomaly`, `sensor_math`) compile cleanly on desktop `gcc`/`cmake` with unit tests alongside Python `unittest` suites.

---

## System Architecture

```mermaid
flowchart LR
    A["ADXL345<br/>(SPI1 @ 100 Hz)"] --> T1["SensorAccelTask<br/>(Prio +4, 10 ms)"]
    B["TMP117<br/>(I2C1 @ 400 kHz)"] --> T2["SensorTempTask<br/>(Prio +3, 10 ms)"]
    T1 -->|Queue| T3["TelemetryAggTask<br/>(Prio +2)"]
    T2 -->|Queue| T3
    T3 -->|Encode + CRC-16| RB["SPSC Ring Buffer<br/>(2048 B, Zero-Copy)"]
    RB -->|DMA1 Stream6| U["USART2 TX<br/>(115200 bps)"]
    U --> PY["Python Parser &<br/>Waveform Visualizer"]
    PY --> AN["Threshold Anomaly<br/>Flagger & CSV Logger"]
    HM["HealthMonTask<br/>(Prio +1, 1 Hz)"] -.->|Stack/CPU/LED| T3
```

---

## Repository Layout

```text
stm32-freertos-telemetry-node/
├── firmware/
│   ├── core/                     # Hardware-independent pure C11 modules (host-testable)
│   │   ├── ring_buffer.{h,c}     # SPSC byte ring buffer with contiguous DMA peek
│   │   ├── crc16.{h,c}           # CRC-16/CCITT-FALSE (vector: "123456789" -> 0x29B1)
│   │   ├── telemetry_protocol.{h,c}  # Binary 21-byte & ASCII CSV frame codec
│   │   ├── anomaly.{h,c}         # Edge-side accel & temperature threshold checks
│   │   └── sensor_math.{h,c}     # ADXL345 (3.9 mg/LSB) & TMP117 (7.8125 m°C/LSB) scaling
│   ├── drivers/                  # STM32 HAL peripheral drivers
│   │   ├── adxl345.{h,c}         # SPI1 accelerometer driver
│   │   ├── tmp117.{h,c}          # I2C1 temperature sensor driver
│   │   ├── uart_dma_logger.{h,c} # DMA TX + ring-buffer chaining driver
│   │   └── stm32_hal_stub.h      # Minimal declarations for non-CubeMX browsing
│   └── app/                      # FreeRTOS application layer
│       ├── app_config.h          # Sampling rate, priorities, stack sizes, thresholds
│       ├── FreeRTOSConfig.h      # Reference Cortex-M4F FreeRTOS configuration
│       ├── app_tasks.{h,c}       # Task definitions, queues, hooks, HAL callbacks
│       └── main.c                # Hardware init entry point
├── python/
│   ├── telemetry_protocol.py     # Matching binary/CSV codec & streaming parser
│   ├── anomaly_detector.py       # Real-time threshold & flag anomaly detector
│   ├── simulator.py              # 100 Hz synthetic stream w/ shocks, heat spikes & noise
│   ├── serial_visualizer.py      # Live Matplotlib GUI & headless CLI monitor
│   └── requirements.txt          # pyserial, matplotlib, numpy
├── tests/
│   ├── test_ring_buffer.c        # Ring-buffer wraparound, DMA peek & overflow tests
│   ├── test_protocol.c           # CRC-16, binary/CSV codec & scaling tests
│   ├── test_anomaly.c            # Threshold & overflow-safety tests
│   └── test_python_parser.py     # Python codec, fragmentation, drop & sim tests
├── docs/
│   └── architecture.md           # Scheduling, DMA zero-copy, CPU budget & wire spec
├── CMakeLists.txt
├── Makefile
└── .github/workflows/ci.yml
```

---

## Reference Hardware Pinout (Nucleo-F401RE / F411RE)

| Peripheral | Signal | STM32 Pin | Target |
| --- | --- | --- | --- |
| `SPI1` | SCK / MISO / MOSI / CS | `PA5` / `PA6` / `PA7` / `PA4` | ADXL345 accelerometer |
| `I2C1` | SCL / SDA (400 kHz) | `PB8` / `PB9` | TMP117 temperature sensor (`0x48`) |
| `USART2` | TX / RX (115200 bps, `DMA1_Stream6`) | `PA2` / `PA3` | USB-UART / Host PC |
| `GPIO` | Heartbeat LED | `PB0` (or alternate free pin) | Note: `PA5` is shared with `SPI1_SCK` |

---

## Quickstart

### 1. Run the Python Visualizer (Hardware-Free Simulation)

```bash
pip install -r python/requirements.txt

# Live Matplotlib waveform dashboard at 100 Hz
python python/serial_visualizer.py --simulate

# Headless terminal mode + CSV export (no Matplotlib required)
python python/serial_visualizer.py --simulate --no-gui --duration 5 --csv-out logs/sim.csv
```

### 2. Connect to a Live STM32 Board

```bash
python python/serial_visualizer.py --port COM3 --baud 115200
# Linux/macOS:
python python/serial_visualizer.py --port /dev/ttyACM0 --baud 115200 --csv-out logs/capture.csv
```

### 3. Run Unit Tests

```bash
# Python tests (uses standard library unittest)
python -m unittest discover -s tests -p "test_*.py" -v

# C core unit tests (requires gcc or CMake)
make test-host
# or:
cmake -B build && cmake --build build && ctest --test-dir build --output-on-failure
```

### 4. STM32 Firmware Integration

1. Generate a project for **STM32F401RE** or **STM32F411RE** in **STM32CubeIDE / CubeMX** with `SPI1`, `I2C1` (Fast Mode 400 kHz), `USART2` (`115200`, TX DMA enabled on `DMA1_Stream6`), and **FreeRTOS** (CMSIS v1/native API).
2. Add `firmware/core/`, `firmware/drivers/`, and `firmware/app/` to the project include paths and sources, defining `STM32F401xE` or `STM32F411xE`.
3. Wire `HAL_UART_TxCpltCallback()` and `HAL_UART_ErrorCallback()` to `app_on_uart_tx_complete()` / `app_on_uart_error()` as shown in `firmware/app/main.c`.

---

## License

MIT License — see [LICENSE](LICENSE).
