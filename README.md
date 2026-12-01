# 车载环境监控与报警终端

基于 i.MX6ULL 的 Linux 车载环境监测系统。从自写内核驱动到 Qt 图形界面的完整链路：
AHT20/BMP280 传感器采集 → 报警状态机 → Modbus TCP 从站 → 本地仪表盘 + 远程上位机。

---

## 功能特性

- **双传感器采集**：AHT20（温湿度，`/dev/aht20`）+ BMP280（温度/气压，IIO 子系统），500ms 周期
- **报警状态机**：高温/高湿双条件，带 2℃ / 7%RH 滞回；板上物理按键消音（锁存到环境恢复）
- **本地联动**：报警时 LED 闪烁 + 蜂鸣器响；支持手动控制 LED（灭/亮/闪）与蜂鸣器
- **Modbus TCP 从站**：`0.0.0.0:502`，支持 `0x03` 读保持寄存器、`0x06` 写单寄存器，epoll 多客户端
- **Qt 仪表盘**：全屏 800×480，实时温湿度 + 报警状态 + 连接状态 + 120 点温度趋势曲线
- **故障自恢复**：传感器读失败自动重开、Modbus 客户端断线重连、按键设备热插拔重连
- **文件日志**：带级别/时间戳/文件行号，10MB 自动轮转

---

## 系统架构

```
┌───────────────────────────────────────────────────────────────┐
│                        应用层                                  │
│  ┌─────────────┐        Modbus TCP        ┌───────────────┐   │
│  │  PC 上位机  │ ───────────────────────► │  car-daemon   │   │
│  │ mbpoll / py  │          :502            │  采集线程      │   │
│  └─────────────┘                           │  报警状态机    │   │
│                                            │  Modbus 从站   │   │
│  ┌─────────────┐       127.0.0.1:502      │  日志模块      │   │
│  │  car-ui     │ ───────────────────────► │               │   │
│  │ Qt 仪表盘   │                           └───────┬───────┘   │
│  └─────────────┘                                   │           │
└────────────────────────────────────────────────────┼───────────┘
                                                     │
┌────────────────────────────────────────────────────▼───────────┐
│                        内核层                                   │
│  /dev/aht20    /dev/car_led    /dev/car_buzzer                 │
│  /dev/input/eventN(mykey)      /sys/bus/iio/devices/           │
│  ─────────────────────────────────────────────────────         │
│  aht20.ko  led.ko  beep.ko  key.ko  bmp280.ko                  │
└────────────────────────────────────────────────────────────────┘
```

### 数据流

```
AHT20 ──I2C──► sensor.c ──► ringbuf(64) ──► collector 线程
                                              │
                                    ┌─────────┴─────────┐
                                    ▼                   ▼
                              alarm 状态机         Modbus 寄存器
                                    │                   │
                                    ▼                   ▼
                            LED / 蜂鸣器         Qt / PC 上位机
```

---

## 目录结构

```
car-gateway/
├── drivers/                 # 内核驱动（out-of-tree）
│   ├── aht20.c              # I2C + misc
│   ├── led.c                # platform + misc，支持定时闪烁
│   ├── beep.c               # platform + misc
│   ├── key.c                # platform + input
│   ├── bmp280.c             # I2C + IIO
│   └── Makefile
├── daemon/
│   ├── hal/                 # 硬件抽象：唯一接触 /dev 的层
│   │   ├── sensor.c/h
│   │   └── actuator.c/h
│   ├── core/                # 与硬件无关的业务逻辑
│   │   ├── ringbuf.c/h      # 环形缓冲（mutex + cond）
│   │   ├── collector.c/h    # 采集线程
│   │   ├── alarm.c/h        # 报警状态机
│   │   └── keywatcher.c/h   # 按键监听线程
│   ├── net/
│   │   ├── regmap.h         # 寄存器地址表
│   │   └── modbus.c/h       # Modbus TCP 从站（epoll）
│   ├── util/
│   │   └── log.c/h          # 日志模块
│   └── main.c
├── ui/                      # Qt5 界面
├── tests/
│   ├── test_alarm.c         # 报警状态机单元测试（PC 可跑）
│   └── test_ringbuf.c
├── scripts/
│   ├── start.sh             # 板端一键启动
│   ├── build_all.sh
│   ├── modbus_client.py     # PC 端 Modbus 测试工具
│   └── stress.py            # 并发压测
└── docs/
    └── 调试记录.md
```

**分层约束**（设计上的硬规则）：

| 层 | 允许做的事 | 禁止做的事 |
|---|---|---|
| `hal/` | 打开 `/dev/*`、`read`/`write`、解析协议 | 业务判断 |
| `core/` | 状态机、缓冲、线程同步 | 出现任何 `/dev` 路径 |
| `net/` | 协议编解码、socket | 直接访问硬件 |
| `ui/` | 只通过 Modbus 取数 | 直接读 `/dev` |

---

## 环境依赖

| 项目 | 版本 / 说明 |
|---|---|
| 开发板 | 正点原子 i.MX6ULL MINI（eMMC 版），Cortex-A7 792MHz / 512MB |
| 屏幕 | 4.3 寸 RGB LCD，800×480，GT9147 电容触摸（I2C 地址 `0x14`） |
| 内核 | Linux 4.1.15，`imx_alientek_emmc_defconfig` |
| 交叉编译器 | `arm-linux-gnueabihf-gcc` 4.9.4（Linaro 2017.01） |
| Qt | 5.12.9（板端自带），`linuxfb` 平台插件 + `evdevtouch` |
| 构建 | GNU Make / qmake |

> **工具链必须用 4.9.4**。用更高版本编出来的 `.ko` 会因 `vermagic` 不一致被内核拒绝加载。

---

## 编译

### 内核驱动

```sh
cd drivers
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- \
     KERNELDIR=/path/to/linux-imx-4.1.15
```

产物：`aht20.ko  led.ko  beep.ko  key.ko  bmp280.ko`

验证架构：

```sh
file led.ko     # 必须是 ELF 32-bit LSB relocatable, ARM
```

### 设备树

需在 `arch/arm/boot/dts/imx6ull-alientek-emmc.dts` 中：

1. 关闭厂商节点：`&leds`、`&gpio_keys`、`&tsc` 全部 `status = "disabled"`
2. 新增自有节点：`myled`、`mybeep`、`mykey`、`aht20@38`、`bmp280@77`
3. 触摸节点 `goodix_ts@14` 必须有 `pinctrl-names = "default";`

```sh
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- imx6ull-alientek-emmc.dtb
strings arch/arm/boot/dts/imx6ull-alientek-emmc.dtb | grep mycompany   # 应输出 5 条
```

### 守护进程

```sh
cd daemon
make                        # ARM 版本
make host                   # x86 版本，用于 PC 上调试逻辑
```

### Qt 界面

```sh
cd ui
/opt/qt5-arm/bin/qmake
make -j4
```

---

## 部署与启动

```sh
# 板端
/root/start.sh
```

`start.sh` 做的事：

1. 加载五个驱动（已加载则跳过）
2. 清理残留进程
3. 后台启动 `car-daemon`
4. 校验 Modbus 端口 `502` 已监听
5. 自动探测触摸设备节点并设置 Qt 环境变量
6. 前台启动 `car-ui`

### 手动分步

```sh
# 驱动
insmod aht20.ko; insmod bmp280.ko; insmod led.ko; insmod beep.ko; insmod key.ko

# 守护进程
nohup /root/car-daemon01 >/dev/null 2>&1 &
sleep 1
netstat -ltn | grep ':502'          # 必须有 LISTEN

# Qt 环境
export QT_QPA_PLATFORM="linuxfb:fb=/dev/fb0"
export QT_QPA_GENERIC_PLUGINS="evdevtouch"
export QT_QPA_EVDEV_TOUCHSCREEN_PARAMETERS="/dev/input/event2"

# 界面
/root/car-ui-trend --host 127.0.0.1 --port 502
```

> UI 连 `127.0.0.1` 而不是板子的 eth0 IP——避免网线拔掉或 IP 未配置时连不上。

---

## 驱动接口

| 设备 | 节点 | 操作 | 数据格式 |
|---|---|---|---|
| AHT20 | `/dev/aht20` | `read` | 8 字节：`struct { int32_t temp; int32_t humi; }`，单位 0.01 |
| LED | `/dev/car_led` | `write` 1 字节 | `'0'` 灭 / `'1'` 亮 / `'2'` 300ms 闪烁 |
| 蜂鸣器 | `/dev/car_buzzer` | `write` 1 字节 | `'0'` 停 / `'1'` 响 |
| 按键 | `/dev/input/eventN` | `read` | `name="mykey"`，`EV_KEY` / `KEY_ENTER`，按下 `value=1` |
| BMP280 | `/sys/bus/iio/devices/iio:deviceX/` | `read` | `in_temp_input`（℃）、`in_pressure_input`（kPa） |

**注意**：`eventN` 编号会随驱动加载顺序变化，必须用 `EVIOCGNAME` 按名字 `"mykey"` 查找，不能写死。

---

## Modbus 寄存器表

从站地址 `0.0.0.0:502`，单元号 `1`，功能码 `0x03` / `0x06`。
所有字段**大端**，MBAP 头 7 字节。

| 地址 | 名称 | 单位 | 读写 | 取值范围 |
|---|---|---|---|---|
| `0x0000` | 温度 | 0.01 ℃ | R | -4000 ~ 8500 |
| `0x0001` | 湿度 | 0.01 %RH | R | 0 ~ 10000 |
| `0x0002` | 报警状态 | — | R | 0 正常 / 1 高温 / 2 高湿 / 3 两者 |
| `0x0003` | LED | — | R/W | 0 灭 / 1 亮 / 2 闪烁 |
| `0x0004` | 蜂鸣器 | — | R/W | 0 停 / 1 响 |
| `0x0005` | 温度阈值 | 0.01 ℃ | R/W | 2000 ~ 5000 |
| `0x0006` | 湿度阈值 | 0.01 %RH | R/W | 3000 ~ 9000 |
| `0x0007` | 运行秒数 | s | R | 0 ~ 65535 |

异常响应：`fc | 0x80` + 错误码（`0x01` 非法功能码 / `0x02` 非法地址 / `0x03` 非法数据值）。

### 联调示例

```sh
# 读 8 个寄存器
mbpoll -m tcp -a 1 -r 1 -c 8 -t 4 192.168.1.100

# 或者用自带脚本
python3 scripts/modbus_client.py 192.168.1.100 read 0 8
python3 scripts/modbus_client.py 192.168.1.100 write 3 2      # LED 闪烁
python3 scripts/modbus_client.py 192.168.1.100 write 5 2000   # 温度阈值 20℃
```

---

## 应用层设计

### 报警状态机

```
             temp > 30 或 humi > 65
   ┌────────┐ ─────────────────────► ┌────────┐
   │ 正常   │                        │ 报警   │
   │Normal  │ ◄───────────────────── │ Alarm  │
   └────────┘   temp < 28 且 humi<58 └────────┘
       ▲                                  │
       │                                  │ 按下物理按键
       │                                  ▼
       │                            ┌──────────┐
       └────────────────────────────│ 静音 Muted│
              环境恢复正常才解除锁存  └──────────┘
```

关键设计：

- **滞回**：进入用高阈值（30℃ / 65%RH），退出用低阈值（28℃ / 58%RH），防止在阈值附近反复抖动
- **静音锁存**：按键消音后，即使温度继续升高也不再响；只有环境**完全恢复**才解锁，否则下一帧数据又会重新触发
- **位掩码**：`reason = (heat ? 1 : 0) | (humid ? 2 : 0)`，两个条件用"或"，任一超标即报警

### 线程模型

| 线程 | 职责 | 同步方式 |
|---|---|---|
| 主线程 | 采集循环、报警计算、硬件输出 | `pthread_mutex_t g_lock` 保护共享状态 |
| 按键线程 | 监听 `/dev/input/eventN`，回调消音 | 同上锁 |
| Modbus 线程 | epoll 事件循环，多客户端 | 锁内取寄存器快照 |

**只在状态变化时写硬件**（`static int last_led/last_beep`），否则每 500ms 重复写会让蜂鸣器断续、LED 节奏错乱。

---

## 测试与验证

### 单元测试（PC 上跑，不依赖硬件）

```sh
gcc -std=gnu99 -Idaemon/core -o /tmp/test_alarm tests/test_alarm.c daemon/core/alarm.c
/tmp/test_alarm        # 12 条用例，应输出 ALL PASSED
```

### 功能验收

| # | 操作 | 预期 |
|---|---|---|
| 1 | `cat /dev/aht20 \| hexdump -C -n 8` | 8 字节数据，与室温一致 |
| 2 | `echo 1 > /dev/car_led` | 灯亮 |
| 3 | `echo 2 > /dev/car_led` | 灯 300ms 周期闪烁 |
| 4 | `echo 1 > /dev/car_buzzer` | 响；`echo 0` 停 |
| 5 | `evtest /dev/input/eventN` | 按下/松开各上报一次 `KEY_ENTER` |
| 6 | `python3 scripts/modbus_client.py 127.0.0.1 read 0 8` | 8 个寄存器全部返回 |
| 7 | 阈值改成 2000（20℃） | 5 秒内界面变红、蜂鸣器响、LED 闪 |
| 8 | 按板上 KEY | 蜂鸣器停，界面红色保留 |
| 9 | `killall car-daemon01` | UI 2 秒内显示"断线"，重启后自动恢复 |
| 10 | 断电重启 | 上电后驱动/进程自动就绪 |

### 压测

```sh
python3 scripts/stress.py 192.168.1.100 10 60     # 10 客户端 × 60 秒
```

---

## 排错

| 现象 | 检查 |
|---|---|
| UI 显示"连接失败" | `netstat -ltn \| grep :502`；`pidof car-daemon01` |
| 触摸无反应 | `grep -i touch /proc/bus/input/devices`；`echo $QT_QPA_EVDEV_TOUCHSCREEN_PARAMETERS` |
| 温度不变 / 读失败 | `cat /dev/aht20 \| hexdump -C -n 8`；`lsmod`；`dmesg \| tail` |
| `insmod` 报 `-16` | `cat /sys/kernel/debug/gpio`，看引脚被谁占用 |
| `insmod` 报 `invalid module format` | 编译器版本或 `.config` 与内核不一致，检查 `vermagic` |
| 蜂鸣器一加载就响 | 设备树极性写反，改 `GPIO_ACTIVE_LOW` |
| 蜂鸣器杀掉进程后还在响 | 退出路径必须调用 `act_all_off()` |
| UI 卡顿 | 历史曲线点数无上限，限制在 600 点以内 |
| `make` 报 `缺失分隔符` | 配方行必须是 Tab，不是空格 |

---

## 踩坑记录

开发过程中遇到的、值得记下来的问题（完整版见 `docs/调试记录.md`）：

1. **温度显示 -19.86℃**：`raw_temp * 20000` 在 32 位下溢出回绕，加 `(s64)` 强转后正常
2. **`insmod` 报 `-EBUSY`**：厂商 `gpio-leds` 节点抢先 `gpio_request` 了同一引脚，需 `status = "disabled"`
3. **`pinctrl` 组抢引脚**：同一 GPIO 出现在两个组里，后 probe 的设备覆盖先 probe 的
4. **`dtc` 报 `yylloc` 多重定义**：老内核 + GCC 10，需给 `HOSTCFLAGS` 加 `-fcommon`
5. **`Unknown symbol __aeabi_ldivmod`**：ARM32 上 64 位除法会调用 libgcc，内核不提供，改用 `div_s64()`
6. **气压 25921 kPa**：BMP280 补偿函数返回 Q24.8 定点数，漏了 `>> 8`
7. **`iio_device_register` 空指针 Oops**：定义了 `read_raw` 却没挂到 `struct iio_info`
8. **触摸无反应**：设备树 `reg` 写成 `0x5d`（实际硬件 `0x14`），且缺 `pinctrl-names`

---

## 已知限制

- 单进程单实例：同时只允许一个 daemon 运行（无 pidfile 互斥）
- Modbus 只实现 `0x03` / `0x06`，不支持 `0x01`（线圈）与 `0x10`（批量写）
- 历史数据仅保存在内存与 CSV，未做持久化查询
- UI 未实现横竖屏适配，仅固定 800×480
- 无 OTA 升级能力

---

## 支持的硬件

| 外设 | 型号 | 接口 | 地址/引脚 |
|---|---|---|---|
| 温湿度 | AHT20 | I2C1 | `0x38` |
| 气压 | BMP280 | I2C1 | `0x77` |
| LED | — | GPIO1_IO03 | 低有效 |
| 蜂鸣器 | — | GPIO5_IO01（SNVS） | 低有效 |
| 按键 | — | GPIO1_IO18 | 低有效，外部上拉 |
| 触摸 | GT9147 | I2C2 | `0x14` |

---

## License

GPL-2.0（内核驱动部分） / MIT（应用层代码）