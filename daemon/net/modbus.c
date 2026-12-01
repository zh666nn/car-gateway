#include "modbus.h"
#include "regmap.h"
#include "util/log.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>

#define MAX_EVENTS   64
#define MAX_CLIENTS  32
#define RX_BUF_SIZE  512

struct client {
    int     fd;
    uint8_t rx[RX_BUF_SIZE];
    int     rx_len;
    char    ip[32];
};

static pthread_t        g_tid;
static volatile int     g_running;
static int              g_listen_fd = -1;
static int16_t         *g_regs;
static int              g_nregs;
static pthread_mutex_t *g_lock;
static struct client    g_clients[MAX_CLIENTS];

/* ==================== 工具 ==================== */

static ssize_t send_all(int fd, const uint8_t *buf, size_t n)
{
    size_t sent = 0;

    while (sent < n) {
        ssize_t r = send(fd, buf + sent, n - sent, MSG_NOSIGNAL);

        if (r > 0) { sent += (size_t)r; continue; }
        if (r < 0 && errno == EINTR) continue;
        return -1;
    }
    return (ssize_t)sent;
}

static int build_exception(uint8_t *resp, uint8_t fc, uint8_t code)
{
    resp[0] = (uint8_t)(fc | 0x80);
    resp[1] = code;
    return 2;
}

static int reg_is_writable(int addr)
{
    switch (addr) {
    case REG_LED: case REG_BEEP: case REG_TEMP_HIGH: case REG_HUMI_HIGH:
        return 1;
    default:
        return 0;
    }
}

static int reg_value_ok(int addr, int v)
{
    switch (addr) {
    case REG_LED:       return (v >= 0 && v <= 2);
    case REG_BEEP:      return (v == 0 || v == 1);
    case REG_TEMP_HIGH: return (v >= 2000 && v <= 5000);
    case REG_HUMI_HIGH: return (v >= 3000 && v <= 9000);
    default:            return 0;
    }
}

/* ==================== PDU ==================== */

static int handle_pdu(const uint8_t *pdu, int pdu_len, uint8_t *resp, int resp_size)
{
    uint8_t  fc;
    int      addr, qty, val, i;
    int16_t  snap[125];

    if (pdu_len < 1)
        return 0;

    fc = pdu[0];

    switch (fc) {

    case 0x03:
        if (pdu_len != 5)
            return build_exception(resp, fc, 0x03);

        addr = (pdu[1] << 8) | pdu[2];
        qty  = (pdu[3] << 8) | pdu[4];

        if (qty < 1 || qty > 125)
            return build_exception(resp, fc, 0x03);
        if (addr < 0 || addr + qty > g_nregs)
            return build_exception(resp, fc, 0x02);
        if (2 + qty * 2 > resp_size)
            return build_exception(resp, fc, 0x03);

        /* 锁内只做一次拷贝，锁外组包 —— 别持锁做 I/O */
        if (g_lock) pthread_mutex_lock(g_lock);
        memcpy(snap, &g_regs[addr], (size_t)qty * sizeof(int16_t));
        if (g_lock) pthread_mutex_unlock(g_lock);

        resp[0] = fc;
        resp[1] = (uint8_t)(qty * 2);

        for (i = 0; i < qty; i++) {
            resp[2 + i * 2] = (uint8_t)((snap[i] >> 8) & 0xFF);
            resp[3 + i * 2] = (uint8_t)(snap[i] & 0xFF);
        }
        return 2 + qty * 2;

    case 0x06:
        if (pdu_len != 5)
            return build_exception(resp, fc, 0x03);

        addr = (pdu[1] << 8) | pdu[2];
        val  = (pdu[3] << 8) | pdu[4];

        if (!reg_is_writable(addr))
            return build_exception(resp, fc, 0x02);
        if (!reg_value_ok(addr, val))
            return build_exception(resp, fc, 0x03);

        if (g_lock) pthread_mutex_lock(g_lock);
        g_regs[addr] = (int16_t)val;
        if (g_lock) pthread_mutex_unlock(g_lock);

        memcpy(resp, pdu, 5);
        return 5;

    default:
        return build_exception(resp, fc, 0x01);
    }
}

/* ==================== 客户端管理 ==================== */

static void clients_init(void)
{
    int i;

    for (i = 0; i < MAX_CLIENTS; i++) {
        g_clients[i].fd     = -1;
        g_clients[i].rx_len = 0;
        g_clients[i].ip[0]  = '\0';
    }
}

static struct client *client_alloc(void)
{
    int i;

    for (i = 0; i < MAX_CLIENTS; i++)
        if (g_clients[i].fd < 0)
            return &g_clients[i];

    return NULL;
}

static void client_free(struct client *c, int epfd)
{
    if (c->fd >= 0) {
        epoll_ctl(epfd, EPOLL_CTL_DEL, c->fd, NULL);
        close(c->fd);
        LOGI("客户端 %s 断开", c->ip);
        c->fd = -1;
    }
    c->rx_len = 0;
    c->ip[0]  = '\0';
}

/* 从缓冲区里切出完整帧并处理；返回 -1 表示应断开 */
static int consume_frames(struct client *c)
{
    uint8_t out[300];
    uint8_t resp[260];
    int     flen, total, pdu_len, resp_len;

    while (c->rx_len >= 6) {

        flen = (c->rx[4] << 8) | c->rx[5];

        if (flen < 2 || flen > 254) {
            LOGW("%s 非法 MBAP len=%d", c->ip, flen);
            return -1;
        }

        total = 6 + flen;               /* 6 字节 MBAP + flen */
        if (c->rx_len < total)
            break;                      /* 半包，等下一次 recv */

        pdu_len  = flen - 1;            /* 去掉 unit 字节 */
        resp_len = handle_pdu(c->rx + 7, pdu_len, resp, (int)sizeof(resp));

        if (resp_len > 0) {
            out[0] = c->rx[0];
            out[1] = c->rx[1];
            out[2] = 0x00;
            out[3] = 0x00;
            out[4] = (uint8_t)((resp_len + 1) >> 8);
            out[5] = (uint8_t)((resp_len + 1) & 0xFF);
            out[6] = c->rx[6];
            memcpy(out + 7, resp, (size_t)resp_len);

            if (send_all(c->fd, out, (size_t)(7 + resp_len)) < 0) {
                LOGW("%s 发送失败: %s", c->ip, strerror(errno));
                return -1;
            }
        }

        c->rx_len -= total;
        if (c->rx_len > 0)
            memmove(c->rx, c->rx + total, (size_t)c->rx_len);
    }

    return 0;
}

static void handle_accept(int listen_fd, int epfd)
{
    struct sockaddr_in peer;
    socklen_t           plen;
    struct epoll_event  ev;
    struct client      *c;
    int                 fd;

    for (;;) {
        plen = sizeof(peer);
        fd = accept(listen_fd, (struct sockaddr *)&peer, &plen);

        if (fd < 0) {
            if (errno == EINTR) continue;
            break;                      /* EAGAIN：没有更多连接 */
        }

        c = client_alloc();
        if (c == NULL) {
            LOGW("客户端已满（%d），拒绝", MAX_CLIENTS);
            close(fd);
            continue;
        }

        c->fd     = fd;
        c->rx_len = 0;
        inet_ntop(AF_INET, &peer.sin_addr, c->ip, sizeof(c->ip));

        ev.events   = EPOLLIN;
        ev.data.ptr = c;
        epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &ev);

        LOGI("客户端接入: %s (fd=%d)", c->ip, fd);
    }
}

static int handle_read(struct client *c)
{
    ssize_t n;
    int     space = RX_BUF_SIZE - c->rx_len;

    if (space <= 0) {
        LOGW("%s 接收缓冲满", c->ip);
        return -1;
    }

    n = recv(c->fd, c->rx + c->rx_len, (size_t)space, 0);

    if (n == 0)
        return -1;                      /* 对端关闭 */
    if (n < 0) {
        if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)
            return 0;
        return -1;
    }

    c->rx_len += (int)n;
    return consume_frames(c);
}

/* ==================== 线程 ==================== */

static void *modbus_thread(void *arg)
{
    int                port = (int)(intptr_t)arg;
    struct sockaddr_in addr;
    struct epoll_event ev;
    struct epoll_event evs[MAX_EVENTS];
    struct client     *c;
    int                opt = 1;
    int                epfd = -1;
    int                n, i;

    clients_init();

    epfd = epoll_create1(0);
    if (epfd < 0) {
        LOGE("epoll_create1 失败: %s", strerror(errno));
        return NULL;
    }

    g_listen_fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
    if (g_listen_fd < 0) {
        LOGE("socket 创建失败: %s", strerror(errno));
        goto fail;
    }

    setsockopt(g_listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    memset(&addr, 0, sizeof(addr));
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port        = htons((uint16_t)port);

    if (bind(g_listen_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        LOGE("bind %d 失败: %s", port, strerror(errno));
        goto fail;
    }

    if (listen(g_listen_fd, 8) < 0) {
        LOGE("listen 失败: %s", strerror(errno));
        goto fail;
    }

    ev.events   = EPOLLIN;
    ev.data.ptr = NULL;                 /* NULL = 监听 socket */
    epoll_ctl(epfd, EPOLL_CTL_ADD, g_listen_fd, &ev);

    LOGI("Modbus TCP 监听 0.0.0.0:%d（寄存器 %d 个，多客户端）", port, g_nregs);

    while (g_running) {
        n = epoll_wait(epfd, evs, MAX_EVENTS, 500);

        if (n < 0) {
            if (errno == EINTR) continue;
            LOGE("epoll_wait 失败: %s", strerror(errno));
            break;
        }

        for (i = 0; i < n; i++) {
            c = evs[i].data.ptr;

            if (c == NULL) {
                handle_accept(g_listen_fd, epfd);
                continue;
            }

            if (evs[i].events & (EPOLLERR | EPOLLHUP)) {
                client_free(c, epfd);
                continue;
            }

            if (handle_read(c) < 0)
                client_free(c, epfd);
        }
    }

fail:
    for (i = 0; i < MAX_CLIENTS; i++)
        if (g_clients[i].fd >= 0) {
            close(g_clients[i].fd);
            g_clients[i].fd = -1;
        }

    if (g_listen_fd >= 0) { close(g_listen_fd); g_listen_fd = -1; }
    if (epfd >= 0)        close(epfd);

    return NULL;
}

int modbus_start(int port, int16_t *regs, int nregs, pthread_mutex_t *lock)
{
    if (regs == NULL || nregs <= 0)
        return -1;

    g_regs    = regs;
    g_nregs   = nregs;
    g_lock    = lock;
    g_running = 1;

    if (pthread_create(&g_tid, NULL, modbus_thread,
                       (void *)(intptr_t)port) != 0) {
        LOGE("Modbus 线程创建失败");
        g_running = 0;
        return -1;
    }

    return 0;
}

void modbus_stop(void)
{
    if (!g_running)
        return;

    g_running = 0;

    if (g_listen_fd >= 0)
        shutdown(g_listen_fd, SHUT_RDWR);

    pthread_join(g_tid, NULL);
}