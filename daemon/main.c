#include "log.h"
#include "sensor.h"
#include "ringbuf.h"
#include "collector.h"

#include <stdio.h>
#include <unistd.h>

int main(void)
{
    struct ringbuf rb;
    struct sample  s;
    int            n;

    log_init("./car-daemon.log");
    LOGI("car-daemon start");

    ringbuf_init(&rb);

    if (collector_start(&rb, 500) != 0) {
        LOGE("collector_start failed");
        ringbuf_destroy(&rb);
        log_close();
        return 1;
    }

    /* 消费 20 条，模拟以后 Modbus / UI 取数据 */
    for (n = 0; n < 20; n++) {
        if (ringbuf_pop(&rb, &s) != 0)
            break;

        printf("[%lld] T=%.2f C   H=%.2f %%\n",
               (long long)s.ts_ms, s.temp / 100.0, s.humi / 100.0);
    }

    ringbuf_close(&rb);
    collector_stop();
    ringbuf_destroy(&rb);

    LOGI("car-daemon stop");
    log_close();
    return 0;
}