#include "actuator.h"

#include "util/log.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#define LED_DEV   "/dev/car_led"
#define BEEP_DEV  "/dev/car_buzzer"

static int g_led_fd  = -1;
static int g_beep_fd = -1;

/*
 * 写一个字节。fd 无效时先尝试重开，写失败就关掉等下次重开。
 * 这样驱动被 rmmod 再 insmod 之后，程序不用重启也能自愈。
 */
static void write_dev(int *fd, const char *path, char c)
{
    int n;

    if (*fd < 0) {
        *fd = open(path, O_WRONLY | O_CLOEXEC);
        if (*fd < 0)
            return;
    }

    n = write(*fd, &c, 1);
    if (n != 1) {
        LOGW("写 %s 失败: %s", path, strerror(errno));
        close(*fd);
        *fd = -1;
    }
}

int act_init(void)
{
    g_led_fd = open(LED_DEV, O_WRONLY | O_CLOEXEC);
    if (g_led_fd < 0)
        LOGW("打开 %s 失败: %s（LED 不可用）", LED_DEV, strerror(errno));

    g_beep_fd = open(BEEP_DEV, O_WRONLY | O_CLOEXEC);
    if (g_beep_fd < 0)
        LOGW("打开 %s 失败: %s（蜂鸣器不可用）",
             BEEP_DEV, strerror(errno));

    if (g_led_fd < 0 && g_beep_fd < 0)
        return -1;

    return 0;
}

void act_led(char mode)
{
    write_dev(&g_led_fd, LED_DEV, mode);
}

void act_beep(int on)
{
    write_dev(&g_beep_fd, BEEP_DEV, on ? '1' : '0');
}

void act_all_off(void)
{
    act_led(ACT_LED_OFF);
    act_beep(0);
}