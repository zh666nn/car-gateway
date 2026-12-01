# 车载环境监控与报警终端（car-gateway）

基于 NXP i.MX6ULL 的嵌入式环境监控终端：从自写内核驱动读取温湿度，经环形缓冲
交给业务层，实现阈值报警与硬件联动，并支持按键消音。

核心设计目标是 **数据不丢、行为可预测**。

- 当前版本：`v0.2-w2`
- 平台：i.MX6ULL（Cortex-A7）+ Linux 4.1.15
- 语言：C99 / POSIX

---

## 硬件

| 项目 | 型号 / 接口 |
|---|---|
| 主控 | NXP i.MX6ULL，Cortex-A7 @792MHz，512MB DDR3 |
| 温度湿度 | AHT20，I2C，地址 `0x38` |
| 气压 | BMP280，I2C，地址 `0x77` |
| LED | GPIO1_IO03（低电平点亮） |
| 蜂鸣器 | GPIO5_IO01（低电平驱动） |
| 按键 | GPIO1_IO18（input 子系统） |
| 显示 | 4.3 寸 RGB 屏（W4 使用） |
| 系统 | Linux 4.1.15 + buildroot rootfs |

所有外设驱动均为手写内核模块（见 `drivers/`），不使用 `gpio-leds` / `gpio-keys`
等标准框架，目的是完整掌握字符设备、input 子系统与 IIO 框架。

---

## 架构

```
        ┌─────────────────────────────────────────────┐
        │  应用层   控制台输出（W4 起替换为 Qt 界面）     │
        └──────────────────────┬──────────────────────┘
                               │ ringbuf（容量 64）
        ┌──────────────────────▼──────────────────────┐
        │  业务层                                     │
        │  ├─ alarm.c        报警状态机（滞回 + 锁存）  │
        │  └─ collector.c    采集线程（500ms 周期）     │
        └──────────────────────┬──────────────────────┘
                               │ struct aht20_data
        ┌──────────────────────▼──────────────────────┐
        │  HAL 层                                     │
        │  ├─ sensor.c   唯一知道 /dev/aht20 的地方    │
        │  └─ actuator.c 唯一知道 /dev/car_led 的地方   │
        └──────────────────────┬──────────────────────┘
                               │ read() / write()
        ┌──────────────────────▼──────────────────────┐
        │  内核层                                     │
        │  aht20.ko  led.ko  beep.ko  key.ko  bmp280.ko│
        └─────────────────────────────────────────────┘
```

分层约束：

- **`hal/`** 是唯一允许出现 `/dev/xxx` 路径的地方
- **`core/`** 不依赖具体硬件，可以在 PC 上编译和单元测试
- **`util/`** 不依赖本项目任何其他模块

---

## 目录结构

```
car-gateway/
├── daemon/
│   ├── main.c                程序入口：接线、信号处理、主循环
│   ├── hal/                  硬件抽象层
│   │   ├── sensor.c/.h       AHT20 读取
│   │   └── actuator.c/.h     LED / 蜂鸣器输出
│   ├── core/                 业务逻辑
│   │   ├── ringbuf.c/.h      环形缓冲（阻塞式，永不丢数据）
│   │   ├── collector.c/.h    采集线程
│   │   ├── alarm.c/.h        报警状态机（纯逻辑，可单测）
│   │   └── keywatcher.c/.h   按键监听线程（input 子系统）
│   └── util/
│       └── log.c/.h          日志（原子追加 + 轮转）
├── drivers/                  内核模块源码
│   ├── aht20.c  led.c  beep.c  key.c  bmp280.c
│   └── Makefile
├── tests/
│   ├── test_ringbuf.c
│   └── test_alarm.c
├── scripts/                  构建与部署脚本
├── docs/
│   └── 调试记录.md            真实踩过的坑，8 条
├── Makefile
└── README.md
```

---

## 报警规则

### 阈值

| 项 | 进入报警 | 退出报警 | 滞回 |
|---|---|---|---|
| 温度 | > 30.00 ℃ | ≤ 28.00 ℃ | 2 ℃ |
| 湿度 | > 65.00 %RH | ≤ 58.00 %RH | 7 %RH |

两个条件**任一**满足即报警——安全类告警用"或"逻辑。高温意味着可能有人被困，
高湿意味着车窗起雾，二者各自都是独立危险源，要求"同时满足"会放过一半场景。

阈值定义在 `daemon/core/alarm.c` 顶部，单位 0.01：

```c
#define TEMP_HIGH_100   3000   /* 30.00 ℃ */
#define TEMP_LOW_100    2800   /* 28.00 ℃ */
#define HUMI_HIGH_100   6500   /* 65.00 %RH */
#define HUMI_LOW_100    5800   /* 58.00 %RH */
```

### 状态流转

```
                   超阈值                   按按键
    正常  ────────────────────→  报警中  ────────────→  已消音
     ↑                             │  ↑                    │
     │        降到退出阈值          │  │    仍在报警区        │
     └─────────────────────────────┘  └────────────────────┘
                                     （温湿度不降，不再响）

    两个条件都退出 → 静音锁存自动解除 → 下次超阈值重新报警
```

### 滞回

进入和退出使用不同阈值，避免数值在阈值附近抖动时蜂鸣器以秒级频率反复开关。

滞回区间取**传感器噪声的 3~5 倍**。AHT20 温度噪声约 ±0.02 ℃、湿度约 ±0.3 %RH，
2 ℃ / 7 %RH 有充足余量。测试时可临时改小（例如 63/60），正式运行前改回。

### 静音锁存

按键消音后 `muted = 1` 会**保持**，即使温度继续升高也不再响。

这一点是必要的：否则按下的 500 ms 后新一轮采样就会把报警重新触发，按键等于无效。
只有当两个条件**全部**恢复正常，`muted` 才清零，为下一次报警重新武装。

### 硬件输出

| 状态 | LED | 蜂鸣器 |
|---|---|---|
| 正常 | 灭 | 停 |
| 报警中 | 300 ms 周期闪烁 | 长鸣 |
| 已消音 | 灭 | 停 |

**只在状态变化时写设备**（`apply_outputs()` 里的 `last` 判断）。
否则每 500 ms 重复下发 `'1'` / `'2'` 会导致蜂鸣器断续、LED 节奏错乱。

---

## 编译

### 交叉编译（板子上跑）

```bash
make clean && make
file car-daemon
# 期望：ELF 32-bit LSB executable, ARM, EABI5 ...
```

### 本机编译（PC 上调试逻辑）

```bash
make host
./car-daemon-x86 --quiet
```

> ARM 与 x86 的 `.o` 不能混用，`make host` 会先 `make clean`。

### 单元测试

```bash
# 环形缓冲：200 条验证不丢不乱序
gcc -std=gnu99 -Wall -Wextra -Idaemon/core \
    -o tests/test_ringbuf tests/test_ringbuf.c daemon/core/ringbuf.c -lpthread
./tests/test_ringbuf

# 报警状态机：12 条覆盖滞回与锁存边界
gcc -std=gnu99 -Wall -Wextra -Idaemon/core \
    -o tests/test_alarm tests/test_alarm.c daemon/core/alarm.c
./tests/test_alarm
```

---

## 部署

### 1. 拷贝到板子

```bash
# Ubuntu
make clean && make
arm-linux-gnueabihf-strip car-daemon     # 可选，减小体积
sync
```

```bash
# 板子（SD 卡传输）
mount /dev/mmcblk1p1 /mnt/sd
cp /mnt/sd/car-daemon /root/
chmod +x /root/car-daemon
sync
umount /mnt/sd
```

> `chmod +x` 不能省。FAT32 不保存权限位。

### 2. 加载驱动

```bash
insmod aht20.ko
insmod led.ko
insmod beep.ko
insmod key.ko
insmod bmp280.ko
```

加载顺序无关。各驱动 probe 成功后会打印：

```
aht20_driver 0-0038: AHT20 Driver Probed Successfully!
car_led myled: led ready, gpio=3 active_low=1
car_buzzer mybeep: buzzer ready, gpio=129 active_low=1
```

### 3. 运行

```bash
cd /root
./car-daemon            # 正常：报警时灯闪 + 蜂鸣器响
./car-daemon --quiet    # 调试：只闪灯不响
```

`Ctrl+C` 会触发 `act_all_off()`，灯灭、蜂鸣器停，然后有序退出。

---

## 接口说明

| 设备 | 路径 | 接口 |
|---|---|---|
| AHT20 | `/dev/aht20` | `read()` 返回 8 字节 `{int32 temp; int32 humi;}`，单位 0.01 ℃ / 0.01 %RH |
| LED | `/dev/car_led` | `write()` `'0'` 灭 / `'1'` 亮 / `'2'` 300ms 闪烁 |
| 蜂鸣器 | `/dev/car_buzzer` | `write()` `'0'` 停 / `'1'` 响 |
| 按键 | `/dev/input/eventN` | `name = "mykey"`，`EV_KEY` / `KEY_ENTER` |
| BMP280 | `/sys/bus/iio/devices/iio:deviceN` | `in_temp_input`（℃）、`in_pressure_input`（kPa） |

按键消音：报警状态下按一次，蜂鸣器立即停止、LED 熄灭。该动作**不改变报警条件**，
仅锁存静音状态，待温湿度恢复正常后自动解除。

> event 编号在每次重启后会变，程序通过 `EVIOCGNAME` 按名字 `mykey` 查找，
> 不依赖固定编号。

---

## 验收

```bash
# 1. 驱动层
cat /dev/aht20 | hexdump -C -n 8          # 8 字节有效数据
echo 2 > /dev/car_led                     # LED 闪烁
echo 1 > /dev/car_buzzer && echo 0 > /dev/car_buzzer

# 2. 单元测试
./tests/test_ringbuf                      # 200 条全收
./tests/test_alarm                        # 12 条全过

# 3. 程序
./car-daemon --quiet
#   常温：灯灭、不响
#   捂热传感器：灯闪、打印「>>> 报警触发：高温」
#   按按键：灯灭、打印「用户按键消音」
#   松手降温：打印「<<< 报警解除」
#   再捂热：重新报警（锁存已解除）
```

### 异常场景

| 场景 | 预期行为 |
|---|---|
| 拔掉 AHT20 | 打印 `read failed`，程序不退出，3 次后自动重连 |
| 插回 AHT20 | 自动恢复采集 |
| 未加载 `led.ko` | 打印警告，采集与报警逻辑照常运行 |
| 未加载 `key.ko` | 打印警告，无消音功能，其余正常 |
| `Ctrl+C` | 灯灭、蜂鸣器停，日志完整落盘 |

---

## 技术要点

- **内核态定点运算**：`raw * 20000` 在 32 位下会溢出（温度 > -9℃ 即触发），
  中间量必须显式转 `s64`；内核态不能用浮点。
- **环形缓冲 + 条件变量**：容量 64，满时**阻塞生产者而不覆盖**，
  用 `while` 而非 `if` 等待（防虚假唤醒）。
- **报警状态机**：滞回 + 静音锁存，纯逻辑无硬件依赖，12 条单元测试覆盖边界。
- **多线程共享状态**：`g_alarm` 被主线程和按键线程同时读写，用 `pthread_mutex` 保护。
- **硬件输出幂等**：状态不变不写设备，避免重复下发导致的断续。
- **日志模块**：`O_APPEND` 原子追加、10 MB 自动轮转、错误级别 `fsync`、
  单次 `write` 写整行。
- **设备寻址不写死**：input 设备按 `EVIOCGNAME` 找，避免重启后编号变化。
- **5 个手写内核驱动**：字符设备（misc）、input 子系统、IIO 框架，覆盖
  I2C 传输、定时器、中断、等待队列。

更详细的排错过程见 [`docs/调试记录.md`](docs/调试记录.md)。

---

## 已知限制

- 采集间隔固定 500 ms，未做成配置项
- 环形缓冲满时阻塞生产者，未实现丢弃策略
- 报警阈值编译期固定，未支持运行时修改
- 单进程架构，UI 与采集耦合（W5 可演进为守护进程 + 界面双进程）
- 气压数据已能读取，尚未接入业务逻辑

---

## 路线图

| 阶段 | 内容 | 状态 |
|---|---|---|
| W1 | 环境搭建、日志、HAL、环形缓冲、采集线程 | ✅ |
| W2 | 报警状态机、LED/蜂鸣器联动、按键消音 | ✅ |
| W3 | Modbus TCP 从站（0x03 / 0x06） | 🚧 |
| W4 | Qt 界面：仪表盘 + 历史数据 | ⬜ |
| W5 | 开机自启、压测、部署文档 | ⬜ |

---

## 许可

个人学习项目，代码可自由参考。