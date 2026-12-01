#include "keywatcher.h"
#include <stdio.h> 
#include "util/log.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <pthread.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <unistd.h>

#define KEY_NAME       "mykey"
#define KEY_SCAN_MAX   32
#define SELECT_TIMEOUT 1        /* 秒，用于定期检查 g_running */

static pthread_t g_tid;
static volatile int g_running;
static void (*g_cb)(void);

/*
 * 扫描 /dev/input/event0~31，按名字找设备。
 * 不能用写死的编号——板子重启后 event 编号会变。
 */
static int find_key_device(void)
{
    char path[64];
    char name[256];
    int  i;

    for (i = 0; i < KEY_SCAN_MAX; i++) {
        int fd;

        snprintf(path, sizeof(path), "/dev/input/event%d", i);
        fd = open(path, O_RDONLY | O_CLOEXEC);
        if (fd < 0)
            continue;

        memset(name, 0, sizeof(name));
        if (ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name) >= 0 &&
            strcmp(name, KEY_NAME) == 0) {
            LOGI("找到按键设备 %s（name=%s）", path, name);
            return fd;
        }

        close(fd);
    }

    return -1;
}

static void *key_thread(void *arg)
{
    int fd = -1;
    struct input_event ev;
    fd_set rfds;
    struct timeval tv;

    (void)arg;

    while (g_running) {
        if (fd < 0) {
            fd = find_key_device();
            if (fd < 0) {
                sleep(2);          /* 驱动还没加载，等一等 */
                continue;
            }
        }

        FD_ZERO(&rfds);
        FD_SET(fd, &rfds);
        tv.tv_sec  = SELECT_TIMEOUT;
        tv.tv_usec = 0;

        int n = select(fd + 1, &rfds, NULL, NULL, &tv);

        if (n < 0) {
            if (errno == EINTR)
                continue;
            LOGW("select 失败: %s，重开设备", strerror(errno));
            close(fd);
            fd = -1;
            continue;
        }

        if (n == 0)
            continue;              /* 超时，回去检查 g_running */

        if (read(fd, &ev, sizeof(ev)) != (ssize_t)sizeof(ev)) {
            LOGW("read 失败: %s，重开设备", strerror(errno));
            close(fd);
            fd = -1;
            continue;
        }

        /* 只关心「按下」这一个事件 */
        if (ev.type == EV_KEY && ev.code == KEY_ENTER && ev.value == 1) {
            LOGI("按键按下");
            if (g_cb)
                g_cb();
        }
    }

    if (fd >= 0)
        close(fd);

    return NULL;
}

int keywatcher_start(void (*cb)(void))
{
    g_cb      = cb;
    g_running = 1;

    if (pthread_create(&g_tid, NULL, key_thread, NULL) != 0) {
        LOGE("按键线程创建失败");
        return -1;
    }

    return 0;
}

void keywatcher_stop(void)
{
    if (!g_running)
        return;

    g_running = 0;
    pthread_join(g_tid, NULL);
}