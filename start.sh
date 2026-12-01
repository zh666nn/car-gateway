#!/bin/sh
# /root/start.sh

# 1. 驱动
for m in aht20 bmp280 led beep key; do
    [ -f /root/$m.ko ] || continue
    lsmod | grep -q "^$m " || insmod /root/$m.ko
done

# 2. 清理旧进程
killall car-ui-trend >/dev/null 2>&1
killall car-daemon01 >/dev/null 2>&1
sleep 1

# 3. daemon
nohup /root/car-daemon01 >/dev/null 2>&1 &
sleep 1

if ! netstat -ltn 2>/dev/null | grep -q ':502'; then
    echo "错误: Modbus 502 未监听"
    tail -20 /var/log/car-daemon.log
    exit 1
fi
echo "daemon OK"

# 4. 触摸
TOUCH=$(grep -A5 -iE "Name=.*(touch|gt9|goodix|edt|ft5)" /proc/bus/input/devices \
        | grep -o "event[0-9]*" | head -1)
echo "触摸: ${TOUCH:-未找到}"

export QT_QPA_PLATFORM="linuxfb:fb=/dev/fb0"
export QT_QPA_GENERIC_PLUGINS="evdevtouch"
[ -n "$TOUCH" ] && export QT_QPA_EVDEV_TOUCHSCREEN_PARAMETERS="/dev/input/$TOUCH"

# 5. UI（前台，Ctrl+C 退出）
exec /root/car-ui-trend --host 127.0.0.1 --port 502