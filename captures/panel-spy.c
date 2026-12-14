#define _GNU_SOURCE
#include <alsa/asoundlib.h>
#include <dlfcn.h>
#include <stdio.h>

static int (*real_out)(snd_seq_t *, snd_seq_event_t *) = NULL;
static int (*real_direct)(snd_seq_t *, snd_seq_event_t *) = NULL;
static FILE *lf = NULL;

static void init(void) {
    if (!real_out) real_out = dlsym(RTLD_NEXT, "snd_seq_event_output");
    if (!real_direct) real_direct = dlsym(RTLD_NEXT, "snd_seq_event_output_direct");
    if (!lf) lf = fopen("/tmp/gigatool/preload.log", "a");
}

static void logev(snd_seq_event_t *ev) {
    if (!lf || !ev) return;
    if (ev->type == SND_SEQ_EVENT_SYSEX) {
        const unsigned char *p = (const unsigned char *)ev->data.ext.ptr;
        unsigned int n = ev->data.ext.len;
        if (!p) return;
        fprintf(lf, "SYSEX src=%u:%u dst=%u:%u len=%u",
                ev->source.client, ev->source.port,
                ev->dest.client, ev->dest.port, n);
        for (unsigned int i = 0; i < n && i < 300; i++) fprintf(lf, " %02X", p[i]);
        fprintf(lf, "\n"); fflush(lf);
    } else if (ev->type == SND_SEQ_EVENT_CONTROLLER) {
        fprintf(lf, "CC ch=%u ctrl=%u val=%d\n",
                ev->data.control.channel, ev->data.control.param,
                ev->data.control.value); fflush(lf);
    } else if (ev->type == SND_SEQ_EVENT_NOTEON || ev->type == SND_SEQ_EVENT_NOTEOFF) {
        fprintf(lf, "NOTE type=%d ch=%u note=%u vel=%u\n", ev->type,
                ev->data.note.channel, ev->data.note.note, ev->data.note.velocity);
        fflush(lf);
    }
}

int snd_seq_event_output(snd_seq_t *seq, snd_seq_event_t *ev) {
    init(); logev(ev);
    return real_out(seq, ev);
}

int snd_seq_event_output_direct(snd_seq_t *seq, snd_seq_event_t *ev) {
    init(); logev(ev);
    return real_direct(seq, ev);
}
