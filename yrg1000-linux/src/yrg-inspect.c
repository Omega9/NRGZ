#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <getopt.h>

#define MAX_IF 32
#define MAX_EP 8

struct ep {
    int addr;
    int attr;
    int maxpacket;
};

struct iface {
    int num;
    int alt;
    int cls;
    int sub;
    int proto;
    int neps;
    struct ep eps[MAX_EP];
};

static struct iface ifs[MAX_IF];
static int nif;

static int dev_class, dev_sub, dev_proto;
static int id_vendor = -1, id_product = -1;
static int ncfg;
static int cur_cfg;

static char *src_name = NULL;

static int parse_field(const char *line, const char *key)
{
    const char *p = line;
    size_t kl = strlen(key);
    char *end = NULL;
    long v;

    while (*p == ' ' || *p == '\t')
        p++;
    if (strncmp(p, key, kl) != 0)
        return -1;
    p += kl;
    if (*p != ' ' && *p != '\t' && *p != '\0')
        return -1;
    while (*p == ' ' || *p == '\t')
        p++;
    v = strtol(p, &end, 0);
    if (end == p)
        return -1;
    return (int)v;
}

static int is_marker(const char *line, const char *marker)
{
    const char *p = line;
    size_t ml = strlen(marker);

    while (*p == ' ' || *p == '\t')
        p++;
    if (strncmp(p, marker, ml) != 0)
        return 0;
    p += ml;
    while (*p == ' ' || *p == '\t')
        p++;
    return *p == '\0';
}

static int ends_with_descriptor(const char *line)
{
    size_t n = strlen(line);
    static const char suffix[] = "Descriptor:";

    while (n > 0 && (line[n - 1] == ' ' || line[n - 1] == '\t'))
        n--;
    if (n < sizeof(suffix) - 1)
        return 0;
    return strncmp(line + n - (sizeof(suffix) - 1), suffix, sizeof(suffix) - 1) == 0;
}

static void iface_begin(struct iface *cur, int *have)
{
    memset(cur, 0, sizeof(*cur));
    cur->num = -1;
    cur->alt = 0;
    *have = 1;
}

static void iface_commit(struct iface *cur, int *have)
{
    if (!*have)
        return;
    if (nif < MAX_IF)
        ifs[nif++] = *cur;
    *have = 0;
}

static void ep_begin(struct ep *cur, int *have)
{
    memset(cur, 0, sizeof(*cur));
    cur->addr = -1;
    *have = 1;
}

static void ep_commit(struct iface *ifc, struct ep *cur, int *have)
{
    if (!*have)
        return;
    if (ifc->neps < MAX_EP)
        ifc->eps[ifc->neps++] = *cur;
    *have = 0;
}

static int parse(FILE *f)
{
    char *line = NULL;
    size_t cap = 0;
    ssize_t len;
    struct iface cur_if;
    struct ep cur_ep;
    int have_if = 0, have_ep = 0;
    int v;

    while ((len = getline(&line, &cap, f)) != -1) {
        size_t n = (size_t)len;

        while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r'))
            line[--n] = '\0';

        if (is_marker(line, "Configuration Descriptor:")) {
            ep_commit(&cur_if, &cur_ep, &have_ep);
            iface_commit(&cur_if, &have_if);
            ncfg++;
            cur_cfg = ncfg;
            continue;
        }

        if (is_marker(line, "Interface Descriptor:")) {
            ep_commit(&cur_if, &cur_ep, &have_ep);
            iface_commit(&cur_if, &have_if);
            iface_begin(&cur_if, &have_if);
            continue;
        }

        if (is_marker(line, "Endpoint Descriptor:")) {
            ep_commit(&cur_if, &cur_ep, &have_ep);
            ep_begin(&cur_ep, &have_ep);
            continue;
        }

        if (ends_with_descriptor(line)) {
            ep_commit(&cur_if, &cur_ep, &have_ep);
            continue;
        }

        if (*line != ' ' && *line != '\t') {
            ep_commit(&cur_if, &cur_ep, &have_ep);
            iface_commit(&cur_if, &have_if);
        }

        if ((v = parse_field(line, "idVendor")) >= 0) {
            if (id_vendor < 0)
                id_vendor = v;
            continue;
        }
        if ((v = parse_field(line, "idProduct")) >= 0) {
            if (id_product < 0)
                id_product = v;
            continue;
        }
        if ((v = parse_field(line, "bDeviceClass")) >= 0 && !have_if && dev_class == 0) {
            dev_class = v;
            continue;
        }
        if ((v = parse_field(line, "bDeviceSubClass")) >= 0 && !have_if) {
            dev_sub = v;
            continue;
        }
        if ((v = parse_field(line, "bDeviceProtocol")) >= 0 && !have_if) {
            dev_proto = v;
            continue;
        }

        if (!have_if)
            continue;

        if ((v = parse_field(line, "bInterfaceNumber")) >= 0) {
            cur_if.num = v;
            continue;
        }
        if ((v = parse_field(line, "bAlternateSetting")) >= 0) {
            cur_if.alt = v;
            continue;
        }
        if ((v = parse_field(line, "bInterfaceClass")) >= 0) {
            cur_if.cls = v;
            continue;
        }
        if ((v = parse_field(line, "bInterfaceSubClass")) >= 0) {
            cur_if.sub = v;
            continue;
        }
        if ((v = parse_field(line, "bInterfaceProtocol")) >= 0) {
            cur_if.proto = v;
            continue;
        }

        if (!have_ep)
            continue;

        if ((v = parse_field(line, "bEndpointAddress")) >= 0) {
            cur_ep.addr = v;
            continue;
        }
        if ((v = parse_field(line, "bmAttributes")) >= 0) {
            cur_ep.attr = v;
            continue;
        }
        if ((v = parse_field(line, "wMaxPacketSize")) >= 0) {
            cur_ep.maxpacket = v & 0x7ff;
            continue;
        }
    }

    ep_commit(&cur_if, &cur_ep, &have_ep);
    iface_commit(&cur_if, &have_if);
    free(line);
    return 0;
}

static int is_midi(const struct iface *i)
{
    return i->cls == 1 && i->sub == 3;
}

static int is_vendor(const struct iface *i)
{
    return i->cls == 255;
}

static int is_storage(const struct iface *i)
{
    return i->cls == 8;
}

static int iface_has_bulk(const struct iface *i)
{
    int k;
    for (k = 0; k < i->neps; k++)
        if ((i->eps[k].attr & 3) == 2)
            return 1;
    return 0;
}

static const char *iface_role(const struct iface *i)
{
    switch (i->cls) {
    case 0:
        return "class defined at device level";
    case 1:
        if (i->sub == 1)
            return "AudioControl";
        if (i->sub == 2)
            return "AudioStreaming";
        if (i->sub == 3)
            return "MIDIStreaming";
        return "Audio (unknown subclass)";
    case 3:
        return "HID";
    case 8:
        return "MassStorage";
    case 255:
        return "VendorSpecific";
    default:
        return "other";
    }
}

static const char *ep_kind(int attr)
{
    switch (attr & 3) {
    case 0:
        return "control";
    case 1:
        return "isochronous";
    case 2:
        return "bulk";
    case 3:
        return "interrupt";
    default:
        return "?";
    }
}

int main(int argc, char **argv)
{
    static struct option opts[] = {
        {"json", no_argument, 0, 'j'},
        {"help", no_argument, 0, 'h'},
        {0, 0, 0, 0}
    };
    int json = 0, c, k, m;
    FILE *f;
    int has_midi = 0, has_vendor = 0, has_storage = 0, midi_all_bulk = 1;
    int midi_count = 0;
    int verdict;

    while ((c = getopt_long(argc, argv, "jh", opts, NULL)) != -1) {
        switch (c) {
        case 'j':
            json = 1;
            break;
        case 'h':
            printf("usage: yrg-inspect [--json] DUMP|- \n");
            return 0;
        default:
            fprintf(stderr, "usage: yrg-inspect [--json] DUMP|-\n");
            return 1;
        }
    }

    if (optind >= argc) {
        fprintf(stderr, "usage: yrg-inspect [--json] DUMP|-\n");
        return 1;
    }

    src_name = argv[optind];
    if (strcmp(src_name, "-") == 0) {
        f = stdin;
        src_name = "stdin";
    } else {
        f = fopen(src_name, "r");
        if (!f) {
            perror(src_name);
            return 3;
        }
    }

    parse(f);
    if (f != stdin)
        fclose(f);

    for (k = 0; k < nif; k++) {
        if (is_midi(&ifs[k])) {
            has_midi = 1;
            midi_count++;
            if (!iface_has_bulk(&ifs[k]))
                midi_all_bulk = 0;
        }
        if (is_vendor(&ifs[k]))
            has_vendor = 1;
        if (is_storage(&ifs[k]))
            has_storage = 1;
    }

    if (has_vendor)
        verdict = 2;
    else if (has_midi && midi_all_bulk)
        verdict = 0;
    else if (has_midi)
        verdict = 4;
    else
        verdict = 3;

    if (json) {
        printf("{\n");
        printf("  \"source\": \"%s\",\n", src_name);
        if (id_vendor >= 0 && id_product >= 0)
            printf("  \"id\": \"%04x:%04x\",\n", id_vendor, id_product);
        else
            printf("  \"id\": null,\n");
        printf("  \"device_class\": [%d, %d, %d],\n", dev_class, dev_sub, dev_proto);
        printf("  \"interfaces\": [\n");
        for (k = 0; k < nif; k++) {
            printf("    {\"number\": %d, \"alt\": %d, \"class\": %d, \"subclass\": %d,"
                   " \"protocol\": %d, \"role\": \"%s\", \"endpoints\": [",
                   ifs[k].num, ifs[k].alt, ifs[k].cls, ifs[k].sub, ifs[k].proto,
                   iface_role(&ifs[k]));
            for (m = 0; m < ifs[k].neps; m++)
                printf("%s{\"address\": %d, \"type\": \"%s\", \"max_packet\": %d}",
                       m ? ", " : "", ifs[k].eps[m].addr,
                       ep_kind(ifs[k].eps[m].attr), ifs[k].eps[m].maxpacket);
            printf("]}%s\n", k + 1 < nif ? "," : "");
        }
        printf("  ],\n");
        printf("  \"verdict\": %d\n", verdict);
        printf("}\n");
        return verdict;
    }

    printf("YRG descriptor report\n");
    printf("  source: %s\n", src_name);
    if (id_vendor >= 0 && id_product >= 0)
        printf("  usb id: %04x:%04x\n", id_vendor, id_product);
    else
        printf("  usb id: not found in dump\n");
    printf("  device class: %d/%d/%d\n", dev_class, dev_sub, dev_proto);
    printf("  configurations: %d\n", ncfg ? ncfg : 1);
    printf("  interfaces: %d\n", nif);

    for (k = 0; k < nif; k++) {
        printf("    #%d alt %d  class %d sub %d proto %d  %s  (endpoints %d)\n",
               ifs[k].num, ifs[k].alt, ifs[k].cls, ifs[k].sub, ifs[k].proto,
               iface_role(&ifs[k]), ifs[k].neps);
        for (m = 0; m < ifs[k].neps; m++)
            printf("        ep 0x%02x %s  %-12s maxpacket %d\n",
                   ifs[k].eps[m].addr,
                   (ifs[k].eps[m].addr & 0x80) ? "IN " : "OUT",
                   ep_kind(ifs[k].eps[m].attr), ifs[k].eps[m].maxpacket);
    }

    printf("\n");

    if (verdict == 0) {
        printf("verdict: CLASS-COMPLIANT MIDI (%d interface%s)\n",
               midi_count, midi_count == 1 ? "" : "s");
        printf("  standard Audio/MIDIStreaming over bulk endpoints.\n");
        printf("  The in-kernel snd-usb-audio driver already handles this device.\n");
        printf("  No custom driver or kernel patch is required.\n");
        printf("  Next: install the udev rule for a stable device name and use\n");
        printf("  the ALSA sequencer (aconnect) as usual.\n");
    } else if (verdict == 2) {
        printf("verdict: VENDOR-SPECIFIC INTERFACE PRESENT\n");
        printf("  A class-compliant MIDI interface may still exist and work, but the\n");
        printf("  vendor interface carries functions the kernel does not implement.\n");
        printf("  This is the only case that justifies a userspace layer.\n");
        printf("  Capture a raw descriptor dump and document the vendor requests\n");
        printf("  observed on the bus before writing any code.\n");
    } else if (verdict == 4) {
        printf("verdict: MIDIStreaming WITHOUT BULK ENDPOINTS\n");
        printf("  Non-standard transport for the MIDI class. This is a quirk\n");
        printf("  candidate for snd-usb-audio, not a userspace task.\n");
        printf("  Do not patch anything until the dump is confirmed on real hardware.\n");
    } else {
        printf("verdict: NO MIDI INTERFACE FOUND\n");
        printf("  The dump contains no Audio/MIDIStreaming interface.\n");
        if (has_storage)
            printf("  A MassStorage interface is present: the device may be in\n"
                   "  firmware-update mode rather than MIDI mode.\n");
        printf("  Check the device mode switch, the cable, and whether the dump was taken\n");
        printf("  while the device was enumerated.\n");
    }

    return verdict;
}
