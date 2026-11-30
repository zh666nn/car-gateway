#ifndef RINGBUF_H
#define RINGBUF_H

#include <stdint.h>
#include <pthread.h>

#define RINGBUF_CAP   64

struct sample {
    int64_t ts_ms;      /* CLOCK_MONOTONIC 毫秒 */
    int32_t temp;       /* 0.01 ℃   */
    int32_t humi;       /* 0.01 %RH */
};

struct ringbuf {
    struct sample   buf[RINGBUF_CAP];
    int             head;        /* 下一个写入下标 */
    int             tail;        /* 下一个读取下标 */
    int             count;       /* 当前元素个数 */
    int             closed;
    pthread_mutex_t lock;
    pthread_cond_t  not_empty;   /* 队列非空，唤醒消费者 */
    pthread_cond_t  not_full;    /* 队列未满，唤醒生产者 */
};

int  ringbuf_init(struct ringbuf *rb);
void ringbuf_destroy(struct ringbuf *rb);

/* 满则阻塞，直到有空位或 closed */
int  ringbuf_push(struct ringbuf *rb, const struct sample *s);

/* 空则阻塞，直到有数据或 closed */
int  ringbuf_pop(struct ringbuf *rb, struct sample *s);

/* 唤醒所有阻塞者，之后 push/pop 返回 -1 */
void ringbuf_close(struct ringbuf *rb);

#endif /* RINGBUF_H */