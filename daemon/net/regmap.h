#ifndef CAR_REGMAP_H
#define CAR_REGMAP_H

#include <stdint.h>

/*
 * Modbus 保持寄存器映射（4xxxx 区，从 40001 起）
 * 数组索引 == 报文里的「起始地址」
 */
enum modbus_reg {
    REG_TEMP      = 0,   /* 温度 0.01℃，只读 */
    REG_HUMI      = 1,   /* 湿度 0.01%RH，只读 */
    REG_ALARM     = 2,   /* 报警 0正常/1高温/2高湿/3两者，只读 */
    REG_LED       = 3,   /* LED 0灭/1亮/2闪，读写 */
    REG_BEEP      = 4,   /* 蜂鸣器 0停/1响，读写 */
    REG_TEMP_HIGH = 5,   /* 温度阈值 0.01℃，读写 */
    REG_HUMI_HIGH = 6,   /* 湿度阈值 0.01%RH，读写 */
    REG_UPTIME    = 7,   /* 运行秒数，只读（65535 后回绕） */
    REG_COUNT     = 8
};

#endif /* CAR_REGMAP_H */