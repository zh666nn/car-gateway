#include "alarm.h"

#include <stdio.h>

static int g_fail = 0;

static void check(const char *what, int cond)
{
    if (!cond) {
        printf("  FAIL  %s\n", what);
        g_fail++;
    } else {
        printf("  ok    %s\n", what);
    }
}

int main(void)
{
    struct alarm a;

    alarm_init(&a);

    printf("[1] 常温 25.00℃ / 45.00%%RH\n");
    alarm_on_value(&a, 2500, 4500);
    check("不报警", a.active == 0 && a.reason == REASON_NONE);

    printf("[2] 升温 30.50℃\n");
    alarm_on_value(&a, 3050, 4500);
    check("触发高温报警", a.active == 1 && a.reason == REASON_HEAT);

    printf("[3] 降到 28.50℃（滞回区内）\n");
    alarm_on_value(&a, 2850, 4500);
    check("仍然报警", a.active == 1 && a.reason == REASON_HEAT);

    printf("[4] 降到 27.50℃\n");
    alarm_on_value(&a, 2750, 4500);
    check("解除报警", a.active == 0 && a.reason == REASON_NONE);

    printf("[5] 再升温 31.00℃\n");
    alarm_on_value(&a, 3100, 4500);
    check("再次报警", a.active == 1);

    printf("[6] 按一下按键消音\n");
    alarm_on_key(&a);
    check("不响了，但报警条件还在",
          a.active == 0 && a.enabled == 1 && a.muted == 1);

    printf("[7] 温度还高 32.00℃\n");
    alarm_on_value(&a, 3200, 4500);
    check("保持静音", a.active == 0);

    printf("[8] 降到 27.00℃（恢复正常）\n");
    alarm_on_value(&a, 2700, 4500);
    check("静音锁存被解除", a.muted == 0 && a.active == 0);

    printf("[9] 再次升温 31.00℃\n");
    alarm_on_value(&a, 3100, 4500);
    check("重新报警", a.active == 1);

    printf("[10] 同时高湿 70.00%%RH\n");
    alarm_on_value(&a, 3100, 7000);
    check("高温+高湿",
          a.reason == (REASON_HEAT | REASON_HUMID) && a.active == 1);

    printf("[11] 湿度降到 60.00%%RH（滞回区内）\n");
    alarm_on_value(&a, 3100, 6000);
    check("湿度仍算超限", a.reason == (REASON_HEAT | REASON_HUMID));

    printf("[12] 湿度降到 57.00%%RH\n");
    alarm_on_value(&a, 3100, 5700);
    check("只剩高温", a.reason == REASON_HEAT && a.active == 1);

    printf("\n%s（%d 个失败）\n", g_fail ? "FAILED" : "ALL PASSED", g_fail);
    return g_fail ? 1 : 0;
}