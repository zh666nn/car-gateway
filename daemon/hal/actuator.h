#ifndef CAR_ACTUATOR_H
#define CAR_ACTUATOR_H

/* LED 三种状态，对应驱动的 write 字符 */
#define ACT_LED_OFF     '0'
#define ACT_LED_ON      '1'
#define ACT_LED_BLINK   '2'

int  act_init(void);           /* 打开设备，失败返回 -1（不致命） */
void act_led(char mode);
void act_beep(int on);
void act_all_off(void);        /* 退出时兜底 */

#endif /* CAR_ACTUATOR_H */