#ifndef CAR_ALARM_H
#define CAR_ALARM_H

#include <stdint.h>

/* 阈值，单位 0.01（和 HAL 层的整数表示一致，全链路不用浮点） */
#define TEMP_HIGH_100   3000    /* 30.00 ℃ 进入报警 */
#define TEMP_LOW_100    2800    /* 28.00 ℃ 退出报警（滞回 2℃） */
#define HUMI_HIGH_100   6500    /* 65.00 %RH 进入报警 */
#define HUMI_LOW_100    5800    /* 58.00 %RH 退出报警（滞回 7%） */

enum alarm_reason {
    REASON_NONE  = 0,
    REASON_HEAT  = 1 << 0,
    REASON_HUMID = 1 << 1,
};

struct alarm {
    int temp_high;   /* 0.01 ℃ */
    int temp_low;
    int humi_high;   /* 0.01 %RH */
    int humi_low;
    int reason;
    int enabled;
    int muted;
    int active;
};

void alarm_set_threshold(struct alarm *a, int temp_high, int humi_high);
void        alarm_init(struct alarm *a);
void        alarm_on_value(struct alarm *a, int32_t temp, int32_t humi);
void        alarm_on_key(struct alarm *a);
const char *alarm_reason_str(int reason);

#endif /* CAR_ALARM_H */