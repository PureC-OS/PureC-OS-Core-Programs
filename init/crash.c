#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <kernel/postmortem/bugcheck_codes.h>
#include <kernel/postmortem/pm_abi.h>
#include "crash.h"

#define CRASH_DIR "/var/crash"

static char *read_all(const char *path, size_t *length)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return NULL;
    size_t cap = 65536, len = 0;
    char *buf = malloc(cap);
    while (buf) {
        if (len == cap) {
            char *grown = realloc(buf, cap * 2);
            if (!grown) {
                free(buf);
                buf = NULL;
                break;
            }
            buf = grown;
            cap *= 2;
        }
        ssize_t n = read(fd, buf + len, cap - len);
        if (n <= 0)
            break;
        len += (size_t)n;
    }
    close(fd);
    *length = len;
    return buf;
}

static bool write_all(int fd, const void *data, size_t length)
{
    const char *p = data;
    while (length) {
        ssize_t n = write(fd, p, length);
        if (n <= 0)
            return false;
        p += n;
        length -= (size_t)n;
    }
    return true;
}

static bool save_file(const char *path, const void *data, size_t length)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0)
        return false;
    bool ok = write_all(fd, data, length);
    if (ok)
        fsync(fd);
    close(fd);
    return ok;
}

static bool root_is_live(void)
{
    size_t len = 0;
    char *text = read_all("/proc/rootfs", &len);
    bool live = text && len >= 11 && strstr(text, "status=live") != NULL;
    free(text);
    return live;
}

static const char *kind_name(uint32_t kind)
{
    switch (kind) {
    case PM_KIND_BUGCHECK: return "bugcheck";
    case PM_KIND_TRAP: return "trap";
    case PM_KIND_NESTED: return "nested";
    case PM_KIND_MANUAL: return "manual";
    default: return "unknown";
    }
}

static const char *cpu_state_name(uint32_t state)
{
    switch (state) {
    case PM_CPU_PANICKED: return "panicked";
    case PM_CPU_PARKED: return "parked";
    case PM_CPU_NO_RESPONSE: return "no response";
    default: return "absent";
    }
}

#define FIELD(s) (int)strnlen((s), sizeof(s)), (s)

static void write_info(FILE *out, const struct pm_info *pm, uint64_t size)
{
    fprintf(out, "STOP 0x%08x %s\n", (unsigned)pm->code, bugcheck_code_name(pm->code));
    fprintf(out, "Subsystem: %s\n", bugcheck_subsystem_name(pm->code));
    fprintf(out, "Kind: %s%s\n", kind_name(pm->kind), pm->nested ? " (nested)" : "");
    fprintf(out, "Message: %.*s\n", FIELD(pm->message));
    fprintf(out, "At: %.*s:%u %.*s()  CPU%u\n", FIELD(pm->file), (unsigned)pm->line, FIELD(pm->func),
            (unsigned)pm->cpu);
    fprintf(out, "Params: 0x%llx 0x%llx 0x%llx 0x%llx\n", (unsigned long long)pm->param[0],
            (unsigned long long)pm->param[1], (unsigned long long)pm->param[2], (unsigned long long)pm->param[3]);
    fprintf(out, "Kernel: %.*s build %.*s %.*s\n", FIELD(pm->kernel_version), FIELD(pm->build_uuid),
            FIELD(pm->build_time));
    fprintf(out, "Uptime at crash: %llu.%03llu s\n", (unsigned long long)(pm->time_ns / 1000000000ull),
            (unsigned long long)(pm->time_ns / 1000000ull % 1000ull));

    if (pm->arch != PM_ARCH_X86_64 || pm->cpu_stride < sizeof(struct pm_cpu))
        return;
    for (uint32_t i = 0; i < pm->cpu_count; i++) {
        uint64_t at = (uint64_t)offsetof(struct pm_info, cpus) + (uint64_t)i * pm->cpu_stride;
        if (at + sizeof(struct pm_cpu) > size)
            break;
        const struct pm_cpu *c = (const struct pm_cpu *)((const uint8_t *)pm + at);
        if (c->state == PM_CPU_ABSENT)
            continue;
        fprintf(out, "\nCPU%u (APIC %u): %s, pid %d tid %d%s\n", (unsigned)c->logical_id, (unsigned)c->apic_id,
                cpu_state_name(c->state), (int)c->pid, (int)c->tid,
                (c->flags & PM_REGS_USER_MODE) ? ", user mode" : "");
        if (!(c->flags & PM_REGS_VALID))
            continue;
        const struct pm_regs_x86_64 *r = &c->regs;
        fprintf(out, "  RIP=%016llx RSP=%016llx RBP=%016llx RFLAGS=%016llx\n", (unsigned long long)r->rip,
                (unsigned long long)r->rsp, (unsigned long long)r->rbp, (unsigned long long)r->rflags);
        fprintf(out, "  RAX=%016llx RBX=%016llx RCX=%016llx RDX=%016llx\n", (unsigned long long)r->rax,
                (unsigned long long)r->rbx, (unsigned long long)r->rcx, (unsigned long long)r->rdx);
        fprintf(out, "  RSI=%016llx RDI=%016llx R8 =%016llx R9 =%016llx\n", (unsigned long long)r->rsi,
                (unsigned long long)r->rdi, (unsigned long long)r->r8, (unsigned long long)r->r9);
        fprintf(out, "  CR2=%016llx CR3=%016llx vector=%lld error=%llx\n", (unsigned long long)r->cr2,
                (unsigned long long)r->cr3, (long long)(r->vector == PM_NO_VECTOR ? -1 : (long long)r->vector),
                (unsigned long long)r->error_code);
    }
}

static bool write_summary(const char *path, const struct pm_dump_header *dh)
{
    FILE *out = fopen(path, "w");
    if (!out)
        return false;
    fprintf(out, "PureC OS crash report #%llu (dump ABI %u, %llu bytes, %u records)\n\n",
            (unsigned long long)dh->sequence, (unsigned)dh->abi_version, (unsigned long long)dh->total_size,
            (unsigned)dh->record_count);
    uint64_t offset = 0;
    const struct pm_record *r;
    while ((r = pm_dump_record(dh, &offset)) != NULL) {
        const uint8_t *payload = (const uint8_t *)(r + 1);
        switch (r->type) {
        case PM_REC_INFO:
            if (r->size >= sizeof(struct pm_info))
                write_info(out, (const struct pm_info *)payload, r->size);
            break;
        case PM_REC_STACK:
            fprintf(out, "\n[stack of CPU%u: %llu bytes at %016llx, see .dump]\n", (unsigned)r->cpu,
                    (unsigned long long)r->size, (unsigned long long)r->addr);
            break;
        case PM_REC_MEMORY:
            fprintf(out, "\n[memory near CPU%u: %llu bytes at %016llx, see .dump]\n", (unsigned)r->cpu,
                    (unsigned long long)r->size, (unsigned long long)r->addr);
            break;
        case PM_REC_KLOG:
            fprintf(out, "\n--- kernel log before the crash ---\n");
            fwrite(payload, 1, (size_t)r->size, out);
            if (r->size && payload[r->size - 1] != '\n')
                fputc('\n', out);
            break;
        default:
            break;
        }
    }
    bool ok = fflush(out) == 0;
    fsync(fileno(out));
    fclose(out);
    return ok;
}

int crash_report_save(char **saved_path)
{
    *saved_path = NULL;
    size_t length = 0;
    char *data = read_all("/proc/crashdump", &length);
    if (!data)
        return 0;
    const struct pm_dump_header *dh = (const struct pm_dump_header *)data;
    if (length < sizeof(*dh) || dh->magic != PM_DUMP_MAGIC || dh->total_size > length ||
        dh->total_size < sizeof(*dh)) {
        free(data);
        return 0; /* пусто — паники не было */
    }

    mkdir("/var", 0755);
    mkdir(CRASH_DIR, 0700);

    char stamp[32] = "";
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    if (tm && tm->tm_year >= 120) /* часы ещё не поставлены — без даты в имени */
        strftime(stamp, sizeof(stamp), "-%Y%m%d-%H%M%S", tm);

    size_t cap = strlen(CRASH_DIR) + strlen(stamp) + 64;
    char *base = malloc(cap);
    char *path = malloc(cap + 8);
    if (!base || !path) {
        free(base);
        free(path);
        free(data);
        return -1;
    }
    snprintf(base, cap, "%s/crash-%llu%s", CRASH_DIR, (unsigned long long)dh->sequence, stamp);

    snprintf(path, cap + 8, "%s.dump", base);
    bool ok = save_file(path, data, (size_t)dh->total_size);
    snprintf(path, cap + 8, "%s.txt", base);
    ok = ok && write_summary(path, dh);

    if (ok && !root_is_live()) {
        int fd = open("/proc/crashdump", O_WRONLY);
        if (fd >= 0) {
            write_all(fd, "clear", 5);
            close(fd);
        }
    }
    free(data);
    free(base);
    if (!ok) {
        free(path);
        return -1;
    }
    *saved_path = path;
    return 1;
}
