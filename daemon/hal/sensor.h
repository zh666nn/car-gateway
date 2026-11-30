#ifndef SENSOR_H
#define SENSOR_H

#include <stdint.h>

/* 必须与内核 struct aht20_data 严格一致：两个 int，共 8 字节 */
struct aht20_data {
    int32_t temp;    /* 0.01 ℃   */
    int32_t humi;    /* 0.01 %RH */
};

int     sensor_open(void);
void    sensor_close(void);
int     sensor_read(struct aht20_data *out);
int64_t sensor_now_ms(void);       /* CLOCK_MONOTONIC 毫秒 */

#endif /* SENSOR_H */