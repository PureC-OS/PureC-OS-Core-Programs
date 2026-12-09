#include "include/hosted/errno.h"
#include "include/hosted/fcntl.h"
#include "include/hosted/pwd.h"
#include "include/hosted/stdio.h"
#include "include/hosted/stdlib.h"
#include "include/hosted/string.h"
#include "include/hosted/sys/resource.h"
#include "include/hosted/sys/stat.h"
#include "include/hosted/sys/time.h"
#include "include/hosted/time.h"
#include "include/hosted/utime.h"
#include "include/hosted/sys/utsname.h"
#include "include/hosted/sys/mount.h"
#include "include/purec/sysasm.h"
#include "include/hosted/sched.h"
#include "include/hosted/unistd.h"
#include "include/hosted/termios.h"
#include <stdbool.h>
#include "include/purec.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

static mode_t current_umask = 022;

mode_t umask(mode_t mask)
{
    mode_t previous = current_umask;
    current_umask = mask & 0777;
    return previous;
}

uid_t getuid(void) { return (uid_t)pc_getuid(); }
uid_t geteuid(void) { return (uid_t)pc_syscall(SYS_GETEUID, 0, 0, 0); }
gid_t getgid(void) { return (gid_t)pc_syscall(SYS_GETGID, 0, 0, 0); }
gid_t getegid(void) { return (gid_t)pc_syscall(SYS_GETEGID, 0, 0, 0); }

static int id_result(int64_t result)
{
    if (result < 0)
    {
        errno = EPERM;
        return -1;
    }
    return 0;
}

int setuid(uid_t uid) { return id_result(pc_syscall(SYS_SETUID, uid, 0, 0)); }
int setgid(gid_t gid) { return id_result(pc_syscall(SYS_SETGID, gid, 0, 0)); }
int seteuid(uid_t uid) { return setresuid((uid_t)-1, uid, (uid_t)-1); }
int setegid(gid_t gid) { return setresgid((gid_t)-1, gid, (gid_t)-1); }

int setresuid(uid_t ruid, uid_t euid, uid_t suid)
{
    return id_result(pc_syscall(SYS_SETRESUID, ruid, euid, suid));
}

int setresgid(gid_t rgid, gid_t egid, gid_t sgid)
{
    return id_result(pc_syscall(SYS_SETRESGID, rgid, egid, sgid));
}

int getresuid(uid_t *ruid, uid_t *euid, uid_t *suid)
{
    uint32_t value[3];
    if (id_result(pc_syscall(SYS_GETRESUID, (uint64_t)(uintptr_t)&value[0],
                             (uint64_t)(uintptr_t)&value[1],
                             (uint64_t)(uintptr_t)&value[2])) < 0)
        return -1;
    *ruid = value[0];
    *euid = value[1];
    *suid = value[2];
    return 0;
}

int getresgid(gid_t *rgid, gid_t *egid, gid_t *sgid)
{
    uint32_t value[3];
    if (id_result(pc_syscall(SYS_GETRESGID, (uint64_t)(uintptr_t)&value[0],
                             (uint64_t)(uintptr_t)&value[1],
                             (uint64_t)(uintptr_t)&value[2])) < 0)
        return -1;
    *rgid = value[0];
    *egid = value[1];
    *sgid = value[2];
    return 0;
}

pid_t vfork(void) { return fork(); }

int __purec_fs_errno(int32_t status, int fallback);

int chmod(const char *path, unsigned int mode)
{
    if (!path)
    {
        errno = EFAULT;
        return -1;
    }
    int32_t status = pc_chmod(path, mode & 07777);
    if (status < 0)
    {
        errno = __purec_fs_errno(status, ENOENT);
        return -1;
    }
    return 0;
}

int fchmod(int fd, unsigned int mode)
{
    (void)mode;
    if (fd < 0)
    {
        errno = EBADF;
        return -1;
    }
    return 0;
}

int getrusage(int who, struct rusage *usage)
{
    if (who != RUSAGE_SELF && who != RUSAGE_CHILDREN && who != RUSAGE_THREAD)
    {
        errno = EINVAL;
        return -1;
    }
    if (!usage)
    {
        errno = EFAULT;
        return -1;
    }
    memset(usage, 0, sizeof(*usage));
    return 0;
}

int fchown(int fd, uid_t owner, gid_t group)
{
    (void)owner;
    (void)group;
    if (fd < 0)
    {
        errno = EBADF;
        return -1;
    }
    return 0;
}

static int utimes_apply(const char *path, uint32_t atime, uint32_t mtime)
{
    if (!path)
    {
        errno = EFAULT;
        return -1;
    }
    int32_t result = pc_utimes(path, atime, mtime);
    if (result < 0)
    {
        errno = (int)-result;
        return -1;
    }
    return 0;
}

int utime(const char *path, const struct utimbuf *times)
{
    if (!times)
        return utimes_apply(path, 0xFFFFFFFFu, 0xFFFFFFFFu);
    return utimes_apply(path, (uint32_t)times->actime, (uint32_t)times->modtime);
}

int utimes(const char *path, const struct timeval times[2])
{
    if (!times)
        return utimes_apply(path, 0xFFFFFFFFu, 0xFFFFFFFFu);
    return utimes_apply(path, (uint32_t)times[0].tv_sec,
                        (uint32_t)times[1].tv_sec);
}

int utimensat(int dirfd, const char *path, const struct timespec times[2],
              int flags)
{
    (void)flags;
    if (!path || (path[0] != '/' && dirfd != AT_FDCWD))
    {
        errno = path ? ENOSYS : EFAULT;
        return -1;
    }
    if (!times || (times[0].tv_nsec == UTIME_NOW && times[1].tv_nsec == UTIME_NOW))
        return utimes_apply(path, 0xFFFFFFFFu, 0xFFFFFFFFu);
    struct stat info;
    bool need_stat = times[0].tv_nsec == UTIME_OMIT ||
                     times[1].tv_nsec == UTIME_OMIT ||
                     times[0].tv_nsec == UTIME_NOW ||
                     times[1].tv_nsec == UTIME_NOW;
    if (need_stat && stat(path, &info) < 0)
        return -1;
    uint32_t now = (uint32_t)time(0);
    uint32_t values[2];
    for (int i = 0; i < 2; i++)
    {
        if (times[i].tv_nsec == UTIME_OMIT)
            values[i] = (uint32_t)(i == 0 ? info.st_atime : info.st_mtime);
        else if (times[i].tv_nsec == UTIME_NOW)
            values[i] = now;
        else
            values[i] = (uint32_t)times[i].tv_sec;
    }
    return utimes_apply(path, values[0], values[1]);
}

int futimens(int fd, const struct timespec times[2])
{
    char path[512];
    int64_t status = pc_syscall(SYS_FD_PATH, (uint64_t)fd, (uint64_t)(uintptr_t)path, sizeof(path));
    if (status < 0)
    {
        errno = EBADF;
        return -1;
    }
    return utimensat(AT_FDCWD, path, times, 0);
}

int rmdir(const char *path)
{
    struct stat info;
    if (stat(path, &info) < 0)
        return -1;
    if (!S_ISDIR(info.st_mode))
    {
        errno = ENOTDIR;
        return -1;
    }
    if (unlink(path) < 0)
        return -1;
    return 0;
}

int setpgid(pid_t pid, pid_t group)
{
    (void)pid;
    (void)group;
    return 0;
}

pid_t getpgrp(void) { return getpid(); }

pid_t getpgid(pid_t pid) { return pid ? pid : getpid(); }

pid_t getsid(pid_t pid) { return pid ? pid : getpid(); }

pid_t setsid(void) { return getpid(); }

char *getpass(const char *prompt)
{
    static char buffer[256];
    int fd = open("/dev/tty", O_RDWR);
    bool own = fd >= 0;
    if (!own)
        fd = 0;
    if (prompt)
        write(own ? fd : 2, prompt, strlen(prompt));
    struct termios saved, quiet;
    bool raw = tcgetattr(fd, &saved) == 0;
    if (raw)
    {
        quiet = saved;
        quiet.c_lflag &= ~(tcflag_t)ECHO;
        tcsetattr(fd, TCSAFLUSH, &quiet);
    }
    size_t n = 0;
    char c;
    while (read(fd, &c, 1) == 1 && c != '\n' && c != '\r')
        if (n + 1 < sizeof(buffer))
            buffer[n++] = c;
    buffer[n] = 0;
    if (raw)
        tcsetattr(fd, TCSAFLUSH, &saved);
    write(own ? fd : 2, "\n", 1);
    if (own)
        close(fd);
    return buffer;
}

int setitimer(int which, const struct itimerval *value, struct itimerval *old)
{
    int64_t result = pc_syscall(SYS_SETITIMER, (uint64_t)(uint32_t)which,
                                (uint64_t)(uintptr_t)value,
                                (uint64_t)(uintptr_t)old);
    if (result < 0)
    {
        errno = (int)-result;
        return -1;
    }
    return 0;
}

int getitimer(int which, struct itimerval *value)
{
    int64_t result = pc_syscall(SYS_GETITIMER, (uint64_t)(uint32_t)which,
                                (uint64_t)(uintptr_t)value, 0);
    if (result < 0)
    {
        errno = (int)-result;
        return -1;
    }
    return 0;
}

useconds_t ualarm(useconds_t usecs, useconds_t interval)
{
    struct itimerval value;
    struct itimerval old;
    value.it_value.tv_sec = (time_t)(usecs / 1000000u);
    value.it_value.tv_usec = (suseconds_t)(usecs % 1000000u);
    value.it_interval.tv_sec = (time_t)(interval / 1000000u);
    value.it_interval.tv_usec = (suseconds_t)(interval % 1000000u);
    if (setitimer(ITIMER_REAL, &value, &old) < 0)
        return (useconds_t)-1;
    return (useconds_t)(old.it_value.tv_sec * 1000000L + old.it_value.tv_usec);
}

pid_t tcgetpgrp(int fd)
{
    (void)fd;
    errno = ENOTTY;
    return -1;
}

int tcsetpgrp(int fd, pid_t group)
{
    (void)fd;
    (void)group;
    errno = ENOTTY;
    return -1;
}

int getrlimit(int resource, struct rlimit *limit)
{
    if (!limit)
    {
        errno = EFAULT;
        return -1;
    }
    limit->rlim_cur = resource == RLIMIT_NOFILE ? 64 : RLIM_INFINITY;
    limit->rlim_max = limit->rlim_cur;
    return 0;
}

int setrlimit(int resource, const struct rlimit *limit)
{
    (void)resource;
    (void)limit;
    return 0;
}

int uname(struct utsname *name)
{
    if (!name)
    {
        errno = EFAULT;
        return -1;
    }
    int64_t result = pc_syscall(SYS_UNAME, (uint64_t)(uintptr_t)name, 0, 0);
    if (result < 0)
    {
        errno = (int)-result;
        return -1;
    }
    return 0;
}

static int uts_set(long number, const char *name, size_t length)
{
    if (!name && length)
    {
        errno = EFAULT;
        return -1;
    }
    int64_t result = pc_syscall((uint64_t)number, (uint64_t)(uintptr_t)name,
                                (uint64_t)length, 0);
    if (result < 0)
    {
        errno = (int)-result;
        return -1;
    }
    return 0;
}

int sethostname(const char *name, size_t length)
{
    return uts_set(SYS_SETHOSTNAME, name, length);
}

int setdomainname(const char *name, size_t length)
{
    return uts_set(SYS_SETDOMAINNAME, name, length);
}

int gethostname(char *name, size_t length)
{
    struct utsname uts;
    if (uname(&uts) != 0)
        return -1;
    size_t size = strlen(uts.nodename);
    if (size >= length)
    {
        errno = ENAMETOOLONG;
        return -1;
    }
    memcpy(name, uts.nodename, size + 1);
    return 0;
}

int getdomainname(char *name, size_t length)
{
    struct utsname uts;
    if (uname(&uts) != 0)
        return -1;
    size_t size = strlen(uts.domainname);
    if (size >= length)
    {
        errno = EINVAL;
        return -1;
    }
    memcpy(name, uts.domainname, size + 1);
    return 0;
}

int unshare(int flags)
{
    int64_t result = pc_syscall(SYS_UNSHARE, (uint64_t)(uint32_t)flags, 0, 0);
    if (result < 0)
    {
        errno = (int)-result;
        return -1;
    }
    return 0;
}

int setns(int fd, int nstype)
{
    int64_t result = pc_syscall(SYS_SETNS, (uint64_t)(int64_t)fd,
                                (uint64_t)(uint32_t)nstype, 0);
    if (result < 0)
    {
        errno = (int)-result;
        return -1;
    }
    return 0;
}

int mount(const char *source, const char *target, const char *filesystemtype,
          unsigned long mountflags, const void *data)
{
    int64_t result = __pc_syscall6(SYS_MOUNT, (uint64_t)(uintptr_t)source,
                                   (uint64_t)(uintptr_t)target,
                                   (uint64_t)(uintptr_t)filesystemtype,
                                   (uint64_t)mountflags,
                                   (uint64_t)(uintptr_t)data, 0);
    if (result < 0)
    {
        errno = (int)-result;
        return -1;
    }
    return 0;
}

int umount2(const char *target, int flags)
{
    int64_t result = pc_syscall(SYS_UMOUNT2, (uint64_t)(uintptr_t)target,
                                (uint64_t)(uint32_t)flags, 0);
    if (result < 0)
    {
        errno = (int)-result;
        return -1;
    }
    return 0;
}

int umount(const char *target)
{
    return umount2(target, 0);
}

int clone(int (*function)(void *), void *stack, int flags, void *argument, ...)
{
    (void)stack;
    if (!function)
    {
        errno = EINVAL;
        return -1;
    }
    int64_t result = pc_syscall(SYS_CLONE, (uint64_t)(uint32_t)flags, 0, 0);
    if (result < 0)
    {
        errno = (int)-result;
        return -1;
    }
    if (result == 0)
        _exit(function(argument));
    return (int)result;
}

static char passwd_name[64];
static char passwd_password[64];
static char passwd_gecos[128];
static char passwd_home[128];
static char passwd_shell[128];
static struct passwd passwd_entry;

static bool passwd_fill(char *line, const char *want_name, long want_uid)
{
    char *fields[7] = {0};
    int count = 0;
    char *cursor = line;
    fields[count++] = cursor;
    while (*cursor && count < 7)
    {
        if (*cursor == ':')
        {
            *cursor = '\0';
            fields[count++] = cursor + 1;
        }
        cursor++;
    }
    if (count < 7)
        return false;
    char *newline = strchr(fields[6], '\n');
    if (newline)
        *newline = '\0';
    long uid = strtol(fields[2], 0, 10);
    if (want_name ? strcmp(fields[0], want_name) != 0 : uid != want_uid)
        return false;
    strncpy(passwd_name, fields[0], sizeof(passwd_name) - 1);
    strncpy(passwd_password, fields[1], sizeof(passwd_password) - 1);
    strncpy(passwd_gecos, fields[4], sizeof(passwd_gecos) - 1);
    strncpy(passwd_home, fields[5], sizeof(passwd_home) - 1);
    strncpy(passwd_shell, fields[6], sizeof(passwd_shell) - 1);
    passwd_entry.pw_name = passwd_name;
    passwd_entry.pw_passwd = passwd_password;
    passwd_entry.pw_uid = (uid_t)uid;
    passwd_entry.pw_gid = (gid_t)strtol(fields[3], 0, 10);
    passwd_entry.pw_gecos = passwd_gecos;
    passwd_entry.pw_dir = passwd_home;
    passwd_entry.pw_shell = passwd_shell;
    return true;
}

static struct passwd *passwd_lookup(const char *name, long uid)
{
    FILE *file = fopen("/etc/passwd", "r");
    if (!file)
        return 0;
    char line[512];
    struct passwd *result = 0;
    while (fgets(line, sizeof(line), file))
    {
        if (passwd_fill(line, name, uid))
        {
            result = &passwd_entry;
            break;
        }
    }
    fclose(file);
    return result;
}

struct passwd *getpwnam(const char *name)
{
    if (!name)
        return 0;
    return passwd_lookup(name, 0);
}

struct passwd *getpwuid(uid_t uid) { return passwd_lookup(0, (long)uid); }

static void template_fill(char *tail, size_t count)
{
    static const char alphabet[] = "abcdefghijklmnopqrstuvwxyz0123456789";
    uint8_t random[16];
    pc_syscall(SYS_GETRANDOM, (uint64_t)(uintptr_t)random, count, 0);
    for (size_t i = 0; i < count; i++)
        tail[i] = alphabet[random[i] % (sizeof(alphabet) - 1)];
}

static char *template_tail(char *path, size_t *count)
{
    size_t length = strlen(path);
    if (length < 6 || strcmp(path + length - 6, "XXXXXX") != 0)
        return 0;
    *count = 6;
    return path + length - 6;
}

int mkstemp(char *path)
{
    size_t count;
    char *tail = path ? template_tail(path, &count) : 0;
    if (!tail)
    {
        errno = EINVAL;
        return -1;
    }
    for (int attempt = 0; attempt < 100; attempt++)
    {
        template_fill(tail, count);
        int fd = open(path, O_RDWR | O_CREAT | O_EXCL, 0600);
        if (fd >= 0)
            return fd;
        if (errno != EEXIST)
            return -1;
    }
    errno = EEXIST;
    return -1;
}

char *mktemp(char *path)
{
    size_t count;
    char *tail = path ? template_tail(path, &count) : 0;
    if (!tail)
    {
        errno = EINVAL;
        if (path)
            path[0] = '\0';
        return path;
    }
    for (int attempt = 0; attempt < 100; attempt++)
    {
        template_fill(tail, count);
        if (access(path, F_OK) != 0)
            return path;
    }
    path[0] = '\0';
    return path;
}

char *mkdtemp(char *path)
{
    size_t count;
    char *tail = path ? template_tail(path, &count) : 0;
    if (!tail)
    {
        errno = EINVAL;
        return 0;
    }
    for (int attempt = 0; attempt < 100; attempt++)
    {
        template_fill(tail, count);
        if (mkdir(path, 0700) == 0)
            return path;
        if (errno != EEXIST)
            return 0;
    }
    errno = EEXIST;
    return 0;
}

void *mempcpy(void *destination, const void *source, size_t count)
{
    memcpy(destination, source, count);
    return (char *)destination + count;
}

char *stpcpy(char *destination, const char *source)
{
    size_t length = strlen(source);
    memcpy(destination, source, length + 1);
    return destination + length;
}

char *strsep(char **cursor, const char *delimiters)
{
    char *start = *cursor;
    if (!start)
        return 0;
    char *end = start + strcspn(start, delimiters);
    if (*end)
    {
        *end = '\0';
        *cursor = end + 1;
    }
    else
    {
        *cursor = 0;
    }
    return start;
}

int vsprintf(char *buffer, const char *format, va_list arguments)
{
    return vsnprintf(buffer, (size_t)0x7FFFFFFF, format, arguments);
}

int vasprintf(char **result, const char *format, va_list arguments)
{
    va_list copy;
    va_copy(copy, arguments);
    int length = vsnprintf(0, 0, format, copy);
    va_end(copy);
    if (length < 0)
        return -1;
    char *text = (char *)malloc((size_t)length + 1);
    if (!text)
    {
        errno = ENOMEM;
        return -1;
    }
    vsnprintf(text, (size_t)length + 1, format, arguments);
    *result = text;
    return length;
}

int asprintf(char **result, const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    int length = vasprintf(result, format, arguments);
    va_end(arguments);
    return length;
}

size_t confstr(int name, char *buffer, size_t length)
{
    const char *value = "/usr/bin:/bin";
    if (name != _CS_PATH)
    {
        errno = EINVAL;
        return 0;
    }
    size_t needed = strlen(value) + 1;
    if (buffer && length)
    {
        size_t copy = needed < length ? needed : length - 1;
        memcpy(buffer, value, copy);
        buffer[copy] = '\0';
    }
    return needed;
}

char *getlogin(void)
{
    static char login[64];
    const char *user = getenv("USER");
    if (!user)
    {
        struct passwd *entry = getpwuid(getuid());
        user = entry ? entry->pw_name : 0;
    }
    if (!user)
        return 0;
    strncpy(login, user, sizeof(login) - 1);
    return login;
}

long long strtoll(const char *text, char **end, int base) { return (long long)strtol(text, end, base); }

int getloadavg(double loadavg[], int count)
{
    (void)loadavg;
    (void)count;
    return -1;
}

#include "include/hosted/sys/statvfs.h"

int statvfs(const char *path, struct statvfs *info)
{
    if (!path || !info)
    {
        errno = EINVAL;
        return -1;
    }
    struct ext2_super_info super;
    if (pc_ext2_super(&super) < 0 || !super.block_size)
    {
        struct memory_monitor_info m;
        if (!pc_memory_info(&m))
        {
            errno = ENOSYS;
            return -1;
        }
        memset(info, 0, sizeof(*info));
        info->f_bsize = 4096;
        info->f_frsize = 4096;
        info->f_blocks = m.total_bytes / 4096;
        info->f_bfree = m.total_bytes > m.used_bytes ? (m.total_bytes - m.used_bytes) / 4096 : 0;
        info->f_bavail = info->f_bfree;
        info->f_namemax = 255;
        return 0;
    }
    memset(info, 0, sizeof(*info));
    info->f_bsize = super.block_size;
    info->f_frsize = super.block_size;
    info->f_blocks = super.total_blocks;
    info->f_bfree = super.free_blocks;
    info->f_bavail = super.free_blocks;
    info->f_files = super.total_inodes;
    info->f_ffree = super.free_inodes;
    info->f_favail = super.free_inodes;
    info->f_fsid = super.magic;
    info->f_namemax = 255;
    return 0;
}

int fstatvfs(int fd, struct statvfs *info)
{
    (void)fd;
    (void)info;
    errno = ENOSYS;
    return -1;
}
