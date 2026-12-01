#ifndef LOG_H
#define LOG_H

enum log_level {
    LOG_DEBUG = 0,
    LOG_INFO,
    LOG_WARN,
    LOG_ERROR,
};
void log_set_console(int on);
void log_init(const char *path);
void log_close(void);
void log_write(int level, const char *file, int line, const char *fmt, ...)
    __attribute__((format(printf, 4, 5)));

#define LOGD(...) log_write(LOG_DEBUG, __FILE__, __LINE__, __VA_ARGS__)
#define LOGI(...) log_write(LOG_INFO,  __FILE__, __LINE__, __VA_ARGS__)
#define LOGW(...) log_write(LOG_WARN,  __FILE__, __LINE__, __VA_ARGS__)
#define LOGE(...) log_write(LOG_ERROR, __FILE__, __LINE__, __VA_ARGS__)

#endif /* LOG_H */