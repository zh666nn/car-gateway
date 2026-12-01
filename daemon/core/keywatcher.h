#ifndef CAR_KEYWATCHER_H
#define CAR_KEYWATCHER_H

/*
 * 启动一个后台线程监听板载按键。
 * 按键按下（value == 1）时调用 cb。
 * 回调在按键线程里执行，注意加锁。
 */
int  keywatcher_start(void (*cb)(void));
void keywatcher_stop(void);

#endif /* CAR_KEYWATCHER_H */