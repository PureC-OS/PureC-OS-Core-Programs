#include "../lib/common.h"

#define PCI_SYSFS "/sys/bus/pci/devices"

struct pci_dev {
    char *slot;
    unsigned bus, dev, fn;
    unsigned vendor, device, class_code, revision;
};

struct name16 {
    unsigned id;
    const char *name;
};

struct class_name {
    unsigned base, sub;
    const char *name;
};

static const struct name16 vendors[] = {
    {0x1002, "AMD/ATI"}, {0x1022, "AMD"}, {0x1033, "NEC"}, {0x104c, "Texas Instruments"},
    {0x10de, "NVIDIA"}, {0x10ec, "Realtek"}, {0x1106, "VIA"}, {0x1179, "Toshiba"},
    {0x1180, "Ricoh"}, {0x11ab, "Marvell"}, {0x1217, "O2 Micro"}, {0x1234, "Bochs/QEMU"},
    {0x1344, "Micron"}, {0x144d, "Samsung"}, {0x14c3, "MediaTek"}, {0x14e4, "Broadcom"},
    {0x15ad, "VMware"}, {0x15b7, "Western Digital/SanDisk"}, {0x168c, "Qualcomm Atheros"},
    {0x17cb, "Qualcomm"}, {0x17aa, "Lenovo"}, {0x1912, "Renesas"}, {0x1987, "Phison"},
    {0x1aa9, "Red Hat (virtio)"}, {0x1af4, "Red Hat (virtio)"}, {0x1b21, "ASMedia"},
    {0x1b36, "Red Hat (QEMU)"}, {0x1b4b, "Marvell"}, {0x1c5c, "SK hynix"}, {0x1cc1, "ADATA"},
    {0x1d6a, "Aquantia"}, {0x1e0f, "KIOXIA"}, {0x1e4b, "MAXIO"}, {0x2646, "Kingston"},
    {0x80ee, "VirtualBox"}, {0x8086, "Intel"}, {0x9005, "Adaptec"},
};

static const struct class_name classes[] = {
    {0x00, 0x00, "Non-VGA unclassified device"}, {0x00, 0x01, "VGA compatible unclassified device"},
    {0x01, 0x00, "SCSI storage controller"}, {0x01, 0x01, "IDE interface"},
    {0x01, 0x02, "Floppy disk controller"}, {0x01, 0x04, "RAID bus controller"},
    {0x01, 0x05, "ATA controller"}, {0x01, 0x06, "SATA controller"},
    {0x01, 0x07, "Serial Attached SCSI controller"}, {0x01, 0x08, "Non-Volatile memory controller"},
    {0x01, 0xff, "Mass storage controller"},
    {0x02, 0x00, "Ethernet controller"}, {0x02, 0x80, "Network controller"},
    {0x03, 0x00, "VGA compatible controller"}, {0x03, 0x01, "XGA compatible controller"},
    {0x03, 0x02, "3D controller"}, {0x03, 0x80, "Display controller"},
    {0x04, 0x00, "Multimedia video controller"}, {0x04, 0x01, "Multimedia audio controller"},
    {0x04, 0x03, "Audio device"}, {0x04, 0x80, "Multimedia controller"},
    {0x05, 0x00, "RAM memory"}, {0x05, 0x01, "FLASH memory"}, {0x05, 0x80, "Memory controller"},
    {0x06, 0x00, "Host bridge"}, {0x06, 0x01, "ISA bridge"}, {0x06, 0x02, "EISA bridge"},
    {0x06, 0x04, "PCI bridge"}, {0x06, 0x07, "CardBus bridge"}, {0x06, 0x80, "Bridge"},
    {0x07, 0x00, "Serial controller"}, {0x07, 0x01, "Parallel controller"},
    {0x07, 0x03, "Modem"}, {0x07, 0x80, "Communication controller"},
    {0x08, 0x00, "PIC"}, {0x08, 0x01, "DMA controller"}, {0x08, 0x02, "Timer"},
    {0x08, 0x03, "RTC"}, {0x08, 0x05, "SD Host controller"}, {0x08, 0x06, "IOMMU"},
    {0x08, 0x80, "System peripheral"},
    {0x09, 0x00, "Keyboard controller"}, {0x09, 0x02, "Mouse controller"},
    {0x09, 0x80, "Input device controller"},
    {0x0b, 0x40, "Co-processor"},
    {0x0c, 0x00, "FireWire (IEEE 1394)"}, {0x0c, 0x03, "USB controller"},
    {0x0c, 0x05, "SMBus"}, {0x0c, 0x80, "Serial bus controller"},
    {0x0d, 0x11, "Bluetooth"}, {0x0d, 0x80, "Wireless controller"},
    {0x10, 0x80, "Encryption controller"},
    {0x11, 0x80, "Signal processing controller"},
    {0x12, 0x00, "Processing accelerators"},
    {0x13, 0x00, "Non-Essential Instrumentation"},
};

static const char *base_names[] = {
    "Unclassified device", "Mass storage controller", "Network controller",
    "Display controller", "Multimedia controller", "Memory controller", "Bridge",
    "Communication controller", "Generic system peripheral", "Input device controller",
    "Docking station", "Processor", "Serial bus controller", "Wireless controller",
    "Intelligent controller", "Satellite communications controller",
    "Encryption controller", "Signal processing controller", "Processing accelerators",
    "Non-Essential Instrumentation",
};

static const char *usb_kind(unsigned prog_if)
{
    switch (prog_if) {
    case 0x00: return " (UHCI)";
    case 0x10: return " (OHCI)";
    case 0x20: return " (EHCI)";
    case 0x30: return " (xHCI)";
    case 0x40: return " (USB4)";
    default: return "";
    }
}

static const char *vendor_name(unsigned id)
{
    for (size_t i = 0; i < sizeof(vendors) / sizeof(vendors[0]); i++)
        if (vendors[i].id == id)
            return vendors[i].name;
    return NULL;
}

static const char *class_text(unsigned class_code)
{
    unsigned base = class_code >> 16, sub = (class_code >> 8) & 0xff;
    for (size_t i = 0; i < sizeof(classes) / sizeof(classes[0]); i++)
        if (classes[i].base == base && classes[i].sub == sub)
            return classes[i].name;
    if (base < sizeof(base_names) / sizeof(base_names[0]))
        return base_names[base];
    return base == 0xff ? "Unassigned class" : "Unknown class";
}

static bool read_hex(const char *slot, const char *attr, unsigned *out)
{
    char path[UTIL_PATH];
    snprintf(path, sizeof(path), "%s/%s/%s", PCI_SYSFS, slot, attr);
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    char *line = NULL;
    size_t cap = 0;
    bool ok = getline(&line, &cap, f) > 0;
    fclose(f);
    if (ok) {
        char *end = NULL;
        unsigned long v = strtoul(line, &end, 16);
        ok = end != line;
        *out = (unsigned)v;
    }
    free(line);
    return ok;
}

static int by_slot(const void *a, const void *b)
{
    const struct pci_dev *x = a, *y = b;
    if (x->bus != y->bus) return x->bus < y->bus ? -1 : 1;
    if (x->dev != y->dev) return x->dev < y->dev ? -1 : 1;
    if (x->fn != y->fn) return x->fn < y->fn ? -1 : 1;
    return 0;
}

static bool parse_ids(const char *text, int *vendor, int *device)
{
    char *end = NULL;
    *vendor = -1;
    *device = -1;
    if (*text != ':') {
        *vendor = (int)strtoul(text, &end, 16);
        if (end == text) return false;
        text = end;
    }
    if (*text == '\0') return true;
    if (*text != ':') return false;
    text++;
    if (*text == '\0') return true;
    *device = (int)strtoul(text, &end, 16);
    return end != text && *end == '\0';
}

static bool parse_slot(const char *text, int *bus, int *dev, int *fn)
{
    char *end = NULL;
    *bus = *dev = *fn = -1;
    const char *colon = strchr(text, ':');
    if (colon) {
        if (colon != text) {
            *bus = (int)strtoul(text, &end, 16);
            if (end != colon) return false;
        }
        text = colon + 1;
    }
    if (*text && *text != '.') {
        *dev = (int)strtoul(text, &end, 16);
        if (end == text) return false;
        text = end;
    }
    if (*text == '.') {
        text++;
        *fn = (int)strtoul(text, &end, 16);
        if (end == text) return false;
        text = end;
    }
    return *text == '\0';
}

int main(int argc, char **argv)
{
    util_init(argc, argv);
    struct opts o;
    opts_begin(&o, argc, argv);
    bool numeric = false, both = false;
    int want_bus = -1, want_dev = -1, want_fn = -1, want_vendor = -1, want_device = -1;
    int c;
    while ((c = opts_next(&o, "ns:d:")) != -1) {
        switch (c) {
        case 'n': if (numeric) both = true; numeric = true; break;
        case 's':
            if (!parse_slot(o.arg, &want_bus, &want_dev, &want_fn)) {
                fprintf(stderr, "%s: bad slot '%s' (expected [bus]:[dev][.fn])\n", prog, o.arg);
                return 1;
            }
            break;
        case 'd':
            if (!parse_ids(o.arg, &want_vendor, &want_device)) {
                fprintf(stderr, "%s: bad id '%s' (expected [vendor]:[device])\n", prog, o.arg);
                return 1;
            }
            break;
        case 'L':
            if (opts_long(&o, "help")) {
                util_usage("[-n | -nn] [-s [bus]:[dev][.fn]] [-d [vendor]:[device]]");
                return 0;
            }
            return util_bad_option(&o, c);
        default: return util_bad_option(&o, c);
        }
    }
    if (both)
        numeric = false;

    DIR *dir = opendir(PCI_SYSFS);
    if (!dir) {
        fprintf(stderr, "%s: cannot open %s: %s (is sysfs mounted on /sys?)\n", prog, PCI_SYSFS,
                strerror(errno));
        return 1;
    }
    struct pci_dev *list = NULL;
    size_t count = 0, cap = 0;
    struct dirent *e;
    while ((e = readdir(dir)) != NULL) {
        unsigned seg, b, d, f;
        if (sscanf(e->d_name, "%x:%x:%x.%x", &seg, &b, &d, &f) != 4 &&
            sscanf(e->d_name, "%x:%x.%x", &b, &d, &f) != 3)
            continue;
        struct pci_dev p = {0};
        p.bus = b; p.dev = d; p.fn = f;
        if (!read_hex(e->d_name, "vendor", &p.vendor) || !read_hex(e->d_name, "device", &p.device))
            continue;
        read_hex(e->d_name, "class", &p.class_code);
        read_hex(e->d_name, "revision", &p.revision);
        if (count == cap) {
            cap = cap ? cap * 2 : 32;
            struct pci_dev *grown = realloc(list, cap * sizeof(*list));
            if (!grown) {
                closedir(dir);
                return util_perr("realloc");
            }
            list = grown;
        }
        list[count++] = p;
    }
    closedir(dir);
    qsort(list, count, sizeof(*list), by_slot);

    size_t shown = 0;
    for (size_t i = 0; i < count; i++) {
        struct pci_dev *p = &list[i];
        if ((want_bus >= 0 && (unsigned)want_bus != p->bus) ||
            (want_dev >= 0 && (unsigned)want_dev != p->dev) ||
            (want_fn >= 0 && (unsigned)want_fn != p->fn) ||
            (want_vendor >= 0 && (unsigned)want_vendor != p->vendor) ||
            (want_device >= 0 && (unsigned)want_device != p->device))
            continue;
        shown++;
        unsigned cls = p->class_code >> 8;
        printf("%02x:%02x.%x ", p->bus, p->dev, p->fn);
        if (numeric) {
            printf("%04x: %04x:%04x", cls, p->vendor, p->device);
        } else {
            const char *vn = vendor_name(p->vendor);
            const char *extra = (cls == 0x0c03) ? usb_kind(p->class_code & 0xff) : "";
            printf("%s%s", class_text(p->class_code), extra);
            if (both)
                printf(" [%04x]", cls);
            printf(": %s", vn ? vn : "Unknown vendor");
            printf(both ? " [%04x:%04x]" : " device %04x:%04x", p->vendor, p->device);
        }
        if (p->revision)
            printf(" (rev %02x)", p->revision);
        putchar('\n');
    }
    free(list);
    return shown ? 0 : 2;
}
