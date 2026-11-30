#include "sensor.h"
#include "log.h"

#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>

#define SENSOR_DEV       "/dev/aht20"
#define READ_SLOW_US     200000     /* 超过 200ms 视为异常 */
#define MAX_FAIL         3

static int  s_fd   = -1;
static int  s_fail = 0;

static long now_us(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000000L + ts.tv_nsec / 1000L;
}

int64_t sensor_now_ms(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

int sensor_open(void)
{
    if (s_fd >= 0)
        return 0;

    s_fd = open(SENSOR_DEV, O_RDONLY | O_CLOEXEC);
    if (s_fd < 0) {
        LOGW("open %s failed: %s", SENSOR_DEV, strerror(errno));
        return -1;
    }

    LOGI("sensor opened, fd=%d", s_fd);
    s_fail = 0;
    return 0;
}

void sensor_close(void)
{
    if (s_fd >= 0) {
        close(s_fd);
        s_fd = -1;
    }
}

/* AHT20 量程：-40~85℃、0~100%RH，放大 100 倍后就是下面这些数 */
static int plausible(const struct aht20_data *d)
{
    return d->temp >= -4000 && d->temp <= 8500 &&
           d->humi >= 0     && d->humi <= 10000;
}

int sensor_read(struct aht20_data *out)
{
    ssize_t n;
    long    t0, dt;

    if (s_fd < 0 && sensor_open() != 0)
        return -1;

    t0 = now_us();

    do {
        n = read(s_fd, out, sizeof(*out));
    } while (n < 0 && errno == EINTR);      /* 被信号打断就重试 */

    dt = now_us() - t0;

    /* 必须正好 8 字节：少了说明驱动给了半个结构体 */
    if (n != (ssize_t)sizeof(*out)) {
        LOGE("read returned %ld, expect %zu: %s",
             (long)n, sizeof(*out), strerror(errno));

        if (++s_fail >= MAX_FAIL) {
            LOGW("连续失败 %d 次，重开设备", s_fail);
            sensor_close();          /* 下次 read 会自动 open */
            s_fail = 0;
        }
        return -1;
    }

    s_fail = 0;

    if (dt > READ_SLOW_US)
        LOGW("sensor read took %ld ms", dt / 1000);

    if (!plausible(out)) {
        LOGW("数据超量程: temp=%d humi=%d", out->temp, out->humi);
        return -1;
    }

    return 0;
}