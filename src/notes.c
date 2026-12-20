/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - notes qui defilent (voir notes.h) */
#include <string.h>
#include "notes.h"

nview_t nv;

static const song_t *sng;
/* lecture des notes : chaque piste est lue pour elle-meme, sans fusion (l'ordre entre
 * pistes n'a pas d'importance pour le dessin) : bien plus rapide que le lecteur fusionne */
static seq_trk_t *tk;                   /* une entree par piste (memoire fournie) */
static u16    ntk, tcur;                /* format 2 : piste en cours */
static int    q_ok;
static u16    div_;
static u16    ppb;                      /* pixels par noire */
static u32    beat_t, sig_t;            /* duree d'un temps (ticks), debut de la mesure de reference */
static u16    bar_beats;
static long   col_done;                 /* derniere colonne dessinee */
static long   clr_done;                 /* derniere colonne effacee d'avance */
static u8     lay_of[16];               /* valeur de pixel de chaque canal */
static u8     cidx_of[16];              /* numero de couleur de chaque canal */
static unsigned short fgpel, bgpel, colpel[NV_LMAX];
static short  ncol;
static int    filt = -1;                /* canal affiche (-1 : tous) */

/* piano roll */
static short  rh, ytop, kmax_v;
/* portees */
static short  yc4, hh, hw;
static u8     head_h[16];               /* demi-hauteur de la tete, colonne par colonne */
static unsigned short head_row[16];     /* motif de la tete, ligne par ligne (hh + dy) */
static short  ds;                       /* bande de batterie en bas */
static short  hn;                       /* hauteur utile au-dessus de la bande */

#define NACT 96
#define NEVER 0xFFFFFFFFUL
typedef struct {
    u32  start, end;
    long s0;                            /* colonne de debut (tete de note) */
    short y;                            /* ligne (centre) */
    u8   key, ch, lay, sharp;
    short d;                            /* portees : position diatonique */
} act_t;
static act_t act[NACT];
static int   nact;
static u8    act_idx[16][128];          /* note tenue (non terminee) : index + 1 dans act */

static void act_remove(int i)
{
    act_t *a = &act[i];
    if (a->end == NEVER && act_idx[a->ch][a->key] == i + 1) act_idx[a->ch][a->key] = 0;
    if (i != --nact) {
        act[i] = act[nact];
        if (act_idx[act[i].ch][act[i].key] == nact + 1) act_idx[act[i].ch][act[i].key] = (u8)(i + 1);
    }
}

/* ------------------------------------------------------------------ pixels */
/* pas de multiplication 32 bits (sous-programme lent sur 68000) : tables */
#define NV_HMAX 480
static unsigned short *lbase[8];        /* debut de chaque plan */
static unsigned short  rowoff[NV_HMAX]; /* decalage de chaque ligne (mots) */
static short  H, WDW;                   /* copies locales (evite les relectures) */

/* efface un mot (16 colonnes) dans tous les tampons : l'effacement se fait par mots
 * entiers, un peu en avance, quand le balayage entre dans un nouveau mot (une boucle
 * par ligne et par tampon et par colonne serait trop lente sur 68000) */
static void clear_word(int k)
{
    short l, y, wdw = WDW;
    for (l = 0; l < nv.layers; l++) {
        unsigned short *p = lbase[l] + k, f = (bgpel >> l & 1) ? 0xFFFF : 0;
        for (y = H; y > 0; y--, p += wdw) *p = f;
    }
}

static void clear_all(void)
{
    int p;
    for (p = 0; p < nv.layers; p++) memset(lbase[p], (bgpel >> p & 1) ? 0xFF : 0, (size_t)nv.lstride * 2);
}

/* ------------------------------------------------------------------ geometrie */
static u32 tick_of(long c) { return (u32)c * div_ / ppb; }
static long col_of(u32 t)  { return (long)(t * ppb / div_); }

static int isqrt(int v) { int r = 0; while ((r + 1) * (r + 1) <= v) r++; return r; }

static const u8 diat[12] = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };    /* C C# D D# E F F# G G# A A# B */
static const u8 black[12] = { 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0 };

static short y_of_d(int d) { return (short)(yc4 - (d - 35) * nv.s); }  /* d = 35 : do central */

static void layout(void)
{
    int r, lo, hi, i;
    ds = nv.h / 40;
    if (ds < 4) ds = 4;
    hn = nv.h - ds - 2;
    if (nv.mode == NV_ROLL) {
        ppb = (u16)(nv.w / 16 < 8 ? 8 : nv.w / 16);
        lo = 36; hi = 83;
        if (sng && filt >= 0 && sng->ckmin[filt] <= sng->ckmax[filt]) { lo = sng->ckmin[filt]; hi = sng->ckmax[filt]; }
        else if (sng && sng->kmin <= sng->kmax) { lo = sng->kmin; hi = sng->kmax; }
        while (hi - lo + 1 < 24) { if (lo > 0) lo--; if (hi < 127 && hi - lo + 1 < 24) hi++; }
        r = hi - lo + 1;
        rh = (short)(hn / r);
        if (rh > 8) rh = 8;
        if (rh < 1) rh = 1;
        kmax_v = (short)hi;
        ytop = (short)((hn - rh * r) / 2);     /* negatif si trop de notes : le milieu reste visible */
    } else {
        ppb = (u16)(nv.w / 16 < 12 ? 12 : nv.w / 16);
        nv.s = (short)(hn / 34);
        if (nv.s > 6) nv.s = 6;
        if (nv.s < 2) nv.s = 2;
        yc4 = (short)(hn / 2);
        hh = nv.s / 2;                  /* tete de note : plus petite que l'interligne */
        hw = nv.s + 2;
        for (i = 0; i < hw; i++) {
            int e = 2 * i - (hw - 1), n = (hw - 1) * (hw - 1);
            head_h[i] = (u8)((isqrt(4 * hh * hh * (n - e * e) / n) + 1) / 2);
        }
        for (i = 0; i <= 2 * hh; i++) {
            int dy = i - hh, k;
            unsigned short m = 0;
            for (k = 0; k < hw; k++) if (dy >= -head_h[k] && dy <= head_h[k]) m |= (unsigned short)(1u << (hw - 1 - k));
            head_row[i] = m;
        }
        nv.y_g = y_of_d(39);            /* sol 4 */
        nv.y_f = y_of_d(31);            /* fa 3 */
    }
}

static void reset_image(void)
{
    col_done = -1;
    clr_done = -1;
    nv.cur = nv.pcur = 0;
    nv.dn = 0;
    nv.full = 1;
    if (nv.bits) clear_all();
}

/* lit le delta suivant de la piste : 0 = fin de piste */
static int trk_delta(seq_trk_t *t)
{
    const u8 *p = t->p;
    u32 v = 0;
    int k = 0;
    u8 c;
    do {
        if (p >= t->end || ++k > 4) return 0;
        c = *p++;
        v = (v << 7) | (c & 0x7F);
    } while (c & 0x80);
    t->p = p;
    t->next += v;
    return 1;
}

static void reset_cursor(void)
{
    u16 i;
    nact = 0;
    memset(act_idx, 0, sizeof(act_idx));
    beat_t = div_; sig_t = 0; bar_beats = 4;
    q_ok = 0;
    if (!sng || !tk) return;
    ntk = sng->ntrk;
    tcur = 0;
    for (i = 0; i < ntk; i++) {
        tk[i].p = sng->trk[i].p;
        tk[i].end = sng->trk[i].end;
        tk[i].rs = 0;
        tk[i].next = 0;
        tk[i].on = (sng->fmt != 2 || i == 0) ? 1 : 0;
        if (tk[i].on && !trk_delta(&tk[i])) tk[i].on = 0;
    }
    q_ok = 1;
}

/* ------------------------------------------------------------------ API */
long notes_need(int w, int h, int layers)
{
    return (long)layers * ((w + 15) / 16) * 2L * h;
}

void notes_init(unsigned short *mem, int w, int h, int layers, int nc, const unsigned short *pels,
                unsigned short fg, unsigned short bg)
{
    nv.bits = mem;
    nv.w = (short)w;
    nv.h = (short)h;
    nv.bufw = (short)((w + 15) & ~15);
    nv.wdw = nv.bufw / 16;
    nv.lstride = (long)nv.wdw * h;
    nv.layers = (short)(layers > 8 ? 8 : layers);
    if (nv.layers < 1) nv.layers = 1;
    ncol = (short)(nc > NV_LMAX ? NV_LMAX : nc < 1 ? 1 : nc);
    { int i; for (i = 0; i < ncol; i++) colpel[i] = pels[i]; }
    fgpel = fg; bgpel = bg;
    if (nv.h > NV_HMAX) nv.h = NV_HMAX;
    H = nv.h;
    WDW = nv.wdw;
    {
        int i;
        unsigned short o = 0;
        for (i = 0; i < nv.layers; i++) lbase[i] = mem + i * nv.lstride;
        for (i = 0; i < H; i++, o += (unsigned short)WDW) rowoff[i] = o;
    }
    if (!div_) div_ = 96;
    layout();
    reset_image();
}

void notes_filter(int ch) { filt = (ch >= 0 && ch < 16) ? ch : -1; }

void notes_mode(int mode)
{
    nv.mode = (short)mode;
    layout();
    reset_image();
    reset_cursor();
}

void notes_song(const song_t *s, void *seqmem)
{
    int c, n = 0;
    sng = (s && seqmem) ? s : 0;
    tk = sng ? (seq_trk_t *)seqmem : 0;
    div_ = (sng && sng->div) ? sng->div : 96;
    for (c = 0; c < 16; c++) {
        cidx_of[c] = 0;
        if (sng && (sng->chan_used & (1u << c)) && c != 9) cidx_of[c] = (u8)(n++ % ncol);
        lay_of[c] = (u8)colpel[cidx_of[c]];
    }
    if (nv.bits) {
        layout();
        reset_image();
    }
    reset_cursor();
}

int notes_layer(int ch) { return cidx_of[ch & 15]; }

/* ------------------------------------------------------------------ evenements */
/* Le dessin avance par groupes de colonnes qui tiennent dans un mot (16 au plus) :
 * chaque note est traitee une fois par groupe avec un masque de bits, au lieu d'une
 * fois par colonne. g_t[j] : premier tick de la colonne j du groupe (g_t[g_n] = fin). */
static u32   g_t[17];
static int   g_n, g_k, g_b;                     /* colonnes, mot, bit de la premiere colonne */
static long  g_a0;                              /* colonne absolue de debut */

static const unsigned short lm_t[16] = {
    0xFFFF, 0x7FFF, 0x3FFF, 0x1FFF, 0x0FFF, 0x07FF, 0x03FF, 0x01FF,
    0x00FF, 0x007F, 0x003F, 0x001F, 0x000F, 0x0007, 0x0003, 0x0001 };
static const unsigned short rm_t[16] = {
    0x8000, 0xC000, 0xE000, 0xF000, 0xF800, 0xFC00, 0xFE00, 0xFF00,
    0xFF80, 0xFFC0, 0xFFE0, 0xFFF0, 0xFFF8, 0xFFFC, 0xFFFE, 0xFFFF };
#define bits_of(j1, j2) ((unsigned short)(lm_t[g_b + (j1)] & rm_t[g_b + (j2)]))

/* motif de largeur w dont la colonne de gauche est la colonne d du groupe (d peut etre < 0) */
static unsigned short pat_mask(unsigned short pat, int w, int d)
{
    unsigned long v = (unsigned long)pat << (32 - w);
    int sh = g_b + d;
    if (sh >= 32 || sh <= -32) return 0;
    if (sh >= 0) v >>= sh; else v <<= -sh;
    return (unsigned short)(v >> 16);
}

/* peint les colonnes m de la ligne y avec la valeur de pixel pel (tous les plans) */
static void or_row(int pel, int y, unsigned short m)
{
    unsigned short o, nm = (unsigned short)~m;
    short p;
    if (y < 0 || y >= H || !m) return;
    o = (unsigned short)(rowoff[y] + g_k);
    for (p = 0; p < nv.layers; p++, pel >>= 1) {
        if (pel & 1) lbase[p][o] |= m; else lbase[p][o] &= nm;
    }
}

static void or_rows(int pel, int y1, int y2, unsigned short m)
{
    unsigned short *p, nm = (unsigned short)~m;
    short n, wdw = WDW, pl;
    if (y1 < 0) y1 = 0;
    if (y2 >= H) y2 = H - 1;
    if (y1 > y2 || !m) return;
    for (pl = 0; pl < nv.layers; pl++, pel >>= 1) {
        p = lbase[pl] + rowoff[y1] + g_k;
        if (pel & 1) for (n = (short)(y2 - y1); n >= 0; n--, p += wdw) *p |= m;
        else for (n = (short)(y2 - y1); n >= 0; n--, p += wdw) *p &= nm;
    }
}

static int col_in_group(u32 t)                  /* colonne du groupe qui contient le tick t */
{
    int j = 0;
    while (j < g_n - 1 && g_t[j + 1] <= t) j++;
    return j;
}

static void note_end(u8 ch, u8 key, u32 t)
{
    int i = act_idx[ch][key];
    if (i && act[i - 1].start <= t) { act[i - 1].end = t; act_idx[ch][key] = 0; }
}

static void note_on(u8 ch, u8 key, u32 t, int draw)
{
    act_t *a;
    note_end(ch, key, t);                       /* note relancee */
    if (nact >= NACT) return;
    a = &act[nact++];
    a->start = t;
    a->end = NEVER;
    a->s0 = draw ? g_a0 + col_in_group(t) : g_a0;
    a->key = key;
    a->ch = ch;
    a->lay = lay_of[ch];
    a->sharp = black[key % 12];
    a->d = (short)((key / 12) * 7 + diat[key % 12]);
    if (nv.mode == NV_ROLL) a->y = (short)(ytop + (kmax_v - key) * rh);
    else a->y = y_of_d(a->d);
    act_idx[ch][key] = (u8)nact;
}

/* lit les evenements de chaque piste jusqu'au tick t (exclu) */
static void read_to(u32 t, int draw)
{
    u16 i = 0, last;
    if (!q_ok) return;
    last = (sng->fmt == 2) ? tcur : ntk - 1;
    if (sng->fmt == 2) i = tcur;
    for (; i <= last; i++) {
        seq_trk_t *T = &tk[i];
        while (T->on && T->next < t) {
            const u8 *p = T->p, *end = T->end;
            u8 st, hi, ch;
            u32 tick = T->next;
            if (p >= end) { T->on = 0; break; }
            st = *p;
            if (st & 0x80) p++;
            else if (!(st = T->rs)) { T->on = 0; break; }
            if (st < 0xF0) {
                u8 d1, d2 = 0;
                T->rs = st;
                hi = st & 0xF0; ch = st & 0x0F;
                if (hi == 0xC0 || hi == 0xD0) { if (p + 1 > end) { T->on = 0; break; } d1 = p[0]; p += 1; }
                else { if (p + 2 > end) { T->on = 0; break; } d1 = p[0]; d2 = p[1]; p += 2; }
                d1 &= 0x7F;
                if (filt >= 0 && ch != filt && (hi == 0x90 || hi == 0x80 || hi == 0xB0)) { T->p = p; if (!trk_delta(T)) T->on = 0; continue; }
                if (hi == 0x90 && d2) {
                    if (ch == 9) { if (draw) { int j = col_in_group(tick); or_rows(fgpel, nv.h - ds, nv.h - 2, bits_of(j, j)); } }
                    else note_on(ch, d1, tick, draw);
                } else if (hi == 0x80 || hi == 0x90) {
                    if (ch != 9) note_end(ch, d1, tick);
                } else if (hi == 0xB0 && (d1 == 123 || d1 == 120)) {
                    int k;
                    for (k = 0; k < 128; k++) note_end(ch, (u8)k, tick);
                }
            } else {
                u32 l = 0;
                int k = 0;
                u8 type = 0, c;
                if (st == 0xFF) { if (p >= end) { T->on = 0; break; } type = *p++; }
                else if (st != 0xF0 && st != 0xF7) { T->on = 0; break; }
                do {
                    if (p >= end || ++k > 4) { T->on = 0; break; }
                    c = *p++;
                    l = (l << 7) | (c & 0x7F);
                } while (c & 0x80);
                if (!T->on || l > (u32)(end - p)) { T->on = 0; break; }
                if (st == 0xFF && type == 0x2F) { T->on = 0; T->p = p; break; }
                if (st == 0xFF && type == 0x58 && l >= 2 && p[1] < 7) {
                    u32 b = (u32)div_ * 4 >> p[1];
                    if (b) { beat_t = b; bar_beats = p[0] ? p[0] : 4; sig_t = tick; }
                }
                p += l;
            }
            T->p = p;
            if (!trk_delta(T)) T->on = 0;
        }
        /* format 2 : piste suivante, a la suite de celle-ci */
        if (sng->fmt == 2 && !T->on && i == tcur && tcur + 1 < ntk) {
            seq_trk_t *N = &tk[++tcur];
            N->on = 1;
            N->next = T->next;
            if (!trk_delta(N)) N->on = 0;
            last = tcur;
        }
    }
}

/* ------------------------------------------------------------------ dessin */
static void ledgers(unsigned short m, int d)
{
    int e;
    if (!m) return;
    if (d >= 47) for (e = 47; e <= d; e += 2) or_row(fgpel, y_of_d(e), m);
    else if (d <= 23) for (e = 23; e >= d; e -= 2) or_row(fgpel, y_of_d(e), m);
    else if (d == 35) or_row(fgpel, y_of_d(35), m);
}

/* dessine les n colonnes a partir de la colonne absolue a0 (meme mot de l'anneau) */
static void draw_group(long a0, int n)
{
    int x0 = (int)(a0 % nv.w), i, j, k;
    unsigned short all;
    g_a0 = a0; g_n = n; g_k = x0 >> 4; g_b = x0 & 15;
    {                                            /* g_t[j] = (a0 + j) * div / ppb, sans division par colonne */
        u32 num = (u32)a0 * div_, q = num / ppb, r = num - q * ppb, dq = div_ / ppb, dr = div_ - dq * ppb;
        for (j = 0; ; j++) {
            g_t[j] = q;
            if (j == n) break;
            q += dq; r += dr;
            if (r >= ppb) { q++; r -= ppb; }
        }
    }
    all = bits_of(0, n - 1);
    read_to(g_t[n], 1);

    /* grille : barres de mesure (et temps en piano roll) */
    if (beat_t && g_t[n] > g_t[0] && g_t[n] > sig_t) {
        u32 rel = g_t[0] > sig_t ? g_t[0] - sig_t : 0;
        u32 nb = (rel + beat_t - 1) / beat_t, b;
        for (b = sig_t + nb * beat_t; b < g_t[n]; b += beat_t, nb++) {
            unsigned short m = bits_of(col_in_group(b), col_in_group(b));
            int bar = (nb % bar_beats) == 0, y;
            if (nv.mode == NV_STAFF) {
                if (bar) { or_rows(fgpel, y_of_d(45), y_of_d(37), m); or_rows(fgpel, y_of_d(33), y_of_d(25), m); }
            } else {
                int step = bar ? 2 : 4;
                for (y = 0; y < hn; y += step) or_row(fgpel, y, m);
            }
        }
    }
    if (nv.mode == NV_STAFF) {
        for (k = 25; k <= 33; k += 2) or_row(fgpel, y_of_d(k), all);
        for (k = 37; k <= 45; k += 2) or_row(fgpel, y_of_d(k), all);
    } else {
        unsigned short dots = all & 0x8888;    /* lignes des do : pointilles */
        for (k = (kmax_v / 12) * 12; k >= 0; k -= 12) {
            int y = ytop + (kmax_v - k) * rh + rh / 2;
            if (y < 0) continue;
            if (y >= hn) break;
            or_row(fgpel, y, dots);
        }
    }

    /* notes */
    for (i = 0; i < nact; i++) {
        act_t *a = &act[i];
        int js, je, done;
        if (a->start >= g_t[n]) continue;
        js = col_in_group(a->start);
        if (a->start < g_t[0]) js = 0;
        if (a->end == NEVER) je = n - 1;
        else {                                   /* derniere colonne ou la note sonne encore a la fin */
            je = -1;
            for (j = n - 1; j >= 0; j--) if (a->end >= g_t[j + 1]) { je = j; break; }
        }
        if (nv.mode == NV_ROLL) {
            if (je < js) je = (a->start >= g_t[0]) ? js : -1;
            if (je >= js) or_rows(a->lay, a->y, a->y + (rh >= 3 ? rh - 2 : rh - 1), bits_of(js, je));
            done = a->end != NEVER && a->end <= g_t[n];
        } else {
            int ho = a->sharp ? 6 : 0, hend = ho + hw;
            long rel0 = g_a0 - a->s0;           /* position dans la note de la colonne 0 */
            if (rel0 <= hend) {                 /* tete (et diese) dans ce groupe : motifs ligne par ligne */
                int d0 = (int)-rel0, r;
                unsigned short gm = bits_of(0, n - 1);
                if (a->sharp) {
                    static const unsigned short sh_row[7] = { 0x0A, 0x0A, 0x1F, 0x0A, 0x1F, 0x0A, 0x0A };
                    for (r = 0; r < 7; r++) or_row(a->lay, a->y - 3 + r, pat_mask(sh_row[r], 5, d0) & gm);
                }
                for (r = 0; r <= 2 * hh; r++) or_row(a->lay, a->y - hh + r, pat_mask(head_row[r], hw, d0 + ho) & gm);
                ledgers(pat_mask((unsigned short)((1u << (hw + 2)) - 1), hw + 2, d0 + ho - 1) & gm, a->d);
            }
            /* trait de duree apres la tete, tant que la note sonne */
            {
                int jd = (int)(hend - rel0);
                if (jd < js) jd = js;
                if (jd <= je && jd < n) or_row(a->lay, a->y, bits_of(jd, je));
            }
            done = a->end != NEVER && a->end <= g_t[n] && rel0 + n > hend;
        }
        if (done) act_remove(i--);
    }
}

/* balayage : l'image ne defile pas, la ligne "maintenant" avance de gauche a droite
 * et revient au debut. Devant elle : les notes a venir, puis un blanc ; derriere elle :
 * les notes qui viennent d'etre jouees. A chaque image on ne dessine (et on ne recopie
 * a l'ecran) que les colonnes nouvelles, par mots entiers. */
int notes_step(u32 now_tick)
{
    long c, target, first, a;
    int ahead = nv.w * 2 / 3;
    if (!nv.bits) return 0;
    c = col_of(now_tick);
    target = c + ahead;
    nv.pcur = nv.cur;
    nv.cur = (short)(c % nv.w);
    nv.dn = 0;
    if (target <= col_done) return nv.cur != nv.pcur;
    first = col_done + 1;
    if (first < c - (nv.w - ahead - 32)) {
        /* ouverture en cours de morceau, ou image tres en retard : tout refaire */
        long c0 = c - (nv.w - ahead - 32);
        if (c0 < 0) c0 = 0;
        if (c0 > first) {
            u32 t = tick_of(c0);
            int i;
            read_to(t, 0);
            for (i = 0; i < nact; i++) if (act[i].end != NEVER && act[i].end <= t) act_remove(i--);
            first = c0;
        }
        clear_all();
        nv.full = 1;
        clr_done = first - 1;
    }
    /* groupes de colonnes jusqu'a la fin du mot qui contient target, puis un mot blanc */
    a = first;
    while (a <= target) {
        int x = (int)(a % nv.w), n = 16 - (x & 15);
        if (x + n > nv.w) n = nv.w - x;
        if (!(x & 15) && a > clr_done) clear_word(x >> 4);
        draw_group(a, n);
        a += n;
    }
    col_done = a - 1;
    {
        int x = (int)(a % nv.w), n = 16 - (x & 15);       /* blanc devant les notes nouvelles */
        if (x + n > nv.w) n = nv.w - x;
        if (!(x & 15)) clear_word(x >> 4);
        clr_done = a + n - 1;
    }
    nv.dx = (short)(first % nv.w);
    nv.dn = (short)(clr_done - first + 1);
    if (nv.dn > nv.w) nv.dn = nv.w;
    return 1;
}

/* ------------------------------------------------------------------ ecriture directe */
/* colonnes x0 .. x0+n-1 ecrites directement dans l'ecran (plans entrelaces 1, 2, 4 ou 8),
 * quand la fenetre est entierement visible : les copies VDI logicielles sont lentes sans
 * blitter. vx, vy : coin de la zone de travail a l'ecran ; pel : valeur de pixel de
 * chaque tampon, bg : celle du fond. Le decalage anneau -> ecran est constant (vx & 15). */
void notes_direct(unsigned short *scr, long bpl, int vx, int vy, int x0, int n, const short *clip)
{
    int X1 = vx + x0, X2 = vx + x0 + n, dw1, dw2, sh = vx & 15, r1, r2, nw;
    short row, p, P = nv.layers, k;
    long lpitch = bpl >> 1, a0;
    unsigned short *d0, m1, m2;
    if (X1 < clip[0]) X1 = clip[0];
    if (X2 > clip[2] + 1) X2 = clip[2] + 1;
    r1 = clip[1] - vy; if (r1 < 0) r1 = 0;
    r2 = clip[3] - vy; if (r2 >= nv.h) r2 = nv.h - 1;
    if (X2 <= X1 || r2 < r1) return;
    dw1 = X1 >> 4; dw2 = (X2 - 1) >> 4;
    nw = dw2 - dw1 + 1;
    m1 = lm_t[X1 & 15];
    m2 = rm_t[(X2 - 1) & 15];
    if (nw == 1) m1 &= m2;
    /* mot de l'image qui donne le premier mot ecran (le mot d'avant si decalage) ;
     * les mots lus hors de la ligne ne donnent que des pixels masques (mots de garde) */
    a0 = (long)dw1 - (vx >> 4) - (sh ? 1 : 0);
    d0 = scr + (long)(vy + r1) * lpitch + (long)dw1 * P;
    for (row = (short)r1; row <= r2; row++, d0 += lpitch) {
        for (p = 0; p < P; p++) {
            const unsigned short *sp = lbase[p] + rowoff[row] + a0;
            unsigned short *d = d0 + p, b;
            unsigned long acc = sh ? *sp++ : 0;
            for (k = 0; k < nw; k++, d += P) {
                if (sh) { acc = (acc << 16) | *sp++; b = (unsigned short)(acc >> sh); }
                else b = *sp++;
                if (k == 0) *d = (unsigned short)((*d & ~m1) | (b & m1));
                else if (k == nw - 1) *d = (unsigned short)((*d & ~m2) | (b & m2));
                else *d = b;
            }
        }
    }
}

/* ligne verticale inversee (tous les plans) a la colonne x de la fenetre, decoupee */
void notes_xor(unsigned short *scr, long bpl, int vx, int vy, int x, const short *clip)
{
    int X = vx + x, r1, r2;
    short P = nv.layers, p, row;
    long lpitch = bpl >> 1;
    unsigned short m, *d;
    if (X < clip[0] || X > clip[2]) return;
    r1 = clip[1] - vy; if (r1 < 0) r1 = 0;
    r2 = clip[3] - vy; if (r2 >= nv.h) r2 = nv.h - 1;
    if (r2 < r1) return;
    m = (unsigned short)(0x8000U >> (X & 15));
    d = scr + (long)(vy + r1) * lpitch + (long)(X >> 4) * P;
    for (row = (short)r1; row <= r2; row++, d += lpitch)
        for (p = 0; p < P; p++) d[p] ^= m;
}
