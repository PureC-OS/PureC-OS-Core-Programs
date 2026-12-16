#include "../lib/common.h"
#include "libc/include/purec.h"
#include <dirent.h>
#include <sys/stat.h>

#define SECTOR 512u

static const char *conf_paths[] = {"limine.conf", "EFI/BOOT/limine.conf", "boot/limine/limine.conf"};
#define CONF_COUNT (sizeof(conf_paths) / sizeof(conf_paths[0]))

static uint64_t get64(const uint8_t *p)
{
    uint64_t v = 0;
    for (int i = 7; i >= 0; i--)
        v = (v << 8) | p[i];
    return v;
}

static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static bool all_zero(const uint8_t *p, int n)
{
    for (int i = 0; i < n; i++)
        if (p[i])
            return false;
    return true;
}

static void uuid_text(const uint8_t *g, char *out)
{
    static const char hex[] = "0123456789abcdef";
    int n = 0;
    for (int i = 0; i < 16; i++) {
        if (i == 4 || i == 6 || i == 8 || i == 10)
            out[n++] = '-';
        out[n++] = hex[g[i] >> 4];
        out[n++] = hex[g[i] & 15];
    }
    out[n] = '\0';
}

struct root {
    char disk[48];
    uint64_t lba;
    char name[56];
};

static const char *short_name(const char *name)
{
    return strncmp(name, "/dev/", 5) == 0 ? name + 5 : name;
}

static bool find_disk(const char *name, struct storage_device_info *out)
{
    struct storage_device_info list[16];
    int32_t n = pc_list_disks(list, 16);
    for (int32_t i = 0; i < n; i++)
        if (!strcmp(short_name(list[i].name), short_name(name))) {
            *out = list[i];
            return true;
        }
    return false;
}

static bool partition_lba(const char *disk, uint32_t number, uint64_t *first)
{
    static uint8_t sec[SECTOR], table[SECTOR];
    if (pc_disk_io(disk, 1, sec, 1, false) != 1 || memcmp(sec, "EFI PART", 8) != 0)
        return false;
    uint64_t entries = get64(sec + 72);
    uint32_t count = get32(sec + 80);
    if (get32(sec + 84) != 128 || number == 0 || number > count)
        return false;
    if (pc_disk_io(disk, entries + (number - 1) / 4, table, 1, false) != 1)
        return false;
    const uint8_t *e = table + ((number - 1) % 4) * 128;
    if (all_zero(e, 16))
        return false;
    *first = get64(e + 32);
    return true;
}

static bool partition_by_lba(const char *disk, uint64_t lba, uint32_t *number)
{
    static uint8_t sec[SECTOR], table[SECTOR];
    if (pc_disk_io(disk, 1, sec, 1, false) != 1 || memcmp(sec, "EFI PART", 8) != 0)
        return false;
    uint64_t entries = get64(sec + 72);
    uint32_t count = get32(sec + 80);
    if (get32(sec + 84) != 128 || count > 128)
        return false;
    for (uint32_t i = 0; i < count; i++) {
        if (i % 4 == 0 && pc_disk_io(disk, entries + i / 4, table, 1, false) != 1)
            return false;
        const uint8_t *e = table + (i % 4) * 128;
        if (!all_zero(e, 16) && get64(e + 32) == lba) {
            *number = i + 1;
            return true;
        }
    }
    return false;
}

static int resolve_root(const char *arg, struct root *r)
{
    struct storage_device_info info;
    if (arg) {
        const char *s = short_name(arg);
        size_t len = strlen(s), base = len;
        while (base && s[base - 1] >= '0' && s[base - 1] <= '9')
            base--;
        char diskname[48];
        if (base >= sizeof(diskname))
            return util_err("%s: bad device name", arg);
        memcpy(diskname, s, base);
        diskname[base] = '\0';
        if (base < len) {
            if (!find_disk(diskname, &info))
                return util_err("%s: no such disk", diskname);
            uint32_t number = (uint32_t)atoi(s + base);
            if (!partition_lba(info.name, number, &r->lba))
                return util_err("%s: no such partition", arg);
            snprintf(r->disk, sizeof(r->disk), "%s", info.name);
            snprintf(r->name, sizeof(r->name), "%s%u", info.name, number);
            return 0;
        }
        if (!find_disk(s, &info))
            return util_err("%s: no such disk", arg);
        snprintf(r->disk, sizeof(r->disk), "%s", info.name);
        snprintf(r->name, sizeof(r->name), "%s", info.name);
        r->lba = 0;
        return 0;
    }
    struct ext2_super_info sb;
    char dev[48];
    if (pc_ext2_super(&sb) < 0 || pc_get_root_device(dev, sizeof(dev)) < 0)
        return util_err("the running system is not on an ext2 disk; name the root partition with -r");
    if (!find_disk(dev, &info))
        return util_err("%s: no such disk", dev);
    snprintf(r->disk, sizeof(r->disk), "%s", info.name);
    r->lba = sb.partition_lba;
    uint32_t number;
    if (partition_by_lba(info.name, r->lba, &number))
        snprintf(r->name, sizeof(r->name), "%s%u", info.name, number);
    else
        snprintf(r->name, sizeof(r->name), "%s", info.name);
    return 0;
}

static int read_uuid(const struct root *r, uint8_t uuid[16])
{
    static uint8_t sec[SECTOR];
    if (pc_disk_io(r->disk, r->lba + 2, sec, 1, false) != 1)
        return (util_err("%s: cannot read the superblock", r->name), -1);
    if (sec[56] != 0x53 || sec[57] != 0xEF)
        return (util_err("%s: not an ext2 file system", r->name), -1);
    if (get32(sec + 76) < 1 || all_zero(sec + 104, 16))
        return 1;
    memcpy(uuid, sec + 104, 16);
    return 0;
}

static int assign_uuid(const struct root *r, uint8_t uuid[16])
{
    static uint8_t sec[SECTOR];
    if (pc_disk_io(r->disk, r->lba + 2, sec, 1, false) != 1)
        return util_err("%s: cannot read the superblock", r->name);
    if (pc_getrandom(uuid, 16) != 16)
        return util_err("no random numbers available");
    uuid[6] = (uint8_t)((uuid[6] & 0x0F) | 0x40);
    uuid[8] = (uint8_t)((uuid[8] & 0x3F) | 0x80);
    if (get32(sec + 76) < 1) {
        put32(sec + 76, 1);
        put32(sec + 84, 11);
    }
    memcpy(sec + 104, uuid, 16);
    if (pc_disk_io(r->disk, r->lba + 2, sec, 1, true) != 1)
        return util_err("%s: cannot write the superblock", r->name);
    return 0;
}

struct buf {
    char *p;
    size_t n, cap;
};

static int buf_grow(struct buf *b, size_t extra)
{
    if (b->n + extra + 1 <= b->cap)
        return 0;
    size_t cap = b->cap ? b->cap : 256;
    while (cap < b->n + extra + 1)
        cap *= 2;
    char *p = realloc(b->p, cap);
    if (!p)
        return util_err("out of memory");
    b->p = p;
    b->cap = cap;
    return 0;
}

static int buf_add(struct buf *b, const void *s, size_t n)
{
    if (buf_grow(b, n))
        return 1;
    if (n)
        memcpy(b->p + b->n, s, n);
    b->n += n;
    b->p[b->n] = '\0';
    return 0;
}

static int buf_addf(struct buf *b, const char *fmt, ...)
{
    char probe[1];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(probe, sizeof(probe), fmt, ap);
    va_end(ap);
    if (n < 0)
        return util_err("format error");
    if (buf_grow(b, (size_t)n))
        return 1;
    va_start(ap, fmt);
    vsnprintf(b->p + b->n, (size_t)n + 1, fmt, ap);
    va_end(ap);
    b->n += (size_t)n;
    return 0;
}

static int buf_pad(struct buf *b)
{
    while (b->n % 4)
        if (buf_add(b, "", 1))
            return 1;
    return 0;
}

static char *read_all(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return (util_perr(path), NULL);
    struct buf b = {0};
    char chunk[4096];
    size_t got;
    while ((got = fread(chunk, 1, sizeof(chunk), f)) > 0)
        if (buf_add(&b, chunk, got)) {
            fclose(f);
            free(b.p);
            return NULL;
        }
    fclose(f);
    if (!b.p && buf_grow(&b, 0))
        return NULL;
    if (b.p)
        b.p[b.n] = '\0';
    *len = b.n;
    return b.p;
}

static int rewrite(const char *text, size_t len, const char *uuid, struct buf *out)
{
    size_t count = 0;
    for (size_t i = 0; i < len; i++)
        if (text[i] == '\n')
            count++;
    if (len && text[len - 1] != '\n')
        count++;
    const char **lines = malloc((count + 1) * sizeof(*lines));
    size_t *lens = malloc((count + 1) * sizeof(*lens));
    if (!lines || !lens) {
        free(lines);
        free(lens);
        return util_err("out of memory");
    }
    size_t start = 0, c = 0, entries = 0;
    for (size_t i = 0; i <= len && c < count; i++) {
        if (i == len || text[i] == '\n') {
            lines[c] = text + start;
            lens[c] = i - start;
            if (lens[c] && lines[c][lens[c] - 1] == '\r')
                lens[c]--;
            if (lens[c] && lines[c][0] == '/')
                entries++;
            c++;
            start = i + 1;
        }
    }
    bool *has_cmdline = calloc(entries + 2, sizeof(bool));
    if (!has_cmdline) {
        free(lines);
        free(lens);
        return util_err("out of memory");
    }
    size_t entry = 0;
    for (size_t i = 0; i < count; i++) {
        if (lens[i] && lines[i][0] == '/') {
            entry++;
            continue;
        }
        size_t k = 0;
        while (k < lens[i] && (lines[i][k] == ' ' || lines[i][k] == '\t'))
            k++;
        if (entry > 0 && lens[i] - k >= 8 && !strncmp(lines[i] + k, "cmdline:", 8))
            has_cmdline[entry] = true;
    }
    char token[64];
    snprintf(token, sizeof(token), "root=UUID=%s", uuid);
    int rc = 0;
    entry = 0;
    for (size_t i = 0; i < count && !rc; i++) {
        size_t k = 0;
        while (k < lens[i] && (lines[i][k] == ' ' || lines[i][k] == '\t'))
            k++;
        if (lens[i] && lines[i][0] == '/') {
            entry++;
            rc = buf_add(out, lines[i], lens[i]) || buf_add(out, "\n", 1);
            if (!rc && !has_cmdline[entry])
                rc = buf_addf(out, "    cmdline: %s\n", token);
        } else if (entry > 0 && lens[i] - k >= 8 && !strncmp(lines[i] + k, "cmdline:", 8)) {
            char *rest = malloc(lens[i] + 1);
            if (!rest) {
                rc = util_err("out of memory");
                break;
            }
            const char *v = lines[i] + k + 8, *end = lines[i] + lens[i];
            while (v < end && *v == ' ')
                v++;
            size_t r = 0;
            while (v < end) {
                if ((size_t)(end - v) >= 10 && !strncmp(v, "root=UUID=", 10)) {
                    while (v < end && *v != ' ')
                        v++;
                    while (v < end && *v == ' ')
                        v++;
                    continue;
                }
                rest[r++] = *v++;
            }
            while (r && rest[r - 1] == ' ')
                r--;
            rest[r] = '\0';
            rc = buf_addf(out, "    cmdline: %s%s%s\n", rest, r ? " " : "", token);
            free(rest);
        } else {
            rc = buf_add(out, lines[i], lens[i]) || buf_add(out, "\n", 1);
        }
    }
    free(lines);
    free(lens);
    free(has_cmdline);
    return rc ? -1 : 0;
}

static int update_file(const char *path, const char *uuid, bool dry)
{
    if (!util_exists(path))
        return 1;
    size_t len;
    char *text = read_all(path, &len);
    if (!text)
        return -1;
    struct buf out = {0};
    int n = rewrite(text, len, uuid, &out);
    free(text);
    if (n < 0 || !out.p) {
        free(out.p);
        return (util_err("%s: cannot rewrite the configuration", path), -1);
    }
    if (dry) {
        printf("--- %s\n%s", path, out.p);
        free(out.p);
        return 0;
    }
    FILE *f = fopen(path, "w");
    if (!f) {
        free(out.p);
        return (util_perr(path), -1);
    }
    size_t w = fwrite(out.p, 1, out.n, f);
    bool ok = fclose(f) == 0 && w == out.n;
    free(out.p);
    if (!ok)
        return (util_err("%s: write failed", path), -1);
    printf("updated %s\n", path);
    return 0;
}

#define KERNEL_DIR "usr/lib/kernel"
#define FALLBACK_INITRD "initfb.cpi"
#define FALLBACK_VER "kernelfb.ver"
#define OLD_FALLBACK_VER "kernel-fallback.ver"

struct kconf {
    char *name;
    char *version;
    char *resolution;
    char *fallback_resolution;
    char *cmdline;
    int timeout;
};

static void kset(char **dst, const char *value)
{
    char *copy = strdup(value);
    if (!copy) {
        util_err("out of memory");
        exit(1);
    }
    free(*dst);
    *dst = copy;
}

static void trim(char *s)
{
    size_t n = strlen(s);
    while (n && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '\t'))
        s[--n] = '\0';
    size_t i = 0;
    while (s[i] == ' ' || s[i] == '\t')
        i++;
    if (i)
        memmove(s, s + i, strlen(s + i) + 1);
}

static void kconf_read(const char *path, struct kconf *k)
{
    memset(k, 0, sizeof(*k));
    kset(&k->name, "PureC OS");
    kset(&k->version, "");
    kset(&k->resolution, "1920x1080x32");
    kset(&k->fallback_resolution, "1280x800x32");
    kset(&k->cmdline, "");
    k->timeout = 10;
    FILE *f = fopen(path, "r");
    if (!f)
        return;
    char *line = NULL;
    size_t cap = 0;
    while (util_getline(&line, &cap, f) > 0) {
        trim(line);
        if (!line[0] || line[0] == '#')
            continue;
        char *eq = strchr(line, '=');
        if (!eq)
            continue;
        *eq = '\0';
        char *key = line, *value = eq + 1;
        trim(key);
        trim(value);
        if (!strcmp(key, "KERNEL_NAME"))
            kset(&k->name, value);
        else if (!strcmp(key, "KERNEL_VERSION"))
            kset(&k->version, value);
        else if (!strcmp(key, "KERNEL_RESOLUTION"))
            kset(&k->resolution, value);
        else if (!strcmp(key, "KERNEL_FALLBACK_RESOLUTION"))
            kset(&k->fallback_resolution, value);
        else if (!strcmp(key, "KERNEL_CMDLINE"))
            kset(&k->cmdline, value);
        else if (!strcmp(key, "KERNEL_TIMEOUT"))
            k->timeout = atoi(value);
    }
    free(line);
    fclose(f);
}

static int vercmp(const char *a, const char *b)
{
    while (*a || *b) {
        while (*a && (*a < '0' || *a > '9'))
            a++;
        while (*b && (*b < '0' || *b > '9'))
            b++;
        long x = 0, y = 0;
        while (*a >= '0' && *a <= '9')
            x = x * 10 + (*a++ - '0');
        while (*b >= '0' && *b <= '9')
            y = y * 10 + (*b++ - '0');
        if (x != y)
            return x < y ? -1 : 1;
    }
    return 0;
}

static bool newest_entry(const char *dir, const char *marker, char *out, size_t cap)
{
    DIR *d = opendir(dir);
    if (!d)
        return false;
    out[0] = '\0';
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.')
            continue;
        char sub[UTIL_PATH], probe[UTIL_PATH];
        util_join(sub, sizeof(sub), dir, e->d_name);
        if (marker) {
            util_join(probe, sizeof(probe), sub, marker);
            if (!util_exists(probe))
                continue;
        } else if (!util_is_dir(sub)) {
            continue;
        }
        if (!out[0] || vercmp(e->d_name, out) > 0)
            snprintf(out, cap, "%s", e->d_name);
    }
    closedir(d);
    return out[0] != '\0';
}

static int copy_file(const char *src, const char *dst)
{
    FILE *in = fopen(src, "rb");
    if (!in)
        return util_perr(src);
    FILE *out = fopen(dst, "wb");
    if (!out) {
        fclose(in);
        return util_perr(dst);
    }
    int rc = util_copy_stream(in, out);
    fclose(in);
    if (fclose(out) != 0 || rc)
        return util_err("%s: write failed", dst);
    return 0;
}

static bool same_file(const char *a, const char *b)
{
    struct stat sa, sb;
    if (stat(a, &sa) || stat(b, &sb) || sa.st_size != sb.st_size)
        return false;
    FILE *fa = fopen(a, "rb"), *fb = fopen(b, "rb");
    bool same = fa && fb;
    char *ba = malloc(65536), *bb = malloc(65536);
    if (!ba || !bb)
        same = false;
    while (same) {
        size_t na = fread(ba, 1, 65536, fa), nb = fread(bb, 1, 65536, fb);
        if (na != nb || memcmp(ba, bb, na))
            same = false;
        if (na < 65536)
            break;
    }
    free(ba);
    free(bb);
    if (fa)
        fclose(fa);
    if (fb)
        fclose(fb);
    return same;
}

static void read_line(const char *path, char *out, size_t cap)
{
    out[0] = '\0';
    FILE *f = fopen(path, "r");
    if (!f)
        return;
    if (!fgets(out, (int)cap, f))
        out[0] = '\0';
    fclose(f);
    trim(out);
}

static int write_line(const char *path, const char *text)
{
    FILE *f = fopen(path, "w");
    if (!f)
        return util_perr(path);
    fprintf(f, "%s\n", text);
    if (fclose(f) != 0)
        return util_err("%s: write failed", path);
    return 0;
}

static int mkdir_p(const char *path)
{
    char *copy = strdup(path);
    if (!copy)
        return util_err("out of memory");
    for (char *p = copy + 1; ; p++) {
        if (*p == '/' || *p == '\0') {
            char saved = *p;
            *p = '\0';
            if (!util_is_dir(copy) && mkdir(copy, 0755) != 0 && !util_is_dir(copy)) {
                util_perr(copy);
                free(copy);
                return 1;
            }
            *p = saved;
            if (!saved)
                break;
        }
    }
    free(copy);
    return 0;
}

static int install_modules(const char *mods, const char *target, bool dry)
{
    DIR *d = opendir(mods);
    if (!d)
        return 0;
    if (!dry && mkdir_p(target)) {
        closedir(d);
        return 1;
    }
    int installed = 0, kept = 0, failed = 0;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.')
            continue;
        char src[UTIL_PATH], dst[UTIL_PATH];
        util_join(src, sizeof(src), mods, e->d_name);
        util_join(dst, sizeof(dst), target, e->d_name);
        if (!util_exists(src))
            continue;
        if (same_file(src, dst)) {
            kept++;
            continue;
        }
        if (dry) {
            printf("would install %s -> %s\n", e->d_name, dst);
            installed++;
            continue;
        }
        unlink(dst);
        if (copy_file(src, dst)) {
            failed++;
            continue;
        }
        installed++;
    }
    closedir(d);
    printf("modules in %s: %d installed, %d unchanged\n", target, installed, kept);
    if (failed)
        return util_err("%d modules could not be installed into %s", failed, target);
    return 0;
}

static void fallback_ver_path(const char *bootdir, char *out, size_t cap)
{
    char old[UTIL_PATH];
    util_join(old, sizeof(old), bootdir, OLD_FALLBACK_VER);
    util_join(out, cap, bootdir, FALLBACK_VER);
    if (!util_exists(out) && util_exists(old))
        snprintf(out, cap, "%s", old);
}

static int install_kernel(const char *root, const char *boot, bool dry, struct kconf *k, char *previous, size_t pcap)
{
    char base[UTIL_PATH], version[64], dir[UTIL_PATH], path[UTIL_PATH];
    util_join(base, sizeof(base), root[0] ? root : "/", KERNEL_DIR);
    if (!newest_entry(base, "kernel.elf", version, sizeof(version)))
        return util_err("no kernel found in %s", base);
    util_join(dir, sizeof(dir), base, version);
    util_join(path, sizeof(path), dir, "kconfig");
    kconf_read(path, k);
    if (!k->version[0])
        kset(&k->version, version);

    char bootdir[UTIL_PATH], cur[UTIL_PATH], fb[UTIL_PATH], rel[UTIL_PATH], fbrel[UTIL_PATH], src[UTIL_PATH];
    util_join(bootdir, sizeof(bootdir), boot, "boot");
    util_join(cur, sizeof(cur), bootdir, "kernel.elf");
    util_join(fb, sizeof(fb), bootdir, "kernel-fallback.elf");
    util_join(rel, sizeof(rel), bootdir, "kernel.ver");
    fallback_ver_path(bootdir, fbrel, sizeof(fbrel));
    util_join(src, sizeof(src), dir, "kernel.elf");
    if (!util_is_dir(bootdir))
        return util_err("%s: no boot directory (is the boot partition mounted?)", bootdir);

    char current[64];
    read_line(rel, current, sizeof(current));
    if (util_exists(cur) && same_file(src, cur)) {
        printf("kernel %s is already installed\n", k->version);
    } else if (dry) {
        printf("would install kernel %s -> %s (previous kernel -> %s)\n", k->version, cur, fb);
        snprintf(previous, pcap, "%s", current);
    } else {
        if (util_exists(cur)) {
            char old_initrd[UTIL_PATH], fb_initrd[UTIL_PATH];
            util_join(old_initrd, sizeof(old_initrd), bootdir, "initramfs.cpio");
            util_join(fb_initrd, sizeof(fb_initrd), bootdir, FALLBACK_INITRD);
            unlink(fb);
            if (rename(cur, fb) != 0) {
                if (copy_file(cur, fb))
                    util_err("no fallback kernel could be kept; the previous kernel is replaced");
                else
                    unlink(cur);
            }
            if (util_exists(old_initrd) && copy_file(old_initrd, fb_initrd))
                util_err("the fallback kernel keeps no matching initramfs");
            write_line(fbrel, current[0] ? current : "unknown");
        }
        if (copy_file(src, cur)) {
            if (util_exists(fb) && rename(fb, cur) == 0)
                util_err("restored the previous kernel");
            return 1;
        }
        write_line(rel, k->version);
        printf("installed kernel %s -> %s\n", k->version, cur);
    }
    if (!previous[0]) {
        fallback_ver_path(bootdir, fbrel, sizeof(fbrel));
        read_line(fbrel, previous, pcap);
    }

    char mods[UTIL_PATH], lib[UTIL_PATH], target[UTIL_PATH];
    util_join(mods, sizeof(mods), dir, "modules");
    util_join(lib, sizeof(lib), root[0] ? root : "/", "lib/modules");
    util_join(target, sizeof(target), lib, k->version);
    if (install_modules(mods, target, dry))
        return 1;

    char seed[UTIL_PATH], etc[UTIL_PATH], conf[UTIL_PATH];
    util_join(seed, sizeof(seed), dir, "manifest.conf");
    util_join(etc, sizeof(etc), root[0] ? root : "/", "etc/kernel");
    util_join(conf, sizeof(conf), etc, "manifest.conf");
    if (util_exists(conf) || !util_exists(seed))
        return 0;
    if (dry) {
        printf("would create %s\n", conf);
        return 0;
    }
    if (mkdir_p(etc) || copy_file(seed, conf))
        return util_err("%s: cannot create the boot module list", conf);
    printf("created %s\n", conf);
    return 0;
}

static int cpio_entry(struct buf *b, uint32_t *ino, const char *name, uint32_t mode, const void *data, size_t size)
{
    size_t namesize = strlen(name) + 1;
    if (buf_addf(b, "070701%08X%08X%08X%08X%08X%08X%08X%08X%08X%08X%08X%08X%08X", (*ino)++, mode, 0u, 0u,
                 (mode & 040000u) ? 2u : 1u, 0u, (uint32_t)size, 0u, 0u, 0u, 0u, (uint32_t)namesize, 0u))
        return 1;
    if (buf_add(b, name, namesize) || buf_pad(b))
        return 1;
    if (size && buf_add(b, data, size))
        return 1;
    return buf_pad(b);
}

static int load_manifest(const char *path, struct buf *names)
{
    size_t len;
    char *text = read_all(path, &len);
    if (!text)
        return 1;
    int rc = 0;
    char *save = text;
    while (*save && !rc) {
        char *nl = strchr(save, '\n');
        if (nl)
            *nl = '\0';
        char *line = save;
        save = nl ? nl + 1 : save + strlen(save);
        char *hash = strchr(line, '#');
        if (hash)
            *hash = '\0';
        trim(line);
        if (!line[0])
            continue;
        if (strchr(line, '/') || strchr(line, ' ') || strchr(line, '\t')) {
            rc = util_err("%s: bad module name \"%s\"", path, line);
            break;
        }
        rc = buf_addf(names, "%s\n", line);
    }
    free(text);
    return rc;
}

static int generate_initramfs(const char *root, const char *boot, const char *version, const char *manifest, bool dry)
{
    char libdir[UTIL_PATH], moddir[UTIL_PATH], out[UTIL_PATH], conf[UTIL_PATH];
    const char *r = root[0] ? root : "/";
    if (manifest)
        snprintf(conf, sizeof(conf), "%s", manifest);
    else
        util_join(conf, sizeof(conf), r, "etc/kernel/manifest.conf");
    util_join(libdir, sizeof(libdir), r, "lib/modules");
    util_join(moddir, sizeof(moddir), libdir, version);
    char bootdir[UTIL_PATH];
    util_join(bootdir, sizeof(bootdir), boot, "boot");
    util_join(out, sizeof(out), bootdir, "initramfs.cpio");
    if (!util_is_dir(bootdir))
        return util_err("%s: no boot directory (is the boot partition mounted?)", bootdir);
    struct buf names = {0};
    if (load_manifest(conf, &names))
        return 1;
    if (!names.p || !names.n) {
        free(names.p);
        return util_err("%s: no boot modules are listed", conf);
    }
    struct buf cpio = {0};
    uint32_t ino = 1;
    char name[UTIL_PATH];
    int rc = 0;
    snprintf(name, sizeof(name), "lib/modules/%s", version);
    rc = cpio_entry(&cpio, &ino, "etc", 040755, NULL, 0) || cpio_entry(&cpio, &ino, "lib", 040755, NULL, 0) ||
         cpio_entry(&cpio, &ino, "lib/modules", 040755, NULL, 0) || cpio_entry(&cpio, &ino, name, 040755, NULL, 0) ||
         cpio_entry(&cpio, &ino, "etc/initramfs.modules", 0100644, names.p, names.n);
    int count = 0;
    char *save = names.p;
    while (!rc && *save) {
        char *nl = strchr(save, '\n');
        *nl = '\0';
        char file[UTIL_PATH], entry[UTIL_PATH];
        snprintf(entry, sizeof(entry), "%s.so", save);
        util_join(file, sizeof(file), moddir, entry);
        size_t size;
        char *data = util_exists(file) ? read_all(file, &size) : NULL;
        if (!data) {
            rc = util_err("boot module \"%s\" listed in %s is missing: %s", save, conf, file);
            break;
        }
        snprintf(entry, sizeof(entry), "lib/modules/%s/%s.so", version, save);
        rc = cpio_entry(&cpio, &ino, entry, 0100644, data, size);
        free(data);
        count++;
        save = nl + 1;
    }
    if (!rc)
        rc = cpio_entry(&cpio, &ino, "mnt", 040755, NULL, 0) || cpio_entry(&cpio, &ino, "sbin", 040755, NULL, 0);
    if (!rc) {
        char file[UTIL_PATH];
        util_join(file, sizeof(file), r, "sbin/emergency");
        size_t size;
        char *data = util_exists(file) ? read_all(file, &size) : NULL;
        if (data) {
            rc = cpio_entry(&cpio, &ino, "sbin/emergency", 0100755, data, size);
            free(data);
        } else {
            fprintf(stderr, "mkinitcpio: warning: %s is missing, the initramfs will have no emergency shell\n", file);
        }
    }
    if (!rc)
        rc = cpio_entry(&cpio, &ino, "TRAILER!!!", 0, NULL, 0);
    free(names.p);
    if (rc) {
        free(cpio.p);
        return 1;
    }
    if (dry) {
        printf("would generate %s (%d modules, %lu bytes)\n", out, count, (unsigned long)cpio.n);
        free(cpio.p);
        return 0;
    }
    FILE *f = fopen(out, "wb");
    if (!f) {
        free(cpio.p);
        return util_perr(out);
    }
    size_t w = fwrite(cpio.p, 1, cpio.n, f);
    bool ok = fclose(f) == 0 && w == cpio.n;
    free(cpio.p);
    if (!ok)
        return util_err("%s: write failed", out);
    printf("generated %s (%d modules for kernel %s)\n", out, count, version);
    return 0;
}

static bool installed_version(const char *root, const char *boot, const char *wanted, char *out, size_t cap)
{
    const char *r = root[0] ? root : "/";
    char lib[UTIL_PATH], probe[UTIL_PATH], bootdir[UTIL_PATH], rel[UTIL_PATH], base[UTIL_PATH], newest[64];
    util_join(lib, sizeof(lib), r, "lib/modules");
    if (wanted) {
        snprintf(out, cap, "%s", wanted);
        return true;
    }
    util_join(bootdir, sizeof(bootdir), boot, "boot");
    util_join(rel, sizeof(rel), bootdir, "kernel.ver");
    read_line(rel, out, cap);
    if (out[0]) {
        util_join(probe, sizeof(probe), lib, out);
        if (util_is_dir(probe))
            return true;
    }
    util_join(base, sizeof(base), r, KERNEL_DIR);
    if (newest_entry(base, "kernel.elf", newest, sizeof(newest))) {
        char kc[UTIL_PATH], dir[UTIL_PATH];
        struct kconf k;
        util_join(dir, sizeof(dir), base, newest);
        util_join(kc, sizeof(kc), dir, "kconfig");
        kconf_read(kc, &k);
        snprintf(out, cap, "%s", k.version[0] ? k.version : newest);
        util_join(probe, sizeof(probe), lib, out);
        if (util_is_dir(probe))
            return true;
    }
    return newest_entry(lib, NULL, out, cap);
}

static int write_limine(const char *boot, const struct kconf *k, const char *previous, bool dry)
{
    char fb[UTIL_PATH], fbinit[UTIL_PATH], bootdir[UTIL_PATH];
    util_join(bootdir, sizeof(bootdir), boot, "boot");
    util_join(fb, sizeof(fb), bootdir, "kernel-fallback.elf");
    util_join(fbinit, sizeof(fbinit), bootdir, FALLBACK_INITRD);
    bool has_fallback = util_exists(fb);
    const char *fb_initrd = util_exists(fbinit) ? FALLBACK_INITRD : "initramfs.cpio";
    struct buf t = {0};
    int rc = buf_addf(&t, "timeout: %d\nverbose: yes\n\n", k->timeout);
    rc = rc || buf_addf(&t,
                        "/%s %s\n    protocol: limine\n    resolution: %s\n    kernel_path: boot():/boot/kernel.elf\n",
                        k->name, k->version, k->resolution);
    if (has_fallback)
        rc = rc || buf_addf(&t, "    module_path: boot():/boot/kernel-fallback.elf\n");
    rc = rc || buf_addf(&t, "    module_path: boot():/EFI/BOOT/BOOTX64.EFI\n    module_path: boot():/boot/initramfs.cpio\n");
    if (k->cmdline[0])
        rc = rc || buf_addf(&t, "    cmdline: %s\n", k->cmdline);
    if (has_fallback) {
        rc = rc || buf_addf(&t,
                            "\n/%s%s%s (previous kernel)\n    protocol: limine\n    resolution: %s\n"
                            "    kernel_path: boot():/boot/kernel-fallback.elf\n"
                            "    module_path: boot():/EFI/BOOT/BOOTX64.EFI\n    module_path: boot():/boot/%s\n",
                            k->name, previous[0] ? " " : "", previous, k->fallback_resolution, fb_initrd);
        if (k->cmdline[0])
            rc = rc || buf_addf(&t, "    cmdline: %s\n", k->cmdline);
    }
    if (rc) {
        free(t.p);
        return 1;
    }
    int done = 0;
    for (size_t i = 0; i < CONF_COUNT; i++) {
        char path[UTIL_PATH];
        util_join(path, sizeof(path), boot, conf_paths[i]);
        if (i > 0 && !util_exists(path))
            continue;
        if (dry) {
            printf("--- %s\n%s", path, t.p);
            done++;
            continue;
        }
        FILE *f = fopen(path, "w");
        if (!f) {
            free(t.p);
            return util_perr(path);
        }
        size_t w = fwrite(t.p, 1, t.n, f);
        if (fclose(f) != 0 || w != t.n) {
            free(t.p);
            return util_err("%s: write failed", path);
        }
        printf("generated %s\n", path);
        done++;
    }
    free(t.p);
    return done ? 0 : util_err("cannot write limine.conf under %s", boot);
}

static const char *usage_text = "[-P | -g] [-k VERSION] [-c MANIFEST] [-r ROOT] [-b BOOTDIR] [-u] [-n]";

int main(int argc, char **argv)
{
    util_init(argc, argv);
    const char *root_arg = NULL;
    const char *boot = NULL;
    const char *manifest = NULL;
    const char *wanted = NULL;
    bool assign = false, dry = false, preset = false, generate = false;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--help")) {
            util_usage(usage_text);
            return 0;
        } else if (!strcmp(argv[i], "-r") && i + 1 < argc) {
            root_arg = argv[++i];
        } else if (!strcmp(argv[i], "-b") && i + 1 < argc) {
            boot = argv[++i];
        } else if (!strcmp(argv[i], "-c") && i + 1 < argc) {
            manifest = argv[++i];
        } else if (!strcmp(argv[i], "-k") && i + 1 < argc) {
            wanted = argv[++i];
        } else if (!strcmp(argv[i], "-u")) {
            assign = true;
        } else if (!strcmp(argv[i], "-n")) {
            dry = true;
        } else if (!strcmp(argv[i], "-P")) {
            preset = true;
        } else if (!strcmp(argv[i], "-g")) {
            generate = true;
        } else {
            return util_err("usage: mkinitcpio %s", usage_text);
        }
    }
    if (preset && generate)
        return util_err("-P and -g cannot be combined (-P already generates the initramfs)");
    const char *pkg_root = getenv("PKG_ROOT");
    if (!pkg_root || !strcmp(pkg_root, "/"))
        pkg_root = "";
    char boot_buf[UTIL_PATH];
    if (!boot) {
        util_join(boot_buf, sizeof(boot_buf), pkg_root[0] ? pkg_root : "/", "boot");
        boot = boot_buf;
    }
    if (preset) {
        struct kconf k;
        char previous[64] = "";
        if (install_kernel(pkg_root, boot, dry, &k, previous, sizeof(previous)))
            return 1;
        if (generate_initramfs(pkg_root, boot, k.version, manifest, dry))
            return 1;
        if (write_limine(boot, &k, previous, dry))
            return 1;
        if (pkg_root[0] && !root_arg) {
            util_err("installing into %s: run mkinitcpio -r ROOT there to set root=UUID", pkg_root);
            return 1;
        }
    } else if (generate) {
        char version[64];
        if (!installed_version(pkg_root, boot, wanted, version, sizeof(version)))
            return util_err("cannot tell the kernel version; name it with -k");
        if (generate_initramfs(pkg_root, boot, version, manifest, dry))
            return 1;
        if (!root_arg && !assign)
            return 0;
    }
    struct root r;
    if (resolve_root(root_arg, &r))
        return 1;
    uint8_t uuid[16];
    int rc = read_uuid(&r, uuid);
    if (rc < 0)
        return 1;
    if (rc == 1) {
        if (!assign)
            return util_err("%s has no UUID; run again with -u to assign one", r.name);
        if (dry)
            return util_err("%s has no UUID; -n cannot assign one", r.name);
        if (assign_uuid(&r, uuid))
            return 1;
        printf("assigned a new UUID to %s\n", r.name);
    }
    char text[40];
    uuid_text(uuid, text);
    printf("root %s UUID=%s\n", r.name, text);
    int done = 0;
    for (size_t i = 0; i < CONF_COUNT; i++) {
        char path[UTIL_PATH];
        util_join(path, sizeof(path), boot, conf_paths[i]);
        int s = update_file(path, text, dry);
        if (s == 0)
            done++;
        else if (s < 0 || s > 1)
            return 1;
    }
    if (!done)
        return util_err("no limine.conf found under %s (is the boot partition mounted?)", boot);
    return 0;
}
