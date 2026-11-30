# 车载环境监控与报警终端（car-gateway）

基于 i.MX6ULL 的嵌入式数据采集终端：从内核驱动读取温湿度，经环形缓冲交给业务层，
支持阈值报警、硬件联动与 Modbus TCP 远程读取。核心设计目标是**数据不丢**。

## 硬件

| 项目 | 型号 |
|---|---|
| 主控 | NXP i.MX6ULL（Cortex-A7 792MHz，512MB DDR3） |
| 温湿度 | AHT20（I2C，地址 0x38） |
| 气压 | BMP280（I2C，地址 0x77） |
| 指示 | LED（GPIO1_IO03）、蜂鸣器（GPIO5_IO01）、按键（GPIO1_IO18） |
| 系统 | Linux 4.1.15，正点原子 BSP，buildroot rootfs |

## 架构

```
        ┌──────────────────────────────────────────┐
        │  应用层  car-ui (Qt)  /  Modbus TCP 主站   │
        └───────────────────┬──────────────────────┘
                            │ ringbuf（环形缓冲，容量 64）
        ┌───────────────────▼──────────────────────┐
        │  业务层  报警状态机 / 数据持久化 / 协议解析  │
        └───────────────────┬──────────────────────┘
                            │ 结构体 struct sample
        ┌───────────────────▼──────────────────────┐
        │  HAL 层  sensor.c（唯一知道 /dev/aht20 的地方）│
        └───────────────────┬──────────────────────┘
                            │ read() 8 字节
        ┌───────────────────▼──────────────────────┐
        │  内核层  aht20.ko / led.ko / beep.ko /     │
        │          key.ko / bmp280.ko               │
        └──────────────────────────────────────────┘
```

## 目录结构

```
car-gateway/
├── daemon/
│   ├── main.c              程序入口
│   ├── hal/                硬件抽象层（只允许这里出现 /dev 路径）
│   │   └── sensor.c/.h
│   ├── core/               业务逻辑（不依赖具体硬件）
│   │   ├── ringbuf.c/.h    环形缓冲
│   │   └── collector.c/.h  采集线程
│   └── util/               工具（不依赖本项目其他模块）
│       └── log.c/.h
├── drivers/                内核模块源码（5 个 .ko）
├── ui/                     Qt 界面（W4）
├── tests/                  PC 上的单元测试
├── scripts/                构建与部署脚本
├── docs/
│   └── 调试记录.md
├── Makefile
└── README.md
```

## 编译

```bash
# 交叉编译（板子上跑）
make clean && make
file car-daemon          # 应显示 ELF 32-bit LSB executable, ARM

# 本机编译（PC 上调试用）
make host
./car-daemon-x86
```

## 部署

```bash
# 1. 拷到板子
scp car-daemon root@<板子IP>:/root/
scp drivers/*.ko root@<板子IP>:/root/

# 2. 板子上加载驱动（顺序无关）
insmod aht20.ko
insmod led.ko
insmod beep.ko
insmod key.ko
insmod bmp280.ko

# 3. 运行
cd /root && ./car-daemon
```

## 接口说明

| 设备 | 路径 | 接口 |
|---|---|---|
| AHT20 | `/dev/aht20` | `read()` 返回 8 字节 `{int temp; int humi;}`，单位 0.01℃ / 0.01%RH |
| LED | `/dev/car_led` | `write()` `'0'` 灭 / `'1'` 亮 / `'2'` 闪烁 |
| 蜂鸣器 | `/dev/car_buzzer` | `write()` `'0'` 停 / `'1'` 响 |
| 按键 | `/dev/input/eventN` | name = `mykey`，EV_KEY / KEY_ENTER |
| BMP280 | `/sys/bus/iio/devices/iio:deviceN` | `in_temp_input`（℃）、`in_pressure_input`（kPa） |

## 验收

```bash
./tests/test_ringbuf        # 200 条全收，无 MISMATCH
./car-daemon                # 每 500ms 一行温湿度
拔掉传感器 → 打印 read failed，程序不退出
插回 → 3 次失败后自动恢复
```

## 技术要点

- 内核态定点运算，32 位溢出防护（`s64` 中间量）
- 环形缓冲 + 条件变量，阻塞式背压，永不丢数据
- 日志模块：`O_APPEND` 原子追加、10MB 自动轮转、错误级别 `fsync`
- 5 个字符设备 / IIO / input 子系统驱动，全部手写
- 设备树：pinctrl 电气属性、引脚冲突排查、官方节点禁用

## 已知限制

- 采集间隔固定 500ms，未做成配置项
- 环形缓冲满时阻塞生产者，未做丢弃策略
- 单进程架构（W5 可演进为守护进程 + UI 双进程）