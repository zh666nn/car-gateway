#include "core/alarm.h"
#include "core/collector.h"
#include "core/ringbuf.h"
#include "hal/actuator.h"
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
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;

static void apply_outputs(int active);  

static void on_key_pressed(void)
{
    pthread_mutex_lock(&g_lock);

    alarm_on_key(&g_alarm);          /* 置 muted=1，active=0 */
    apply_outputs(g_alarm.active);   /* 立刻关灯、停响 */

    LOGI("用户按键消音，报警原因：%s", alarm_reason_str(g_alarm.reason));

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
static void apply_outputs(int active)
{
    static int last = -1;    /* -1 表示还没下发过 */

    if (active == last)
        return;

    last = active;

    if (active) {
        act_led(ACT_LED_BLINK);
        act_beep(1);
        LOGW(">>> 报警触发：%s", alarm_reason_str(g_alarm.reason));
    } else {
        act_led(ACT_LED_OFF);
        act_beep(0);
        LOGI("<<< 报警解除（原因：%s）", alarm_reason_str(g_alarm.reason));
    }
}

int main(void)
{
    struct sigaction sa;
    int ret = 1;

    log_init("/var/log/car-daemon.log");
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
        alarm_on_value(&g_alarm, s.temp, s.humi);
        apply_outputs(g_alarm.active);
        pthread_mutex_unlock(&g_lock);
    }

    LOGI("主循环退出");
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