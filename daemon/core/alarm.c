#include "alarm.h"

#include <string.h>

void alarm_init(struct alarm *a)
{
    memset(a, 0, sizeof(*a));
    a->temp_high = TEMP_HIGH_100;
    a->temp_low  = TEMP_LOW_100;
    a->humi_high = HUMI_HIGH_100;
    a->humi_low  = HUMI_LOW_100;
}
void alarm_set_threshold(struct alarm *a, int temp_high, int humi_high)
{
    if (temp_high <= 0 || humi_high <= 0)
        return;

    a->temp_high = temp_high;
    a->temp_low  = temp_high - (TEMP_HIGH_100 - TEMP_LOW_100);   /* 保持 2 ℃ 滞回 */
    a->humi_high = humi_high;
    a->humi_low  = humi_high - (HUMI_HIGH_100 - HUMI_LOW_100);   /* 保持 7 % 滞回 */
}
/*
 * 每来一个采样点调用一次。
 *
 * 滞回的实现：某个条件「已经在报警」时，用低阈值判断是否退出；
 * 否则用高阈值判断是否进入。这样温度在 30 附近抖动时不会反复开关。
 */
void alarm_on_value(struct alarm *a, int32_t temp, int32_t humi)
{
    int heat;
    int humid;
    int reason;

      if (a->reason & REASON_HEAT)
        heat = (temp > a->temp_low);        /* 已在报警，用低阈值判断退出 */
    else
        heat = (temp > a->temp_high);

    if (a->reason & REASON_HUMID)
        humid = (humi > a->humi_low);
    else
        humid = (humi > a->humi_high);

    reason = (heat ? REASON_HEAT : 0) | (humid ? REASON_HUMID : 0);

    a->reason  = reason;
    a->enabled = (reason != 0);

    /* 条件全部恢复正常，解除静音锁存，为下一次报警做准备 */
    if (!a->enabled)
        a->muted = 0;

    a->active = (a->enabled && !a->muted);
}

void alarm_on_key(struct alarm *a)
{
    if (a->enabled)
        a->muted = 1;

    a->active = 0;
}

const char *alarm_reason_str(int reason)
{
    switch (reason) {
    case REASON_NONE:
        return "无";
    case REASON_HEAT:
        return "高温";
    case REASON_HUMID:
        return "高湿";
    case (REASON_HEAT | REASON_HUMID):
        return "高温+高湿";
    default:
        return "未知";
    }
}