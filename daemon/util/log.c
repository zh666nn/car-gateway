#include "log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <pthread.h>
#include <sys/stat.h>

#define LOG_MAX_SIZE    (10 * 1024 * 1024)   /* 10MB 触发轮转 */
#define LOG_LINE_MAX    1024

static int             g_fd = -1;
static char            g_path[256];
static int             g_min_level = LOG_DEBUG;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_console = 0;
void log_set_console(int on)
{
    g_console = on;
}

static const char *level_name(int level)
{
    static const char *names[] = { "DEBUG", "INFO ", "WARN ", "ERROR" };

    if (level < 0 || level > LOG_ERROR)
        return "?????";
    return names[level];
}

/* O_APPEND：多个线程/进程追加不会互相覆盖
 * O_CLOEXEC：exec 之后自动关闭，防止 fd 泄漏到子进程 */
static int log_open_fd(void)
{
    int fd = open(g_path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);

    if (fd < 0)
        return -1;

    if (g_fd >= 0)
        close(g_fd);
    g_fd = fd;
    return 0;
}

void log_init(const char *path)
{
    snprintf(g_path, sizeof(g_path), "%s", path);

    if (log_open_fd() != 0) {
        /* 打不开就退回 /tmp —— 日志失败绝不能拖死主程序 */
        snprintf(g_path, sizeof(g_path), "/tmp/car-daemon.log");
        log_open_fd();
    }
}

void log_close(void)
{
    pthread_mutex_lock(&g_lock);
    if (g_fd >= 0) {
        fsync(g_fd);
        close(g_fd);
        g_fd = -1;
    }
    pthread_mutex_unlock(&g_lock);
}

void log_write(int level, const char *file, int line, const char *fmt, ...)
{
    char            msg[LOG_LINE_MAX];
    char            linebuf[LOG_LINE_MAX + 128];
    struct timespec ts;
    struct tm       tm;
    va_list         ap;
    int             len;

    if (level < g_min_level)
        return;

    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    clock_gettime(CLOCK_REALTIME, &ts);
    localtime_r(&ts.tv_sec, &tm);      /* localtime_r 是线程安全版本 */

    len = snprintf(linebuf, sizeof(linebuf),
                   "%04d-%02d-%02d %02d:%02d:%02d.%03ld [%s] %s:%d %s\n",
                   tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                   tm.tm_hour, tm.tm_min, tm.tm_sec,
                   ts.tv_nsec / 1000000L,
                   level_name(level), file, line, msg);

    if (len <= 0)
        return;
    if (len >= (int)sizeof(linebuf))       /* 被截断时防止越界读 */
        len = sizeof(linebuf) - 1;
    if (g_console)
        fputs(msg, stderr);
    pthread_mutex_lock(&g_lock);

    if (g_fd < 0)
        log_open_fd();

    if (g_fd >= 0) {
        struct stat st;

        /* 超过 10MB 轮转：rename 在同一文件系统内是原子操作 */
        if (fstat(g_fd, &st) == 0 && st.st_size > LOG_MAX_SIZE) {
            char bak[272];

            snprintf(bak, sizeof(bak), "%s.1", g_path);
            close(g_fd);
            g_fd = -1;
            rename(g_path, bak);
            log_open_fd();
        }

        if (g_fd >= 0) {
            /* 一次 write 写完整行：保证不交错 */
            if (write(g_fd, linebuf, len) < 0) {
                /* 写失败不递归打日志，避免死循环 */
            }

            /* 只有 ERROR 落盘，其余靠内核页缓存 */
            if (level >= LOG_ERROR)
                fsync(g_fd);
        }
    }

    pthread_mutex_unlock(&g_lock);
}