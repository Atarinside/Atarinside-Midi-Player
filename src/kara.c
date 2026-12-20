/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - mode karaoke plein ecran (voir kara.h) */
#include <string.h>
#include <gem.h>
#include <mint/osbind.h>
#include "kara.h"
#include "kfont.h"
#include "mem.h"
#include "charset.h"
#include "player.h"

/* ------------------------------------------------------------------ */
/* donnees                                                             */
/* ------------------------------------------------------------------ */
#define KF_NL   1                       /* nouvelle ligne avant la syllabe */
#define KF_PARA 2                       /* nouveau paragraphe (ligne vide) avant */

typedef struct {
    u32 tick;
    const u8 *p;                        /* texte dans le fichier charge */
    short x, w;                         /* position dans la ligne, largeur (pixels) */
    u8  len, fl;
} ksyl_t;

typedef struct {
    u32 t0, tsw;                        /* premiere syllabe ; passage a cette ligne */
    u16 s0, s1;                         /* syllabes [s0, s1) ; s0 == s1 : ligne vide */
    short x0, vl, vr;                   /* debut, partie visible (sans espaces) */
} kline_t;

static ksyl_t  *syl;
static kline_t *lin;
static int  nsyl, nlin, k_utf8, k_dos, lin_cap;
static u32  k_div;

/* ecran */
static short kvh;
static const kfont_t *fl_, *fs_, *ft_;  /* police des paroles, petite police, toute petite (bas d'ecran) */
static int  k_xd, k_yd;                 /* pixels doubles en largeur / en hauteur */
static short fdh, sdh, tdh;             /* hauteur des polices a l'ecran */
static short k_dw;                      /* largeur des lignes (bureau) */
static short k_mw;                      /* mots par ligne de masque (avec marge) */
#define NCACHE 4                        /* lignes deja dessinees (masques) */
static unsigned short *m_cur, *m_tmp, *m_cache[NCACHE];
static int  cur_idx = -1, cache_idx[NCACHE], cache_age[NCACHE], cache_clock;
static long m_size;                     /* octets par masque */
static unsigned short dbl[256];         /* octet -> 16 bits, chaque bit double */
static unsigned char a2l[256];          /* jeu Atari -> Latin-1 */

/* couleurs (index VDI) : voir kara_init */
static short c_bg, c_past, c_fut, c_hi, c_acc, c_hdr, c_dim, c_track, c_shadow, c_bar;
static int  d_past;                     /* lignes passees en trame (1 pixel sur 2) */
static int  k_mono, k_c4, k_planes, k_shadow;

/* textes de l'interface (jeu Atari) */
static const char *t_hint = "", *t_hint2 = "", *t_hint3 = "", *t_nolyr = "", *t_stop = "", *t_pause = "";

/* geometrie */
static short ax, ay, aw, ah;
static short pad, hdr_h, bar_y, bar_h, foot_y, ytop, ybot, lh, cy, bpad;
static GRECT kclip;                     /* decoupe en cours (coordonnees ecran) */
static int   ka_ok;                     /* reglages VDI du remplissage en place (kbar) */
static short ka_col;
/* vumetre : grille de vu_R rangs de vu_C canaux, entre les paroles et le bas */
static int   k_vu, k_vuon;              /* demande, affiche (la place suffit) */
static short vu_y, vu_rh, vu_cw, vu_R, vu_C, vu_numw, vu_barw, vu_namew;
static short k_vupx[16];                /* barre dessinee (pixels) */
static const char *k_vunm[16];          /* nom dessine */
static char *k_scr;                     /* memoire ecran (glissement rapide), 0 : VDI */
static long  k_bpl;
static short k_sw;
static int   k_blit;                    /* blitter (STE, Mega ST/STE, Falcon) : glissement par le blitter */
long  k_tscroll, k_nscroll;             /* mesure (journal) */

/* etat de l'affichage */
static int  kcur;                       /* ligne chantee */
static int  ktgt;                       /* ligne visee pendant le glissement */
static short koff, kdist;               /* glissement : fait, total (pixels) */
static long  kt0;                       /* debut du glissement */
static short kwx;                       /* fin de la partie chantee (x dans la zone) */
static u32   k_sec = 0xffffffffUL;      /* seconde affichee */
static short k_barw = -1;
static int   k_state = -1;
#define ANIM_MS 450

/* ------------------------------------------------------------------ */
/* lecture des paroles                                                 */
/* ------------------------------------------------------------------ */
static const u8 *rd_vlq(const u8 *p, const u8 *e, u32 *v)
{
    u32 r = 0;
    int i;
    for (i = 0; i < 4 && p < e; i++) {
        u8 c = *p++;
        r = (r << 7) | (c & 0x7F);
        if (!(c & 0x80)) { *v = r; return p; }
    }
    return 0;
}

/* parcours des meta-evenements texte (01 et 05) d'une piste */
typedef void (*kmeta_fn)(u8 type, const u8 *d, u32 len, u32 tick, void *ctx);

static void walk_track(const smf_track_t *t, kmeta_fn fn, void *ctx)
{
    const u8 *p = t->p, *e = t->end;
    u32 tick = 0, l, dt;
    u8 rs = 0, st;
    while (p < e) {
        if (!(p = rd_vlq(p, e, &dt))) break;
        tick += dt;
        if (p >= e) break;
        st = *p;
        if (st & 0x80) p++;
        else if (rs) st = rs;
        else break;
        if (st == 0xFF) {
            u8 ty;
            if (p >= e) break;
            ty = *p++;
            if (!(p = rd_vlq(p, e, &l)) || l > (u32)(e - p)) break;
            if (ty == 0x2F) break;
            if (ty == 0x01 || ty == 0x05) fn(ty, p, l, tick, ctx);
            p += l;
        } else if (st == 0xF0 || st == 0xF7) {
            if (!(p = rd_vlq(p, e, &l)) || l > (u32)(e - p)) break;
            p += l;
            rs = 0;
        } else if (st >= 0x80 && st < 0xF0) {
            rs = st;
            p += ((st & 0xF0) == 0xC0 || (st & 0xF0) == 0xD0) ? 1 : 2;
        } else break;
    }
}

typedef struct { u16 n1, n5, slash; u8 kar; } kcount_t;

static int printable(const u8 *d, u32 l)
{
    u32 i;
    for (i = 0; i < l; i++) if (d[i] > ' ') return 1;
    return 0;
}

static void count_fn(u8 ty, const u8 *d, u32 l, u32 tick, void *ctx)
{
    kcount_t *c = (kcount_t *)ctx;
    (void)tick;
    if (ty == 0x05) { if (l && c->n5 < 65000U) c->n5++; return; }
    if (l >= 6 && !memcmp(d, "@KMIDI", 6)) { c->kar = 1; return; }
    if (l && d[0] == '@') return;
    if (!printable(d, l) && !(l && (d[0] == '/' || d[0] == '\\'))) return;
    if (c->n1 < 65000U) c->n1++;
    if (l && (d[0] == '/' || d[0] == '\\') && c->slash < 65000U) c->slash++;
}

/* decoupage d'un evenement en syllabes */
typedef struct { u8 type; u8 pend; int store; } kcut_t;

static void add_syl(kcut_t *c, const u8 *p, u32 n, u32 tick)
{
    if (!n) return;
    if (n > 255) n = 255;
    if (c->store) {
        ksyl_t *s = &syl[nsyl];
        s->tick = tick; s->p = p; s->len = (u8)n; s->fl = c->pend; s->x = 0; s->w = 0;
    }
    nsyl++;
    c->pend = 0;
}

static void cut_fn(u8 ty, const u8 *d, u32 l, u32 tick, void *ctx)
{
    kcut_t *c = (kcut_t *)ctx;
    u32 i = 0, a;
    int breaks = 0;
    if (ty != c->type) return;
    if (nsyl >= 8000) return;
    while (l && d[l - 1] == 0) l--;                     /* textes termines par un zero */
    if (ty == 0x01 && l && d[0] == '@') return;          /* informations karaoke */
    while (i < l && (d[i] == '\\' || d[i] == '/')) {
        u8 f = d[i] == '\\' ? KF_PARA : KF_NL;
        if (f > c->pend) c->pend = f;
        i++;
    }
    a = i;
    for (; i < l; i++) {
        u8 ch = d[i];
        if (ch == '\r' || ch == '\n') {
            add_syl(c, d + a, i - a, tick);
            if (!(ch == '\n' && i > 0 && d[i - 1] == '\r')) breaks++;
            if (c->pend < (breaks >= 2 ? KF_PARA : KF_NL)) c->pend = breaks >= 2 ? KF_PARA : KF_NL;
            a = i + 1;
        } else breaks = 0;
    }
    add_syl(c, d + a, l - a, tick);
}

/* detection UTF-8, jeu DOS / Atari (fichiers faits sous DOS : 0x82 = e accent aigu...),
   sinon Latin-1 / Windows-1252 */
typedef struct { u16 ok, bad, dos, lat; u8 type; } kutf_t;

static void utf_fn(u8 ty, const u8 *d, u32 l, u32 tick, void *ctx)
{
    kutf_t *u = (kutf_t *)ctx;
    u32 i = 0;
    (void)tick;
    if (ty != u->type) return;
    while (i < l) {
        u8 c = d[i];
        if (c < 0x80) { i++; continue; }
        if (c == 0x81 || c == 0x82 || c == 0x83 || (c >= 0x87 && c <= 0x8B)) u->dos++;   /* rares en Windows-1252 */
        else if (c >= 0xC0) u->lat++;
        if ((c & 0xE0) == 0xC0 && i + 1 < l && (d[i + 1] & 0xC0) == 0x80) { u->ok++; i += 2; }
        else if ((c & 0xF0) == 0xE0 && i + 2 < l && (d[i + 1] & 0xC0) == 0x80 && (d[i + 2] & 0xC0) == 0x80) { u->ok++; i += 3; }
        else { u->bad++; i++; }
    }
}

/* caractere suivant -> code Latin-1 de la police (0 : rien a dessiner) */
static int kcp(const u8 **pp, const u8 *e)
{
    const u8 *p = *pp;
    u32 c = *p++;
    if (k_utf8 && c >= 0xC0) {
        if ((c & 0xE0) == 0xC0 && p < e) c = ((c & 0x1F) << 6) | (*p++ & 0x3F);
        else if ((c & 0xF0) == 0xE0 && p + 1 < e) { c = ((c & 0x0F) << 12) | ((u32)(p[0] & 0x3F) << 6) | (p[1] & 0x3F); p += 2; }
        else { while (p < e && (*p & 0xC0) == 0x80) p++; c = '?'; }
    }
    *pp = p;
    if (k_dos && c >= 0x80 && c < 0x100) c = a2l[c];        /* jeu DOS / Atari -> Latin-1 */
    if (c < 32) return c == '\t' ? ' ' : 0;
    if (c < 127) return (int)c;
    if (c >= 160 && c <= 255) return (int)c;
    switch (c) {
    case 0x91: case 0x92: case 0x2018: case 0x2019: return '\'';
    case 0x93: case 0x94: case 0x201C: case 0x201D: return '"';
    case 0x85: case 0x2026: return '.';
    case 0x96: case 0x97: case 0x2013: case 0x2014: return '-';
    case 0x8C: case 0x152: return 'O';
    case 0x9C: case 0x153: return 'o';
    case 0x80: case 0x20AC: return 'E';
    }
    return '?';
}

static short adv_of(const kfont_t *f, int c)
{
    return (short)(f->adv[c - 32] << k_xd);
}

static short syl_width(const ksyl_t *s)
{
    const u8 *p = s->p, *e = s->p + s->len;
    short w = 0;
    while (p < e) { int c = kcp(&p, e); if (c) w += adv_of(fl_, c); }
    return w;
}

static int syl_starts_space(const ksyl_t *s) { return s->len && s->p[0] == ' '; }
static int syl_ends_space(const ksyl_t *s) { return s->len && s->p[s->len - 1] == ' '; }

/* lignes : construction (store = 0 : comptage seulement) */
static void close_line(int store, int a, int b)
{
    if (store && nlin >= lin_cap) return;
    if (store) {
        kline_t *L = &lin[nlin];
        short vl = 0x7fff, vr = 0, x;
        int s;
        for (s = a; s < b; s++) {
            const u8 *p = syl[s].p, *e = syl[s].p + syl[s].len;
            x = syl[s].x;
            while (p < e) {
                int c = kcp(&p, e);
                if (!c) continue;
                if (c != ' ' && c != 160) { if (x < vl) vl = x; if (x + adv_of(fl_, c) > vr) vr = x + adv_of(fl_, c); }
                x += adv_of(fl_, c);
            }
        }
        if (vl > vr) vl = vr = 0;
        L->s0 = (u16)a; L->s1 = (u16)b;
        L->t0 = syl[a].tick;
        L->x0 = (short)((k_dw - (vr - vl)) / 2 - vl);
        L->vl = L->x0 + vl;
        L->vr = L->x0 + vr;
        L->tsw = 0;
    }
    nlin++;
}

static void blank_line(int store, int at)
{
    if (!nlin || (store && nlin >= lin_cap)) return;
    if (store) {
        if (lin[nlin - 1].s0 == lin[nlin - 1].s1) return;
        lin[nlin].s0 = lin[nlin].s1 = (u16)at;
        lin[nlin].t0 = lin[nlin].tsw = 0;
        lin[nlin].x0 = lin[nlin].vl = lin[nlin].vr = 0;
    }
    nlin++;
}

static void build_lines(int store)
{
    short maxw = k_dw - k_dw / 8, lw = 0;
    int s, a = 0, k, last_blank = 0;
    nlin = 0;
    for (s = 0; s < nsyl; s++) {
        short w;
        if (s > a && (syl[s].fl & (KF_NL | KF_PARA))) {
            close_line(store, a, s); a = s; lw = 0; last_blank = 0;
            if (syl[s].fl & KF_PARA) {              /* ligne vide (une seule) */
                if (!store) { if (!last_blank) nlin++; }
                else blank_line(store, s);
                last_blank = 1;
            }
        }
        w = syl_width(&syl[s]);
        if (lw + w > maxw && s > a) {              /* trop long : couper avant le mot */
            int b = s;
            for (k = s; k > a; k--)
                if (syl_starts_space(&syl[k]) || syl_ends_space(&syl[k - 1])) { b = k; break; }
            close_line(store, a, b); a = b; last_blank = 0;
            lw = 0;
            for (k = b; k < s; k++) { syl[k].x = lw; lw += syl[k].w; }
        }
        syl[s].x = lw; syl[s].w = w; lw += w;
    }
    if (nsyl) close_line(store, a, nsyl);
}

static u32 syl_dur(int s, int last_in_line)
{
    u32 d = 2 * k_div, cap = last_in_line ? k_div : 4 * k_div;
    if (s + 1 < nsyl) d = syl[s + 1].tick >= syl[s].tick ? syl[s + 1].tick - syl[s].tick : 0;
    return d > cap ? cap : d;
}

static void build_switch(void)
{
    int i, prev = -1;
    for (i = 0; i < nlin; i++) {
        kline_t *L = &lin[i];
        if (L->s0 == L->s1) continue;
        if (prev < 0) L->tsw = 0;
        else {
            kline_t *P = &lin[prev];
            u32 endp = syl[P->s1 - 1].tick + syl_dur(P->s1 - 1, 1);
            u32 early = L->t0 > 2 * k_div ? L->t0 - 2 * k_div : 0;
            L->tsw = endp > early ? endp : early;
            if (L->tsw > L->t0) L->tsw = L->t0;
            if (L->tsw < P->tsw) L->tsw = P->tsw;
        }
        prev = i;
    }
}

static void cache_reset(void)
{
    int i;
    cur_idx = -1;
    for (i = 0; i < NCACHE; i++) cache_idx[i] = -1;
}

void kara_free(void)
{
    if (lin) mem_put(lin);
    if (syl) mem_put(syl);
    lin = 0; syl = 0; nsyl = 0; nlin = 0;
    cache_reset();
}

int kara_has(void) { return nlin > 0 && nsyl >= 4; }
int kara_dos(void) { return k_dos; }
int kara_nsyl(void) { return nsyl; }
int kara_nlines(void) { return nlin; }

int kara_song(const song_t *s)
{
    int ti, best = -1, n;
    u16 bestn = 0;
    u8 type = 0;
    kcount_t tot;
    kcut_t cut;
    kutf_t u;

    kara_free();
    if (!s || !s->ntrk || !fl_) return 0;
    k_div = s->div ? s->div : 96;
    memset(&tot, 0, sizeof(tot));
    /* piste des paroles : .KAR (texte 01) sinon paroles 05, sinon texte avec / et \ */
    {
        u16 b1 = 0, b5 = 0;
        int t1 = -1, t5 = -1, ts = -1;
        u16 bs = 0;
        for (ti = 0; ti < s->ntrk; ti++) {
            kcount_t c;
            memset(&c, 0, sizeof(c));
            walk_track(&s->trk[ti], count_fn, &c);
            if (c.kar) tot.kar = 1;
            if (c.n1 > b1) { b1 = c.n1; t1 = ti; }
            if (c.n5 > b5) { b5 = c.n5; t5 = ti; }
            if (c.slash >= 2 && c.n1 > bs) { bs = c.n1; ts = ti; }
        }
        if (tot.kar && b1 >= 4) { best = t1; type = 0x01; bestn = b1; }
        else if (b5 >= 4) { best = t5; type = 0x05; bestn = b5; }
        else if (bs >= 8) { best = ts; type = 0x01; bestn = bs; }
    }
    if (best < 0) return 0;
    (void)bestn;
    memset(&u, 0, sizeof(u));
    u.type = type;
    walk_track(&s->trk[best], utf_fn, &u);
    k_utf8 = u.ok > 0 && u.bad == 0;
    k_dos = !k_utf8 && u.dos > u.lat;

    cut.type = type; cut.pend = 0; cut.store = 0;
    nsyl = 0;
    walk_track(&s->trk[best], cut_fn, &cut);
    n = nsyl;
    if (n < 4) { nsyl = 0; return 0; }
    syl = (ksyl_t *)mem_get((u32)n * sizeof(ksyl_t));
    if (!syl) { nsyl = 0; return 0; }
    cut.pend = 0; cut.store = 1;
    nsyl = 0;
    walk_track(&s->trk[best], cut_fn, &cut);
    if (nsyl > n) nsyl = n;
    syl[0].fl = 0;

    build_lines(0);
    n = nlin;
    lin = (kline_t *)mem_get((u32)(n + 1) * sizeof(kline_t));
    if (!lin) { kara_free(); return 0; }
    lin_cap = n;
    build_lines(1);
    if (nlin > n) nlin = n;
    while (nlin && lin[nlin - 1].s0 == lin[nlin - 1].s1) nlin--;
    build_switch();
    cache_reset();
    return kara_has();
}

/* ------------------------------------------------------------------ */
/* couleurs : palette du plein ecran                                   */
/* ------------------------------------------------------------------ */
/* Le plein ecran change les couleurs 2 a 15 (0 blanc et 1 noir restent : barre de menus)
 * et les rend en sortant. Fond : degrade horizontal bleu nuit -> violet, plus clair au
 * centre, lisse par une trame ordonnee 4 x 4. Le degrade ne depend que de x : le
 * glissement vertical des paroles le laisse intact. Valeurs choisies sur la grille du
 * ST (8 niveaux par composante) pour rester distinctes sur toutes les machines. */
#define L(v) ((short)((v) * 1000 / 7))
static const short pal16[14][3] = {
    { L(0), L(0), L(1) }, { L(0), L(0), L(2) }, { L(1), L(0), L(2) }, { L(1), L(0), L(3) },   /* 2..6 fond */
    { L(2), L(0), L(3) }, { L(2), L(0), L(3) }, { L(2), L(0), L(3) },                       /* 7, 8 : libres */
    { L(7), L(6), L(2) },                       /* 9  chante (or)          */
    { L(5), L(5), L(7) },                       /* 10 lignes suivantes     */
    { L(3), L(3), L(5) },                       /* 11 lignes passees       */
    { L(4), L(4), L(6) },                       /* 12 textes discrets      */
    { L(2), L(2), L(4) },                       /* 13 rail de la barre     */
    { L(7), L(4), L(3) },                       /* 14 reserve              */
    { L(1), L(1), L(2) }                        /* 15 reserve              */
};
static const short pal4[2][3] = { { L(1), L(0), L(3) }, { L(7), L(6), L(2) } };   /* 2 bleu nuit, 3 or */
#undef L
static short pal_old[16][3];
static int   pal_on, pal_first, pal_last;

void kara_palette(int on)
{
    int i;
    short rgb[3];
    if (k_mono || on == pal_on) return;
    for (i = pal_first; i <= pal_last; i++) {
        if (on) {
            vq_color(kvh, i, 1, pal_old[i]);
            if (k_c4) { rgb[0] = pal4[i - 2][0]; rgb[1] = pal4[i - 2][1]; rgb[2] = pal4[i - 2][2]; }
            else { rgb[0] = pal16[i - 2][0]; rgb[1] = pal16[i - 2][1]; rgb[2] = pal16[i - 2][2]; }
            vs_color(kvh, i, rgb);
        } else vs_color(kvh, i, pal_old[i]);
    }
    pal_on = on;
}

/* fond : nombre de niveaux, couleurs, intensite selon x (0..(n-1)*256) */
static short lev_col[8];
static int   nlev;

static long ramp_v(short x)             /* x : colonne de l'ecran */
{
    long c = k_sw / 2, u = x - c, u2;
    if (u < 0) u = -u;
    u = u * 256 / c;                    /* 0 au centre, 256 au bord */
    if (u > 256) u = 256;
    u2 = u * u / 256;
    return (long)(nlev - 1) * (256 - u2);                       /* plus clair au centre */
}

/* trame ordonnee 4 x 4 ; pendant un glissement, ce qui est dessine prend la trame de sa
 * position d'arrivee (k_phase) : a la fin, tout le fond est aligne (glissement multiple de 4) */
static const unsigned char bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
static short k_phase;

static short lev_of(long v, short x, short y)
{
    int l = (int)(v >> 8), f = (int)((v & 255) >> 4);
    if (f > bayer[y & 3][x & 3]) l++;
    if (l >= nlev) l = nlev - 1;
    return (short)l;
}

/* motif du fond : 16 lignes de l'ecran au format du materiel, recopiees par le VDI */
#define TILE_H 16
static unsigned short *tile;
static int  tile_ok;                    /* 0 : a construire, 1 : pret, -1 : impossible (fond uni) */
static long tile_bpl;

static void tile_build(void)
{
    unsigned short pel[8];
    short i, r, g, x;
    tile_ok = -1;
    if (!tile || !k_scr || nlev < 2) return;    /* fond uni : un simple rectangle, plus rapide */
    if (k_planes == 16) {               /* Falcon 16 bits : RRRRRGGGGGGBBBBB */
        for (i = 0; i < nlev; i++) {
            short rgb[3];
            vq_color(kvh, lev_col[i], 1, rgb);
            pel[i] = (unsigned short)((((long)rgb[0] * 31 / 1000) << 11) | (((long)rgb[1] * 63 / 1000) << 5) | ((long)rgb[2] * 31 / 1000));
        }
        for (x = 0; x < k_sw; x++) {    /* intensite calculee une fois par colonne */
            long v = ramp_v(x);
            for (r = 0; r < TILE_H; r++) tile[(long)r * (tile_bpl / 2) + x] = pel[lev_of(v, x, r)];
        }
    } else {
        /* valeur des pixels : tracee puis relue (le fond la recouvre ensuite) */
        for (i = 0; i < nlev; i++) {
            short p[4], pv, iv;
            p[0] = p[2] = ax; p[1] = p[3] = ay;
            vs_clip(kvh, 0, p);
            vswr_mode(kvh, MD_REPLACE);
            vsl_color(kvh, lev_col[i]);
            vsl_width(kvh, 1);
            v_pline(kvh, 2, p);
            ka_ok = 0;
            v_get_pixel(kvh, ax, ay, &pv, &iv);
            pel[i] = (unsigned short)pv;
        }
        memset(tile, 0, TILE_H * tile_bpl);
        for (g = 0; g < k_sw / 16; g++)
            for (x = 0; x < 16; x++) {          /* intensite calculee une fois par colonne */
                long v = ramp_v((short)(g * 16 + x));
                unsigned short b = (unsigned short)(0x8000 >> x);
                for (r = 0; r < TILE_H; r++) {
                    unsigned short pv = pel[lev_of(v, (short)(g * 16 + x), r)];
                    unsigned short *w = tile + (long)r * (tile_bpl / 2) + g * k_planes;
                    for (i = 0; i < k_planes; i++) if (pv & (1 << i)) w[i] |= b;
                }
            }
    }
    tile_ok = 1;
}

/* ------------------------------------------------------------------ */
/* initialisation                                                      */
/* ------------------------------------------------------------------ */
int kara_init(short vh, short scr_w, short scr_h, short dw, short pixw, short pixh, short ncolors, short planes, int blitter)
{
    short mode = (blitter & 1) ? 0 : 3;         /* sans blitter (TT) : TT-RAM, plus rapide pour le processeur */
    int i, j;
    long need;
    short vht;
    kvh = vh;
    k_dw = dw;
    k_planes = planes;
    for (i = 0; i < 256; i++) {
        unsigned short v = 0;
        for (j = 0; j < 8; j++) if (i & (0x80 >> j)) v |= (unsigned short)(0xC000 >> (2 * j));
        dbl[i] = v;
    }
    for (i = 0; i < 256; i++) a2l[i] = (unsigned char)(i < 128 ? i : '?');
    for (i = 0xA0; i <= 0xFF; i++) { int a = uni_to_atari((unsigned long)i); if (a >= 0x80 && a2l[a] == '?') a2l[a] = (unsigned char)i; }
    a2l[0xB4] = 'o'; a2l[0xB5] = 'O';           /* oe, OE : pas dans Latin-1 */

    /* pixels non carres : ST moyenne resolution (hauts), TT basse resolution (larges) */
    k_xd = pixw * 4 < pixh * 3;
    k_yd = pixw * 2 > pixh * 3;
    vht = k_yd ? scr_h / 2 : scr_h;
    fl_ = (vht >= 380 && !k_xd && !k_yd) ? &kf_big : &kf_small;
    fs_ = &kf_small;
    ft_ = &kf_tiny;
    fdh = (short)(fl_->h << k_yd);
    sdh = (short)(fs_->h << k_yd);
    tdh = (short)(ft_->h << k_yd);
    k_sw = scr_w;
    k_mw = (short)((dw + 15) / 16 + 3);
    need = (long)k_mw * 2 * fdh;
    m_size = need;
    k_blit = (blitter & 2) != 0;
    m_cur = (unsigned short *)Mxalloc((2 + NCACHE) * need, mode);  /* blitter : memoire ST obligatoire */
    if ((long)m_cur == -32L) m_cur = (unsigned short *)Malloc((2 + NCACHE) * need);
    if ((long)m_cur <= 0) { m_cur = 0; fl_ = 0; return -1; }
    m_tmp = m_cur + need / 2;
    for (i = 0; i < NCACHE; i++) m_cache[i] = m_tmp + (long)(i + 1) * (need / 2);
    cache_reset();

    /* motif du fond (ecran standard : 1, 2, 4, 8 plans ou 16 bits) */
    tile_bpl = (long)scr_w * planes / 8;
    if ((planes == 1 || planes == 2 || planes == 4 || planes == 8 || planes == 16) && !(scr_w & 15)) {
        tile = (unsigned short *)Mxalloc(TILE_H * tile_bpl, mode);
        if ((long)tile == -32L) tile = (unsigned short *)Malloc(TILE_H * tile_bpl);
        if ((long)tile <= 0) tile = 0;
    }

    k_mono = ncolors <= 2;
    k_c4 = ncolors > 2 && ncolors < 16;
    if (k_mono) {                       /* blanc, bandeaux noirs, ligne chantee dans un cadre noir */
        nlev = 1; lev_col[0] = 0;
        c_bg = 0; c_fut = 1; c_past = 1; d_past = 1; c_hi = 0; c_acc = 0;
        c_hdr = 0; c_dim = 0; c_track = 0; c_bar = 0; c_shadow = 1; k_shadow = 0;
    } else if (k_c4) {                  /* 4 couleurs : bleu nuit, texte blanc, or */
        pal_first = 2; pal_last = 3;
        nlev = 1; lev_col[0] = 2;                   /* fond bleu nuit uni */
        c_bg = 2; c_fut = 0; c_past = 0; d_past = 1; c_hi = 0; c_acc = 3;
        c_hdr = 0; c_dim = 0; c_track = 2; c_bar = 3; c_shadow = 1; k_shadow = 1;
    } else {
        pal_first = 2; pal_last = 15;
        nlev = 5;
        for (i = 0; i < 5; i++) lev_col[i] = (short)(2 + i);
        c_bg = 3; c_fut = 10; c_past = 11; d_past = 0; c_hi = 0; c_acc = 9;
        c_hdr = 0; c_dim = 12; c_track = 13; c_bar = 9; c_shadow = 1; k_shadow = 1;
    }
    return 0;
}

void kara_texts(const char *hint, const char *hint2, const char *hint3, const char *nolyr, const char *stopped, const char *paused)
{
    t_hint = hint; t_hint2 = hint2; t_hint3 = hint3; t_nolyr = nolyr; t_stop = stopped; t_pause = paused;
}

/* ------------------------------------------------------------------ */
/* dessin                                                              */
/* ------------------------------------------------------------------ */
static int rc_and(const GRECT *a, GRECT *b)
{
    short x1 = a->g_x > b->g_x ? a->g_x : b->g_x;
    short y1 = a->g_y > b->g_y ? a->g_y : b->g_y;
    short x2 = (a->g_x + a->g_w) < (b->g_x + b->g_w) ? (a->g_x + a->g_w) : (b->g_x + b->g_w);
    short y2 = (a->g_y + a->g_h) < (b->g_y + b->g_h) ? (a->g_y + a->g_h) : (b->g_y + b->g_h);
    b->g_x = x1; b->g_y = y1; b->g_w = x2 - x1; b->g_h = y2 - y1;
    return b->g_w > 0 && b->g_h > 0;
}

/* rectangle plein (zone : coordonnees relatives), decoupe par kclip */
/* reglages VDI du remplissage gardes d'un appel a l'autre (un appel VDI coute cher) ;
 * ka_ok = 0 des qu'un autre dessin les change, et au debut de chaque image */
/* valeur de pixel d'une couleur VDI (index 1 n'est pas le pixel 1 sur ST) : tracee puis relue,
 * le point d'origine est remis ; gardee pour la suite */
static short kpx[16];
static unsigned short kpx_ok;

static short pix_of(short col)
{
    short p[4], pv, iv, ov, oi;
    if (col < 0 || col > 15) return -1;
    if (kpx_ok & (1u << col)) return kpx[col];
    p[0] = p[2] = ax; p[1] = p[3] = ay;
    v_get_pixel(kvh, ax, ay, &ov, &oi);
    vs_clip(kvh, 0, p);
    vswr_mode(kvh, MD_REPLACE);
    vsl_width(kvh, 1);
    vsl_color(kvh, col);
    v_pline(kvh, 2, p);
    v_get_pixel(kvh, ax, ay, &pv, &iv);
    vsl_color(kvh, oi);
    v_pline(kvh, 2, p);
    ka_ok = 0;
    kpx[col] = pv; kpx_ok |= (unsigned short)(1u << col);
    return pv;
}

/* rectangle plein ecrit directement dans l'ecran (plans entrelaces 1, 2, 4 ou 8) :
 * bien plus rapide qu'un appel VDI pour les petites barres du vumetre */
static void fill_direct(short x, short y, short w, short h, short pv)
{
    short np = (short)k_planes, x1 = x + w - 1, wa = x >> 4, wb = x1 >> 4, i, pl;
    unsigned short ml = (unsigned short)(0xFFFFu >> (x & 15)), mr = (unsigned short)(0xFFFFu << (15 - (x1 & 15)));
    for (; h > 0; h--, y++) {
        unsigned short *row = (unsigned short *)(k_scr + (long)y * k_bpl) + (long)wa * np;
        for (i = wa; i <= wb; i++) {
            unsigned short m = 0xFFFFu;
            if (i == wa) m &= ml;
            if (i == wb) m &= mr;
            for (pl = 0; pl < np; pl++) {
                if (pv & (1 << pl)) row[pl] |= m;
                else row[pl] &= (unsigned short)~m;
            }
            row += np;
        }
    }
}

static void kbar(short x, short y, short w, short h, short col)
{
    GRECT r;
    short p[4];
    r.g_x = ax + x; r.g_y = ay + y; r.g_w = w; r.g_h = h;
    if (!rc_and(&kclip, &r)) return;             /* decoupe faite ici : pas de decoupe VDI */
    if (k_scr && (k_planes == 1 || k_planes == 2 || k_planes == 4 || k_planes == 8)) {
        short pv = pix_of(col);
        if (pv >= 0) { fill_direct(r.g_x, r.g_y, r.g_w, r.g_h, pv); return; }
    }
    p[0] = r.g_x; p[1] = r.g_y; p[2] = r.g_x + r.g_w - 1; p[3] = r.g_y + r.g_h - 1;
    if (!ka_ok) {
        vswr_mode(kvh, MD_REPLACE);
        vsf_interior(kvh, FIS_SOLID);
        vsf_perimeter(kvh, 0);
        vs_clip(kvh, 0, p);
        ka_ok = 1; ka_col = -1;
    }
    if (col != ka_col) { vsf_color(kvh, col); ka_col = col; }
    v_bar(kvh, p);
}

/* fond (degrade) du rectangle */
static void kbg(short x, short y, short w, short h)
{
    GRECT r;
    MFDB src, dst;
    short pxy[8], yy, y1;
    if (tile_ok == 0 && pal_on == !k_mono && kclip.g_x <= ax && kclip.g_y <= ay
        && kclip.g_x + kclip.g_w > ax && kclip.g_y + kclip.g_h > ay) tile_build();
    if (tile_ok != 1) { kbar(x, y, w, h, c_bg); return; }
    r.g_x = ax + x; r.g_y = ay + y; r.g_w = w; r.g_h = h;
    if (!rc_and(&kclip, &r)) return;
    src.fd_addr = tile; src.fd_w = k_sw; src.fd_h = TILE_H; src.fd_wdwidth = (short)(k_sw / 16);
    src.fd_stand = 0; src.fd_nplanes = k_planes; src.fd_r1 = src.fd_r2 = src.fd_r3 = 0;
    dst.fd_addr = 0;
    y1 = r.g_y + r.g_h;
    for (yy = r.g_y; yy < y1; ) {
        short t = (yy - k_phase) & (TILE_H - 1), n = TILE_H - t;
        if (n > y1 - yy) n = y1 - yy;
        pxy[0] = r.g_x; pxy[1] = t; pxy[2] = r.g_x + r.g_w - 1; pxy[3] = t + n - 1;
        pxy[4] = r.g_x; pxy[5] = yy; pxy[6] = r.g_x + r.g_w - 1; pxy[7] = yy + n - 1;
        vro_cpyfm(kvh, S_ONLY, pxy, &src, &dst);
        yy += n;
    }
}

/* masque (rows lignes) -> ecran : colonnes [sx, sx + w) du masque, en (sx + dx, y) ;
 * transparent (seuls les points du texte sont dessines) */
static void kblit(unsigned short *m, short rows, short sx, short w, short y, short fg, short dx)
{
    GRECT r;
    MFDB src, dst;
    short pxy[8], col[2];
    if (sx < 0) { w += sx; sx = 0; }
    if (sx + w > aw) w = aw - sx;
    if (w <= 0) return;
    r.g_x = ax + sx + dx; r.g_y = ay + y; r.g_w = w; r.g_h = rows;
    if (!rc_and(&kclip, &r)) return;
    src.fd_addr = m; src.fd_w = (short)(k_mw * 16); src.fd_h = rows; src.fd_wdwidth = k_mw;
    src.fd_stand = 0; src.fd_nplanes = 1; src.fd_r1 = src.fd_r2 = src.fd_r3 = 0;
    dst.fd_addr = 0;
    pxy[0] = r.g_x - ax - dx; pxy[1] = r.g_y - (ay + y);
    pxy[2] = pxy[0] + r.g_w - 1; pxy[3] = pxy[1] + r.g_h - 1;
    pxy[4] = r.g_x; pxy[5] = r.g_y; pxy[6] = r.g_x + r.g_w - 1; pxy[7] = r.g_y + r.g_h - 1;
    col[0] = fg; col[1] = 0;
    vrt_cpyfm(kvh, MD_TRANS, pxy, &src, &dst, col);
}

/* texte avec son ombre (un point en bas a droite) */
static void kshow(unsigned short *m, short rows, short sx, short w, short y, short fg)
{
    if (k_shadow) kblit(m, rows, sx, w, y + 1, c_shadow, 1);
    kblit(m, rows, sx, w, y, fg, 0);
}

static void orrow(unsigned short *row, unsigned long v, short x)
{
    short wi = x >> 4, sh = x & 15;
    if (x < 0 || wi >= k_mw - 2) return;
    row[wi] |= (unsigned short)(v >> (16 + sh));
    row[wi + 1] |= (unsigned short)(v >> sh);
    if (sh) row[wi + 2] |= (unsigned short)(v << (16 - sh));
}

static void put_glyph(unsigned short *m, const kfont_t *f, int c, short x)
{
    int gi = c - 32, w = f->w[gi], bpr, r, i;
    const unsigned char *b;
    if (!w) return;
    b = f->bits + f->off[gi];
    bpr = (w + 7) >> 3;
    x += (short)(f->bear[gi] << k_xd);
    for (r = 0; r < f->h; r++) {
        unsigned long v = 0;
        for (i = 0; i < bpr; i++) v |= (unsigned long)b[i] << (24 - 8 * i);
        b += bpr;
        if (!v) continue;
        if (k_xd) v = ((unsigned long)dbl[v >> 24] << 16) | dbl[(v >> 16) & 0xFF];
        if (k_yd) {
            orrow(m + (long)(2 * r) * k_mw, v, x);
            orrow(m + (long)(2 * r + 1) * k_mw, v, x);
        } else orrow(m + (long)r * k_mw, v, x);
    }
}

static void mclear(unsigned short *m, short rows)
{
    memset(m, 0, (long)rows * k_mw * 2);
}

/* texte d'une ligne de paroles dans un masque */
static void render_line(int k, unsigned short *m)
{
    kline_t *L = &lin[k];
    int s;
    mclear(m, fdh);
    for (s = L->s0; s < L->s1; s++) {
        const u8 *p = syl[s].p, *e = syl[s].p + syl[s].len;
        short x = L->x0 + syl[s].x;
        while (p < e) {
            int c = kcp(&p, e);
            if (!c) continue;
            if (x >= 0) put_glyph(m, fl_, c, x);
            x += adv_of(fl_, c);
        }
    }
}

/* texte de l'interface (jeu Atari) ; renvoie la largeur ; dessin si m */
static short atext(unsigned short *m, const kfont_t *f, const char *s, short x, short maxw)
{
    short w = 0;
    for (; *s; s++) {
        int c = a2l[(unsigned char)*s];
        short a;
        if (c < 32 || (c >= 127 && c < 160)) continue;
        a = (short)(f->adv[c - 32] << k_xd);
        if (maxw && w + a > maxw) break;
        if (m) put_glyph(m, f, c, (short)(x + w));
        w += a;
    }
    return w;
}

/* texte de l'interface a la position (x, y) de la zone ; x < 0 : centre ; le fond est deja la */
static void ktext(const kfont_t *f, const char *s, short x, short y, short maxw, short fg)
{
    short rows = (short)(f->h << k_yd), w;
    char buf[100];
    w = atext(0, f, s, 0, 0);
    strncpy(buf, s, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = 0;
    if (maxw && w > maxw) {                     /* trop long : "..." */
        short dw3 = atext(0, f, "...", 0, 0);
        int n = (int)strlen(buf);
        while (n > 0 && atext(0, f, buf, 0, 0) + dw3 > maxw) buf[--n] = 0;
        strcat(buf, "...");
        w = atext(0, f, buf, 0, 0);
    }
    if (x < 0) x = (aw - w) / 2;
    mclear(m_tmp, rows);
    atext(m_tmp, f, buf, x, 0);
    if (k_mono) kblit(m_tmp, rows, x, w + 2, y, fg, 0);
    else kshow(m_tmp, rows, x, w + 2, y, fg);
}

static void dither(unsigned short *m, short rows, short y)
{
    short r, i;
    for (r = 0; r < rows; r++) {
        unsigned short pat = ((y + r) & 1) ? 0x5555 : 0xAAAA, *row = m + (long)r * k_mw;
        for (i = 0; i < k_mw; i++) row[i] &= pat;
    }
}

static int cache_find(int k)
{
    int i;
    for (i = 0; i < NCACHE; i++) if (cache_idx[i] == k) { cache_age[i] = ++cache_clock; return i; }
    return -1;
}

static unsigned short *line_mask(int k)
{
    int i, old = 0;
    if (k == cur_idx) return m_cur;
    i = cache_find(k);
    if (i >= 0) return m_cache[i];
    for (i = 1; i < NCACHE; i++) if (cache_age[i] < cache_age[old]) old = i;   /* la plus ancienne */
    render_line(k, m_cache[old]);
    cache_idx[old] = k;
    cache_age[old] = ++cache_clock;
    return m_cache[old];
}

static short line_y(int k)                      /* haut de la bande de la ligne k */
{
    return (short)(cy + (k - kcur) * lh - koff);
}

/* x de fin de la partie chantee de la ligne k au tick t */
static short wipe_x(int k, u32 t)
{
    kline_t *L = &lin[k];
    int s;
    short x = L->vl - bpad;
    if (t < L->t0) return x;
    for (s = L->s0; s < L->s1; s++) {
        u32 d;
        if (t < syl[s].tick) break;
        d = syl_dur(s, s == L->s1 - 1);
        {
            short xs = L->x0 + syl[s].x, xe;
            if (!d || t >= syl[s].tick + d) xe = xs + syl[s].w;
            else xe = (short)(xs + (long)syl[s].w * (long)(t - syl[s].tick) / (long)d);
            if (xe > x) x = xe;
        }
    }
    if (s == L->s1 && x >= L->vr) x = L->vr + bpad;
    return x;
}

/* ligne en cours : texte de la partie [xa, xb), chantee ou non (par-dessus) */
static void cur_seg(int k, short y, short xa, short xb, int sung)
{
    kline_t *L = &lin[k];
    short bl = L->vl - bpad, br = L->vr + bpad, ty = y + (lh - fdh) / 2;
    if (xa < bl) xa = bl;
    if (xb > br) xb = br;
    if (xb <= xa) return;
    if (sung) kblit(m_cur, fdh, xa, xb - xa, ty, c_acc, 0);
    else if (k_mono) {                          /* blanc tramé sur le bandeau noir */
        memcpy(m_tmp, m_cur, m_size);
        dither(m_tmp, fdh, ty);
        kblit(m_tmp, fdh, xa, xb - xa, ty, c_hi, 0);
    } else kshow(m_cur, fdh, xa, xb - xa, ty, c_hi);
}

/* bandeau arrondi de la ligne chantee (monochrome) */
static void cur_band(int k, short y)
{
    GRECT r;
    short p[4], bt = (lh - fdh) / 4;
    r.g_x = ax + lin[k].vl - bpad; r.g_y = ay + y + bt;
    r.g_w = lin[k].vr - lin[k].vl + 2 * bpad; r.g_h = lh - 2 * bt;
    p[0] = r.g_x; p[1] = r.g_y; p[2] = r.g_x + r.g_w - 1; p[3] = r.g_y + r.g_h - 1;
    if (!rc_and(&kclip, &r)) return;
    {
        short c[4];
        c[0] = r.g_x; c[1] = r.g_y; c[2] = r.g_x + r.g_w - 1; c[3] = r.g_y + r.g_h - 1;
        vs_clip(kvh, 1, c);
    }
    vswr_mode(kvh, MD_REPLACE);
    vsf_interior(kvh, FIS_SOLID);
    vsf_color(kvh, 1);
    vsf_perimeter(kvh, 0);
    v_rfbox(kvh, p);
    vs_clip(kvh, 0, p);
    ka_ok = 0;
}

static void draw_cur(int k, short y)
{
    if (cur_idx != k) {
        int i = cache_find(k);
        if (i >= 0) memcpy(m_cur, m_cache[i], m_size);    /* deja dessinee */
        else render_line(k, m_cur);
        cur_idx = k;
    }
    kbg(0, y, aw, lh);
    if (k_mono) cur_band(k, y);
    cur_seg(k, y, kwx, lin[k].vr + bpad, 0);
    cur_seg(k, y, lin[k].vl - bpad, kwx, 1);
}

/* une ligne entiere a sa place (fond compris) ; le texte est pret avant de dessiner */
static void draw_line(int k, short y)
{
    kline_t *L;
    unsigned short *m;
    short ty = y + (lh - fdh) / 2;
    if (k < 0 || k >= nlin || lin[k].s0 == lin[k].s1) { kbg(0, y, aw, lh); return; }
    L = &lin[k];
    if (k == kcur) { draw_cur(k, y); return; }
    m = line_mask(k);
    if (k < kcur && d_past) {
        memcpy(m_tmp, m, m_size);
        dither(m_tmp, fdh, ty);
        m = m_tmp;
    }
    kbg(0, y, aw, lh);
    if (k_mono || (k < kcur && d_past)) kblit(m, fdh, L->vl - 2, L->vr - L->vl + 4, ty, k < kcur ? c_past : c_fut, 0);
    else kshow(m, fdh, L->vl - 2, L->vr - L->vl + 4, ty, k < kcur ? c_past : c_fut);
}

/* paroles dans la bande [y0, y1) de la zone (decoupe en plus de kclip) */
static void draw_lines(short y0, short y1)
{
    GRECT save = kclip, r;
    int k, k0, k1;
    if (y0 < ytop) y0 = ytop;
    if (y1 > ybot) y1 = ybot;
    if (y1 <= y0) return;
    r.g_x = ax; r.g_y = ay + y0; r.g_w = aw; r.g_h = y1 - y0;
    if (!rc_and(&save, &r)) return;
    kclip = r;
    /* bandes des lignes (indices hors du texte : fond seul) */
    k0 = kcur + (y0 - cy + koff + 4 * lh) / lh - 4;
    k1 = kcur + (y1 - 1 - cy + koff + 4 * lh) / lh - 4;
    for (k = k0; k <= k1; k++) {
        short y = line_y(k);
        if (y + lh <= y0 || y >= y1) continue;
        draw_line(k, y);
    }
    kclip = save;
}

static void fmt_t(char *o, u32 s)
{
    u32 m = s / 60;
    s %= 60;
    if (m >= 100) m = 99;
    o[0] = (char)('0' + m / 10); o[1] = (char)('0' + m % 10); o[2] = ':';
    o[3] = (char)('0' + s / 10); o[4] = (char)('0' + s % 10); o[5] = 0;
}

static short time_w(void)
{
    return atext(0, fs_, "00:00 / 00:00", 0, 0) + pad;
}

/* fond des bandeaux du haut et du bas */
static void hdr_bg(short x, short y, short w, short h)
{
    if (k_mono) kbar(x, y, w, h, 1);
    else kbg(x, y, w, h);
}

static void draw_time(const kinfo_t *in)
{
    char t[40];
    short x0 = aw - time_w() - 2 * pad;
    hdr_bg(x0, pad - 1, aw - x0, sdh + 2);
    if (in->state == 0) return;
    fmt_t(t, in->pos_ms / 1000);
    strcat(t, " / ");
    fmt_t(t + strlen(t), (in->dur_ms + 500) / 1000);
    ktext(fs_, t, aw - 2 * pad - atext(0, fs_, t, 0, 0), pad, 0, c_dim);
}

/* bandeau du bas : rappel des touches, ou PAUSE */
static void draw_footer(const kinfo_t *in)
{
    hdr_bg(0, foot_y, aw, ah - foot_y);
    if (in->state == 2) ktext(fs_, t_pause, -1, ah - sdh - pad / 2, 0, c_acc);
    else {
        const char *h = t_hint;                 /* le plus long rappel qui tient en largeur */
        if (atext(0, ft_, h, 0, 0) > aw - 4 * pad) h = t_hint2;
        if (atext(0, ft_, h, 0, 0) > aw - 4 * pad) h = t_hint3;
        ktext(ft_, h, -1, ah - tdh - pad / 2, aw - 4 * pad, c_dim);
    }
}

/* ------------------------------------------------------------------ */
/* vumetre : numero du canal, barre, nom de l'instrument               */
/* ------------------------------------------------------------------ */
void kara_vu(int on) { k_vu = on; }

static void vu_xy(int c, short *x, short *y)
{
    *x = (short)(2 * pad + (c % vu_C) * vu_cw);
    *y = (short)(vu_y + (c / vu_C) * vu_rh);
}

static short vu_px_of(const kinfo_t *in, int c)
{
    return in->vu ? (short)((long)in->vu[c] * vu_barw / 127) : 0;
}

/* barre du canal c a la longueur px (seule la difference est dessinee) */
static void vu_bar(int c, short px)
{
    short x, y, bx, by, bh, old = k_vupx[c];
    vu_xy(c, &x, &y);
    bx = x + vu_numw; bh = vu_rh - 4; by = y + 2;
    if (px > old) kbar(bx + old, by, px - old, bh, c_bar);
    else if (px < old) {
        hdr_bg(bx + px, by, old - px, bh);
        kbar(bx + px, by + bh / 2, old - px, 1, c_track);
    }
    k_vupx[c] = px;
}

static void vu_name(int c, const char *nm)
{
    short x, y, nx;
    k_vunm[c] = nm;
    if (vu_namew <= 0) return;
    vu_xy(c, &x, &y);
    nx = x + vu_numw + vu_barw + 6;
    hdr_bg(nx, y, vu_namew, vu_rh);
    if (nm && nm[0]) ktext(ft_, nm, nx, y + 1, vu_namew, c_dim);
}

static void draw_vu(const kinfo_t *in)
{
    int c;
    char n[4];
    hdr_bg(0, vu_y - pad / 2, aw, foot_y - (vu_y - pad / 2));
    for (c = 0; c < 16; c++) {
        short x, y;
        vu_xy(c, &x, &y);
        n[0] = (char)(c >= 9 ? '1' : ' '); n[1] = (char)('0' + (c + 1) % 10); n[2] = 0;
        ktext(ft_, n, x, y + 1, 0, c_dim);
        kbar(x + vu_numw, y + 2 + (vu_rh - 4) / 2, vu_barw, 1, c_track);
        k_vupx[c] = 0;
        vu_bar(c, vu_px_of(in, c));
        vu_name(c, in->vu_nm ? in->vu_nm[c] : 0);
    }
}

/* changements seulement */
static void vu_frame(const kinfo_t *in)
{
    int c;
    for (c = 0; c < 16; c++) {
        short px = vu_px_of(in, c);
        const char *nm = in->vu_nm ? in->vu_nm[c] : 0;
        if (px != k_vupx[c]) vu_bar(c, px);
        if (nm != k_vunm[c]) vu_name(c, nm);
    }
}

static int vu_changed(const kinfo_t *in)
{
    int c;
    if (!k_vuon) return 0;
    for (c = 0; c < 16; c++) {
        if (vu_px_of(in, c) != k_vupx[c]) return 1;
        if ((in->vu_nm ? in->vu_nm[c] : 0) != k_vunm[c]) return 1;
    }
    return 0;
}

static short bar_w(const kinfo_t *in);
static void draw_bar(const kinfo_t *in)
{
    short w = bar_w(in), x0 = 2 * pad, bw = aw - 4 * pad;
    if (w > bw) w = bw;
    hdr_bg(0, bar_y - 1, aw, bar_h + 2);
    kbar(x0 + w, bar_y + bar_h / 2, bw - w, 1, c_track);
    if (w > 0) kbar(x0, bar_y, w, bar_h, c_bar);
    k_barw = w;
}

static void draw_message(const kinfo_t *in)
{
    const char *sub = in->state == 0 ? t_stop : t_nolyr;
    short y = cy;
    kbg(0, ytop, aw, ybot - ytop);
    if (in->state && in->title && in->title[0]) {
        short rows = fdh, w;
        char buf[100];
        strncpy(buf, in->title, sizeof(buf) - 1);
        buf[sizeof(buf) - 1] = 0;
        w = atext(0, fl_, buf, 0, 0);
        while (w > aw - 2 * pad && strlen(buf) > 3) { buf[strlen(buf) - 1] = 0; w = atext(0, fl_, buf, 0, 0); }
        mclear(m_tmp, rows);
        atext(m_tmp, fl_, buf, (aw - w) / 2, 0);
        if (k_mono) kblit(m_tmp, rows, (aw - w) / 2, w + 2, y + (lh - fdh) / 2, 1, 0);
        else kshow(m_tmp, rows, (aw - w) / 2, w + 2, y + (lh - fdh) / 2, c_hi);
        y += lh;
    }
    ktext(fs_, sub, -1, y + (lh - sdh) / 2, aw - 2 * pad, k_mono ? 1 : c_dim);
}

void kara_begin(short x, short y, short w, short h)
{
    ax = x; ay = y; aw = w; ah = h;
    pad = sdh / 2 < 3 ? 3 : sdh / 2;
    hdr_h = sdh + 2 * pad;
    bar_h = ah >= 380 ? 3 : 2;
    bar_y = hdr_h - bar_h - 1;                  /* barre de progression au bas du bandeau */
    hdr_h += 2;
    foot_y = ah - tdh - pad;                    /* rappel des touches : toute petite police */
    if (foot_y > ah - sdh - pad) foot_y = ah - sdh - pad;   /* place pour PAUSE */
    ytop = hdr_h + pad;
    ybot = foot_y - pad / 2;
    lh = (short)((fdh * 3 / 2 + 3) & ~3);       /* multiple de 4 : la trame du fond reste en place */
    k_vuon = 0;
    if (k_vu) {
        vu_R = ah >= 300 ? 4 : 2;
        vu_C = (short)(16 / vu_R);
        vu_rh = tdh + 2;
        vu_y = foot_y - vu_R * vu_rh - pad / 2;
        vu_cw = (aw - 4 * pad) / vu_C;
        vu_numw = atext(0, ft_, "16", 0, 0) + 4;
        if (vu_cw - vu_numw >= 70) {            /* place pour le nom de l'instrument */
            vu_barw = (vu_cw - vu_numw) / 3;
            vu_namew = vu_cw - vu_numw - vu_barw - 10;
        } else {
            vu_barw = vu_cw - vu_numw - 6;
            vu_namew = 0;
        }
        if (vu_y - pad - ytop >= 2 * lh && vu_barw > 4) {   /* au moins deux lignes de paroles */
            k_vuon = 1;
            ybot = vu_y - pad;
        }
    }
    cy = (short)(ytop + (long)(ybot - ytop) * 11 / 20 - lh / 2);
    /* lignes entieres seulement : au repos, aucune ligne coupee en haut ou en bas */
    ytop = cy - ((cy - ytop) / lh) * lh;
    ybot = cy + lh + ((ybot - cy - lh) / lh) * lh;
    bpad = (short)(fdh / 3);
    kcur = 0; ktgt = 0; koff = 0; kdist = 0;
    kwx = -32000;
    cache_reset();
    k_sec = 0xffffffffUL; k_barw = -1; k_state = -1;
}

static int line_at(u32 t)
{
    int k = kcur, i;
    if (k < 0 || k >= nlin) k = 0;
    if (lin[k].tsw > t) k = 0;                  /* retour en arriere */
    for (i = k + 1; i < nlin; i++) {
        if (lin[i].s0 == lin[i].s1) continue;
        if (lin[i].tsw > t) break;
        k = i;
    }
    while (k < nlin && lin[k].s0 == lin[k].s1) k++;
    return k < nlin ? k : nlin - 1;
}

void kara_draw(const GRECT *clip, const kinfo_t *in)
{
    GRECT a;
    a.g_x = ax; a.g_y = ay; a.g_w = aw; a.g_h = ah;
    kclip = *clip;
    ka_ok = 0;
    if (!rc_and(&a, &kclip)) return;
    if (koff == 0 && kara_has() && in->state) {
        kcur = line_at(in->tick);
        kwx = wipe_x(kcur, in->tick);
    }
    hdr_bg(0, 0, aw, hdr_h);
    kbg(0, hdr_h, aw, ytop - hdr_h);
    ktext(fs_, in->title ? in->title : "", 2 * pad, pad, aw - 5 * pad - time_w(), c_hdr);
    draw_time(in);
    draw_bar(in);
    if (kara_has() && in->state) draw_lines(ytop, ybot);
    else draw_message(in);
    if (k_vuon) {
        kbg(0, ybot, aw, vu_y - pad / 2 - ybot);
        draw_vu(in);
    } else kbg(0, ybot, aw, foot_y - ybot);
    draw_footer(in);
    k_sec = in->pos_ms / 1000;
    k_state = in->state;
}

/* glissement : facteur 0..256, depart et arrivee en douceur (u^2 (3 - 2u)) */
static short ease(long ms)
{
    long u;
    if (ms <= 0) return 0;
    if (ms >= ANIM_MS) return 256;
    u = ms * 256 / ANIM_MS;
    return (short)(u * u * (768 - 2 * u) / 65536L);
}

void kara_fast(void *scr, long bpl)
{
    k_scr = (char *)scr;
    k_bpl = bpl;
    kpx_ok = 0;
    tile_ok = 0;                                /* motif refait (palette, valeurs des pixels) */
}

/* copie vers le bas de la memoire (dst < src), n pair */
static void fcopy(char *dst, const char *src, long n)
{
    long blk = n / 40;
    if (blk > 0) {
        __asm__ volatile (
            "1: movem.l (%0)+,%%d1-%%d7/%%a2-%%a4\n\t"
            "movem.l %%d1-%%d7/%%a2-%%a4,(%1)\n\t"
            "lea 40(%1),%1\n\t"
            "subq.l #1,%2\n\t"
            "bne.s 1b"
            : "+a"(src), "+a"(dst), "+d"(blk)
            :
            : "d1", "d2", "d3", "d4", "d5", "d6", "d7", "a2", "a3", "a4", "memory", "cc");
    }
    n %= 40;
    while (n >= 2) { *(short *)dst = *(const short *)src; dst += 2; src += 2; n -= 2; }
}

/* copie par le blitter, par tranches courtes en mode HOG (environ 1 ms chacune) :
 * entre deux tranches le processeur reprend la main et sert les interruptions (MIDI) */
static char *bl_dst, *bl_src;
static short bl_rows, bl_words;

static long blit_sv(void)
{
    volatile unsigned short *b = (volatile unsigned short *)0xFF8A00L;
    volatile unsigned char *c = (volatile unsigned char *)0xFF8A00L;
    short per = (short)(1024 / bl_words), left = bl_rows;
    if (per < 1) per = 1;
    b[0x20 / 2] = 2; b[0x22 / 2] = 2;                       /* source : pas en x et en fin de ligne */
    *(volatile long *)(c + 0x24) = (long)bl_src;
    b[0x28 / 2] = 0xFFFF; b[0x2A / 2] = 0xFFFF; b[0x2C / 2] = 0xFFFF;
    b[0x2E / 2] = 2; b[0x30 / 2] = 2;
    *(volatile long *)(c + 0x32) = (long)bl_dst;
    b[0x36 / 2] = (unsigned short)bl_words;
    c[0x3A] = 2;                                            /* source seule */
    c[0x3B] = 3;                                            /* copie */
    c[0x3D] = 0;                                            /* pas de decalage */
    while (left > 0) {
        short n = left > per ? per : left;
        b[0x38 / 2] = (unsigned short)n;
        c[0x3C] = 0xC0;                                     /* depart, mode HOG */
        while (c[0x3C] & 0x80) ;
        left -= n;
    }
    return 0;
}

static void scroll_up(short d)
{
    MFDB s;
    short pxy[8];
    if (d <= 0) return;
    if (d >= ybot - ytop) { draw_lines(ytop, ybot); return; }
    if (k_scr && ax <= 1 && ax + aw >= k_sw - 1) {     /* lignes entieres de l'ecran : copie directe */
        char *dst = k_scr + (long)(ay + ytop) * k_bpl;
        long t0 = (long)player_hz200();
        if (k_blit && !(k_bpl & 1) && k_bpl / 2 <= 0x7fff) {
            bl_dst = dst; bl_src = dst + (long)d * k_bpl;
            bl_rows = ybot - ytop - d; bl_words = (short)(k_bpl / 2);
            Supexec(blit_sv);
        } else fcopy(dst, dst + (long)d * k_bpl, (long)(ybot - ytop - d) * k_bpl);
        k_tscroll += (long)player_hz200() - t0; k_nscroll++;
        return;
    }
    s.fd_addr = 0;
    pxy[0] = ax; pxy[1] = ay + ytop + d; pxy[2] = ax + aw - 1; pxy[3] = ay + ybot - 1;
    pxy[4] = ax; pxy[5] = ay + ytop; pxy[6] = ax + aw - 1; pxy[7] = ay + ybot - 1 - d;
    vro_cpyfm(kvh, S_ONLY, pxy, &s, &s);
}

static short bar_w(const kinfo_t *in)
{
    u32 p;
    short bw = aw - 4 * pad;
    if (!in->state || !in->dur_ms) return 0;
    p = in->pos_ms > in->dur_ms ? in->dur_ms : in->pos_ms;
    return (short)((long)bw * (long)(p / 100) / (long)(in->dur_ms / 100 ? in->dur_ms / 100 : 1));
}

/* rien a dessiner ? (evite les appels a l'AES) */
int kara_idle(const kinfo_t *in)
{
    if (in->state != k_state || kdist) return 0;
    if (in->state && in->pos_ms / 1000 != k_sec) return 0;
    if (bar_w(in) != k_barw) return 0;
    if (vu_changed(in)) return 0;
    if (!kara_has() || !in->state) return 1;
    if (line_at(in->tick) != kcur) return 0;
    return wipe_x(kcur, in->tick) == kwx;
}

int kara_frame(const kinfo_t *in)
{
    GRECT a;
    a.g_x = ax; a.g_y = ay; a.g_w = aw; a.g_h = ah;
    kclip = a;
    ka_ok = 0;                                  /* l'interface a pu changer les reglages VDI */
    if (in->state != k_state) { kara_draw(&a, in); return 0; }
    if (in->state && in->pos_ms / 1000 != k_sec) { k_sec = in->pos_ms / 1000; draw_time(in); }
    if (in->state) {
        short w = bar_w(in);
        if (w > k_barw && k_barw >= 0) { kbar(2 * pad + k_barw, bar_y, w - k_barw, bar_h, c_bar); k_barw = w; }
        else if (w != k_barw) draw_bar(in);
    }
    if (k_vuon && !kdist) vu_frame(in);        /* pas pendant le glissement */
    if (!kara_has() || !in->state) return 0;

    if (kdist == 0) {
        int t = line_at(in->tick);
        if (t != kcur) {
            if (t > kcur && t - kcur <= 3) {    /* ligne suivante : glissement */
                short y = line_y(kcur);
                if (kwx < lin[kcur].vr + bpad) {  /* finir la couleur de la ligne chantee */
                    cur_seg(kcur, y, kwx, lin[kcur].vr + bpad, 1);
                    kwx = lin[kcur].vr + bpad;
                }
                ktgt = t;
                kdist = (short)((t - kcur) * lh);
                koff = 0;
                {                               /* lignes qui vont entrer par le bas : pretes avant */
                    int k;
                    for (k = kcur; k < nlin; k++) {
                        short yf = (short)(cy + (k - ktgt) * lh);
                        if (yf >= ybot) break;
                        if (yf + lh > ybot - kdist && lin[k].s0 != lin[k].s1) line_mask(k);
                    }
                }
                kt0 = -1;                       /* l'horloge part a l'image suivante */
                return 1;
            } else {                            /* saut : tout redessiner */
                kcur = t;
                kwx = wipe_x(kcur, in->tick);
                draw_lines(ytop, ybot);
                return 0;
            }
        }
    }
    if (kdist) {
        short s, d;
        if (kt0 < 0) kt0 = in->now_ms;
        s = (short)((long)kdist * ease(in->now_ms - kt0) / 256);
        d = s - koff;
        if (d > 0) {
            (void)Vsync();                      /* au retour du balayage : pas de dechirure */
            scroll_up(d);
            koff = s;
            k_phase = kdist - koff;
            draw_lines(ybot - d, ybot);
            k_phase = 0;
        }
        if (s >= kdist) {                       /* arrivee : couleurs de la ligne passee et de la nouvelle */
            int old = kcur;
            kcur = ktgt; koff = 0; kdist = 0;
            kwx = wipe_x(kcur, in->tick);
            draw_lines(line_y(old), line_y(old) + lh);
            draw_lines(line_y(kcur), line_y(kcur) + lh);
            return 0;
        }
        return 1;
    }
    {
        short x = wipe_x(kcur, in->tick), y = line_y(kcur);
        if (x > kwx) {
            short from = kwx;
            if (from <= lin[kcur].vl) from = lin[kcur].vl - bpad;
            if (cur_idx != kcur) { draw_lines(y, y + lh); kwx = x; return 0; }
            {
                GRECT save = kclip, r;
                r.g_x = ax; r.g_y = ay + ytop; r.g_w = aw; r.g_h = ybot - ytop;
                rc_and(&save, &r);
                kclip = r;
                cur_seg(kcur, y, from, x, 1);
                kclip = save;
            }
            kwx = x;
        } else if (x < kwx) {
            kwx = x;
            draw_lines(y, y + lh);
        }
    }
    return 0;
}
