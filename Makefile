CC       ?= gcc
CFLAGS   ?= -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -Ifirmware/core
LDFLAGS  ?= -lm
PYTHON   ?= python3

BUILD_DIR := build
CORE_SRCS := \
	firmware/core/ring_buffer.c \
	firmware/core/crc16.c \
	firmware/core/telemetry_protocol.c \
	firmware/core/anomaly.c \
	firmware/core/sensor_math.c

TEST_BINS := \
	$(BUILD_DIR)/test_ring_buffer \
	$(BUILD_DIR)/test_protocol \
	$(BUILD_DIR)/test_anomaly

.PHONY: all test test-host test-python simulate clean

all: test-host

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/test_ring_buffer: tests/test_ring_buffer.c $(CORE_SRCS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

$(BUILD_DIR)/test_protocol: tests/test_protocol.c $(CORE_SRCS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

$(BUILD_DIR)/test_anomaly: tests/test_anomaly.c $(CORE_SRCS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

test-host: $(TEST_BINS)
	@for t in $(TEST_BINS); do echo "Running $$t..."; ./$$t || exit 1; done

test-python:
	$(PYTHON) -m unittest discover -s tests -p "test_*.py" -v

test: test-host test-python

simulate:
	$(PYTHON) python/serial_visualizer.py --simulate --no-gui --duration 5

clean:
	rm -rf $(BUILD_DIR)
