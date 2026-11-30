#include "ringbuf.h"

#include <string.h>

int ringbuf_init(struct ringbuf *rb)
{
    memset(rb, 0, sizeof(*rb));

    pthread_mutex_init(&rb->lock, NULL);
    pthread_cond_init(&rb->not_empty, NULL);
    pthread_cond_init(&rb->not_full, NULL);

    return 0;
}

void ringbuf_destroy(struct ringbuf *rb)
{
    pthread_mutex_destroy(&rb->lock);
    pthread_cond_destroy(&rb->not_empty);
    pthread_cond_destroy(&rb->not_full);
}

void ringbuf_close(struct ringbuf *rb)
{
    pthread_mutex_lock(&rb->lock);

    rb->closed = 1;
    pthread_cond_broadcast(&rb->not_empty);
    pthread_cond_broadcast(&rb->not_full);

    pthread_mutex_unlock(&rb->lock);
}

int ringbuf_push(struct ringbuf *rb, const struct sample *s)
{
    pthread_mutex_lock(&rb->lock);

    /* 必须 while：pthread_cond_wait 可能被"虚假唤醒" */
    while (rb->count == RINGBUF_CAP && !rb->closed)
        pthread_cond_wait(&rb->not_full, &rb->lock);

    if (rb->closed) {
        pthread_mutex_unlock(&rb->lock);
        return -1;
    }

    rb->buf[rb->head] = *s;
    rb->head = (rb->head + 1) % RINGBUF_CAP;
    rb->count++;

    pthread_cond_signal(&rb->not_empty);
    pthread_mutex_unlock(&rb->lock);

    return 0;
}

int ringbuf_pop(struct ringbuf *rb, struct sample *s)
{
    pthread_mutex_lock(&rb->lock);

    while (rb->count == 0 && !rb->closed)
        pthread_cond_wait(&rb->not_empty, &rb->lock);

    if (rb->count == 0 && rb->closed) {
        pthread_mutex_unlock(&rb->lock);
        return -1;
    }

    *s = rb->buf[rb->tail];
    rb->tail = (rb->tail + 1) % RINGBUF_CAP;
    rb->count--;

    pthread_cond_signal(&rb->not_full);
    pthread_mutex_unlock(&rb->lock);

    return 0;
}