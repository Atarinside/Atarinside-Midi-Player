/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - lecture des fichiers MIDI standard (voir smf.h) */
#include <string.h>
#include <mint/osbind.h>
#include "smf.h"
#include "mem.h"

/* ------------------------------------------------------------------ */
/* petits utilitaires                                                  */
/* ------------------------------------------------------------------ */
static u32 be32(const u8 *p) { return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3]; }
static u16 be16(const u8 *p) { return (u16)((p[0] << 8) | p[1]); }
static u32 le32(const u8 *p) { return ((u32)p[3] << 24) | ((u32)p[2] << 16) | ((u32)p[1] << 8) | p[0]; }

/* quantite a longueur variable (4 octets maximum) ; NULL si illisible */
static const u8 *rd_vlq(const u8 *p, const u8 *end, u32 *v)
{
    u32 r = 0;
    int i;
    for (i = 0; i < 4; i++) {
        u8 c;
        if (p >= end) return 0;
        c = *p++;
        r = (r << 7) | (c & 0x7F);
        if (!(c & 0x80)) { *v = r; return p; }
    }
    return 0;
}

#define mem_alloc(n) mem_get(n)

/* ------------------------------------------------------------------ */
/* lecture d'un evenement (sans le delta qui le precede)               */
/* ------------------------------------------------------------------ */
static int parse_ev(const seq_trk_t *t, smf_ev_t *e)
{
    const u8 *p = t->p, *end = t->end;
    u8 st;
    u32 l;

    if (p >= end) return 0;
    st = *p;
    if (st & 0x80) p++;
    else {
        st = t->rs;                     /* running status */
        if (!st) return 0;
    }
    e->status = st;
    e->newrs = t->rs;                   /* tolerant : SysEx et meta n'annulent pas le running status */
    if (st < 0xF0) {
        u8 hi = st & 0xF0;
        e->len3 = (hi == 0xC0 || hi == 0xD0) ? 2 : 3;
        if (p >= end || (*p & 0x80)) return 0;
        e->d1 = *p++;
        e->d2 = 0;
        if (e->len3 == 3) {
            if (p >= end || (*p & 0x80)) return 0;
            e->d2 = *p++;
        }
        e->newrs = st;
    } else if (st == 0xF0 || st == 0xF7) {
        p = rd_vlq(p, end, &l);
        if (!p || l > (u32)(end - p)) return 0;
        e->data = p; e->len = l;
        p += l;
    } else if (st == 0xFF) {
        if (p >= end) return 0;
        e->meta = *p++;
        p = rd_vlq(p, end, &l);
        if (!p || l > (u32)(end - p)) return 0;
        e->data = p; e->len = l;
        p += l;
    } else
        return 0;                       /* F1..FE : interdit dans un fichier */
    e->next = p;
    return 1;
}

/* lit le delta suivant ; 0 si la piste est finie */
static int trk_delta(seq_trk_t *t)
{
    u32 d;
    const u8 *p = rd_vlq(t->p, t->end, &d);
    if (!p) return 0;
    t->p = p;
    t->next += d;
    return 1;
}

/* ------------------------------------------------------------------ */
/* sequenceur : toutes pistes fusionnees dans l'ordre du temps         */
/* formats 0 et 1 : tas binaire (le prochain evenement est a la racine) */
/* a egalite de temps, la piste de plus petit numero passe d'abord     */
/* ------------------------------------------------------------------ */
/* redescend la racine du tas a sa place */
static void sift(seq_t *q)
{
    seq_hent_t *h = q->heap, v = h[0];
    u16 n = q->hn, i = 0;
    for (;;) {
        u16 c = (u16)(i + i + 1);
        seq_hent_t *p;
        if (c >= n) break;
        p = h + c;
        if (c + 1 < n && (p[1].k < p[0].k || (p[1].k == p[0].k && p[1].i < p[0].i))) { p++; c++; }
        if (p->k > v.k || (p->k == v.k && p->i > v.i)) break;
        h[i] = *p;
        i = c;
    }
    h[i] = v;
}

/* construction : tri par insertion (une seule fois, au debut) */
static void heap_build(seq_t *q)
{
    seq_hent_t *h = q->heap;
    u16 n = q->hn, i, j;
    for (i = 1; i < n; i++) {
        seq_hent_t v = h[i];
        for (j = i; j > 0 && (h[j - 1].k > v.k || (h[j - 1].k == v.k && h[j - 1].i > v.i)); j--)
            h[j] = h[j - 1];
        h[j] = v;
    }
}

static void seq_find(seq_t *q)
{
    if (q->fmt == 2)
        q->best = (q->cur < q->n && q->t[q->cur].on) ? (s32)q->cur : -1;
    else
        q->best = q->hn ? (s32)q->heap[0].i : -1;
}

/* fin d'une piste ; format 2 : la suivante demarre a cet instant */
static void trk_stop(seq_t *q, u16 i, u32 tick)
{
    q->t[i].on = 0;
    if (q->fmt == 2) {
        if (i == q->cur) {
            while (++q->cur < q->n) {
                q->t[q->cur].next += tick;
                if (q->t[q->cur].on) break;
            }
        }
    } else if (q->hn && q->heap[0].i == i) {    /* retirer la racine du tas */
        q->heap[0] = q->heap[--q->hn];
        if (q->hn) sift(q);
    }
}

void seq_init(seq_t *q, const song_t *s, void *mem)
{
    u16 i;
    q->t = (seq_trk_t *)mem;
    q->heap = (seq_hent_t *)((u8 *)mem + (u32)s->ntrk * sizeof(seq_trk_t));
    q->hn = 0;
    q->n = s->ntrk;
    q->fmt = s->fmt;
    q->cur = 0;
    q->warn = 0;
    q->ev_ok = 0;
    for (i = 0; i < q->n; i++) {
        seq_trk_t *t = &q->t[i];
        t->p = s->trk[i].p;
        t->end = s->trk[i].end;
        t->next = 0;
        t->rs = 0;
        t->on = (u8)trk_delta(t);
        if (t->on) {
            q->heap[q->hn].k = t->next;
            q->heap[q->hn].i = i;
            q->hn++;
        }
    }
    if (q->fmt == 2) {                  /* premiere piste non vide */
        while (q->cur < q->n && !q->t[q->cur].on) q->cur++;
    } else
        heap_build(q);                  /* un tableau trie est un tas valable */
    seq_find(q);
}

int seq_peek(seq_t *q)
{
    while (!q->ev_ok) {
        seq_trk_t *t;
        if (q->best < 0) return 0;
        t = &q->t[q->best];
        if (parse_ev(t, &q->ev)) {
            q->ev.tick = t->next;
            q->ev_ok = 1;
        } else {
            if (t->p < t->end) q->warn |= SMF_W_BADEV;
            trk_stop(q, (u16)q->best, t->next);
            seq_find(q);
        }
    }
    return 1;
}

void seq_commit(seq_t *q)
{
    seq_trk_t *t;
    if (!q->ev_ok || q->best < 0) return;
    t = &q->t[q->best];
    t->p = q->ev.next;
    t->rs = q->ev.newrs;
    q->ev_ok = 0;
    if ((q->ev.status == 0xFF && q->ev.meta == 0x2F) || !trk_delta(t))
        trk_stop(q, (u16)q->best, q->ev.tick);
    else if (q->fmt != 2) {
        q->heap[0].k = t->next;         /* la racine a avance : la redescendre */
        sift(q);
    }
    seq_find(q);
}

/* ------------------------------------------------------------------ */
/* analyse du fichier                                                  */
/* ------------------------------------------------------------------ */
static void copy_text(char *dst, int max, const u8 *src, u32 len)
{
    int i = 0;
    while (len-- && i < max - 1) {
        u8 c = *src++;
        if (c >= 32 && c != 127) dst[i++] = (char)c;
    }
    while (i > 0 && dst[i - 1] == ' ') i--;
    dst[i] = 0;
}

static void detect_sysex(song_t *s, const u8 *d, u32 len)
{
    if (len >= 4 && d[0] == 0x7E && d[2] == 0x09 && (d[3] == 0x01 || d[3] == 0x03))
        s->types |= SMF_T_GM;
    else if (len >= 4 && d[0] == 0x41 && d[2] == 0x42 && d[3] == 0x12)
        s->types |= SMF_T_GS;
    else if (len >= 4 && d[0] == 0x41 && d[2] == 0x16 && d[3] == 0x12)
        s->types |= SMF_T_MT32;
    else if (len >= 3 && d[0] == 0x43 && (d[1] & 0xF0) == 0x10 && d[2] == 0x4C)
        s->types |= SMF_T_XG;
}

/* prepassage : duree, type, titre, canaux, paroles.
 * Chaque piste est lue d'un trait (pas de fusion : rapide sur 68000) ;
 * les changements de tempo sont notes puis tries pour calculer la duree. */
typedef struct { u32 tick, tempo; } tmark_t;

/* lecture rapide d'une piste (boucle sans appel de fonction : environ 10 fois
 * plus rapide que parse_ev sur 68000) */
static void meta_info(song_t *s, u16 ti, u8 t, const u8 *d, u32 l, int *kar)
{
    switch (t) {
    case 0x03:
        if (!s->title[0] && ti == 0) copy_text(s->title, sizeof(s->title), d, l);
        break;
    case 0x01:
        if (l >= 6 && !memcmp(d, "@KMIDI", 6)) *kar = 1;
        else if (*kar && l >= 2 && d[0] == '@' && d[1] == 'T') {
            /* karaoke : 1re ligne @T = titre (passe avant le nom de piste), 2e = artiste */
            if (!(*kar & 2)) { copy_text(s->title, sizeof(s->title), d + 2, l - 2); if (s->title[0]) *kar |= 2; }
            else if (!(*kar & 4)) { copy_text(s->artist, sizeof(s->artist), d + 2, l - 2); if (s->artist[0]) *kar |= 4; }
        } else if (*kar && l && d[0] != '@')
            s->nlyrics++;
        break;
    case 0x05:
        s->nlyrics++;
        break;
    }
}

static void scan_track(song_t *s, u16 ti, u32 base, tmark_t *tm, u32 *ntm, u32 maxtm, int *kar, u32 *endt)
{
    const u8 *p = s->trk[ti].p, *end = s->trk[ti].end;
    u32 tick = base, notes = 0, l;
    u16 chm = 0;
    u8 rs = 0, st, c;
    int k;

    for (;;) {
        /* delta */
        l = 0; k = 0;
        do {
            if (p >= end || ++k > 4) goto done;
            c = *p++;
            l = (l << 7) | (c & 0x7F);
        } while (c & 0x80);
        tick += l;
        if (p >= end) goto done;
        st = *p;
        if (st & 0x80) p++;
        else if (!(st = rs)) goto bad;
        if (st < 0xF0) {
            rs = st;
            chm |= (u16)(1u << (st & 0x0F));
            if ((st & 0xE0) == 0xC0) {                  /* C0, D0 : 1 octet */
                if ((st & 0xF0) == 0xC0 && p < end && s->prog0[st & 0x0F] == 0xFF) s->prog0[st & 0x0F] = *p & 0x7F;
                p++;
            }
            else {
                if ((st & 0xF0) == 0x90 && p + 1 < end && p[1]) {
                    u8 ch = st & 0x0F, key = p[0];
                    notes++;
                    if (s->chan_notes[ch] != 0xFFFF) s->chan_notes[ch]++;
                    if (key < 128) {
                        if (ch != 9) {
                            if (key < s->kmin) s->kmin = key;
                            if (key > s->kmax) s->kmax = key;
                        }
                        if (key < s->ckmin[ch]) s->ckmin[ch] = key;
                        if (key > s->ckmax[ch]) s->ckmax[ch] = key;
                    }
                }
                p += 2;
            }
            continue;
        }
        if (st == 0xFF) {
            if (p >= end) goto bad;
            c = *p++;                                   /* type */
        }
        else if (st != 0xF0 && st != 0xF7) goto bad;
        l = 0; k = 0;
        do {
            if (p >= end || ++k > 4) goto bad;
            l = (l << 7) | (*p & 0x7F);
        } while (*p++ & 0x80);
        if (l > (u32)(end - p)) goto bad;
        if (st == 0xF0) detect_sysex(s, p, l);
        else if (st == 0xFF) {
            if (c == 0x2F) goto done;
            if (c == 0x51) {
                if (l == 3 && !s->fixed_tempo) {
                    if (tm && *ntm < maxtm) {
                        tm[*ntm].tick = tick;
                        tm[*ntm].tempo = ((u32)p[0] << 16) | ((u32)p[1] << 8) | p[2];
                    }
                    (*ntm)++;
                }
            } else if (c == 0x01 || c == 0x03 || c == 0x05)
                meta_info(s, ti, c, p, l, kar);
        }
        p += l;
    }
bad:
    if (p < end) s->warn |= SMF_W_BADEV;
done:
    s->chan_used |= chm;
    s->nnotes += notes;
    *endt = tick;
}

#define TM_STATIC 128
static tmark_t tm_static[TM_STATIC];     /* la plupart des fichiers ont peu de tempos */

static int prescan(song_t *s)
{
    u32 ntm, maxtm = TM_STATIC, i, j, last, base, endt;
    tmark_t *tm = tm_static, *big = 0;
    int kar, pass;
    unsigned long long us = 0;
    u32 tempo, t0;

    /* passe 1 : tout, tempos dans le tableau statique ; passe 2 seulement s'il a deborde */
    for (pass = 0; pass < 2; pass++) {
        u16 ti;
        ntm = 0; kar = 0; base = 0; last = 0;
        s->chan_used = 0; s->nnotes = 0; s->nlyrics = 0; s->types = 0; s->title[0] = 0; s->artist[0] = 0;
        memset(s->chan_notes, 0, sizeof(s->chan_notes));
        s->kmin = 127; s->kmax = 0;
        memset(s->ckmin, 127, sizeof(s->ckmin));
        memset(s->ckmax, 0, sizeof(s->ckmax));
        memset(s->prog0, 0xFF, sizeof(s->prog0));
        s->warn &= ~SMF_W_BADEV;
        for (ti = 0; ti < s->ntrk; ti++) {
            scan_track(s, ti, s->fmt == 2 ? base : 0, tm, &ntm, maxtm, &kar, &endt);
            if (endt > last) last = endt;
            if (s->fmt == 2) base = endt;
        }
        if (ntm <= maxtm) break;
        big = (tmark_t *)mem_alloc(ntm * sizeof(tmark_t));
        if (!big) { ntm = maxtm; break; }       /* pas de place : duree approchee */
        tm = big;
        maxtm = ntm;
    }
    s->ntempo = (u16)(ntm > 65535UL ? 65535UL : ntm);
    /* tri par tick (deja trie dans chaque piste : insertion rapide) */
    for (i = 1; i < ntm; i++) {
        tmark_t v = tm[i];
        for (j = i; j > 0 && tm[j - 1].tick > v.tick; j--) tm[j] = tm[j - 1];
        tm[j] = v;
    }
    tempo = s->fixed_tempo ? s->fixed_tempo : 500000UL;
    t0 = 0;
    for (i = 0; i < ntm; i++) {
        u32 tk = tm[i].tick > last ? last : tm[i].tick;
        us += (unsigned long long)(tk - t0) * tempo;
        t0 = tk;
        tempo = tm[i].tempo ? tm[i].tempo : 500000UL;
    }
    us += (unsigned long long)(last - t0) * tempo;
    if (big) mem_put(big);
    s->last_tick = last;
    s->dur_ms = (u32)(us / ((unsigned long long)s->div * 1000ULL));
    if (s->nlyrics) s->types |= SMF_T_KAR;
    return SMF_OK;
}

int smf_parse(u8 *buf, u32 len, song_t *s)
{
    const u8 *b = buf, *end, *rinam, *riart;
    u32 rinam_l, riart_l;
    int r;
    u32 i, pos, hlen;
    u16 decl, n;

    memset(s, 0, sizeof(*s));
    s->mem = buf;
    s->memlen = len;

    /* enveloppe RIFF RMID : bloc "data" (le fichier MIDI) et bloc "LIST" "INFO" (titre, artiste) */
    rinam = riart = 0; rinam_l = riart_l = 0;
    if (len >= 12 && !memcmp(b, "RIFF", 4) && !memcmp(b + 8, "RMID", 4)) {
        const u8 *data = 0;
        u32 dlen = 0;
        pos = 12;
        while (pos + 8 <= len) {
            u32 cl = le32(b + pos + 4);
            if (cl > len - pos - 8) cl = len - pos - 8;
            if (!memcmp(b + pos, "data", 4) && !data) { data = b + pos + 8; dlen = cl; }
            else if (!memcmp(b + pos, "LIST", 4) && cl >= 4 && !memcmp(b + pos + 8, "INFO", 4)) {
                u32 q = pos + 12, qe = pos + 8 + cl;
                while (q + 8 <= qe) {
                    u32 sl = le32(b + q + 4);
                    if (sl > qe - q - 8) sl = qe - q - 8;
                    if (!memcmp(b + q, "INAM", 4)) { rinam = b + q + 8; rinam_l = sl; }
                    else if (!memcmp(b + q, "IART", 4)) { riart = b + q + 8; riart_l = sl; }
                    q += 8 + sl + (sl & 1);
                }
            }
            pos += 8 + cl + (cl & 1);
        }
        if (data) { b = data; len = dlen; }
    }
    /* en-tete MThd, eventuellement precede d'octets parasites (MacBinary...) */
    for (i = 0; i + 14 <= len && i < 4096; i++)
        if (b[i] == 'M' && !memcmp(b + i, "MThd", 4)) break;
    if (i + 14 > len || i >= 4096) return SMF_E_FORMAT;
    b += i; len -= i;
    end = b + len;
    hlen = be32(b + 4);
    if (hlen < 6 || hlen > len - 8) return SMF_E_FORMAT;
    s->fmt  = be16(b + 8);
    decl    = be16(b + 10);
    s->div  = be16(b + 12);
    if (s->fmt > 2) return SMF_E_FORMAT;

    if (s->div & 0x8000) {              /* SMPTE : images/s x sous-images */
        int fps = 256 - (s->div >> 8);
        int tpf = s->div & 0xFF;
        if (!tpf) tpf = 1;
        if (fps == 29) {                /* 29,97 i/s : 30 i/s ralenti de 1,001 */
            s->div = (u16)(30 * tpf);
            s->fixed_tempo = 1001000UL;
        } else {
            s->div = (u16)(fps * tpf);
            s->fixed_tempo = 1000000UL;
        }
    }
    if (!s->div) s->div = 96;

    /* deux passes : compter puis noter les pistes */
    for (n = 0, i = 0; i < 2; i++) {
        u16 k = 0;
        pos = 8 + hlen;
        while (pos + 8 <= len) {
            const u8 *c = b + pos;
            u32 cl = be32(c + 4);
            if (!memcmp(c, "MTrk", 4)) {
                if (i) {
                    s->trk[k].p = c + 8;
                    s->trk[k].end = (cl <= len - pos - 8) ? c + 8 + cl : end;
                    if (cl > len - pos - 8) s->warn |= SMF_W_TRUNC;
                }
                k++;
                if (cl > len - pos - 8) break;
                pos += 8 + cl;
            } else if (c[0] >= 'A' && c[0] <= 'z' && c[1] >= 'A' && c[1] <= 'z'
                       && cl <= len - pos - 8) {
                pos += 8 + cl;          /* bloc inconnu : sauter */
            } else {                    /* desalignement : chercher le prochain MTrk */
                pos++;
                while (pos + 8 <= len && memcmp(b + pos, "MTrk", 4)) pos++;
            }
        }
        if (!i) {
            n = k;
            if (!n) return SMF_E_EMPTY;
            s->trk = (smf_track_t *)mem_alloc((u32)n * sizeof(smf_track_t));
            if (!s->trk) return SMF_E_MEM;
        }
    }
    s->ntrk = n;
    if (n != decl) s->warn |= SMF_W_NTRK;
    if (s->fmt == 0 && n > 1) s->fmt = 1;
    r = prescan(s);
    if (riart && !s->artist[0]) copy_text(s->artist, sizeof(s->artist), riart, riart_l);
    if (rinam && rinam_l > 1) copy_text(s->title, sizeof(s->title), rinam, rinam_l);
    return r;
}

int smf_load(const char *path, song_t *s)
{
    long fh, size, got;
    u8 *buf;
    int r;

    memset(s, 0, sizeof(*s));
    fh = Fopen(path, 0);
    if (fh < 0) return SMF_E_OPEN;
    size = Fseek(0L, (short)fh, 2);
    Fseek(0L, (short)fh, 0);
    if (size <= 0) { Fclose((short)fh); return SMF_E_FORMAT; }
    buf = (u8 *)mem_alloc((u32)size);
    if (!buf) { Fclose((short)fh); return SMF_E_MEM; }
    got = Fread((short)fh, size, buf);
    Fclose((short)fh);
    if (got != size) { mem_put(buf); return SMF_E_READ; }
    r = smf_parse(buf, (u32)size, s);
    if (r != SMF_OK) {
        if (s->trk) mem_put(s->trk);
        mem_put(buf);
        memset(s, 0, sizeof(*s));
    }
    return r;
}

void smf_free(song_t *s)
{
    if (s->trk) mem_put(s->trk);
    if (s->mem) mem_put(s->mem);
    memset(s, 0, sizeof(*s));
}
