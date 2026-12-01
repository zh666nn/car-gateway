CROSS    ?= arm-linux-gnueabihf-
CC       := $(CROSS)gcc
CFLAGS   := -Wall -Wextra -O2 -std=gnu99 -D_GNU_SOURCE -pthread
CFLAGS   += -Idaemon -Idaemon/util -Idaemon/hal -Idaemon/core
LDFLAGS  := -pthread -lrt

SRCS := daemon/main.c \
        daemon/util/log.c \
        daemon/hal/sensor.c \
        daemon/hal/actuator.c \
        daemon/core/ringbuf.c \
        daemon/core/alarm.c \
        daemon/core/collector.c \
        daemon/core/keywatcher.c \
        daemon/net/modbus.c
OBJS := $(SRCS:.c=.o)

TARGET := car-daemon

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) -o $@ $^ $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f $(OBJS) $(TARGET)

.PHONY: all clean