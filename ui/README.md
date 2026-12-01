# W4 Qt5 车载界面

这是一个面向 800×480 电阻/电容触摸屏的 Qt5 Widgets 全屏界面。UI 只通过
Modbus TCP 访问 `car-daemon`，不直接打开传感器或执行器设备节点。

## 功能

- 每 500 ms 读取一次地址 `0x0000`～`0x0007`，显示温度、湿度、报警状态和运行时间。
- 主界面自绘最近 60 秒的温度/湿度曲线，并标出当前报警阈值；不依赖 Qt Charts。
- 主界面右上角“趋势”进入独立历史页，自绘最近 120 个温度采样点，Y 轴自适应并标注当前值。
- 通过 `0x06` 控制 LED 与蜂鸣器。
- 可修改 `0x0005` 温度阈值和 `0x0006` 湿度阈值，点击“应用”后才写入。
- TCP 连接断开或响应超时后每 1.5 秒自动重连，重连后恢复轮询。
- 所有触摸按钮保持较大的点击区域，UI 以 `showFullScreen()` 启动。

温度、湿度、阈值及报警字段按无符号 16 位 Modbus 寄存器解码，并换算为
`0.01` 单位。严格使用单元号 1、MBAP、功能码 `0x03`/`0x06` 和大端字节序。

## 主机编译与测试

当前 Ubuntu 环境：

```bash
cd ~/car-gateway/ui
qmake car-ui.pro -o Makefile.host
make -f Makefile.host -j2
./car-ui --host 127.0.0.1 --port 502 --windowed
```

网络协议集成测试会启动一个只在 `127.0.0.1` 临时端口监听的假从站：

```bash
cd ~/car-gateway/ui/tests
qmake modbusclient_test.pro -o Makefile.test
make -f Makefile.test
./modbusclient_test
```

期望输出：

```text
connection=1 已连接 · 127.0.0.1:...
connection=0 连接断开，正在重连
connection=1 已连接 · 127.0.0.1:...
PASS: read, fragmented response, write, reconnect
```

800×480 离屏 UI 烟雾测试：

```bash
cd ~/car-gateway/ui/tests
qmake ui_smoke_test.pro -o Makefile.ui-test
make -f Makefile.ui-test
./ui_smoke_test /tmp/car-ui-smoke.png
```

## 交叉编译

项目源码使用 C++11，兼容 Qt 5 Widgets/Network。当前开发机使用
Freescale i.MX Yocto SDK：

```bash
source /opt/fsl-imx-x11/4.1.15-2.1.0/environment-setup-cortexa7hf-neon-poky-linux-gnueabi
cd ~/car-gateway/ui
mkdir -p build-arm
cd build-arm

/opt/fsl-imx-x11/4.1.15-2.1.0/sysroots/x86_64-pokysdk-linux/usr/bin/qmake \
    ../car-ui.pro
make -j2
file ./car-ui
```

期望文件类型：

```text
ELF 32-bit LSB executable, ARM, EABI5
```

这套 SDK 的目标 Qt 版本为 5.12.9，目标 sysroot 为
`cortexa7hf-neon-poky-linux-gnueabi`。构建结果位于
`~/car-gateway/ui/build-arm/car-ui`。

必须先在当前 shell 中执行 `environment-setup-*`。如果直接调用 `/usr/bin/qmake`，
会生成 x86_64 主机程序，不能放到 i.MX6ULL 上运行。需要完全重新交叉编译时：

```bash
cd ~/car-gateway/ui/build-arm
make clean
make -j2
```

## 板端运行

把 `car-ui`、ARM Qt5 运行库和 QPA 插件部署到板端。至少需要：

- `libQt5Core.so*`、`libQt5Gui.so*`、`libQt5Widgets.so*`、`libQt5Network.so*`
- `platforms/libqlinuxfb.so`
- 使用电容触摸时还需要 `generic/libqevdevtouchplugin.so`
- 界面所用中文字体

确认 framebuffer 和触摸节点：

```sh
ls -l /dev/fb0
grep -H . /sys/class/input/event*/device/name
```

若触摸节点是 `/dev/input/event2`，可直接运行：

```sh
cd /root/car-ui
TOUCH_DEVICE=/dev/input/event2 ./run-linuxfb.sh
```

`run-linuxfb.sh` 会设置以下关键环境并启动全屏程序：

```sh
export QT_QPA_PLATFORM="linuxfb:fb=/dev/fb0"
export QT_QPA_GENERIC_PLUGINS="evdevtouch"
export QT_QPA_EVDEV_TOUCHSCREEN_PARAMETERS="/dev/input/event2"
./car-ui --host 127.0.0.1 --port 502
```

UI 与守护进程在同一块板子上，因此默认连接 `127.0.0.1:502`。远程调试时可覆盖：

```sh
CAR_HOST=192.168.1.100 CAR_PORT=502 ./run-linuxfb.sh
```

如果触摸方向不正确，先在
`QT_QPA_EVDEV_TOUCHSCREEN_PARAMETERS` 后追加 Qt 支持的参数，例如
`rotate=180`。不要使用 eglfs。

## 验收步骤

1. 启动 `car-daemon`，确认 UI 顶部显示“已连接”。
2. 确认温度和湿度每 500 ms 更新，曲线持续滚动。
3. 依次点击 LED 灭、亮、闪，观察执行器状态。
4. 控制蜂鸣器停/响；报警状态下守护进程的硬件优先逻辑保持不变。
5. 修改两个阈值并点击“应用”，再次轮询后数值应保持一致。
6. 停止守护进程，UI 显示断线；重新启动后无需操作即可自动恢复。
7. 在板端直接触摸按钮，确认每个按钮可点击且无窗口边框。
