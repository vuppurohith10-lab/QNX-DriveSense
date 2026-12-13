# Build for QNX 8.0 / Raspberry Pi 4 (aarch64).
# Source the QNX SDP environment first:  source ~/qnx800/qnxsdp-env.sh
#
#   make              build build/qnxsdv_v2v
#   make clean        remove build output
#   make VARIANT=gcc_ntoaarch64le   choose the qcc target variant

TARGET  := qnxsdv_v2v
BUILD   = build/$(VARIANT)
VARIANT ?= gcc_ntoaarch64le

CC      := qcc
CFLAGS  := -V$(VARIANT) -std=gnu11 -Wall -Wextra -Wshadow -fstack-protector-strong -O2 -Iinclude -MMD -MP
LDFLAGS := -V$(VARIANT)

SRCS := $(wildcard src/*.c)
OBJS := $(patsubst src/%.c,$(BUILD)/%.o,$(SRCS))

.DEFAULT_GOAL := all
all: $(BUILD)/$(TARGET)

$(BUILD)/$(TARGET): $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $^ -lslog2

$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c -o $@ $<

$(BUILD):
	mkdir -p $@

clean:
	$(RM) $(OBJS) $(OBJS:.o=.d) $(BUILD)/$(TARGET)

-include $(OBJS:.o=.d)

HOST_CC ?= cc
check:
	@mkdir -p build/host-tests
	$(HOST_CC) -std=gnu11 -Wall -Wextra -Werror -Iinclude tests/preview.c src/ml_preview.c src/sign_parser.c -o build/host-tests/preview
	build/host-tests/preview
	@mkdir -p build/host-tests
	$(HOST_CC) -std=gnu11 -Wall -Wextra -Werror -Iinclude tests/policy.c src/safety.c src/sign_parser.c -o build/host-tests/policy
	build/host-tests/policy

	$(HOST_CC) -std=gnu11 -Wall -Wextra -Werror -Iinclude tests/io.c src/ml_preview.c src/ai_detection.c src/traffic_sign.c src/timeutil.c src/sign_parser.c src/safety.c src/shared.c src/control.c -pthread -o build/host-tests/io
	build/host-tests/io

	$(HOST_CC) -std=gnu11 -Wall -Wextra -Werror -Itests/host -Iinclude -Isrc tests/echo.c src/safety.c -pthread -o build/host-tests/echo
	build/host-tests/echo

	$(HOST_CC) -std=gnu11 -Wall -Wextra -Werror -Iinclude -Isrc tests/pwm.c -pthread -o build/host-tests/pwm
	build/host-tests/pwm

.PHONY: all clean check

# Cross-build on the SDK host, run the resulting test on the QNX Pi.
ipc-test: $(BUILD)/qnx_ipc_test
$(BUILD)/qnx_ipc_test: tests/qnx_ipc.c src/control_ipc.c $(wildcard include/*.h) | $(BUILD)
	$(CC) $(filter-out -MMD -MP,$(CFLAGS)) -o $@ tests/qnx_ipc.c src/control_ipc.c
.PHONY: ipc-test

# Stand-alone HC-SR04 bench probe (stop the controller first; it owns GPIO5/6).
sonar-probe: $(BUILD)/sonar_probe
$(BUILD)/sonar_probe: tools/sonar_probe.c | $(BUILD)
	$(CC) $(filter-out -MMD -MP,$(CFLAGS)) -o $@ tools/sonar_probe.c
.PHONY: sonar-probe
