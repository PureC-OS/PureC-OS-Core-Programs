#include "libc/include/purec.h"
#include "libc/include/purec/netd_proto.h"
#include <errno.h>
#include <poll.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <syslog.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>

#define DHCPC_PATH "/bin/dhcpc"
#define MAX_CHILDREN (NET_IF_MAX_COUNT + 4)

struct service {
    const char *slot;
    const char *path;
    const char *name;
    const char *banner;
    const char *give_up;
};

static const struct service services[] = {
    {"@resolved", "/bin/resolved", "resolved", " on 127.0.0.1:53",
     "programs fall back to direct DNS"},
    {"@ntpd", "/bin/ntpd", "ntpd", " on UDP 123", "clock stays on the RTC"},
};
#define SERVICE_COUNT (sizeof(services) / sizeof(services[0]))

struct child {
    char name[NET_IF_NAME_CAPACITY];
    pid_t pid;
    unsigned failures;
    time_t retry_at;
    time_t started_at;
    bool given_up;
};

static struct child children[MAX_CHILDREN];
static volatile sig_atomic_t stop;

static void on_term(int sig)
{
    (void)sig;
    stop = 1;
}

static struct child *slot_for(const char *name, bool create)
{
    for (int i = 0; i < MAX_CHILDREN; i++)
        if (children[i].name[0] && strcmp(children[i].name, name) == 0)
            return &children[i];
    if (!create)
        return 0;
    for (int i = 0; i < MAX_CHILDREN; i++)
        if (!children[i].name[0]) {
            memset(&children[i], 0, sizeof(children[i]));
            snprintf(children[i].name, sizeof(children[i].name), "%s", name);
            return &children[i];
        }
    return 0;
}

static void kernel_dhcp(const char *name, uint32_t op)
{
    struct net_if_config c;
    memset(&c, 0, sizeof(c));
    snprintf(c.name, sizeof(c.name), "%s", name);
    c.op = op;
    (void)pc_net_configure(&c);
}

static const struct service *service_of(const struct child *c)
{
    for (unsigned i = 0; i < SERVICE_COUNT; i++)
        if (strcmp(c->name, services[i].slot) == 0)
            return &services[i];
    return 0;
}

static const char *label(const struct child *c, char *out, size_t cap)
{
    const struct service *svc = service_of(c);
    if (svc)
        snprintf(out, cap, "%s", svc->name);
    else
        snprintf(out, cap, "dhcpc for %s", c->name);
    return out;
}

static void start(struct child *c)
{
    const struct service *svc = service_of(c);
    if (svc && access(svc->path, X_OK) != 0) {
        c->given_up = true;
        syslog(LOG_WARNING, "%s not installed, skipped\n", svc->path);
        return;
    }
    if (!svc)
        kernel_dhcp(c->name, NET_CFG_DHCP_STOP);
    c->started_at = time(0);
    pid_t pid = fork();
    if (pid == 0) {
        const char *path = svc ? svc->path : DHCPC_PATH;
        char *args[3] = {(char *)(svc ? svc->name : "dhcpc"), svc ? 0 : c->name, 0};
        execv(path, args);
        syslog(LOG_INFO, "cannot run %s: %s\n", path, strerror(errno));
        _exit(127);
    }
    char what[48];
    if (pid < 0) {
        syslog(LOG_INFO, "fork failed for %s\n", label(c, what, sizeof(what)));
        c->retry_at = time(0) + 5;
        return;
    }
    c->pid = pid;
    syslog(LOG_INFO, "started %s%s (pid %d)\n", label(c, what, sizeof(what)),
           svc ? svc->banner : "", (int)pid);
}

static void reap(void)
{
    int status;
    pid_t pid;
    while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
        for (int i = 0; i < MAX_CHILDREN; i++) {
            struct child *c = &children[i];
            if (c->pid != pid)
                continue;
            c->pid = 0;
            if (time(0) - c->started_at > 60)
                c->failures = 0;
            c->failures++;
            const struct service *svc = service_of(c);
            char what[48];
            label(c, what, sizeof(what));
            if (c->failures >= 3 && svc) {
                c->given_up = true;
                syslog(LOG_WARNING, "%s keeps failing, %s\n", what, svc->give_up);
                continue;
            }
            if (c->failures >= 3) {
                c->given_up = true;
                kernel_dhcp(c->name, NET_CFG_DHCP_START);
                syslog(LOG_INFO, "dhcpc for %s keeps failing, giving %s back to kernel DHCP\n",
                       c->name, c->name);
                continue;
            }
            unsigned delay = 2u << (c->failures < 5 ? c->failures : 5);
            if (delay > 60)
                delay = 60;
            c->retry_at = time(0) + delay;
            syslog(LOG_INFO, "%s exited (status %d), restart in %u s\n", what,
                   WIFEXITED(status) ? WEXITSTATUS(status) : -1, delay);
        }
    }
}

static void scan(void)
{
    struct net_if_info list[NET_IF_MAX_COUNT];
    int32_t n = pc_net_if_list(list, NET_IF_MAX_COUNT);
    time_t now = time(0);
    for (int32_t i = 0; i < n; i++) {
        if (strcmp(list[i].name, "lo") == 0)
            continue;
        struct child *c = slot_for(list[i].name, true);
        if (!c || c->pid || c->given_up || now < c->retry_at)
            continue;
        start(c);
    }
    for (unsigned i = 0; i < SERVICE_COUNT; i++) {
        struct child *r = slot_for(services[i].slot, true);
        if (r && !r->pid && !r->given_up && now >= r->retry_at)
            start(r);
    }
}


struct client {
    int fd;
    unsigned char *buf;
    size_t have;
    size_t cap;
};

static struct client *clients;
static size_t client_count;
static int listen_fd = -1;

static bool user_in_group(const char *group, uid_t uid, gid_t gid)
{
    FILE *f = fopen("/etc/group", "r");
    if (!f)
        return false;
    struct passwd *pw = getpwuid(uid);
    char *name = pw ? strdup(pw->pw_name) : 0;
    gid_t pgid = pw ? pw->pw_gid : gid;
    char *line = 0;
    size_t cap = 0;
    bool found = false;
    while (!found && getline(&line, &cap, f) > 0) {
        char *p = line;
        char *nl = strchr(p, '\n');
        if (nl)
            *nl = '\0';
        char *f1 = strchr(p, ':');
        if (!f1)
            continue;
        *f1++ = '\0';
        if (strcmp(p, group) != 0)
            continue;
        char *f2 = strchr(f1, ':');
        if (!f2)
            continue;
        f2++;
        char *f3 = strchr(f2, ':');
        if (!f3)
            continue;
        *f3++ = '\0';
        long g = strtol(f2, 0, 10);
        if ((gid_t)g == gid || (gid_t)g == pgid) {
            found = true;
            break;
        }
        char *m = f3;
        while (name && *m) {
            char *comma = strchr(m, ',');
            if (comma)
                *comma = '\0';
            if (strcmp(m, name) == 0) {
                found = true;
                break;
            }
            if (!comma)
                break;
            m = comma + 1;
        }
    }
    free(line);
    free(name);
    fclose(f);
    return found;
}

static bool may_control(uid_t uid, gid_t gid)
{
    return uid == 0 || user_in_group("netdev", uid, gid) || user_in_group("wheel", uid, gid);
}

static int send_reply(int fd, int32_t result, const void *payload, uint32_t length)
{
    size_t total = sizeof(struct netd_header) + length;
    unsigned char *out = malloc(total);
    if (!out)
        return -1;
    struct netd_header h = {NETD_MAGIC, 0, result, length};
    memcpy(out, &h, sizeof(h));
    if (length)
        memcpy(out + sizeof(h), payload, length);
    size_t done = 0;
    int rc = 0;
    while (done < total) {
        ssize_t n = write(fd, out + done, total - done);
        if (n <= 0) {
            rc = -1;
            break;
        }
        done += (size_t)n;
    }
    free(out);
    return rc;
}

static int serve(struct client *c, const struct netd_header *h, const unsigned char *payload)
{
    struct ucred cred;
    socklen_t cl = sizeof(cred);
    memset(&cred, 0, sizeof(cred));
    if (getsockopt(c->fd, SOL_SOCKET, SO_PEERCRED, &cred, &cl) < 0)
        return send_reply(c->fd, -KERR_PERM, 0, 0);
    bool control = false;
    if (h->op == NETD_OP_CONNECT || h->op == NETD_OP_DISCONNECT) {
        control = may_control(cred.uid, cred.gid);
        if (!control) {
            syslog(LOG_WARNING, "wifi request %u denied for uid %u\n", h->op, cred.uid);
            return send_reply(c->fd, -KERR_PERM, 0, 0);
        }
    }
    switch (h->op) {
    case NETD_OP_STATUS: {
        struct wifi_status_info st;
        memset(&st, 0, sizeof(st));
        if (!pc_wifi_status(&st))
            return send_reply(c->fd, -1, 0, 0);
        return send_reply(c->fd, 0, &st, sizeof(st));
    }
    case NETD_OP_SCAN:
        return send_reply(c->fd, pc_wifi_scan(), 0, 0);
    case NETD_OP_LIST: {
        uint32_t want = WIFI_SCAN_MAX;
        if (h->length == sizeof(uint32_t)) {
            memcpy(&want, payload, sizeof(want));
            if (want > WIFI_SCAN_MAX)
                want = WIFI_SCAN_MAX;
        }
        struct wifi_network_info *nets = calloc(want ? want : 1, sizeof(*nets));
        if (!nets)
            return send_reply(c->fd, -KERR_NOMEM, 0, 0);
        int32_t n = want ? pc_wifi_list(nets, want) : 0;
        int rc = send_reply(c->fd, n, nets, n > 0 ? (uint32_t)n * sizeof(*nets) : 0);
        free(nets);
        return rc;
    }
    case NETD_OP_CONNECT: {
        if (h->length != sizeof(struct wifi_connect_request))
            return send_reply(c->fd, -KERR_INVAL, 0, 0);
        struct wifi_connect_request req;
        memcpy(&req, payload, sizeof(req));
        req.ssid[sizeof(req.ssid) - 1] = '\0';
        req.password[sizeof(req.password) - 1] = '\0';
        int32_t r = pc_wifi_connect(req.ssid, req.password);
        memset(&req, 0, sizeof(req));
        return send_reply(c->fd, r, 0, 0);
    }
    case NETD_OP_DISCONNECT:
        return send_reply(c->fd, pc_wifi_disconnect(), 0, 0);
    case NETD_OP_IFLIST: {
        struct net_if_info *list = calloc(NET_IF_MAX_COUNT, sizeof(*list));
        if (!list)
            return send_reply(c->fd, -KERR_NOMEM, 0, 0);
        int32_t n = pc_net_if_list(list, NET_IF_MAX_COUNT);
        int rc = send_reply(c->fd, n, list, n > 0 ? (uint32_t)n * sizeof(*list) : 0);
        free(list);
        return rc;
    }
    }
    return send_reply(c->fd, -KERR_INVAL, 0, 0);
}

static void drop_client(size_t i)
{
    close(clients[i].fd);
    free(clients[i].buf);
    clients[i] = clients[--client_count];
}

static int open_service(void)
{
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", NETD_SOCKET_PATH);
    unlink(NETD_SOCKET_PATH);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0 || listen(fd, 8) < 0) {
        close(fd);
        return -1;
    }
    chmod(NETD_SOCKET_PATH, 0666);
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    return fd;
}

static void accept_client(void)
{
    int fd = accept(listen_fd, NULL, NULL);
    if (fd < 0)
        return;
    struct client *grown = realloc(clients, (client_count + 1) * sizeof(*clients));
    if (!grown) {
        close(fd);
        return;
    }
    clients = grown;
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    clients[client_count++] = (struct client){.fd = fd};
}

static void read_client(size_t i)
{
    struct client *c = &clients[i];
    if (c->have == c->cap) {
        size_t ncap = c->cap ? c->cap * 2 : 256;
        unsigned char *nb = realloc(c->buf, ncap);
        if (!nb) {
            drop_client(i);
            return;
        }
        c->buf = nb;
        c->cap = ncap;
    }
    ssize_t n = read(c->fd, c->buf + c->have, c->cap - c->have);
    if (n <= 0) {
        drop_client(i);
        return;
    }
    c->have += (size_t)n;
    if (c->have < sizeof(struct netd_header))
        return;
    struct netd_header h;
    memcpy(&h, c->buf, sizeof(h));
    if (h.magic != NETD_MAGIC || h.length > NETD_MAX_PAYLOAD) {
        drop_client(i);
        return;
    }
    if (c->have < sizeof(h) + h.length)
        return;
    int rc = serve(c, &h, c->buf + sizeof(h));
    memset(c->buf, 0, c->have);
    drop_client(i);
    (void)rc;
}

static void service_wait(int timeout_ms)
{
    if (listen_fd < 0) {
        sleep((unsigned)(timeout_ms / 1000));
        return;
    }
    struct pollfd *fds = malloc((client_count + 1) * sizeof(*fds));
    if (!fds) {
        sleep(1);
        return;
    }
    fds[0] = (struct pollfd){.fd = listen_fd, .events = POLLIN};
    for (size_t i = 0; i < client_count; i++)
        fds[i + 1] = (struct pollfd){.fd = clients[i].fd, .events = POLLIN};
    size_t before = client_count;
    int ready = poll(fds, (nfds_t)(before + 1), timeout_ms);
    if (ready > 0) {
        for (size_t i = before; i > 0; i--) {
            short ev = fds[i].revents;
            if (ev & (POLLIN | POLLHUP | POLLERR))
                read_client(i - 1);
        }
        if (fds[0].revents & POLLIN)
            accept_client();
    }
    free(fds);
}

int main(void)
{
    int null_fd = open("/dev/null", O_RDWR);
    if (null_fd >= 0) {
        dup2(null_fd, 0);
        dup2(null_fd, 1);
        dup2(null_fd, 2);
        if (null_fd > 2)
            close(null_fd);
    }
    signal(SIGTERM, on_term);
    signal(SIGINT, on_term);
    signal(SIGPIPE, SIG_IGN);
    syslog(LOG_INFO, "started (pid %d)\n", (int)getpid());
    listen_fd = open_service();
    if (listen_fd < 0)
        syslog(LOG_WARNING, "cannot listen on %s\n", NETD_SOCKET_PATH);
    while (!stop) {
        reap();
        scan();
        service_wait(2000);
    }
    for (int i = 0; i < MAX_CHILDREN; i++)
        if (children[i].pid)
            kill(children[i].pid, SIGTERM);
    for (int i = 0; i < 50; i++) {
        reap();
        sleep(0);
    }
    for (size_t i = client_count; i > 0; i--)
        drop_client(i - 1);
    free(clients);
    if (listen_fd >= 0) {
        close(listen_fd);
        unlink(NETD_SOCKET_PATH);
    }
    syslog(LOG_INFO, "stopped\n");
    return 0;
}
