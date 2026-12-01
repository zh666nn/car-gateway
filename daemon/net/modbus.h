#ifndef CAR_MODBUS_H
#define CAR_MODBUS_H

#include <stdint.h>
#include <pthread.h>

#define MODBUS_PORT_DEFAULT   502

/* lock 可为 NULL；非 NULL 时读写 regs 会加锁 */
int  modbus_start(int port, int16_t *regs, int nregs, pthread_mutex_t *lock);
void modbus_stop(void);

#endif /* CAR_MODBUS_H */