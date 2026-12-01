#!/bin/sh

set -eu

APP_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
FB_DEVICE=${FB_DEVICE:-/dev/fb0}
CAR_HOST=${CAR_HOST:-127.0.0.1}
CAR_PORT=${CAR_PORT:-502}
TOUCH_DEVICE=${TOUCH_DEVICE:-}

if [ -z "$TOUCH_DEVICE" ]; then
    for name_path in /sys/class/input/event*/device/name; do
        [ -r "$name_path" ] || continue
        input_name=$(tr -d '\r\n' < "$name_path")
        case "$input_name" in
            *[Tt]ouch*|*[Tt]ouchscreen*|*[Tt]ouchpad*|*[Ff][Tt]5*|*Goodix*)
                TOUCH_DEVICE="/dev/input/$(basename "$(dirname "$(dirname "$name_path")")")"
                break
                ;;
        esac
    done
fi

export QT_QPA_PLATFORM="linuxfb:fb=$FB_DEVICE"
if [ -n "$TOUCH_DEVICE" ]; then
    export QT_QPA_GENERIC_PLUGINS="evdevtouch"
    export QT_QPA_EVDEV_TOUCHSCREEN_PARAMETERS="$TOUCH_DEVICE"
fi

exec "$APP_DIR/car-ui" \
    --host "$CAR_HOST" \
    --port "$CAR_PORT" \
    "$@"

