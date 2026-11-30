#include "ringbuf.h"

#include <stdio.h>
#include <pthread.h>
#include <unistd.h>

static struct ringbuf g_rb;

static void *producer(void *arg)
{
    struct sample s;
    int           i;

    (void)arg;

    for (i = 0; i < 200; i++) {
        s.ts_ms = i;
        s.temp  = i * 10;
        s.humi  = i;
        ringbuf_push(&g_rb, &s);
    }

    printf("producer done (200 条)\n");
    return NULL;
}

static void *consumer(void *arg)
{
    struct sample s;
    int           i;

    (void)arg;

    for (i = 0; i < 200; i++) {
        ringbuf_pop(&g_rb, &s);

        if (s.ts_ms != i) {
            printf("MISMATCH: 期望 %d 实际 %lld\n", i, (long long)s.ts_ms);
            return NULL;
        }

        usleep(1000);       /* 故意慢一点，让队列撑满 */
    }

    printf("consumer done，200 条全收，无丢失无重复\n");
    return NULL;
}

int main(void)
{
    pthread_t a, b;

    ringbuf_init(&g_rb);

    pthread_create(&a, NULL, producer, NULL);
    pthread_create(&b, NULL, consumer, NULL);

    pthread_join(a, NULL);
    pthread_join(b, NULL);

    ringbuf_destroy(&g_rb);
    return 0;
}