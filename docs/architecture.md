# Architecture & Design Notes

## 1. FreeRTOS Task Scheduling (100 Hz Deterministic Pipeline)

The firmware runs strict fixed-priority preemptive scheduling (`configUSE_TIME_SLICING = 0`, `configTICK_RATE_HZ = 1000`) aligned with Rate-Monotonic Scheduling (RMS):

| Task | Priority | Period | Stack (words) | Responsibility |
| --- | --- | --- | --- | --- |
| `SensorAccelTask` | `tskIDLE_PRIORITY + 4` | 10 ms (100 Hz) | 256 | Reads ADXL345 via SPI1 (`vTaskDelayUntil`) |
| `SensorTempTask` | `tskIDLE_PRIORITY + 3` | 10 ms (100 Hz) | 256 | Reads TMP117 via I2C1 (`vTaskDelayUntil`) |
| `TelemetryAggTask` | `tskIDLE_PRIORITY + 2` | Event-driven | 384 | Pairs samples, runs anomaly checks, encodes frame, enqueues DMA TX |
| `HealthMonTask` | `tskIDLE_PRIORITY + 1` | 1000 ms (1 Hz) | 256 | Computes idle-hook CPU delta, checks stack watermarks, toggles heartbeat LED |

### Determinism Notes
- **`vTaskDelayUntil()`** anchors every sensor task wake time to the previous release tick, preventing cumulative drift across SPI/I2C transaction jitter.
- **Non-blocking `xQueueSend(..., 0)`** ensures downstream telemetry stalls never block the 100 Hz sensor sampling loops.
- **TMP117 conversion cadence**: In continuous fast mode without averaging, the TMP117 completes a fresh conversion roughly every 15.5 ms (~64.5 Hz). Reading its result register at 100 Hz always returns the latest completed temperature without waiting on conversion-ready polling.

---

## 2. Zero-Copy DMA UART Logging & SPSC Ring Buffer

Instead of calling blocking `HAL_UART_Transmit()`, `TelemetryAggTask` writes each complete frame into a 2048-byte power-of-two single-producer, single-consumer (SPSC) ring buffer (`firmware/core/ring_buffer.c`).

1. **All-or-nothing writes (`rb_write_all`)** prevent partial/corrupted frames from entering the TX stream if the buffer fills during a burst.
2. **Contiguous DMA slicing (`rb_peek_contiguous`)** exposes the longest linear unread span starting at `tail`, allowing `HAL_UART_Transmit_DMA()` to stream straight from the ring buffer with zero intermediate copies.
3. **ISR chaining (`uart_dma_logger_on_tx_complete`)** advances `tail` by `active_chunk_len` inside `HAL_UART_TxCpltCallback()` and immediately triggers the next contiguous slice if more bytes accumulated during the previous transfer.
4. **High-watermark flag (`TLM_FLAG_RB_HIGH_WATER`)** is asserted once ring-buffer occupancy reaches 75%, giving the host visualizer early warning before drops occur.

---

## 3. CPU Overhead Analysis (Polling vs. DMA + Ring Buffer)

At `115200` baud (10 bits per byte: 1 start + 8 data + 1 stop), each byte requires:

$$t_{\text{byte}} = \frac{10}{115200} \approx 86.8\ \mu\text{s}$$

- **21-byte binary frame @ 100 Hz**:
  - Blocking UART TX time per frame: $21 \times 86.8\ \mu\text{s} \approx 1.82\ \text{ms}$ (**~18.2% CPU** just spinning on `TXE`).
- **35–42 byte ASCII CSV frame @ 100 Hz** (or 1.5–2× burst frames):
  - Blocking UART TX time per frame: $35 \times 86.8\ \mu\text{s} \approx 3.04\ \text{ms}$ (**~30.4% CPU**).
- **DMA + ring buffer (CPU only enqueues bytes + writes DMA registers)**:
  - Typical enqueue + kick overhead is ~5–20 µs per frame on an 84 MHz Cortex-M4 (**< 0.5% CPU**), freeing ~18–30% CPU headroom for deterministic sensor acquisition and edge filtering.

*(Actual cycle counts on target silicon should be measured with the ARM DWT `CYCCNT` register or `HealthMonTask` idle-hook deltas for your specific clock tree and compiler optimization level.)*

---

## 4. Binary Telemetry Wire Protocol (21 Bytes, Little-Endian)

| Offset | Size | Field | Description |
| --- | --- | --- | --- |
| 0 | 2 | `sync` | `0xAA 0x55` frame delimiter |
| 2 | 1 | `msg_type` | `0x01` (`TELEMETRY_MSG_SAMPLE`) |
| 3 | 1 | `payload_len` | `15` bytes |
| 4 | 4 | `timestamp_ms` | `uint32_t` node uptime timestamp (ms) |
| 8 | 2 | `seq` | `uint16_t` monotonic sequence number (detects drops) |
| 10 | 2 | `accel_x_mg` | `int16_t` X acceleration (milli-g) |
| 12 | 2 | `accel_y_mg` | `int16_t` Y acceleration (milli-g) |
| 14 | 2 | `accel_z_mg` | `int16_t` Z acceleration (milli-g) |
| 16 | 2 | `temp_centi_c` | `int16_t` temperature (0.01 °C) |
| 18 | 1 | `flags` | Fault, high-watermark, burst, and edge-anomaly bits |
| 19 | 2 | `crc16` | CRC-16/CCITT-FALSE over bytes `[2..18]` |

### Status Flags Bitmask
- `0x01`: `ACCEL_FAULT` (SPI read error)
- `0x02`: `TEMP_FAULT` (I2C read error)
- `0x04`: `RB_HIGH_WATER` (UART DMA ring buffer ≥ 75% full)
- `0x08`: `ANOMALY_ALERT` (edge threshold violated)
- `0x10`: `BURST_MODE` (burst sampling / shock window active)
