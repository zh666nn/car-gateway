#ifndef COLLECTOR_H
#define COLLECTOR_H

#include "ringbuf.h"

int  collector_start(struct ringbuf *rb, int interval_ms);
void collector_stop(void);

#endif /* COLLECTOR_H */