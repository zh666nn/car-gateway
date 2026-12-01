#include "core/alarm.h"
#include "core/collector.h"
#include "core/ringbuf.h"
#include "hal/actuator.h"
#include "net/modbus.h"
#include "net/regmap.h"
#include "hal/sensor.h"
#include "util/log.h"
#include "core/keywatcher.h"
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t g_running = 1;
static struct ringbuf g_rb;
static struct alarm   g_alarm;
static int16_t g_regs[REG_COUNT];
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_beep_enabled = 1;   /* 1 = 允许蜂鸣器 */
static int g_console      = 0;   /* 1 = 日志同时打到屏幕 */

static void refresh_outputs(void);

static void on_key_pressed(void)
{
        pthread_mutex_lock(&g_lock);
    alarm_on_key(&g_alarm);
    refresh_outputs();
    pthread_mutex_unlock(&g_lock);
}

static void on_signal(int sig)
{
    (void)sig;
    g_running = 0;
    ringbuf_close(&g_rb);   /* 唤醒阻塞在 pop 上的主线程 */
}

/*
 * 只在「报警状态发生变化」时写硬件。
 * 这是今天最关键的一行逻辑。
 */
/* 寄存器语义值 0/1/2 -> 执行器字符 '0'/'1'/'2' */
static int led_reg_to_cmd(int reg)
{
    switch (reg) {
    case 1:  return ACT_LED_ON;
    case 2:  return ACT_LED_BLINK;
    default: return ACT_LED_OFF;
    }
}

/* 统一决策：算出最终该给硬件的命令，只在变化时才写 */
static void refresh_outputs(void)
{
    static int last_led  = -1;
    static int last_beep = -1;
    int led_cmd;
    int beep_on;

    if (g_alarm.active) {               /* 报警优先级最高 */
        led_cmd  = ACT_LED_BLINK;
        beep_on  = g_beep_enabled ? 1 : 0;
    } else {                            /* 平时听 Modbus 的 */
        led_cmd  = led_reg_to_cmd(g_regs[REG_LED]);
        beep_on  = (g_regs[REG_BEEP] != 0) ? 1 : 0;
    }

    if (led_cmd != last_led) {
        act_led(led_cmd);
        last_led = led_cmd;
    }

    if (beep_on != last_beep) {
        act_beep(beep_on);
        last_beep = beep_on;
    }
}


int main(int argc, char *argv[])
{
    struct sigaction sa;
    int ret = 1;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--quiet") == 0)
            g_beep_enabled = 0;
        else if (strcmp(argv[i], "--console") == 0)
            g_console = 1;
    }
    log_init("/var/log/car-daemon.log");
    log_set_console(g_console);  
    LOGI("car-daemon 启动");

    if (sensor_open() != 0) {
        LOGE("打开传感器失败");
        goto out_log;
    }

    if (ringbuf_init(&g_rb) != 0) {
        LOGE("环形缓冲初始化失败");
        goto out_sensor;
    }

    alarm_init(&g_alarm);
        g_regs[REG_TEMP_HIGH] = TEMP_HIGH_100;
    g_regs[REG_HUMI_HIGH] = HUMI_HIGH_100;
        g_regs[REG_LED]       = 0;        /* ← 语义值 0，不是 ACT_LED_OFF */
    g_regs[REG_BEEP]      = 0;

    if (act_init() != 0)
        LOGW("硬件输出不可用，仅打印采集数据");

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_signal;
    sigaction(SIGINT,  &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    if (collector_start(&g_rb, 500) != 0) {
        LOGE("采集线程启动失败");
        goto out_rb;
    }
        if (keywatcher_start(on_key_pressed) != 0)
        LOGW("按键线程启动失败，消音功能不可用");
    else
        LOGI("按键消音已启用");
           if (modbus_start(MODBUS_PORT_DEFAULT, g_regs, REG_COUNT, &g_lock) != 0)
        LOGW("Modbus 启动失败，仅本地采集");

    LOGI("进入主循环");
    ret = 0;

    while (g_running) {
        struct sample s;

        if (ringbuf_pop(&g_rb, &s) != 0)
            break;

        printf("[%lld] T=%.2f C  H=%.2f %%\n",
               (long long)s.ts_ms, s.temp / 100.0, s.humi / 100.0);
        fflush(stdout);
            pthread_mutex_lock(&g_lock);

    alarm_set_threshold(&g_alarm, g_regs[REG_TEMP_HIGH], g_regs[REG_HUMI_HIGH]);
    alarm_on_value(&g_alarm, s.temp, s.humi);

    g_regs[REG_TEMP]   = (int16_t)s.temp;
    g_regs[REG_HUMI]   = (int16_t)s.humi;
    g_regs[REG_ALARM]  = (int16_t)g_alarm.reason;
    g_regs[REG_UPTIME] = (int16_t)(sensor_now_ms() / 1000);

    refresh_outputs();

    pthread_mutex_unlock(&g_lock);
    }

    LOGI("主循环退出");
    modbus_stop();
    keywatcher_stop();  
    collector_stop();
    act_all_off();

out_rb:
    ringbuf_destroy(&g_rb);
out_sensor:
    sensor_close();
out_log:
    LOGI("car-daemon 结束");
    log_close();
    return ret;
}