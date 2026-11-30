#include "collector.h"
#include "sensor.h"
#include "log.h"

#include <pthread.h>
#include <time.h>
#include <unistd.h>

static pthread_t       s_tid;
static int             s_running = 0;
static int             s_interval_ms = 500;
static struct ringbuf *s_rb;

static void *collector_thread(void *arg)
{
    struct aht20_data d;
    struct sample     s;
    struct timespec   ts;
    int               fail = 0;

    (void)arg;
    LOGI("collector started, interval=%d ms", s_interval_ms);

    while (s_running) {
        if (sensor_read(&d) == 0) {
            s.ts_ms = sensor_now_ms();
            s.temp  = d.temp;
            s.humi  = d.humi;

            if (ringbuf_push(s_rb, &s) != 0) {
                LOGW("ringbuf closed, collector exit");
                break;
            }
            fail = 0;
        } else {
            if (++fail == 1)
                LOGW("sensor read failed, will retry");
        }

        ts.tv_sec  = s_interval_ms / 1000;
        ts.tv_nsec = (s_interval_ms % 1000) * 1000000L;
        nanosleep(&ts, NULL);       /* 不用 usleep：usleep 精度差且不接受秒 */
    }

    LOGI("collector stopped");
    return NULL;
}

int collector_start(struct ringbuf *rb, int interval_ms)
{
    if (s_running)
        return -1;

    s_rb          = rb;
    s_interval_ms = (interval_ms > 0) ? interval_ms : 500;
    s_running     = 1;

    if (pthread_create(&s_tid, NULL, collector_thread, NULL) != 0) {
        s_running = 0;
        return -1;
    }

    return 0;
}

void collector_stop(void)
{
    if (!s_running)
        return;

    s_running = 0;
    pthread_join(s_tid, NULL);
}