/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - interface GEM
 *
 * Lecteur de fichiers MIDI pour Atari ST, STE, Mega STE, TT et Falcon d'origine.
 * La musique est jouee sous interruption (Timer A + emission MIDI) : GEM reste libre.
 * Programme (.PRG) et accessoire (.ACC) construits a partir des memes sources.
 * Interface reprise de CEMPLAY (CosmosEx Media Player).
 *
 * NB : chaines en jeu de caracteres Atari : \x82=e aigu, \x8a=e grave, \x85=a grave,
 *      \x88=e circonflexe, \x87=c cedille, \x93=o circonflexe, \x90=E aigu.
 */
#include <string.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <gem.h>
#include <mint/osbind.h>
#include "smf.h"
#include "player.h"
#include "synth.h"
#include "mem.h"
#include "playlist.h"
#include "lang.h"
#include "title.h"
#include "charset.h"
#include "notes.h"
#include "kara.h"

#define APPNAME   "Atarinside Midi Player"
#define VERSION   "1.0"
#define AMP_DATE  "2026-12-20"             /* date de la version (A propos) */
#define INFNAME   "AMPLAY.INF"
#define IDNAME    "AMPLAY.ID"

#define WKIND (NAME | MOVER | CLOSER | UPARROW | DNARROW | VSLIDE)
#define VKIND (NAME | MOVER | CLOSER)

#define WHITE_C 0
#define BLACK_C 1

/* ------------------------------------------------------------------ */
/* etat global                                                         */
/* ------------------------------------------------------------------ */
static short vh, wh = -1;
static short cw, ch, bw, bh_;
static short scr_w, scr_h;
static GRECT scr_rect;
static short work_x, work_y, work_w, work_h;
static short app_id;
static short ncolors = 2;

static int  shuffle;
static int  repeat_mode;        /* 0 non, 1 tout, 2 un morceau */
static int  synth = SY_GM;
static int  xlate_want = 1;     /* MT-32 + fichier GM : traduction a la volee */
static int  volume = 20;        /* cran 0..20 */
#define VOL_MAX 20
static int  sel = -1;
static int  top_line;
static char last_dir[PL_PATH];
static char lang_want[9];              /* langue choisie ; vide au premier lancement : celle du TOS */

/* langue du TOS -> fichier de langue ; anglais si elle n'est pas dans la liste */
static const char *tos_lang(int c)
{
    switch (c) {
    case 1: case 8: return "DE";        /* Allemagne, Suisse alemanique */
    case 2: case 7: return "FR";        /* France, Suisse romande */
    case 4:  return "ES";
    case 5:  return "IT";
    case 6:  return "SV";
    case 12: return "DA";
    case 14: return "NL";
    }
    return "EN";
}
static char app_dir[PL_PATH];
static char status_msg[48];
static long status_until;
static int  first_run;          /* aucun reglage pour cette machine */
static long acc_mem_kb = 160;   /* accessoire : reserve pour les morceaux */

/* machine */
static char mach_id[12];
static char mach_name[24];
static char list_name[PL_PATH + 16];

/* lecture */
#define PS_STOP 0
#define PS_PLAY 1
static int     ps = PS_STOP;
static int     cur = -1;
static song_t  song;
static int     song_ok;
static int     mt32names;
static int     fails;
static char    lyr_line[100];

static short   win_x = -1, win_y = -1;
static int     g_quit;

/* fenetre des instruments (vumetre) */
static short vu_wh = -1;
static int   vu_want;
static short vu_x = -1, vu_y = -1;
static short vwork_x, vwork_y, vwork_w, vwork_h;
static short vu_rowh, vu_barx, vu_barw, vu_namex, vu_W, vu_H;
static u8    vu_lvl[16];                /* niveau affiche (0..127) */
static short vu_px[16];                 /* longueur de barre dessinee */
static const char *vu_nm[16];           /* nom dessine */
static long  vu_last;
static int   vu_idle;
static char  vu_title[24];
#define DOCK_NONE  0
#define DOCK_BELOW 1
#define DOCK_RIGHT 2
#define DOCK_ABOVE 3
#define DOCK_LEFT  4
#define SNAP       12
static int   vu_dock;
static short dock_off;
static void  vu_follow(void);
static int   dock_pos(short w, short h, short *x, short *y);
static void  toggle_vu(void);
static void  vu_redraw_all(void);

/* modes de la fenetre : instruments, notes (piano roll), portees */
#define VM_INSTR 0
#define VM_ROLL  1
#define VM_STAFF 2
#define VM_COUNT 3
static int   vu_mode;
static GRECT vu_clip;                   /* rectangle en cours de dessin */
static unsigned short *nv_mem;          /* tampons des notes (reserves au demarrage) */
static int   nv_layers;                 /* couleurs de notes */
static int   nv_planes;                 /* plans de l'image (ceux de l'ecran, ou 1) */
static short nv_col[NV_LMAX];           /* couleur VDI de chaque tampon */
static void *nv_seq;                    /* lecteur d'avance du morceau */
static long  nv_last, nv_cost, nv_frames, nv_tsum, nv_tstep, nv_fdn, nv_tfull;
static int   has_blitter;
static int   nv_labels = 1;             /* cles des portees a redessiner */
static short nv_hdr;                    /* hauteur de la ligne du haut (canal affiche) */
static int   nv_chan = -1;              /* canal affiche (-1 : tous) */
static const char *nv_hdr_nm;           /* nom affiche dans la ligne du haut */
#define NVY (vwork_y + nv_hdr)
/* l'image des notes est faite des valeurs de pixel de l'ecran, plan par plan (format
   standard du VDI). Copie : ecriture directe quand c'est possible, sinon un morceau est
   recopie dans un petit tampon, converti par vr_trnfm et copie par vro_cpyfm. */
#define NVC_W 5                         /* mots par morceau (64 pixels + un mot de calage) */
static unsigned short *nvc_std, *nvc_dev;
static short scr_planes;
static unsigned short nv_pel[NV_LMAX], nv_bgpel;
static int   nv_pel_ok;
static int   fast_ok, fast_want = 1;    /* ecriture directe a l'ecran (NOTEFAST=0 : jamais) */
static short scr_bpl;
static int   scr_std;                   /* ecran standard (memoire video lineaire) */
static void  vu_set_title(void);
static void  nv_next_chan(int d);
static void  vu_next_mode(void);
static void  vu_redraw(GRECT *area, void (*fn)(void));

/* karaoke plein ecran */
static short kwh = -1;
static short kx, ky, kw, kh;
static int   kara_anim, kara_dirty, kara_test, kara_ok;
static int   kvu_want = 1;              /* vumetre sous les paroles (touche V) */
static const char *kvu_nm[16];
static long  kvu_last;
static long  ks_frames, ks_anim, ks_tsum, ks_tanim, ks_tmax;     /* statistiques (journal) */
static void  kara_open(void);
static void  kara_close(void);

/* titre defilant */
static int   marq_off;
static long  marq_next;
static char  marq_key[PL_DISP];

#ifdef AMP_ACC
long _stksize = 32768L;
static short menu_id = -1;
static int   acc_first_open = 1;
#endif

/* geometrie */
static short pad = 4;
static short y_title, y_artist, y_status, y_btn, h_btn, y_tog, h_tog, y_list, h_line, y_bot, h_bot;
static short n_lines, max_lines, want_lines;
static short W, H;
static short cols = 38;

enum { B_PREV, B_PLAY, B_STOP, B_NEXT, B_VIS, B_KARA, B_VOLM, B_VOLBAR, B_VOLP,
       B_SHUF, B_REP, B_SYN, B_LANG, B_INFO,
       B_ADDF, B_ADDD, B_DEL, B_CLR, B_LOAD, B_SAVE, B_COUNT };
static GRECT btn[B_COUNT];

/* ------------------------------------------------------------------ */
static long now_ms(void) { return (long)player_hz200() * 5; }

/* journal de diagnostic : actif si AMPLAY.DBG ou AMPTEST.FLG est a cote du programme */
static int   dbg_on;
static long  auto_quit_ms;
static char *dbg_buf;
static long  dbg_len;
#define DBG_MAX 16000L

static void dbg(const char *fmt, ...)
{
    char line[200];
    va_list ap;
    int n;
    if (!dbg_on || !dbg_buf) return;
    n = sprintf(line, "%7ld ", now_ms());
    va_start(ap, fmt);
    n += vsprintf(line + n, fmt, ap);
    va_end(ap);
    strcpy(line + n, "\r\n"); n += 2;
    if (dbg_len + n < DBG_MAX) { memcpy(dbg_buf + dbg_len, line, n); dbg_len += n; }
}

static void set_status(const char *s, int seconds)
{
    strncpy(status_msg, s, sizeof(status_msg) - 1);
    status_msg[sizeof(status_msg) - 1] = 0;
    status_until = now_ms() + seconds * 1000L;
}

static int alert(int def, const char *s) { return form_alert(def, s); }

static void path_join(char *out, const char *dir, const char *name)
{
    strcpy(out, dir);
    if (out[0] && out[strlen(out) - 1] != '\\') strcat(out, "\\");
    strcat(out, name);
}

/* ------------------------------------------------------------------ */
/* identification de la machine                                        */
/* Les Atari peuvent partager le meme dossier d'applications : chacun  */
/* a son identifiant, ecrit a la racine de son disque de demarrage.    */
/* ------------------------------------------------------------------ */
static u32 ck_mch, ck_cpu, sv_tos, sv_phys;
static short sv_boot, sv_lang = -1;     /* langue du TOS (code pays), -1 : inconnue */
static long ident_sv(void)
{
    u32 *jar = *(u32 **)0x5a0L;
    int akp = -1, conf;
    ck_mch = 0; ck_cpu = 0;
    if (jar) for (; jar[0]; jar += 2) {
        if (jar[0] == 0x5f4d4348UL) ck_mch = jar[1];
        else if (jar[0] == 0x5f435055UL) ck_cpu = jar[1];
        else if (jar[0] == 0x5f414b50UL) akp = (int)((jar[1] >> 8) & 0xff);    /* _AKP : langue choisie */
    }
    sv_tos = *(u16 *)(*(u32 *)0x4f2L + 2);
    conf = *(u16 *)(*(u32 *)0x4f2L + 0x1c) >> 1;    /* os_conf : pays du TOS (127 = plusieurs langues) */
    sv_lang = (short)(akp >= 0 ? akp : (conf != 127 ? conf : -1));
    sv_phys = *(u32 *)0x42eL;
    sv_boot = *(short *)0x446L;
    return 0;
}

static void machine_ident(void)
{
    char f[16], b[64];
    long fh, n;
    Supexec(ident_sv);
    switch (ck_mch >> 16) {
    case 0:  strcpy(mach_name, "ST"); break;
    case 1:  strcpy(mach_name, (ck_mch & 0xFFFF) == 0x10 ? "Mega STE" : "STE"); break;
    case 2:  strcpy(mach_name, "TT"); break;
    case 3:  strcpy(mach_name, "Falcon"); break;
    default: strcpy(mach_name, "Atari"); break;
    }
    sprintf(f, "%c:\\%s", 'A' + sv_boot, IDNAME);
    fh = Fopen(f, 0);
    if (fh >= 0) {
        n = Fread((short)fh, sizeof(b) - 1, b);
        Fclose((short)fh);
        if (n >= 11 && !strncmp(b, "ID=", 3)) {
            memcpy(mach_id, b + 3, 8);
            mach_id[8] = 0;
            return;
        }
    }
    /* premier lancement sur cette machine : creer l'identifiant */
    sprintf(mach_id, "%08lX", (unsigned long)((u32)Random() << 8 ^ player_hz200() ^ ck_mch ^ sv_phys));
    fh = Fcreate(f, 0);
    if (fh >= 0) {
        n = sprintf(b, "ID=%s\r\nNAME=%s\r\n", mach_id, mach_name);
        Fwrite((short)fh, n, b);
        Fclose((short)fh);
        return;
    }
    /* disque de demarrage protege : signature du materiel */
    sprintf(mach_id, "S%07lX", (unsigned long)((ck_mch ^ (ck_cpu << 20) ^ (sv_tos << 8) ^ sv_phys) & 0x0FFFFFFFUL));
}

/* ------------------------------------------------------------------ */
/* reglages : une section [identifiant] par machine dans AMPLAY.INF     */
/* ------------------------------------------------------------------ */
static char inf_buf[6144];

static long read_inf(void)
{
    char f[PL_PATH + 16];
    long fh, n;
    path_join(f, app_dir, INFNAME);
    fh = Fopen(f, 0);
    if (fh < 0) return 0;
    n = Fread((short)fh, sizeof(inf_buf) - 1, inf_buf);
    Fclose((short)fh);
    if (n < 0) n = 0;
    inf_buf[n] = 0;
    return n;
}

static void load_settings(void)
{
    char *p, *e;
    int mine = 0, found = 0;
    if (!read_inf()) { first_run = 1; return; }
    for (p = inf_buf; *p; p = e) {
        e = p;
        while (*e && *e != '\r' && *e != '\n') e++;
        if (*e) *e++ = 0;
        if (*p == '[') {
            mine = !strncmp(p + 1, mach_id, strlen(mach_id)) && p[1 + strlen(mach_id)] == ']';
            if (mine) found = 1;
            continue;
        }
        if (!mine) continue;
        if (!strncmp(p, "SYNTH=", 6)) { synth = atoi(p + 6); if (synth < 0 || synth >= SY_COUNT) synth = SY_GM; }
        else if (!strncmp(p, "NVCHAN=", 7)) { nv_chan = atoi(p + 7); if (nv_chan < -1 || nv_chan > 15) nv_chan = -1; }
        else if (!strncmp(p, "XLATE=", 6)) xlate_want = atoi(p + 6) ? 1 : 0;
        else if (!strncmp(p, "VOLUME=", 7)) { volume = atoi(p + 7); if (volume < 0 || volume > VOL_MAX) volume = VOL_MAX; }
        else if (!strncmp(p, "SHUF=", 5)) shuffle = atoi(p + 5) ? 1 : 0;
        else if (!strncmp(p, "REP=", 4)) repeat_mode = atoi(p + 4) % 3;
        else if (!strncmp(p, "DIR=", 4)) { strncpy(last_dir, p + 4, PL_PATH - 1); last_dir[PL_PATH - 1] = 0; }
        else if (!strncmp(p, "LANG=", 5)) { strncpy(lang_want, p + 5, sizeof(lang_want) - 1); lang_want[sizeof(lang_want) - 1] = 0; }
        else if (!strncmp(p, "VU=", 3)) vu_want = atoi(p + 3) ? 1 : 0;
        else if (!strncmp(p, "KVU=", 4)) kvu_want = atoi(p + 4) ? 1 : 0;
        else if (!strncmp(p, "VUMODE=", 7)) { vu_mode = atoi(p + 7); if (vu_mode < 0 || vu_mode >= VM_COUNT) vu_mode = VM_INSTR; }
        else if (!strncmp(p, "WINPOS=", 7)) { char *c = strchr(p, ','); win_x = (short)atoi(p + 7); win_y = c ? (short)atoi(c + 1) : -1; }
        else if (!strncmp(p, "WINLINES=", 9)) want_lines = (short)atoi(p + 9);
        else if (!strncmp(p, "VUPOS=", 6)) { char *c = strchr(p, ','); vu_x = (short)atoi(p + 6); vu_y = c ? (short)atoi(c + 1) : -1; }
        else if (!strncmp(p, "VUDOCK=", 7)) { char *c = strchr(p, ','); vu_dock = atoi(p + 7); dock_off = c ? (short)atoi(c + 1) : 0; if (vu_dock < 0 || vu_dock > 4) vu_dock = 0; }
        else if (!strncmp(p, "NOTEFAST=", 9)) fast_want = atoi(p + 9) ? 1 : 0;
        else if (!strncmp(p, "ACCMEM=", 7)) { acc_mem_kb = atol(p + 7); if (acc_mem_kb < 32) acc_mem_kb = 32; }
    }
    if (!found) first_run = 1;
}

static char inf_out[sizeof(inf_buf) + 700];  /* pas de malloc : interdit dans un accessoire */

static void save_settings(void)
{
    char f[PL_PATH + 16], mine[600], *out = inf_out, *p, *e;
    long fh, n, o = 0;
    int skip = 0;
    short w, h;
    if (wh >= 0) wind_get(wh, WF_CURRXYWH, &win_x, &win_y, &w, &h);
    if (vu_wh >= 0) wind_get(vu_wh, WF_CURRXYWH, &vu_x, &vu_y, &w, &h);
    sprintf(mine, "[%s] %s\r\nSYNTH=%d\r\nVOLUME=%d\r\nSHUF=%d\r\nREP=%d\r\nDIR=%s\r\nLANG=%s\r\nVU=%d\r\n"
            "NVCHAN=%d\r\nXLATE=%d\r\nVUMODE=%d\r\nWINPOS=%d,%d\r\nWINLINES=%d\r\nVUPOS=%d,%d\r\nVUDOCK=%d,%d\r\nACCMEM=%ld\r\nKVU=%d\r\n",
            mach_id, mach_name, synth, volume, shuffle, repeat_mode, last_dir, lang_code(), vu_want, nv_chan, xlate_want, vu_mode,
            win_x, win_y, want_lines, vu_x, vu_y, vu_dock, dock_off, acc_mem_kb, kvu_want);
    /* recopier les sections des autres machines */
    n = read_inf();
    (void)n;
    for (p = inf_buf; *p; p = e) {
        e = p;
        while (*e && *e != '\n') e++;
        if (*e) e++;
        if (*p == '[') skip = !strncmp(p + 1, mach_id, strlen(mach_id)) && p[1 + strlen(mach_id)] == ']';
        if (!skip && (e - p) > 0 && !(e - p <= 2 && (*p == '\r' || *p == '\n'))
            && o + (e - p) < (long)sizeof(inf_buf)) {
            memcpy(out + o, p, e - p);
            o += e - p;
        }
    }
    strcpy(out + o, mine);
    o += strlen(mine);
    path_join(f, app_dir, INFNAME);
    fh = Fcreate(f, 0);
    if (fh >= 0) {
        Fwrite((short)fh, o, out);
        Fclose((short)fh);
    }
    pl_save_m3u(list_name);
}

/* ------------------------------------------------------------------ */
/* geometrie                                                           */
/* ------------------------------------------------------------------ */
static void rc_set(GRECT *r, short x, short y, short w, short h) { r->g_x = x; r->g_y = y; r->g_w = w; r->g_h = h; }

static void layout(void)
{
    short x, i, wq, gap = 3, avail, dx, dy, dw, dh, fixed, bx, by, bw2, bh2, ow, oh;
    wind_get(0, WF_WORKXYWH, &dx, &dy, &dw, &dh);
    wind_calc(WC_BORDER, WKIND, 100, 100, 200, 200, &bx, &by, &bw2, &bh2);
    ow = bw2 - 200; oh = bh2 - 200;
    W = 38 * cw + 2 * pad;
    if (W > dw - ow) W = dw - ow;
    cols = (W - 2 * pad) / cw;
    y_title  = pad;
    y_artist = y_title + ch + 2;
    y_status = y_artist + ch + 2;
    y_btn    = y_status + ch + 5;
    h_btn    = ch + 8;
    y_tog    = y_btn + h_btn + 4;
    h_tog    = ch + 4;
    y_list   = y_tog + h_tog + 6;
    h_line   = ch + 2;
    h_bot    = ch + 4;

    avail = dh - oh;
    fixed = y_list + 6 + h_bot + pad;
    n_lines = (avail - fixed) / h_line;
    if (n_lines > 16) n_lines = 16;
    if (n_lines < 3) n_lines = 3;
    max_lines = n_lines;
    if (want_lines >= 3 && want_lines < n_lines) n_lines = want_lines;
    y_bot = y_list + n_lines * h_line + 6;
    H = y_bot + h_bot + pad;

    x = pad;
    {
        short tw = (cols >= 38) ? 4 * cw : 3 * cw + 4;
        for (i = B_PREV; i <= B_KARA; i++) { rc_set(&btn[i], x, y_btn, tw, h_btn); x += tw + gap; }
    }
    x += 4;
    rc_set(&btn[B_VOLM], x, y_btn, 2 * cw, h_btn);
    rc_set(&btn[B_VOLP], W - pad - 2 * cw, y_btn, 2 * cw, h_btn);
    rc_set(&btn[B_VOLBAR], x + 2 * cw + 4, y_btn + 2, (W - pad - 2 * cw - 4) - (x + 2 * cw + 4), h_btn - 4);

    x = pad;
    rc_set(&btn[B_SHUF], x, y_tog, 10 * cw, h_tog); x += 10 * cw + gap;
    rc_set(&btn[B_REP],  x, y_tog, 11 * cw, h_tog); x += 11 * cw + gap;
    rc_set(&btn[B_SYN],  x, y_tog, 9 * cw, h_tog);
    rc_set(&btn[B_INFO], W - pad - 2 * cw, y_tog, 2 * cw, h_tog);
    rc_set(&btn[B_LANG], W - pad - 5 * cw - gap, y_tog, 3 * cw, h_tog);
    if (btn[B_SYN].g_x + btn[B_SYN].g_w + gap > btn[B_LANG].g_x)          /* basse resolution */
        btn[B_SYN].g_w = btn[B_LANG].g_x - gap - btn[B_SYN].g_x;

    wq = (W - 2 * pad - 6 * gap - cw) / 6;
    x = pad;
    for (i = B_ADDF; i <= B_SAVE; i++) { rc_set(&btn[i], x, y_bot, wq, h_bot); x += wq + gap; }
}

/* ------------------------------------------------------------------ */
/* dessin                                                              */
/* ------------------------------------------------------------------ */
static short ox, oy;

static void fill_rect(short x, short y, short w, short h, short color)
{
    short p[4];
    x += ox; y += oy;
    p[0] = x; p[1] = y; p[2] = x + w - 1; p[3] = y + h - 1;
    vsf_interior(vh, FIS_SOLID);
    vsf_color(vh, color);
    vsf_perimeter(vh, 0);
    v_bar(vh, p);
}

static void frame_rect(short x, short y, short w, short h)
{
    short p[10];
    x += ox; y += oy;
    vsl_color(vh, BLACK_C);
    p[0] = x;         p[1] = y;
    p[2] = x + w - 1; p[3] = y;
    p[4] = x + w - 1; p[5] = y + h - 1;
    p[6] = x;         p[7] = y + h - 1;
    p[8] = x;         p[9] = y;
    v_pline(vh, 5, p);
}

static void hline(short x1, short x2, short y)
{
    short p[4];
    x1 += ox; x2 += ox; y += oy;
    vsl_color(vh, BLACK_C);
    p[0] = x1; p[1] = y; p[2] = x2; p[3] = y;
    v_pline(vh, 2, p);
}

static void vline(short x, short y1, short y2)
{
    short p[4];
    vsl_color(vh, BLACK_C);
    p[0] = x + ox; p[1] = y1 + oy; p[2] = x + ox; p[3] = y2 + oy;
    v_pline(vh, 2, p);
}

static void text_at(short x, short y, const char *s, short color, int maxchars)
{
    char tmp[100];
    int n = (int)strlen(s);
    if (maxchars > 99) maxchars = 99;
    if (n > maxchars) n = maxchars;
    if (n <= 0) return;
    memcpy(tmp, s, n);
    tmp[n] = 0;
    vswr_mode(vh, MD_TRANS);
    vst_color(vh, color);
    v_gtext(vh, x + ox, y + oy, tmp);
}

static void poly(short n, short *p, short color)
{
    short i;
    for (i = 0; i < n; i++) { p[2 * i] += ox; p[2 * i + 1] += oy; }
    vsf_interior(vh, FIS_SOLID);
    vsf_color(vh, color);
    vsf_perimeter(vh, 0);
    v_fillarea(vh, n, p);
}

static int paused(void) { return ps == PS_PLAY && pstat.state == PS_PAUSE; }

static void cline(short x1, short y1, short x2, short y2, short color)
{
    short p[4];
    p[0] = x1 + ox; p[1] = y1 + oy; p[2] = x2 + ox; p[3] = y2 + oy;
    vswr_mode(vh, MD_REPLACE);
    vsl_color(vh, color);
    v_pline(vh, 2, p);
}

/* micro (karaoke) centre en (cx, cy) ; big : 16 lignes, sinon 8 */
static void draw_mic(short cx, short cy, int big, short color)
{
    if (big) {
        short t = cy - 8;
        fill_rect(cx - 1, t, 3, 1, color);
        fill_rect(cx - 2, t + 1, 5, 6, color);
        fill_rect(cx - 1, t + 7, 3, 1, color);
        cline(cx - 4, t + 4, cx - 4, t + 8, color);
        cline(cx + 4, t + 4, cx + 4, t + 8, color);
        cline(cx - 3, t + 9, cx - 2, t + 10, color);
        cline(cx + 3, t + 9, cx + 2, t + 10, color);
        cline(cx - 1, t + 10, cx + 1, t + 10, color);
        cline(cx, t + 11, cx, t + 13, color);
        cline(cx - 3, t + 14, cx + 3, t + 14, color);
    } else {
        short t = cy - 4;
        fill_rect(cx - 1, t, 3, 4, color);
        cline(cx - 2, t + 2, cx - 2, t + 3, color);
        cline(cx + 2, t + 2, cx + 2, t + 3, color);
        cline(cx - 1, t + 4, cx + 1, t + 4, color);
        cline(cx, t + 5, cx, t + 5, color);
        cline(cx - 2, t + 6, cx + 2, t + 6, color);
    }
}

/* bouton indisponible : un pixel sur deux efface */
static void grey_out(GRECT *r)
{
    short p[4];
    p[0] = ox + r->g_x + 1; p[1] = oy + r->g_y + 1;
    p[2] = ox + r->g_x + r->g_w - 2; p[3] = oy + r->g_y + r->g_h - 2;
    vswr_mode(vh, MD_TRANS);
    vsf_interior(vh, FIS_PATTERN);
    vsf_style(vh, 4);
    vsf_color(vh, WHITE_C);
    vsf_perimeter(vh, 0);
    v_bar(vh, p);
    vswr_mode(vh, MD_REPLACE);
    vsf_interior(vh, FIS_SOLID);
}

static void draw_icon(int id, GRECT *r, short color)
{
    short cx = r->g_x + r->g_w / 2, cy = r->g_y + r->g_h / 2;
    short s = (r->g_h - 6) / 2;
    short p[8];
    if (s < 3) s = 3;
    switch (id) {
    case B_VIS:
        {
            static const short hh[5] = { 3, 6, 4, 7, 2 };
            short k, bwid = 2, x0 = cx - 7, base = cy + s;
            short unit = (2 * s) / 7 > 0 ? (2 * s) / 7 : 1;
            for (k = 0; k < 5; k++)
                fill_rect(x0 + k * 3, base - hh[k] * unit, bwid, hh[k] * unit + 1, color);
        }
        break;
    case B_PLAY:
        if (ps == PS_PLAY && !paused()) {
            fill_rect(cx - s / 2 - 2, cy - s, 3, 2 * s + 1, color);
            fill_rect(cx + s / 2 - 1, cy - s, 3, 2 * s + 1, color);
        } else {
            p[0] = cx - s / 2 - 1; p[1] = cy - s;
            p[2] = cx + s / 2 + 2; p[3] = cy;
            p[4] = cx - s / 2 - 1; p[5] = cy + s;
            poly(3, p, color);
        }
        break;
    case B_STOP:
        fill_rect(cx - s + 1, cy - s + 1, 2 * s - 1, 2 * s - 1, color);
        break;
    case B_KARA:
        draw_mic(cx, cy, r->g_h >= 22, color);
        break;
    case B_PREV:
        fill_rect(cx - s, cy - s, 2, 2 * s + 1, color);
        p[0] = cx + s; p[1] = cy - s;
        p[2] = cx - s + 2; p[3] = cy;
        p[4] = cx + s; p[5] = cy + s;
        poly(3, p, color);
        break;
    case B_NEXT:
        p[0] = cx - s; p[1] = cy - s;
        p[2] = cx + s - 2; p[3] = cy;
        p[4] = cx - s; p[5] = cy + s;
        poly(3, p, color);
        fill_rect(cx + s - 1, cy - s, 2, 2 * s + 1, color);
        break;
    }
}

static void draw_button(int id, const char *label, int inverted)
{
    GRECT *r = &btn[id];
    short bg = inverted ? BLACK_C : WHITE_C, fg = inverted ? WHITE_C : BLACK_C;
    fill_rect(r->g_x, r->g_y, r->g_w, r->g_h, bg);
    frame_rect(r->g_x, r->g_y, r->g_w, r->g_h);
    hline(r->g_x + 1, r->g_x + r->g_w, r->g_y + r->g_h);
    vline(r->g_x + r->g_w, r->g_y + 1, r->g_y + r->g_h);
    if (label) {
        int n = (int)strlen(label), maxc = (r->g_w - 2) / cw;
        short tw;
        if (n > maxc) n = maxc;
        tw = (short)(n * cw);
        text_at(r->g_x + (r->g_w - tw) / 2, r->g_y + (r->g_h - ch) / 2, label, fg, n);
    } else {
        draw_icon(id, r, fg);
    }
}

static void fmt_time(char *out, u32 secs)
{
    if (secs >= 3600) sprintf(out, "%lu:%02lu:%02lu", secs / 3600, (secs / 60) % 60, secs % 60);
    else sprintf(out, "%02lu:%02lu", secs / 60, secs % 60);
}

static u32 elapsed_ms(void)
{
    u32 t;
    if (ps != PS_PLAY || !song_ok) return 0;
    t = player_pos_ms();
    return t > song.dur_ms ? song.dur_ms : t;
}

static void track_label(int i, char *out, int max)
{
    const char *n;
    if (i < 0 || i >= pl_n) { out[0] = 0; return; }
    n = pl[i].disp[0] ? pl[i].disp : pl_basename(pl[i].path);
    strncpy(out, n, max - 1);
    out[max - 1] = 0;
}

static const char *types_label(u16 t);
static void draw_status_line(void)
{
    char s[80], t[16], d[16];
    const char *st;
    fill_rect(pad, y_status, W - 2 * pad, ch, WHITE_C);
    if (status_msg[0] && now_ms() < status_until) {
        text_at(pad, y_status, status_msg, BLACK_C, cols);
        return;
    }
    status_msg[0] = 0;
    if (paused()) st = tr(S_PAUSED);
    else if (ps == PS_PLAY) st = tr(S_PLAYING);
    else st = tr(S_STOPPED);
    if (pl_n) {
        fmt_time(t, elapsed_ms() / 1000);
        fmt_time(d, song_ok && ps == PS_PLAY ? (song.dur_ms + 500) / 1000 : 0);
        if (ps == PS_PLAY) {
            char k[16]; const char *ty = song_ok ? types_label(song.types) : "";
            if (!strcmp(ty, "MIDI")) ty = "GM";
            if (synth == SY_MT32 && xlate_want && song_ok && !(song.types & SMF_T_MT32)) sprintf(k, "%s>MT-32", ty); else strcpy(k, ty);
            sprintf(s, "%-7s %s/%s  %d/%d  %s", st, t, d, cur + 1, pl_n, k);
        }
        else sprintf(s, "%-7s %d", st, pl_n);
    } else
        sprintf(s, "%-7s  %s", st, tr(S_EMPTYLIST));
    text_at(pad, y_status, s, BLACK_C, cols);
}

static void draw_volume(void)
{
    GRECT *r = &btn[B_VOLBAR];
    char pc[6];
    short w = (short)((long)(r->g_w - 4) * volume / VOL_MAX), tw;
    fill_rect(r->g_x, r->g_y, r->g_w, r->g_h, WHITE_C);
    frame_rect(r->g_x, r->g_y, r->g_w, r->g_h);
    if (w > 0) fill_rect(r->g_x + 2, r->g_y + 2, w, r->g_h - 4, BLACK_C);
    sprintf(pc, "%d%%", volume * 100 / VOL_MAX);
    tw = (short)(strlen(pc) * cw);
    if (tw + 4 <= r->g_w - 4) {
        vswr_mode(vh, MD_XOR);
        vst_color(vh, BLACK_C);
        v_gtext(vh, ox + r->g_x + (r->g_w - tw) / 2, oy + r->g_y + (r->g_h - ch) / 2, pc);
        vswr_mode(vh, MD_REPLACE);
    }
}

static void draw_list(void)
{
    short i, y;
    char s[80], lab[PL_DISP];
    short lx = pad, lw = W - 2 * pad;
    for (i = 0; i < n_lines; i++) {
        int idx = top_line + i;
        y = y_list + i * h_line;
        if (idx >= pl_n) {
            fill_rect(lx, y, lw, (n_lines - i) * h_line, WHITE_C);
            break;
        }
        track_label(idx, lab, sizeof(lab));
        sprintf(s, "%c%3d   %s", (idx == cur && ps != PS_STOP) ? '\x03' : ' ', idx + 1, lab);
        fill_rect(lx, y, lw, h_line, idx == sel ? BLACK_C : WHITE_C);
        text_at(lx + 2, y + 1, s, idx == sel ? WHITE_C : BLACK_C, cols);
        if (pl[idx].kar == 1)                               /* karaoke : micro */
            draw_mic(lx + 2 + 5 * cw + cw / 2, y + 1 + ch / 2, ch >= 16, idx == sel ? WHITE_C : BLACK_C);
    }
    if (pl_n == 0) {
        text_at(lx + 2 * cw, y_list + h_line, tr(S_HINT1), BLACK_C, cols - 2);
        text_at(lx + 2 * cw, y_list + 2 * h_line, tr(S_HINT2), BLACK_C, cols - 2);
    }
}

static void header_title(char *t)
{
    if (cur >= 0 && ps != PS_STOP) track_label(cur, t, PL_DISP);
    else strcpy(t, APPNAME);
}

static void draw_title(void)
{
    char t[PL_DISP], d[2 * PL_DISP + 8];
    int n;
    header_title(t);
    fill_rect(0, y_title, W, ch, WHITE_C);
    n = (int)strlen(t);
    if (n > cols) {
        int o = marq_off % (n + 3);
        strcpy(d, t);
        strcat(d, "   ");
        strcat(d, t);
        text_at(pad, y_title, d + o, BLACK_C, cols);
    } else
        text_at(pad, y_title, t, BLACK_C, cols);
}

static const char *types_label(u16 t)
{
    if (t & SMF_T_MT32) return "MT-32";
    if (t & SMF_T_XG) return "XG";
    if (t & SMF_T_GS) return "GS";
    if (t & SMF_T_GM) return "GM";
    return "MIDI";
}

/* ligne 2 : paroles (karaoke) ou informations sur le fichier */
static void draw_artist(void)
{
    char a[100];
    fill_rect(0, y_artist, W, ch, WHITE_C);
    if (cur >= 0 && ps != PS_STOP && song_ok) {
        if (song.types & SMF_T_KAR) {
            int n = (int)strlen(lyr_line);
            text_at(pad, y_artist, n > cols ? lyr_line + n - cols : lyr_line, BLACK_C, cols);
        } else {
            sprintf(a, tr(S_INFO_FMT), types_label(song.types), song.ntrk, pl_basename(pl[cur].path));
            text_at(pad, y_artist, a, BLACK_C, cols);
        }
    } else {
        sprintf(a, tr(S_SYNTH_FMT), synth_name(synth));
        strcat(a, " - ");
        strcat(a, mach_name);
        text_at(pad, y_artist, a, BLACK_C, cols);
    }
}

static void draw_header(void)
{
    fill_rect(0, 0, W, y_btn, WHITE_C);
    draw_title();
    draw_artist();
    draw_status_line();
}

static void draw_controls(void)
{
    const char *rep[3];
    rep[0] = tr(S_REP0); rep[1] = tr(S_REP1); rep[2] = tr(S_REP2);
    draw_button(B_PREV, 0, 0);
    draw_button(B_PLAY, 0, 0);
    draw_button(B_STOP, 0, 0);
    draw_button(B_NEXT, 0, 0);
    draw_button(B_VIS, 0, vu_wh >= 0);
    draw_button(B_KARA, 0, kwh >= 0);
    if (!kara_ok) grey_out(&btn[B_KARA]);      /* aussi sans paroles : titre, vumetre */
    draw_button(B_VOLM, "-", 0);
    draw_button(B_VOLP, "+", 0);
    draw_volume();
    draw_button(B_SHUF, tr(S_SHUF), shuffle);
    draw_button(B_REP, rep[repeat_mode], repeat_mode != 0);
    draw_button(B_SYN, (synth == SY_MT32 && xlate_want) ? "GM>MT-32" : synth_label(synth), 0);
    draw_button(B_LANG, lang_code(), 0);
    draw_button(B_INFO, "?", 0);
}

static void draw_all(void)
{
    draw_header();
    fill_rect(0, y_btn, W, y_list - 3 - y_btn, WHITE_C);
    draw_controls();
    hline(0, W - 1, y_list - 3);
    fill_rect(0, y_list - 2, W, 2, WHITE_C);
    fill_rect(0, y_list, pad, n_lines * h_line, WHITE_C);
    fill_rect(W - pad, y_list, pad, n_lines * h_line, WHITE_C);
    draw_list();
    fill_rect(0, y_list + n_lines * h_line, W, y_bot - 3 - (y_list + n_lines * h_line), WHITE_C);
    hline(0, W - 1, y_bot - 3);
    fill_rect(0, y_bot - 2, W, H - (y_bot - 2), WHITE_C);
    draw_button(B_ADDF, tr(B_L_ADDF), 0);
    draw_button(B_ADDD, tr(B_L_ADDD), 0);
    draw_button(B_DEL,  tr(B_L_DEL), 0);
    draw_button(B_CLR,  tr(B_L_CLR), 0);
    draw_button(B_LOAD, tr(B_L_LOAD), 0);
    draw_button(B_SAVE, tr(B_L_SAVE), 0);
    {
        short x2 = ox + W - pad - 1, y2 = oy + y_bot + h_bot - 1, k, p[4];
        vswr_mode(vh, MD_REPLACE);
        vsl_color(vh, BLACK_C);
        for (k = 3; k <= 9 && k < h_bot; k += 3) {
            p[0] = x2 - k; p[1] = y2; p[2] = x2; p[3] = y2 - k;
            v_pline(vh, 2, p);
        }
    }
}

static int rc_inter(const GRECT *a, GRECT *b)
{
    short x1 = a->g_x > b->g_x ? a->g_x : b->g_x;
    short y1 = a->g_y > b->g_y ? a->g_y : b->g_y;
    short x2 = (a->g_x + a->g_w) < (b->g_x + b->g_w) ? (a->g_x + a->g_w) : (b->g_x + b->g_w);
    short y2 = (a->g_y + a->g_h) < (b->g_y + b->g_h) ? (a->g_y + a->g_h) : (b->g_y + b->g_h);
    b->g_x = x1; b->g_y = y1; b->g_w = x2 - x1; b->g_h = y2 - y1;
    return (b->g_w > 0 && b->g_h > 0);
}

static void (*part_fn)(void);

static void redraw_area(GRECT *area, void (*fn)(void))
{
    GRECT r, wa;
    short clip[4];
    if (wh < 0) return;
    wind_update(BEG_UPDATE);
    graf_mouse(M_OFF, 0);
    wa.g_x = work_x; wa.g_y = work_y; wa.g_w = work_w; wa.g_h = work_h;
    wind_get(wh, WF_FIRSTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    part_fn = fn;
    while (r.g_w > 0 && r.g_h > 0) {
        if (rc_inter(area, &r) && rc_inter(&wa, &r) && rc_inter(&scr_rect, &r)) {
            clip[0] = r.g_x; clip[1] = r.g_y;
            clip[2] = r.g_x + r.g_w - 1; clip[3] = r.g_y + r.g_h - 1;
            vs_clip(vh, 1, clip);
            ox = work_x; oy = work_y;
            if (part_fn) part_fn(); else draw_all();
        }
        wind_get(wh, WF_NEXTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    }
    vs_clip(vh, 0, clip);
    graf_mouse(M_ON, 0);
    wind_update(END_UPDATE);
}

static void redraw_rel(short x, short y, short w, short h, void (*fn)(void))
{
    GRECT a;
    a.g_x = work_x + x; a.g_y = work_y + y; a.g_w = w; a.g_h = h;
    redraw_area(&a, fn);
}

static void redraw_status(void) { redraw_rel(0, y_status, W, ch, draw_status_line); }
static void redraw_artist(void) { redraw_rel(0, y_artist, W, ch, draw_artist); }
static void redraw_header(void) { redraw_rel(0, 0, W, y_btn, draw_header); }
static void redraw_controls(void) { redraw_rel(0, y_btn, W, y_tog + h_tog + 2 - y_btn, draw_controls); }
static void redraw_playing(void) { redraw_header(); redraw_controls(); }
static void redraw_list(void)   { redraw_rel(0, y_list, W, n_lines * h_line, draw_list); }
static void redraw_track(void)  { redraw_playing(); redraw_list(); }

/* ------------------------------------------------------------------ */
/* ascenseur                                                           */
/* ------------------------------------------------------------------ */
static void update_slider(void)
{
    short size, pos;
    if (wh < 0) return;
    if (pl_n <= n_lines) { size = 1000; pos = 0; top_line = 0; }
    else {
        if (top_line > pl_n - n_lines) top_line = pl_n - n_lines;
        if (top_line < 0) top_line = 0;
        size = (short)(1000L * n_lines / pl_n);
        pos = (short)(1000L * top_line / (pl_n - n_lines));
    }
    wind_set(wh, WF_VSLSIZE, size, 0, 0, 0);
    wind_set(wh, WF_VSLIDE, pos, 0, 0, 0);
}

static void ensure_visible(int idx)
{
    if (idx < 0) return;
    if (idx < top_line) top_line = idx;
    else if (idx >= top_line + n_lines) top_line = idx - n_lines + 1;
    update_slider();
}

static void list_changed(void)
{
    if (sel >= pl_n) sel = pl_n - 1;
    if (shuffle) pl_shuffle_build(cur);
    update_slider();
    redraw_header();
    redraw_list();
}

/* ------------------------------------------------------------------ */
/* lecture                                                             */
/* ------------------------------------------------------------------ */
static int next_index(int from, int manual)
{
    int pos;
    if (pl_n == 0) return -1;
    if (from < 0) return shuffle ? pl_shuffle_at(0) : 0;
    if (repeat_mode == 2 && !manual) return from;
    if (shuffle) {
        pos = pl_shuffle_pos(from);
        if (pos < 0) return pl_shuffle_at(0);
        if (pos + 1 < pl_n) return pl_shuffle_at(pos + 1);
        if (repeat_mode == 1 || manual) { pl_shuffle_build(-1); return pl_shuffle_at(0); }
        return -1;
    }
    if (from + 1 < pl_n) return from + 1;
    if (repeat_mode == 1 || manual) return 0;
    return -1;
}

static int prev_index(int from)
{
    int pos;
    if (pl_n == 0) return -1;
    if (from < 0) return 0;
    if (shuffle) {
        pos = pl_shuffle_pos(from);
        return pos > 0 ? pl_shuffle_at(pos - 1) : from;
    }
    return from > 0 ? from - 1 : (repeat_mode == 1 ? pl_n - 1 : 0);
}

static void free_song(void)
{
    kara_free();
    kara_dirty = 1;
    notes_song(0, 0);
    if (nv_seq) { mem_put(nv_seq); nv_seq = 0; }
    if (song_ok) { smf_free(&song); song_ok = 0; }
    if (mem_pool_size()) mem_reset();
}

/* arret complet : interruptions retirees, le materiel est libre */
static void stop_all(void)
{
    player_exit();
    free_song();
    ps = PS_STOP;
}

static const char *load_error(int r)
{
    switch (r) {
    case SMF_E_OPEN:   return tr(E_OPEN);
    case SMF_E_MEM:    return mem_pool_size() ? tr(E_TOOBIG) : tr(E_MEM);
    case SMF_E_READ:   return tr(E_READ);
    case SMF_E_FORMAT: return tr(E_FORMAT);
    }
    return tr(E_EMPTY);
}

static void vu_reset(void);

/* "Artiste - Titre" (convention des listes M3U) */
static char tag_art[48];
static void join_artist(char *disp, const char *artist)
{
    char t[PL_DISP];
    if (!artist[0] || strstr(disp, artist)) return;
    strcpy(t, disp);
    strncpy(disp, artist, PL_DISP - 1);
    disp[PL_DISP - 1] = 0;
    if (strlen(disp) + 3 + strlen(t) < PL_DISP) { strcat(disp, " - "); strcat(disp, t); }
}

/* charge et lance le morceau idx ; chained = enchainement automatique (pas d'alerte) */
static int play_index(int idx, int chained)
{
    int r;
    char s[200];
    if (idx < 0 || idx >= pl_n) return -1;
    player_stop();                      /* l'interruption ne touche plus au morceau */
    free_song();
    graf_mouse(BUSYBEE, 0);
    r = smf_load(pl[idx].path, &song);
    graf_mouse(ARROW, 0);
    dbg("CHARGE %d %s r=%d fmt=%u ntrk=%u div=%u dur=%lu types=%x", idx, pl[idx].path, r,
        song.fmt, song.ntrk, song.div, (unsigned long)song.dur_ms, song.types);
    if (kwh >= 0) chained = 1;                  /* plein ecran : pas d'alerte (souris cachee) */
    if (r != SMF_OK) {
        if (chained) set_status(tr(S_ERRNEXT), 3);
        else {
            sprintf(s, tr(A_CANTPLAY_FMT), pl_basename(pl[idx].path), load_error(r));
            alert(1, s);
        }
        return -1;
    }
    song_ok = 1;
    if (!pl[idx].disp[0] && song.title[0]) {      /* titre trouve au chargement */
        latin1_to_atari_n((const unsigned char *)song.title, (long)strlen(song.title), pl[idx].disp, PL_DISP);
        pl[idx].tagged = 1;
    }
    if (song.artist[0] && pl[idx].disp[0]) {        /* artiste (karaoke, .RMI) : aussi pour une liste ancienne */
        latin1_to_atari_n((const unsigned char *)song.artist, (long)strlen(song.artist), tag_art, sizeof(tag_art));
        join_artist(pl[idx].disp, tag_art);
    }
    r = player_init();
    if (r == PL_E_TIMERA) {
        free_song();
        if (kwh >= 0) kara_close();             /* l'alerte a besoin de la souris */
        alert(1, tr(A_TIMERA));
        ps = PS_STOP;
        return -2;
    }
    player_volume(volume * 100 / VOL_MAX);
    if (synth == SY_MT32 && xlate_want && synth_xlatable(synth, &song) && !synth_gm2mt() && synth_gm2mt_file()) {
        set_status(tr(S_GM2MT), 30);            /* MTGM.MID : environ 15 secondes */
        if (wh >= 0) redraw_status();
    }
    graf_mouse(BUSYBEE, 0);
    mt32names = synth_prepare(synth, &song, xlate_want);
    if (status_msg[0]) set_status("", 0);
    graf_mouse(ARROW, 0);
    if (player_start(&song) != PL_OK) {
        sprintf(s, tr(A_CANTPLAY_FMT), pl_basename(pl[idx].path), tr(E_MEM));
        if (!chained) alert(1, s);
        free_song();
        return -1;
    }
    ps = PS_PLAY;
    cur = idx;
    lyr_line[0] = 0;
    if (nv_chan >= 0 && !(song.chan_used & (1u << nv_chan))) { nv_chan = -1; notes_filter(-1); }   /* canal absent */
    nv_seq = mem_get(SEQ_MEM(song.ntrk));      /* notes qui defilent : lecteur d'avance */
    notes_song(&song, nv_seq);
    if (kara_ok) {
        kara_song(&song);                       /* paroles : karaoke plein ecran */
        pl[idx].kar = kara_has() ? 1 : 2;
        dbg("KARAOKE %d syllabes %d lignes", kara_nsyl(), kara_nlines());
    }
    kara_dirty = 1;
    vu_reset();
    return 0;
}

static void start_fresh(int idx)
{
    if (idx < 0 || idx >= pl_n) { redraw_track(); return; }
    fails = 0;
    sel = idx;
    ensure_visible(idx);
    if (play_index(idx, 0) != 0) {
        if (ps == PS_STOP || !song_ok) stop_all();
    }
    redraw_track();
    if (vu_wh >= 0) vu_redraw_all();
}

/* syllabe en UTF-8 valide (avec au moins un caractere accentue) */
static int utf8_ok(const u8 *p, int n)
{
    int i = 0, multi = 0;
    while (i < n) {
        u8 c = p[i];
        int k = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
        if (k < 0 || i + k >= n + (k ? 0 : 1)) return 0;
        for (i++; k > 0; k--, i++) { if ((p[i] & 0xC0) != 0x80) return 0; multi = 1; }
    }
    return multi;
}

/* paroles : ajouter le texte recu a la ligne affichee */
static void lyrics_step(void)
{
    int changed = 0;
    while (pstat.lyr_tail != pstat.lyr_head) {
        u16 t = pstat.lyr_tail;
        const u8 *p = pstat.lyr_p[t];
        int n = pstat.lyr_len[t], l;
        char tmp[100], all[sizeof(lyr_line) + sizeof(tmp)];
        if (n && (p[0] == '\\' || p[0] == '/')) { lyr_line[0] = 0; p++; n--; }   /* nouvelle ligne */
        if (utf8_ok(p, n)) utf8_to_atari_n(p, n, tmp, sizeof(tmp));
        else if (kara_dos()) {                              /* jeu DOS : deja celui de l'Atari */
            int k = n < (int)sizeof(tmp) - 1 ? n : (int)sizeof(tmp) - 1;
            memcpy(tmp, p, k); tmp[k] = 0;
        } else latin1_to_atari_n(p, n, tmp, sizeof(tmp));
        strcpy(all, lyr_line);
        strcat(all, tmp);
        l = (int)strlen(all);                               /* trop long : garder la fin */
        strcpy(lyr_line, l >= (int)sizeof(lyr_line) ? all + l - (int)sizeof(lyr_line) + 1 : all);
        pstat.lyr_tail = (t + 1) & (LYR_MAX - 1);
        changed = 1;
    }
    if (changed && wh >= 0) redraw_artist();
}

/* appele a chaque tour de boucle */
static void tick(void)
{
    if (ps != PS_PLAY) return;
    if (song_ok && (song.types & SMF_T_KAR)) lyrics_step();
    if (pstat.state == PS_END) {                /* morceau fini : le suivant */
        int n = next_index(cur, 0);
        dbg("FIN %d -> %d", cur, n);
        while (n >= 0) {
            if (play_index(n, 1) == 0) { fails = 0; break; }
            if (ps == PS_STOP) break;           /* Timer A pris : abandon */
            if (++fails >= pl_n) { n = -1; break; }
            n = next_index(n, 0);
        }
        if (n < 0) {
            stop_all();
            cur = -1;
        } else {
            if (sel < 0 || sel == cur - 1 || sel == n) sel = n;
            ensure_visible(cur);
        }
        redraw_track();
        if (vu_wh >= 0) vu_redraw_all();
    }
}

/* ------------------------------------------------------------------ */
/* karaoke plein ecran                                                 */
/* ------------------------------------------------------------------ */
static int kara_noblt;                  /* essai : AMPNOBLT.FLG = glissement par le processeur */
/* blitter : present (1) ; glissement par le blitter (2) sur 68000 (STE, Mega ST/STE) : environ 20 %
 * plus rapide que le processeur ; sur Falcon (68030) il n'apporte rien, le processeur garde la main */
static int kara_blit(void) { return has_blitter ? (1 | (ck_cpu < 20 && !kara_noblt ? 2 : 0)) : 0; }
static long kara_bm = -1;                /* Blitmode d'avant le plein ecran */


static const char *vu_name_of(int c);
static void kara_info(kinfo_t *in)
{
    static char t[PL_DISP];
    header_title(t);
    in->title = t;
    in->state = ps == PS_PLAY && song_ok ? (paused() ? 2 : 1) : 0;
    in->tick = in->state ? player_pos_tick() : 0;
    in->pos_ms = elapsed_ms();
    in->dur_ms = song_ok ? song.dur_ms : 0;
    in->now_ms = now_ms();
    in->vu = 0; in->vu_nm = 0;
    if (kvu_want) {                             /* niveaux : comme la fenetre des instruments (15 par seconde) */
        if (in->now_ms - kvu_last >= 66) {
            int c;
            kvu_last = in->now_ms;
            for (c = 0; c < 16; c++) {
                u8 peak = pstat.level[c];
                pstat.level[c] = 0;
                if (peak > vu_lvl[c]) vu_lvl[c] = peak;
                else vu_lvl[c] = (u8)(vu_lvl[c] > 10 ? vu_lvl[c] - 10 : 0);
                kvu_nm[c] = vu_name_of(c);
            }
        }
        in->vu = vu_lvl; in->vu_nm = kvu_nm;
    }
}

/* redessin de la fenetre karaoke (area = 0 : tout) */
static void kara_full(GRECT *area)
{
    GRECT r;
    kinfo_t in;
    if (kwh < 0) return;
    {
        short top, d;
        wind_get(kwh, WF_TOP, &top, &d, &d, &d);
        kara_palette(top == kwh);
    }
    wind_update(BEG_UPDATE);
    kara_info(&in);
    wind_get(kwh, WF_FIRSTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    while (r.g_w > 0 && r.g_h > 0) {
        if (!area || rc_inter(area, &r)) kara_draw(&r, &in);
        wind_get(kwh, WF_NEXTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    }
    wind_update(END_UPDATE);
}

static void kara_open(void)
{
    short dx, dy, dw, dh;
    if (kwh >= 0) return;
    if (!kara_ok) { set_status(tr(S_K_NONE), 3); if (wh >= 0) redraw_status(); return; }
    wind_get(0, WF_WORKXYWH, &dx, &dy, &dw, &dh);
    kwh = wind_create(0, dx, dy, dw, dh);
    if (kwh < 0) { kwh = -1; return; }
    kara_texts(tr(S_K_HINT), tr(S_K_HINT2), tr(S_K_HINT3), tr(S_K_NOLYR), tr(S_K_STOP), tr(S_K_PAUSE));
    kara_dirty = 0;
    kara_anim = 0;
    graf_mouse(M_OFF, 0);
    if (has_blitter) {                          /* le VDI se sert du blitter pendant le plein ecran */
        kara_bm = Blitmode(-1);
        if (!(kara_bm & 1)) (void)Blitmode((short)(kara_bm | 1)); else kara_bm = -1;
    }
    wind_open(kwh, dx, dy, dw, dh);
    kara_palette(1);
    wind_get(kwh, WF_WORKXYWH, &kx, &ky, &kw, &kh);     /* certains AES gardent un liseré */
    kara_vu(kvu_want);
    kara_begin(kx, ky, kw, kh);
    kara_fast(scr_std ? Logbase() : 0, scr_bpl);
    dbg("KARAOKE plein ecran %d,%d %dx%d", dx, dy, dw, dh);
}

static void kara_close(void)
{
    if (kwh < 0) return;
    dbg("KARA images %ld (%ld ms), glissement %ld (%ld ms), max %ld ms", ks_frames, ks_tsum, ks_anim, ks_tanim, ks_tmax);
    kara_palette(0);                            /* couleurs d'avant, avant le redessin des autres fenetres */
    if (kara_bm >= 0) { (void)Blitmode((short)kara_bm); kara_bm = -1; }
    wind_close(kwh);
    wind_delete(kwh);
    kwh = -1;
    kara_anim = 0;
    graf_mouse(M_ON, 0);
}

/* image suivante : seulement si la fenetre est entierement visible */
static void kara_step(void)
{
    short top, d;
    GRECT r;
    kinfo_t in;
    kara_anim = 0;
    if (kwh < 0) return;
    if (kara_dirty) {                           /* autre morceau, arret : tout redessiner */
        kara_dirty = 0;
        kara_begin(kx, ky, kw, kh);
        kara_full(0);
        return;
    }
    kara_info(&in);
    if (kara_idle(&in)) return;
    wind_get(kwh, WF_TOP, &top, &d, &d, &d);
    if (top != kwh) { kara_palette(0); return; }   /* une autre fenetre devant : couleurs normales */
    wind_update(BEG_UPDATE);
    wind_get(kwh, WF_FIRSTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    if (r.g_x == kx && r.g_y == ky && r.g_w == kw && r.g_h == kh) {
        long t0 = now_ms(), dt;
        kara_info(&in);
        kara_anim = kara_frame(&in);
        while (kara_anim) {                     /* glissement : jusqu'au bout (environ 0,4 s) */
            kara_info(&in);
            kara_anim = kara_frame(&in);
            ks_anim++;
        }
        dt = now_ms() - t0;
        ks_frames++; ks_tsum += dt;
        if (dt > 100) ks_tanim += dt;
        if (dt > ks_tmax) ks_tmax = dt;
    }
    wind_update(END_UPDATE);
}

static void act_play(void);
static void act_pause(void);
static void act_stop(void);
static void act_next(void);
static void act_prev(void);
static void act_volume(int d);

/* touches en plein ecran ; 1 = retour a la fenetre */
static int kara_key(short key)
{
    short sc = (key >> 8) & 0xff, as = key & 0xff;
    dbg("KARA touche %04x", (unsigned short)key);
    if (as >= 'a' && as <= 'z') as -= 32;
    switch (sc) {
    case 0x01: case 0x61: case 0x1c: case 0x72: return 1;     /* Echap, Undo, Retour, Entree */
    case 0x4b: act_prev(); return 0;
    case 0x4d: act_next(); return 0;
    }
    switch (as) {
    case 'K': case 'Q': return 1;
    case ' ': if (ps == PS_PLAY) act_pause(); else act_play(); return 0;
    case 'N': act_next(); return 0;
    case 'P': act_prev(); return 0;
    case 'S': act_stop(); return 0;
    case 'V': kvu_want = !kvu_want; kara_vu(kvu_want); kara_dirty = 1; return 0;   /* vumetre */
    case '+': act_volume(1); return 0;
    case '-': act_volume(-1); return 0;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* actions                                                             */
/* ------------------------------------------------------------------ */
static void act_play(void)
{
    if (paused()) { player_pause(0); redraw_playing(); return; }
    if (ps == PS_PLAY) return;
    if (pl_n == 0) return;
    start_fresh(sel >= 0 ? sel : (shuffle ? pl_shuffle_at(0) : 0));
}

static void act_pause(void)
{
    if (ps != PS_PLAY) return;
    player_pause(!paused());
    redraw_playing();
}

static void act_stop(void)
{
    stop_all();
    redraw_track();
    if (vu_wh >= 0) { vu_reset(); vu_redraw_all(); }
}

static void act_next(void)
{
    int n = next_index(cur, 1);
    if (n >= 0) start_fresh(n);
}

static void act_prev(void)
{
    if (ps == PS_PLAY && elapsed_ms() > 3000) { start_fresh(cur); return; }
    start_fresh(prev_index(cur));
}

static void act_volume(int d)
{
    volume += d;
    if (volume < 0) volume = 0;
    if (volume > VOL_MAX) volume = VOL_MAX;
    player_volume(volume * 100 / VOL_MAX);
    redraw_rel(btn[B_VOLBAR].g_x, btn[B_VOLBAR].g_y, btn[B_VOLBAR].g_w, btn[B_VOLBAR].g_h, draw_volume);
}

static void split_fsel(const char *path, const char *file, char *dir, char *full)
{
    char *p;
    strcpy(dir, path);
    p = (char *)pl_basename(dir);
    *p = 0;
    if (full) path_join(full, dir, file);
    {
        int n = (int)strlen(dir);
        if (n > 3 && dir[n - 1] == '\\') dir[n - 1] = 0;
    }
}

static int fsel(char *path, char *file, const char *title)
{
    short ex = 0;
    if (!path[0]) sprintf(path, "%c:\\*.*", 'A' + Dgetdrv());
    wind_update(BEG_UPDATE);
    if (aes_global[0] >= 0x0140) fsel_exinput(path, file, &ex, title);
    else fsel_input(path, file, &ex);
    wind_update(END_UPDATE);
    return ex == 1;
}

static char fs_path[PL_PATH + 16];

static void init_fs_path(const char *mask)
{
    if (last_dir[0]) {
        strcpy(fs_path, last_dir);
        if (fs_path[strlen(fs_path) - 1] != '\\') strcat(fs_path, "\\");
        strcat(fs_path, mask);
    } else fs_path[0] = 0;
}

static void act_add_file(void)
{
    char file[16] = "", dir[PL_PATH + 16], full[PL_PATH + 32];
    init_fs_path("*.*");
    if (!fsel(fs_path, file, tr(FS_ADDFILE))) return;
    split_fsel(fs_path, file, dir, full);
    strncpy(last_dir, dir, PL_PATH - 1); last_dir[PL_PATH - 1] = 0;
    if (!file[0] || strlen(full) >= PL_PATH) return;
    if (pl_add(full) == 0) { sel = pl_n - 1; ensure_visible(sel); }
    list_changed();
}

static void act_add_dir(void)
{
    char file[16] = "", dir[PL_PATH + 16], s[64];
    int n;
    init_fs_path("*.*");
    if (!fsel(fs_path, file, tr(FS_ADDDIR))) return;
    split_fsel(fs_path, file, dir, 0);
    strncpy(last_dir, dir, PL_PATH - 1); last_dir[PL_PATH - 1] = 0;
    /* nom de dossier tape dans la ligne Selection : ce dossier, sans l'ouvrir dans la boite de choix
       (utile quand elle n'arrive pas a afficher un tres gros dossier) */
    if (file[0] && !strchr(file, '*') && strlen(dir) + strlen(file) + 2 < PL_PATH) {
        char sub[PL_PATH + 16];
        _DTA *old = Fgetdta();
        path_join(sub, dir, file);
        Fsetdta(pl_dta);
        if (Fsfirst(sub, 0x10) == 0 && (pl_dta->dta_attribute & 0x10)) strcpy(dir, sub);
        Fsetdta(old);
    }
    graf_mouse(BUSYBEE, 0);
    n = pl_add_dir(dir);
    graf_mouse(ARROW, 0);
    sprintf(s, tr(S_FILES_FMT), n);
    set_status(s, 3);
    if (pl_dir_err != PLD_OK) {                 /* compte rendu : le dossier n'a pas ete lu en entier */
        char a[200];
        if (pl_dir_err == PLD_READ) sprintf(a, tr(A_DIR_READ), pl_dir_code, n);
        else sprintf(a, tr(pl_dir_err == PLD_LOOP ? A_DIR_LOOP : A_DIR_FULL), n);
        alert(1, a);
    }
    list_changed();
}

static void act_delete(void)
{
    if (sel < 0 || sel >= pl_n) return;
    if (sel == cur && ps != PS_STOP) { set_status(tr(S_STOPFIRST), 3); redraw_status(); return; }
    if (sel < cur) cur--;
    pl_remove(sel);
    list_changed();
}

static void act_clear(void)
{
    if (!pl_n) return;
    if (alert(2, tr(A_CLEAR)) != 1) return;
    stop_all();
    pl_clear();
    cur = sel = -1;
    top_line = 0;
    list_changed();
    redraw_controls();
}

static void act_load(void)
{
    char file[16] = "", dir[PL_PATH + 16], full[PL_PATH + 32], s[64];
    int n;
    init_fs_path("*.M3U");
    if (!fsel(fs_path, file, tr(FS_OPEN))) return;
    split_fsel(fs_path, file, dir, full);
    strncpy(last_dir, dir, PL_PATH - 1); last_dir[PL_PATH - 1] = 0;
    if (!file[0]) return;
    n = pl_load_m3u(full);
    if (n < 0) { alert(1, tr(A_CANTREAD)); return; }
    sprintf(s, tr(S_TRACKS_FMT), n);
    set_status(s, 3);
    list_changed();
}

static void act_save(void)
{
    char file[16], dir[PL_PATH + 16], full[PL_PATH + 32];
    char *dot;
    strcpy(file, tr(S_DEFLIST));
    init_fs_path("*.M3U");
    if (!fsel(fs_path, file, tr(FS_SAVE))) return;
    split_fsel(fs_path, file, dir, full);
    strncpy(last_dir, dir, PL_PATH - 1); last_dir[PL_PATH - 1] = 0;
    if (!file[0]) return;
    dot = strrchr(full, '.');
    if (!dot || strchr(dot, '\\')) strcat(full, ".M3U");
    if (pl_save_m3u(full) < 0) alert(1, tr(A_CANTWRITE));
    else set_status(tr(S_SAVED), 3);
    redraw_status();
}

/* A propos : version, date, site ; boutons Credits et Systeme */
static void act_info(void)
{
    char s[256], m[40];
    int b;
    sprintf(s, tr(A_ABOUT_FMT), APPNAME, VERSION, AMP_DATE);
    b = alert(1, s);
    if (b == 2) alert(1, tr(A_CREDITS));
    else if (b == 3) {
        sprintf(m, "%s (%s)", mach_name, mach_id);
        sprintf(s, tr(A_INFO_FMT), APPNAME " " VERSION, synth_name(synth), m,
                tr(player_txmode() ? S_TX_POLL : S_TX_IRQ));
        alert(1, s);
    }
}

static void toggle_shuffle(void)
{
    shuffle = !shuffle;
    if (shuffle) pl_shuffle_build(cur);
    redraw_controls();
}

static void toggle_repeat(void)
{
    repeat_mode = (repeat_mode + 1) % 3;
    redraw_controls();
}

static void toggle_lang(void)
{
    if (lang_next()) return;
    strcpy(lang_want, lang_code());
    save_settings();
    redraw_track();
    redraw_rel(0, y_bot, W, h_bot + 2, 0);
    if (vu_wh >= 0) { memset(vu_nm, 0, sizeof(vu_nm)); vu_set_title(); vu_redraw_all(); }
}

/* synthetiseur suivant : applique tout de suite (morceau en cours relance au debut) */
/* traduction GM -> MT-32 : basculee tout de suite, sans relancer le morceau */
static void toggle_xlate(void)
{
    if (synth != SY_MT32) { set_status(tr(S_XL_NA), 3); return; }
    xlate_want = !xlate_want;
    if (ps == PS_PLAY && song_ok && synth_xlatable(synth, &song)) {
        player_xlate(xlate_want);
        mt32names = !xlate_want;
        if (vu_wh >= 0 && vu_mode == VM_INSTR) { memset(vu_nm, 0, sizeof(vu_nm)); vu_redraw_all(); }
    }
    set_status(tr(xlate_want ? S_XL_ON : S_XL_OFF), 3);
    redraw_playing();
}

/* bouton du synthe : GM -> MT-32 (traduit) -> MT-32 (original) -> mt32-pi -> GM */
static void toggle_synth(void)
{
    if (synth == SY_MT32 && xlate_want) { toggle_xlate(); return; }
    synth = (synth + 1) % SY_COUNT;
    if (synth == SY_MT32) xlate_want = 1;
    synth_forget();
    set_status(synth_name(synth), 3);
    if (ps == PS_PLAY && cur >= 0) start_fresh(cur);
    else redraw_playing();
}

/* ------------------------------------------------------------------ */
/* souris / clavier                                                    */
/* ------------------------------------------------------------------ */
static int hit_button(short mx, short my)
{
    int i;
    mx -= work_x; my -= work_y;
    for (i = 0; i < B_COUNT; i++) {
        GRECT *r = &btn[i];
        if (mx >= r->g_x && mx < r->g_x + r->g_w && my >= r->g_y && my < r->g_y + r->g_h) return i;
    }
    return -1;
}

static void wait_release(void)
{
    short mx, my, mb, ks;
    do { graf_mkstate(&mx, &my, &mb, &ks); } while (mb & 1);
}

static void main_resize_drag(void);

static void on_click(short mx, short my, short clicks)
{
    int b = hit_button(mx, my);
    short rx = mx - work_x, ry = my - work_y;

    if (b < 0 && ry >= y_bot && ry < y_bot + h_bot && rx >= W - pad - cw - 2) { main_resize_drag(); return; }

    if (b >= 0) {
        if (b == B_VOLBAR) {
            GRECT *r = &btn[B_VOLBAR];
            int v = (int)(((long)(rx - r->g_x) * VOL_MAX + (r->g_w - 1) / 2) / (r->g_w - 1));
            act_volume(v - volume);
            return;
        }
        wait_release();
        switch (b) {
        case B_PREV:  act_prev(); break;
        case B_PLAY:  if (ps == PS_PLAY) act_pause(); else act_play(); break;
        case B_STOP:  act_stop(); break;
        case B_NEXT:  act_next(); break;
        case B_VIS:   toggle_vu(); break;
        case B_KARA:  kara_open(); break;
        case B_VOLM:  act_volume(-1); break;
        case B_VOLP:  act_volume(1); break;
        case B_SHUF:  toggle_shuffle(); break;
        case B_REP:   toggle_repeat(); break;
        case B_SYN:   toggle_synth(); break;
        case B_LANG:  toggle_lang(); break;
        case B_INFO:  act_info(); break;
        case B_ADDF:  act_add_file(); break;
        case B_ADDD:  act_add_dir(); break;
        case B_DEL:   act_delete(); break;
        case B_CLR:   act_clear(); break;
        case B_LOAD:  act_load(); break;
        case B_SAVE:  act_save(); break;
        }
        return;
    }
    if (ry >= y_list && ry < y_list + n_lines * h_line && rx >= pad && rx < W - pad) {
        int idx = top_line + (ry - y_list) / h_line;
        if (idx < pl_n) {
            /* double-clic : celui de l'AES, ou deux clics sur la meme ligne dans le delai du double-clic
               (pendant la lecture, le 2e clic peut arriver avant que l'AES ne compte les clics) */
            static long last_t = -100000L;
            static int last_idx = -1;
            static const short dc_ms[5] = { 450, 330, 275, 220, 165 };
            long t = now_ms();
            short sp = evnt_dclick(0, 0);
            int dbl = clicks >= 2 || (idx == last_idx && t - last_t <= dc_ms[sp >= 0 && sp <= 4 ? sp : 2]);
            sel = idx;
            if (dbl) { last_idx = -1; start_fresh(idx); }
            else { last_idx = idx; last_t = t; redraw_list(); }
        }
    }
}

static int on_key(short key, short kstate)
{
    short sc = (key >> 8) & 0xff, as = key & 0xff;
    (void)kstate;
    if (as >= 'a' && as <= 'z') as -= 32;
    switch (sc) {
    case 0x48: if (sel > 0) { sel--; ensure_visible(sel); redraw_list(); } return 0;
    case 0x50: if (sel < pl_n - 1) { sel++; ensure_visible(sel); redraw_list(); } return 0;
    case 0x4b: act_prev(); return 0;
    case 0x4d: act_next(); return 0;
    case 0x1c: case 0x72: if (sel >= 0) start_fresh(sel); return 0;
    case 0x53: act_delete(); return 0;
    case 0x62: act_info(); return 0;
    }
    switch (as) {
    case ' ': if (ps == PS_PLAY) act_pause(); else act_play(); return 0;
    case 'S': act_stop(); return 0;
    case 'N': act_next(); return 0;
    case 'V': toggle_vu(); return 0;
    case 'K': kara_open(); return 0;
    case 'M': if (vu_wh >= 0) vu_next_mode(); return 0;
    case 'C': nv_next_chan(1); return 0;
    case 'P': act_prev(); return 0;
    case '+': act_volume(1); return 0;
    case '-': act_volume(-1); return 0;
    case 'A': toggle_shuffle(); return 0;
    case 'R': toggle_repeat(); return 0;
    case 'Y': toggle_synth(); return 0;
    case 'T': toggle_xlate(); return 0;
    case 'F': act_add_file(); return 0;
    case 'D': act_add_dir(); return 0;
    case 'O': act_load(); return 0;
    case 'E': act_save(); return 0;
    case 'L': toggle_lang(); return 0;
    case 'Q': case 0x11: return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* fenetre principale                                                  */
/* ------------------------------------------------------------------ */
static int open_window(void)
{
    short x, y, w, h, dx, dy, dw, dh, bx, by;
    wind_get(0, WF_WORKXYWH, &dx, &dy, &dw, &dh);
    wind_calc(WC_BORDER, WKIND, 100, 100, W, H, &bx, &by, &w, &h);
    if (win_x >= 0) { x = win_x; y = win_y; }
    else { x = dx + (dw - w) / 2; y = dy + (dh - h) / 2; }
    if (x + w > dx + dw) x = dx + dw - w;
    if (y + h > dy + dh) y = dy + dh - h;
    if (x < dx) x = dx;
    if (y < dy) y = dy;
    wh = wind_create(WKIND, dx, dy, dw, dh);
    if (wh < 0) return -1;
    wind_set_str(wh, WF_NAME, " " APPNAME " " VERSION " ");
    wind_open(wh, x, y, w, h);
    wind_get(wh, WF_WORKXYWH, &work_x, &work_y, &work_w, &work_h);
    update_slider();
    return 0;
}

static void move_window(short x, short y, short w, short h)
{
    wind_set(wh, WF_CURRXYWH, x, y, w, h);
    wind_get(wh, WF_WORKXYWH, &work_x, &work_y, &work_w, &work_h);
}

static void close_main_window(void)
{
    short w, h;
    if (wh < 0) return;
    kara_close();
    wind_get(wh, WF_CURRXYWH, &win_x, &win_y, &w, &h);
    wind_close(wh);
    wind_delete(wh);
    wh = -1;
}

/* ------------------------------------------------------------------ */
/* fenetre des instruments : un rang par canal MIDI                    */
/* numero du canal, barre de niveau (velocite), nom de l'instrument     */
/* ------------------------------------------------------------------ */
#define VU_NAMEC 17                     /* caracteres du nom */

static void vu_layout(void)
{
    vu_rowh = ch + 2;
    vu_barx = pad + 3 * cw;
    vu_barw = (scr_w <= 320) ? 48 : 80;
    vu_namex = vu_barx + vu_barw + cw;
    vu_W = vu_namex + VU_NAMEC * cw + pad;
    vu_H = 16 * vu_rowh + 2 * pad;
}

static void vu_reset(void)
{
    memset(vu_lvl, 0, sizeof(vu_lvl));
    memset(vu_px, 0, sizeof(vu_px));
    memset(vu_nm, 0, sizeof(vu_nm));
    memset((void *)pstat.level, 0, 16);
    vu_idle = 0;
}

static short bar_color(void) { return ncolors >= 4 ? 3 : BLACK_C; }   /* vert en couleur */

static const char *vu_name_of(int c)
{
    if (ps != PS_PLAY || !song_ok || !(song.chan_used & (1u << c))) return "";
    return synth_instr(mt32names, c, pstat.program[c], pstat.bank[c]);
}

/* dessine le rang c ; what : 1 = barre, 2 = nom, 3 = tout */
static void vu_draw_row(int c, int what)
{
    short y = pad + c * vu_rowh;
    char n[4];
    if (what & 2) {
        fill_rect(0, y, vu_W, vu_rowh, WHITE_C);
        sprintf(n, "%2d", c + 1);
        text_at(pad, y + 1, n, (nv_layers > 1 && c != 9) ? nv_col[notes_layer(c)] : BLACK_C, 2);
        text_at(vu_namex, y + 1, vu_name_of(c), BLACK_C, VU_NAMEC);
    }
    if (what & 1) {
        short px = vu_px[c];
        fill_rect(vu_barx, y + 2, vu_barw, vu_rowh - 4, WHITE_C);
        if (px > 0) fill_rect(vu_barx, y + 2, px, vu_rowh - 4, bar_color());
        frame_rect(vu_barx - 1, y + 1, vu_barw + 2, vu_rowh - 2);
    }
}

static int vu_row_c, vu_row_what;
static void vu_draw_one(void) { vu_draw_row(vu_row_c, vu_row_what); }
static void notes_draw(void);
static void notes_overlay(void);
static void notes_header(void);
static const char *nv_chan_name(void);
static void notes_cursor(short x);
static void notes_partial(void);
static void vu_draw_all(void)
{
    int c;
    if (vu_mode != VM_INSTR) { notes_draw(); return; }
    fill_rect(0, 0, vu_W, vu_H, WHITE_C);
    for (c = 0; c < 16; c++) vu_draw_row(c, 3);
}

/* ------------------------------------------------------------------ */
/* notes qui defilent : copie des tampons 1 bit (un par couleur)       */
/* l'anneau est copie en deux morceaux ; les copies raster ne sont pas */
/* decoupees par vs_clip : decoupe a la main                           */
/* ------------------------------------------------------------------ */
/* ligne du haut : canal affiche et son instrument ; < et > changent de canal */
static const char *nv_chan_name(void)
{
    if (nv_chan < 0 || ps != PS_PLAY || !song_ok) return "";
    return synth_instr(mt32names, nv_chan, pstat.program[nv_chan], pstat.bank[nv_chan]);
}

static void notes_header(void)
{
    char t[64];
    nv_hdr_nm = nv_chan_name();
    fill_rect(0, 0, vwork_w, nv_hdr, WHITE_C);
    if (nv_chan < 0) sprintf(t, "< %s >", tr(S_ALLCH));
    else sprintf(t, "< %d %s >", nv_chan + 1, nv_hdr_nm);
    text_at(pad, 1, t, (nv_layers > 1 && nv_chan >= 0 && nv_chan != 9) ? nv_col[notes_layer(nv_chan)] : BLACK_C,
            (vwork_w - 2 * pad) / cw);
    hline(0, vwork_w - 1, nv_hdr - 1);
}

static void nv_copy(int lay, short sx, short dx, short w, short mode)
{
    MFDB src, dst;
    short pxy[8], col[2], x1, y1, x2, y2;
    x1 = vwork_x + dx; y1 = NVY;
    x2 = x1 + w; y2 = y1 + nv.h;
    if (x1 < vu_clip.g_x) { sx += vu_clip.g_x - x1; x1 = vu_clip.g_x; }
    if (y1 < vu_clip.g_y) y1 = vu_clip.g_y;
    if (x2 > vu_clip.g_x + vu_clip.g_w) x2 = vu_clip.g_x + vu_clip.g_w;
    if (y2 > vu_clip.g_y + vu_clip.g_h) y2 = vu_clip.g_y + vu_clip.g_h;
    if (x2 <= x1 || y2 <= y1) return;
    src.fd_addr = nv.bits + (long)lay * nv.lstride;
    src.fd_w = nv.bufw; src.fd_h = nv.h; src.fd_wdwidth = nv.wdw;
    src.fd_stand = 0; src.fd_nplanes = 1;
    src.fd_r1 = src.fd_r2 = src.fd_r3 = 0;
    dst.fd_addr = 0;
    pxy[0] = sx; pxy[1] = y1 - NVY; pxy[2] = sx + (x2 - x1) - 1; pxy[3] = y2 - 1 - NVY;
    pxy[4] = x1; pxy[5] = y1; pxy[6] = x2 - 1; pxy[7] = y2 - 1;
    col[0] = nv_col[lay];
    col[1] = WHITE_C;
    vrt_cpyfm(vh, mode, pxy, &src, &dst, col);
}

/* valeur de pixel de chaque couleur VDI : tracee puis relue dans la fenetre
   (appele au debut d'un dessin complet, qui recouvre ensuite ce point) */
static unsigned short pel_of(short color)
{
    short p[4], pel, idx;
    p[0] = p[2] = vwork_x; p[1] = p[3] = vwork_y;
    vswr_mode(vh, MD_REPLACE);
    vsl_type(vh, 1);
    vsl_color(vh, color);
    v_pline(vh, 2, p);
    v_get_pixel(vh, vwork_x, vwork_y, &pel, &idx);
    return (unsigned short)pel;
}

/* colonnes x0 .. x0+n-1 de la fenetre (sans retour au debut) */
static void nv_cols(short x0, short n)
{
    if (n <= 0) return;
    if (fast_ok && nv_pel_ok) {                 /* ecriture directe, decoupee par le rectangle en cours */
        short c[4];
        c[0] = vu_clip.g_x; c[1] = vu_clip.g_y;
        c[2] = vu_clip.g_x + vu_clip.g_w - 1; c[3] = vu_clip.g_y + vu_clip.g_h - 1;
        notes_direct((unsigned short *)Logbase(), scr_bpl, vwork_x, NVY, x0, n, c);
        return;
    }
    if (nv_planes == 1) { nv_copy(0, x0, x0, n, MD_REPLACE); return; }   /* noir sur blanc */
    while (n > 0) {
        short k0 = x0 >> 4, off = x0 & 15, cwid = NVC_W * 16 - off, nw, r, pn, P = nv_planes, hh = nv.h;
        MFDB std, dev, scr;
        short pxy[8], x1, y1, x2, y2, sx;
        if (cwid > n) cwid = n;
        nw = (off + cwid + 15) >> 4;
        for (pn = 0; pn < P; pn++) {                /* morceau de chaque plan (format standard) */
            unsigned short *src = nv.bits + (long)pn * nv.lstride + k0, *dst = nvc_std + (long)pn * hh * nw;
            for (r = 0; r < hh; r++, src += nv.wdw, dst += nw) memcpy(dst, src, nw * 2);
        }
        std.fd_addr = nvc_std; dev.fd_addr = nvc_dev;
        std.fd_w = dev.fd_w = (short)(nw * 16); std.fd_h = dev.fd_h = hh;
        std.fd_wdwidth = dev.fd_wdwidth = nw;
        std.fd_nplanes = dev.fd_nplanes = P;
        std.fd_stand = 1; dev.fd_stand = 0;
        std.fd_r1 = std.fd_r2 = std.fd_r3 = dev.fd_r1 = dev.fd_r2 = dev.fd_r3 = 0;
        vr_trnfm(vh, &std, &dev);
        scr.fd_addr = 0;
        sx = off;
        x1 = vwork_x + x0; y1 = NVY; x2 = x1 + cwid; y2 = y1 + hh;
        if (x1 < vu_clip.g_x) { sx += vu_clip.g_x - x1; x1 = vu_clip.g_x; }
        if (y1 < vu_clip.g_y) y1 = vu_clip.g_y;
        if (x2 > vu_clip.g_x + vu_clip.g_w) x2 = vu_clip.g_x + vu_clip.g_w;
        if (y2 > vu_clip.g_y + vu_clip.g_h) y2 = vu_clip.g_y + vu_clip.g_h;
        if (x2 > x1 && y2 > y1) {
            pxy[0] = sx; pxy[1] = y1 - NVY; pxy[2] = sx + (x2 - x1) - 1; pxy[3] = y2 - 1 - NVY;
            pxy[4] = x1; pxy[5] = y1; pxy[6] = x2 - 1; pxy[7] = y2 - 1;
            vro_cpyfm(vh, S_ONLY, pxy, &dev, &scr);
        }
        x0 += cwid;
        n -= cwid;
    }
}

static void notes_draw(void)
{
    if (!nv_mem) {
        fill_rect(0, 0, vwork_w, vwork_h, WHITE_C);
        text_at(pad, pad, tr(S_NONOTES), BLACK_C, (vwork_w - 2 * pad) / cw);
        return;
    }
    notes_header();
    nv_cols(0, nv.w);
    notes_overlay();
}

/* mise a jour : effacer l'ancienne ligne "maintenant", recopier les colonnes nouvelles
   (en deux morceaux si elles passent le bord droit), tracer la nouvelle ligne */
static void notes_cursor(short x)
{
    if (fast_ok && nv_pel_ok) {                 /* ecriture directe */
        short c[4];
        c[0] = vu_clip.g_x; c[1] = vu_clip.g_y;
        c[2] = vu_clip.g_x + vu_clip.g_w - 1; c[3] = vu_clip.g_y + vu_clip.g_h - 1;
        notes_xor((unsigned short *)Logbase(), scr_bpl, vwork_x, NVY, x, c);
        return;
    }
    vswr_mode(vh, MD_XOR);
    vline(x, nv_hdr, nv_hdr + nv.h - 1);
    vswr_mode(vh, MD_REPLACE);
}

static void notes_partial(void)
{
    short w1 = nv.dn, w2 = 0;
    notes_cursor(nv.pcur);
    if (nv.dx + w1 > nv.w) { w1 = nv.w - nv.dx; w2 = nv.dn - w1; }
    nv_cols(nv.dx, w1);
    nv_cols(0, w2);
    nv_labels = (w1 > 0 && nv.dx < 2 * cw) || w2 > 0;  /* la bande recopiee touche les cles */
    notes_overlay();
    nv_labels = 1;
}

/* ligne "maintenant" (inversion : visible sur les notes) et cles */
static void notes_overlay(void)
{
    notes_cursor(nv.cur);
    if (vu_mode == VM_STAFF && nv_labels) {
        short d1, d2;
        vst_alignment(vh, 0, 1, &d1, &d2);          /* centre vertical sur la ligne */
        text_at(1, nv_hdr + nv.y_g, "G", BLACK_C, 1);
        text_at(1, nv_hdr + nv.y_f, "F", BLACK_C, 1);
        vst_alignment(vh, 0, 5, &d1, &d2);
    }
}

static void nv_setup(void)
{
    unsigned short fg = 1;
    if (!nv_mem) return;
    /* valeurs de pixel des couleurs : tracees puis relues dans la fenetre (qui va etre redessinee) */
    if (!nv_pel_ok && vu_wh >= 0) {
        short top, d, clip[4];
        int l;
        wind_get(vu_wh, WF_TOP, &top, &d, &d, &d);
        if (top == vu_wh) {
            wind_update(BEG_UPDATE);
            graf_mouse(M_OFF, 0);
            clip[0] = vwork_x; clip[1] = vwork_y; clip[2] = vwork_x; clip[3] = vwork_y;
            vs_clip(vh, 1, clip);
            nv_bgpel = pel_of(WHITE_C);
            fg = pel_of(BLACK_C);
            for (l = 0; l < nv_layers; l++) nv_pel[l] = pel_of(nv_col[l]);
            nv_pel[nv_layers] = fg;
            vs_clip(vh, 0, clip);
            graf_mouse(M_ON, 0);
            wind_update(END_UPDATE);
            nv_pel_ok = 1;
            dbg("pixels : fond %u noir %u couleurs %u %u %u", nv_bgpel, fg, nv_pel[0], nv_pel[1], nv_pel[2]);
        }
    }
    if (nv_planes == 1) {                       /* image noir sur blanc : 1 = noir */
        if (nv_pel_ok && (nv_bgpel != 0 || nv_pel[nv_layers] != 1)) fast_ok = 0;   /* ecran inverse */
        nv_bgpel = 0;
        fg = 1;
        nv_pel[0] = 1;
        nv_pel_ok = 1;
    } else if (nv_pel_ok) fg = nv_pel[nv_layers];
    if (nv_planes > 1 && !nv_pel_ok) {          /* fenetre pas au premier plan : table du TOS */
        static const unsigned short hw4[16] = { 0, 15, 1, 2, 4, 6, 3, 5, 7, 8, 9, 10, 12, 14, 11, 13 };
        int l;
        nv_bgpel = 0;
        fg = (unsigned short)((1u << nv_planes) - 1);
        for (l = 0; l < nv_layers; l++)
            nv_pel[l] = nv_planes == 2 ? (unsigned short)(nv_col[l] == 1 ? 3 : nv_col[l] == 2 ? 1 : 2)
                                       : (unsigned short)(nv_col[l] < 16 ? hw4[nv_col[l]] : nv_col[l]);
        if (nv_planes == 8) fg = 255;
    }
    nv_hdr = ch + 4;
    notes_filter(nv_chan);
    notes_init(nv_mem, vu_W, vu_H - nv_hdr, nv_planes, nv_layers, nv_pel, fg, nv_bgpel);
    notes_mode(vu_mode == VM_STAFF ? NV_STAFF : NV_ROLL);
    if (song_ok && nv_seq) notes_song(&song, nv_seq);
}

static void vu_set_title(void)
{
    if (vu_wh < 0) return;
    strcpy(vu_title, tr(vu_mode == VM_ROLL ? S_ROLL_TITLE : vu_mode == VM_STAFF ? S_STAFF_TITLE : S_VU_TITLE));
    wind_set_str(vu_wh, WF_NAME, vu_title);
}

/* canal suivant (d = 1) ou precedent (d = -1) parmi ceux du morceau, en passant par "tous" */
static void nv_next_chan(int d)
{
    int c = nv_chan, k;
    u16 used = song_ok ? song.chan_used : 0xFFFF;
    for (k = 0; k < 17; k++) {
        c += d;
        if (c > 15) c = -1;
        if (c < -1) c = 15;
        if (c < 0 || (used & (1u << c))) break;
    }
    nv_chan = c;
    if (vu_mode != VM_INSTR) { nv_setup(); vu_redraw_all(); }
}

static void vu_next_mode(void)
{
    vu_mode = (vu_mode + 1) % VM_COUNT;
    if (vu_mode != VM_INSTR) nv_setup();
    vu_set_title();
    vu_redraw_all();
}

/* une image de notes ; cadence adaptee au cout mesure (un tiers du temps au plus) */
static void notes_frame(void)
{
    long t0 = now_ms(), iv;
    int full = 0;
    GRECT a;
    long blit = -1;
    iv = ck_cpu < 20 ? 400 : 100;               /* 68000 : 2 a 3 images par seconde */
    if (2 * nv_cost > iv) iv = 2 * nv_cost;
    if (iv > 800) iv = 800;
    if (t0 - nv_last < iv) return;
    nv_last = t0;
    if (!nv_mem || ps != PS_PLAY || pstat.state != PS_PLAY) return;
    if (nv_chan >= 0 && nv_chan_name() != nv_hdr_nm) {         /* changement d'instrument */
        GRECT h;
        h.g_x = vwork_x; h.g_y = vwork_y; h.g_w = vwork_w; h.g_h = nv_hdr;
        vu_redraw(&h, notes_header);
    }
    {
        int r = notes_step(player_pos_tick());
        if (!r) return;
        full = nv.full;                     /* image entiere : ne compte pas dans la cadence */
        nv_tstep += now_ms() - t0;
        if (nv.dn) nv_fdn++;
    }
    a.g_x = vwork_x; a.g_y = vwork_y; a.g_w = vwork_w; a.g_h = vwork_h;
    if (has_blitter) {                          /* blitter present : l'activer pendant nos copies */
        blit = Blitmode(-1);
        if (!(blit & 1)) (void)Blitmode((short)(blit | 1)); else blit = -1;
    }
    if (nv.full) { nv.full = 0; vu_redraw(&a, notes_draw); }
    else vu_redraw(&a, notes_partial);
    if (blit >= 0) (void)Blitmode((short)blit);
    t0 = now_ms() - t0;
    if (!full) nv_cost = (3 * nv_cost + t0) / 4; else nv_tfull += t0;
    nv_frames++;
    nv_tsum += t0;
}

static void vu_redraw(GRECT *area, void (*fn)(void))
{
    GRECT r, wa;
    short clip[4], mx, my, mb, ks;
    int hide;
    if (vu_wh < 0) return;
    wind_update(BEG_UPDATE);
    wa.g_x = vwork_x; wa.g_y = vwork_y; wa.g_w = vwork_w; wa.g_h = vwork_h;
    graf_mkstate(&mx, &my, &mb, &ks);
    hide = (mx >= vwork_x - 16 && mx < vwork_x + vwork_w + 16 && my >= vwork_y - 16 && my < vwork_y + vwork_h + 16);
    if (hide) graf_mouse(M_OFF, 0);
    wind_get(vu_wh, WF_FIRSTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    while (r.g_w > 0 && r.g_h > 0) {
        if (rc_inter(area, &r) && rc_inter(&wa, &r) && rc_inter(&scr_rect, &r)) {
            clip[0] = r.g_x; clip[1] = r.g_y;
            clip[2] = r.g_x + r.g_w - 1; clip[3] = r.g_y + r.g_h - 1;
            vs_clip(vh, 1, clip);
            ox = vwork_x; oy = vwork_y;
            vu_clip = r;
            fn();
        }
        wind_get(vu_wh, WF_NEXTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    }
    vs_clip(vh, 0, clip);
    if (hide) graf_mouse(M_ON, 0);
    wind_update(END_UPDATE);
}

static void vu_redraw_all(void)
{
    GRECT a;
    int c;
    if (vu_wh < 0) return;
    for (c = 0; c < 16; c++) vu_nm[c] = vu_name_of(c);
    a.g_x = vwork_x; a.g_y = vwork_y; a.g_w = vwork_w; a.g_h = vwork_h;
    vu_redraw(&a, vu_draw_all);
}

/* environ 15 images par seconde : barres qui ont change et noms changes seulement */
static void vu_step(void)
{
    long now;
    int c, any = 0;
    if (vu_wh < 0) return;
    if (vu_mode != VM_INSTR) { notes_frame(); return; }
    now = now_ms();
    if (now - vu_last < 66) return;
    vu_last = now;
    for (c = 0; c < 16; c++) {
        u8 peak = pstat.level[c];
        int what = 0;
        short px;
        const char *nm;
        pstat.level[c] = 0;
        if (peak > vu_lvl[c]) vu_lvl[c] = peak;
        else vu_lvl[c] = (u8)(vu_lvl[c] > 10 ? vu_lvl[c] - 10 : 0);
        px = (short)((long)vu_lvl[c] * vu_barw / 127);
        if (px != vu_px[c]) { vu_px[c] = px; what |= 1; }
        nm = vu_name_of(c);
        if (nm != vu_nm[c]) { vu_nm[c] = nm; what |= 3; }
        if (what) {
            GRECT a;
            a.g_x = vwork_x; a.g_y = vwork_y + pad + c * vu_rowh; a.g_w = vwork_w; a.g_h = vu_rowh;
            vu_row_c = c; vu_row_what = what;
            vu_redraw(&a, vu_draw_one);
            any = 1;
        }
    }
    vu_idle = any ? 0 : vu_idle + 1;
}

static int vu_open(void)
{
    short x, y, w, h, dx, dy, dw, dh, mx, my, mw, mh;
    if (vu_wh >= 0) { wind_set(vu_wh, WF_TOP, 0, 0, 0, 0); return 0; }
    wind_get(0, WF_WORKXYWH, &dx, &dy, &dw, &dh);
    wind_calc(WC_BORDER, VKIND, 100, 100, vu_W, vu_H, &x, &y, &w, &h);
    if (vu_x < 0) {
        /* premiere ouverture : a droite de la fenetre principale, collee (aimant) ;
         * pas la place : decaler la fenetre principale pour que les deux tiennent cote a cote */
        mx = my = mw = mh = 0;
        if (wh >= 0) wind_get(wh, WF_CURRXYWH, &mx, &my, &mw, &mh);
        if (wh >= 0 && mx + mw + w > dx + dw && mw + w <= dw) {
            GRECT wa;
            mx = dx + (dw - mw - w) / 2;
            move_window(mx, my, mw, mh);
            /* l'AES recopie l'ancien contenu, qui n'est peut-etre pas encore dessine : tout redessiner */
            wa.g_x = work_x; wa.g_y = work_y; wa.g_w = work_w; wa.g_h = work_h;
            redraw_area(&wa, 0);
        }
        if (wh >= 0 && mx + mw + w <= dx + dw) { x = mx + mw; y = my; vu_dock = DOCK_RIGHT; dock_off = 0; }
        else if (wh >= 0 && my + mh + h <= dy + dh) { x = mx; y = my + mh; vu_dock = DOCK_BELOW; dock_off = 0; }
        else { x = dx + dw - w; y = dy + dh - h; vu_dock = DOCK_NONE; }
    } else { x = vu_x; y = vu_y; }
    dock_pos(w, h, &x, &y);
    if (x + w > dx + dw) x = dx + dw - w;
    if (y + h > dy + dh) y = dy + dh - h;
    if (x < dx) x = dx;
    if (y < dy) y = dy;
    vu_wh = wind_create(VKIND, x, y, w, h);
    if (vu_wh < 0) return -1;
    wind_open(vu_wh, x, y, w, h);
    wind_get(vu_wh, WF_WORKXYWH, &vwork_x, &vwork_y, &vwork_w, &vwork_h);
    vu_set_title();
    if (vu_mode != VM_INSTR) nv_setup();
    memset(vu_px, 0, sizeof(vu_px));
    return 0;
}

static void vu_close(void)
{
    short w, h;
    if (vu_wh < 0) return;
    wind_get(vu_wh, WF_CURRXYWH, &vu_x, &vu_y, &w, &h);
    wind_close(vu_wh);
    wind_delete(vu_wh);
    vu_wh = -1;
}

static void toggle_vu(void)
{
    if (vu_wh >= 0) { vu_close(); vu_want = 0; }
    else { vu_want = 1; vu_open(); }
    redraw_controls();
}

/* aimant entre la fenetre des instruments et la fenetre principale (repris de CEMPLAY) */
static int overlap(short a, short al, short b, short bl) { return a < b + bl && b < a + al; }

static int vu_snap(short *x, short *y, short w, short h)
{
    short mx, my, mw, mh;
    int side = DOCK_NONE;
    if (wh < 0) return DOCK_NONE;
    wind_get(wh, WF_CURRXYWH, &mx, &my, &mw, &mh);
    if (overlap(*x, w, mx, mw) && abs(*y - (my + mh)) < SNAP) { *y = my + mh; side = DOCK_BELOW; }
    else if (overlap(*x, w, mx, mw) && abs(*y + h - my) < SNAP) { *y = my - h; side = DOCK_ABOVE; }
    else if (overlap(*y, h, my, mh) && abs(*x - (mx + mw)) < SNAP) { *x = mx + mw; side = DOCK_RIGHT; }
    else if (overlap(*y, h, my, mh) && abs(*x + w - mx) < SNAP) { *x = mx - w; side = DOCK_LEFT; }
    if (side == DOCK_BELOW || side == DOCK_ABOVE) {
        if (abs(*x - mx) < SNAP) *x = mx;
        else if (abs(*x + w - (mx + mw)) < SNAP) *x = mx + mw - w;
        dock_off = *x - mx;
    } else if (side != DOCK_NONE) {
        if (abs(*y - my) < SNAP) *y = my;
        else if (abs(*y + h - (my + mh)) < SNAP) *y = my + mh - h;
        dock_off = *y - my;
    }
    return side;
}

static int dock_pos(short w, short h, short *x, short *y)
{
    short mx, my, mw, mh;
    if (wh < 0 || vu_dock == DOCK_NONE) return 0;
    wind_get(wh, WF_CURRXYWH, &mx, &my, &mw, &mh);
    switch (vu_dock) {
    case DOCK_BELOW: *x = mx + dock_off; *y = my + mh; break;
    case DOCK_ABOVE: *x = mx + dock_off; *y = my - h;  break;
    case DOCK_RIGHT: *x = mx + mw; *y = my + dock_off; break;
    default:         *x = mx - w;  *y = my + dock_off; break;
    }
    return 1;
}

static void vu_follow(void)
{
    short x, y, w, h, nx, ny;
    if (vu_wh < 0) return;
    wind_get(vu_wh, WF_CURRXYWH, &x, &y, &w, &h);
    if (!dock_pos(w, h, &nx, &ny) || (nx == x && ny == y)) return;
    wind_set(vu_wh, WF_CURRXYWH, nx, ny, w, h);
    wind_get(vu_wh, WF_WORKXYWH, &vwork_x, &vwork_y, &vwork_w, &vwork_h);
}

/* fenetre principale : seule la hauteur change (nombre de lignes de la liste) */
static void main_resize_drag(void)
{
    short x, y, w, h, nw, nh, d, fixed = H - n_lines * h_line;
    GRECT a;
    wind_update(BEG_MCTRL);
    graf_rubberbox(work_x, work_y, work_w, fixed + 3 * h_line, &nw, &nh);
    wind_update(END_MCTRL);
    d = (short)((nh - fixed) / h_line);
    if (d < 3) d = 3;
    if (d > max_lines) d = max_lines;
    if (d == n_lines) return;
    want_lines = (d == max_lines) ? 0 : d;
    layout();
    wind_calc(WC_BORDER, WKIND, work_x, work_y, W, H, &x, &y, &w, &h);
    wind_set(wh, WF_CURRXYWH, x, y, w, h);
    wind_get(wh, WF_WORKXYWH, &work_x, &work_y, &work_w, &work_h);
    update_slider();
    a.g_x = work_x; a.g_y = work_y; a.g_w = work_w; a.g_h = work_h;
    redraw_area(&a, 0);
    vu_follow();
}

static void on_message(short *m, int *quit)
{
    switch (m[0]) {
    case WM_REDRAW:
        {
            GRECT a;
            a.g_x = m[4]; a.g_y = m[5]; a.g_w = m[6]; a.g_h = m[7];
            if (m[3] == wh) redraw_area(&a, 0);
            else if (m[3] == kwh && kwh >= 0) kara_full(&a);
            else if (m[3] == vu_wh) { int c; for (c = 0; c < 16; c++) vu_nm[c] = vu_name_of(c); vu_redraw(&a, vu_draw_all); }
        }
        break;
    case WM_TOPPED:
        if (m[3] == wh || m[3] == vu_wh || (m[3] == kwh && kwh >= 0)) wind_set(m[3], WF_TOP, 0, 0, 0, 0);
        break;
    case WM_CLOSED:
        if (m[3] == wh) *quit = 1;
        else if (m[3] == vu_wh) { vu_close(); vu_want = 0; redraw_controls(); }
        break;
    case WM_MOVED:
        if (m[3] == wh) { move_window(m[4], m[5], m[6], m[7]); vu_follow(); }
        else if (m[3] == vu_wh) {
            vu_dock = vu_snap(&m[4], &m[5], m[6], m[7]);
            wind_set(vu_wh, WF_CURRXYWH, m[4], m[5], m[6], m[7]);
            wind_get(vu_wh, WF_WORKXYWH, &vwork_x, &vwork_y, &vwork_w, &vwork_h);
        }
        break;
    case WM_ARROWED:
        if (m[3] != wh) break;
        switch (m[4]) {
        case WA_UPPAGE: top_line -= n_lines; break;
        case WA_DNPAGE: top_line += n_lines; break;
        case WA_UPLINE: top_line--; break;
        case WA_DNLINE: top_line++; break;
        }
        update_slider();
        redraw_list();
        break;
    case WM_VSLID:
        if (m[3] != wh) break;
        if (pl_n > n_lines) top_line = (int)((long)m[4] * (pl_n - n_lines) / 1000);
        update_slider();
        redraw_list();
        break;
    case AP_TERM:
        *quit = 1;
        break;
    }
}

/* ------------------------------------------------------------------ */
/* tache de fond : defilement du titre, titres de la liste             */
/* ------------------------------------------------------------------ */
static void marquee_step(void)
{
    char t[PL_DISP];
    long now;
    if (wh < 0) return;
    header_title(t);
    if (strcmp(t, marq_key)) {
        strcpy(marq_key, t);
        marq_off = 0;
        marq_next = now_ms() + 2000;
        return;
    }
    if ((int)strlen(t) <= cols) return;
    now = now_ms();
    if (now < marq_next) return;
    marq_off = (marq_off + 1) % ((int)strlen(t) + 3);
    marq_next = now + (marq_off == 0 ? 2000 : 300);
    redraw_rel(0, y_title, W, ch, draw_title);
}

/* titres et reperage des karaokes : en tache de fond, un fichier par tour */
static int titles_pending(void)
{
    int i;
    for (i = 0; i < pl_n; i++) if (!pl[i].tagged || !pl[i].kar) return 1;
    return 0;
}

static void titles_step(void)
{
    int i, idx = -1, k = 0, show = 0;
    for (i = top_line; i < top_line + n_lines && i < pl_n; i++)
        if (!pl[i].tagged || !pl[i].kar) { idx = i; break; }
    if (idx < 0)
        for (i = 0; i < pl_n; i++) if (!pl[i].tagged || !pl[i].kar) { idx = i; break; }
    if (idx < 0) return;
    if (!pl[idx].tagged && !pl[idx].disp[0]) {
        if (title_read(pl[idx].path, pl[idx].disp, PL_DISP, tag_art, sizeof(tag_art), &k) == 0) {
            join_artist(pl[idx].disp, tag_art);
            show = 1;
        }
    } else {
        char t[PL_DISP];
        title_read(pl[idx].path, t, PL_DISP, tag_art, sizeof(tag_art), &k);
    }
    pl[idx].tagged = 1;
    if (!pl[idx].kar) { pl[idx].kar = k ? (char)k : 2; if (pl[idx].kar == 1) show = 1; }
    if (show && idx >= top_line && idx < top_line + n_lines)
        redraw_rel(0, y_list + (idx - top_line) * h_line, W, h_line, draw_list);
}

/* ------------------------------------------------------------------ */
/* demarrage                                                           */
/* ------------------------------------------------------------------ */
#ifndef AMP_ACC
static void get_cwd(char *out)
{
    int d = Dgetdrv();
    out[0] = (char)('A' + d);
    out[1] = ':';
    Dgetpath(out + 2, 0);
    if (!out[2]) strcpy(out + 2, "\\");
}
#endif

static void write_log(void)
{
    if (dbg_on && dbg_buf) {
        char df[PL_PATH + 16];
        long fh;
        path_join(df, app_dir, "AMPLAY.LOG");
        fh = Fcreate(df, 0);
        if (fh >= 0) { Fwrite((short)fh, dbg_len, dbg_buf); Fclose((short)fh); }
    }
}

/* premier lancement sur cette machine : quel synthetiseur ? */
static void first_run_wizard(void)
{
    char s[200];
    int r;
    if (!first_run) return;
    first_run = 0;
    if (auto_quit_ms) return;                   /* essai automatique : pas de question */
    sprintf(s, tr(A_FIRSTRUN_FMT), mach_name);
    r = alert(1, s);
    synth = (r == 1) ? SY_MT32 : (r == 2) ? SY_PI : SY_GM;
    save_settings();
}

static int event_step(long timer)
{
    short m[8], mx, my, mb, ks, key, clicks, ev;
    int quit = 0;
    int mask = MU_MESAG | MU_TIMER;
    int tagging = titles_pending();
    if (wh >= 0) mask |= MU_BUTTON | MU_KEYBD;
    if (tagging && timer > 20L) timer = 20L;
    if (vu_wh >= 0 && timer > 33L) timer = 33L;
    if (ps == PS_PLAY && timer > 50L) timer = 50L;  /* enchainement, paroles */
    if (wh >= 0 && timer > 100L) timer = 100L;
    if (kwh >= 0) timer = kara_anim ? 0L : 20L;   /* karaoke : image toutes les 20 ms */
    ev = evnt_multi(mask, 258, 3, 0,
                    0, 0, 0, 0, 0,
                    0, 0, 0, 0, 0,
                    m, timer,
                    &mx, &my, &mb, &ks, &key, &clicks);
    if (ev & MU_MESAG) {
#ifdef AMP_ACC
        if (m[0] == AC_OPEN) {
            if (wh >= 0) wind_set(wh, WF_TOP, 0, 0, 0, 0);
            else {
                if (open_window() == 0 && vu_want) vu_open();
                if (acc_first_open) {
                    acc_first_open = 0;
                    event_step(10L);            /* dessiner la fenetre avant la question */
                    first_run_wizard();
                    if (wh >= 0 && pl_n > 0 && ps == PS_STOP) act_play();
                }
            }
            return 0;
        }
        if (m[0] == AC_CLOSE) {
            wh = -1;                            /* l'AES a deja ferme nos fenetres */
            vu_wh = -1;
            if (kwh >= 0) { kara_palette(0); kwh = -1; graf_mouse(M_ON, 0); }
            save_settings();
            return 0;
        }
        if (m[0] == WM_CLOSED && m[3] == wh) {
            vu_close();
            close_main_window();
            save_settings();
            write_log();
            return 0;
        }
        if (m[0] == AP_TERM) {                  /* arret du systeme ou changement de resolution :
                                                   l'accessoire va disparaitre, rendre les interruptions */
            stop_all();
            save_settings();
            return 0;
        }
#endif
        on_message(m, &quit);
    }
    if ((ev & MU_BUTTON) && kwh >= 0 && (mb & 1)) {   /* clic en plein ecran : retour */
        wait_release();
        kara_close();
        ev &= ~MU_BUTTON;
    }
    if ((ev & MU_KEYBD) && kwh >= 0) {
        if (kara_key(key)) kara_close();
        ev &= ~MU_KEYBD;
    }
    if ((ev & MU_BUTTON) && wh >= 0 && (mb & 1)) {
        short top, d, w = wind_find(mx, my);
        wind_get(wh, WF_TOP, &top, &d, &d, &d);
        if (w == wh && top == wh) on_click(mx, my, clicks);
        else if (w == vu_wh && vu_wh >= 0) {
            wait_release();
            if (vu_mode != VM_INSTR && my - vwork_y < nv_hdr)        /* ligne du haut : canal */
                nv_next_chan(mx - vwork_x < pad + 3 * cw ? -1 : 1);
            else vu_next_mode();
        }
    }
    if ((ev & MU_KEYBD) && wh >= 0) {
        if (on_key(key, ks)) {
#ifdef AMP_ACC
            vu_close();
            close_main_window();
            save_settings();
#else
            quit = 1;
#endif
        }
    }
    tick();
    if (kwh >= 0) kara_step();                  /* plein ecran : le reste est cache */
    else {
        vu_step();
        marquee_step();
        if (tagging) titles_step();
        if (kara_test == 1 && kara_ok && ps == PS_PLAY && song_ok) { kara_test = 2; kara_open(); }   /* essai automatique */
    }
    if (quit) g_quit = 1;
    if ((ev & MU_TIMER) && wh >= 0 && kwh < 0) {
        static u32 last_shown = 0xffffffffUL;
        static int last_paused = -1;
        u32 e = elapsed_ms() / 1000;
        if (e != last_shown || paused() != last_paused || status_msg[0]) {
            last_shown = e; last_paused = paused();
            redraw_status();
        }
    }
    return quit;
}

#ifndef AMP_ACC
/* fin du programme, meme en cas de plantage : rendre le Timer A et les vecteurs */
static long old_term;
static void term_entry(void) { player_kill_sv(); }
#endif

int main(int argc, char **argv)
{
    short work_in[11] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, work_out[57];
    char f[PL_PATH + 16];

    app_id = appl_init();
    if (app_id < 0) return 1;
    vh = graf_handle(&cw, &ch, &bw, &bh_);
    v_opnvwk(work_in, &vh, work_out);
    if (!vh) { appl_exit(); return 1; }
    scr_w = work_out[0] + 1; scr_h = work_out[1] + 1;
    ncolors = work_out[13];
    scr_rect.g_x = 0; scr_rect.g_y = 0; scr_rect.g_w = scr_w; scr_rect.g_h = scr_h;
    {
        short d1, d2;
        vst_alignment(vh, 0, 5, &d1, &d2);
    }

    /* AES 4 et plus (MultiTOS, MagiC, TOS 4) : nous comprenons AP_TERM (arret, changement de resolution) */
    if (aes_global[0] >= 0x0400) shel_write(9, 1, 0, 0L, 0L);

    machine_ident();
#ifdef AMP_ACC
    /* accessoire : reglages a la racine du disque de demarrage */
    app_dir[0] = (char)('A' + sv_boot);
    app_dir[1] = ':';
    app_dir[2] = '\\';
    app_dir[3] = 0;
#else
    graf_mouse(ARROW, 0);
    get_cwd(app_dir);
    {
        char cmd[PL_PATH + 16], tail[130];
        cmd[0] = 0;
        shel_read(cmd, tail);
        if (cmd[0] && cmd[1] == ':' && strlen(cmd) < PL_PATH) {
            char *b = (char *)pl_basename(cmd);
            *b = 0;
            if (b > cmd + 3 && b[-1] == '\\') b[-1] = 0;
            strcpy(app_dir, cmd);
        }
    }
#endif
    load_settings();
    if (!lang_want[0]) strcpy(lang_want, tos_lang(sv_lang));    /* premier lancement */
    if (lang_scan(app_dir) == 0) (void)form_alert(1, "[3][AMPLANG\\*.TXT ?][ OK ]");
    else if (lang_load(lang_want) && lang_load("EN")) (void)lang_next();
    {
        char df[PL_PATH + 16];
        long fh;
        path_join(df, app_dir, "AMPLAY.DBG");
        fh = Fopen(df, 0);
        if (fh >= 0) { Fclose((short)fh); dbg_on = 1; }
        path_join(df, app_dir, "AMPNOBLT.FLG");
        fh = Fopen(df, 0);
        if (fh >= 0) { Fclose((short)fh); kara_noblt = 1; }
        path_join(df, app_dir, "AMPKARA.FLG");      /* essai : plein ecran karaoke automatique */
        fh = Fopen(df, 0);
        if (fh >= 0) { Fclose((short)fh); kara_test = 1; }
        path_join(df, app_dir, "AMPTEST.FLG");
        fh = Fopen(df, 0);
        if (fh >= 0) {
            char b[16];
            long n = Fread((short)fh, 15, b);
            Fclose((short)fh);
            dbg_on = 1;
            if (n > 5 && !strncmp(b, "AUTO=", 5)) { b[n] = 0; auto_quit_ms = atol(b + 5) * 1000L; }
        }
        if (dbg_on) dbg_buf = malloc(DBG_MAX);
        dbg("machine %s id %s mch=%08lx cpu=%lu couleurs=%d ecran %dx%d", mach_name, mach_id,
            (unsigned long)ck_mch, (unsigned long)ck_cpu, ncolors, scr_w, scr_h);
    }

    /* toute la memoire est reservee ici : un accessoire ne doit plus rien allouer ensuite */
    if (pl_init()) { alert(1, tr(A_NOMEM)); goto out_vdi; }
#ifdef AMP_ACC
    {
        long kb = acc_mem_kb;
        while (kb >= 32 && mem_pool((unsigned long)kb * 1024UL)) kb /= 2;
        if (kb < 32) { alert(1, tr(A_NOMEM)); goto out_vdi; }
        dbg("reserve accessoire %ld Ko", kb);
    }
#endif
    path_join(list_name, app_dir, mach_id);
    strcat(list_name, ".M3U");
    pl_load_m3u(list_name);
    synth_set_dir(app_dir);
    if (shuffle) pl_shuffle_build(-1);
    player_volume(volume * 100 / VOL_MAX);
    layout();
    vu_layout();

    /* notes qui defilent : un tampon 1 bit par couleur, reserve ici (pas d'allocation plus tard) */
    {
        static const short c16[NV_LMAX] = { 1, 2, 3, 4, 7, 10 };   /* noir, rouge, vert, bleu, magenta, rouge fonce */
        long need;
        int i;
        if (sv_tos >= 0x0102) {                 /* Blitmode n'existe pas sous TOS 1.00 */
            long b = Blitmode(-1);
            has_blitter = (b >= 0 && b < 4 && (b & 2)) ? 1 : 0;
        }
        {
            short wo[57];
            long la;
            vq_extnd(vh, 1, wo);
            scr_planes = wo[4];
            __asm__ volatile (".dc.w 0xa000\n\tmove.l %%a0,%0" : "=d"(la) : : "d0", "d1", "d2", "a0", "a1", "a2", "cc", "memory");
            scr_bpl = *(short *)(la - 2);           /* BYTES_LIN (Line-A) */
            scr_std = (scr_planes == 1 || scr_planes == 2 || scr_planes == 4 || scr_planes == 8 || scr_planes == 16)
                      && (long)scr_bpl == (long)scr_w * scr_planes / 8 && *(short *)la == scr_planes
                      && Logbase() == Physbase();
            /* plans entrelaces standard (ST, STE, TT, Falcon hors mode 16 bits) ; pas de carte graphique */
            fast_ok = fast_want && (scr_planes == 1 || scr_planes == 2 || scr_planes == 4 || scr_planes == 8)
                      && (long)scr_bpl == (long)scr_w * scr_planes / 8 && *(short *)la == scr_planes;
            dbg("ecran : %d plans, %d octets par ligne, ecriture directe %d", scr_planes, scr_bpl, fast_ok);
        }
        /* image : plans de l'ecran (1, 2, 4, 8) ; au-dela (mode 16 bits) : noir et blanc */
        nv_planes = (scr_planes == 1 || scr_planes == 2 || scr_planes == 4 || scr_planes == 8) ? scr_planes : 1;
        if (nv_planes == 1) fast_ok = fast_ok && scr_planes == 1;
        nv_layers = nv_planes == 1 ? 1 : ncolors >= 16 ? NV_LMAX - 1 : 3;
        for (i = 0; i < nv_layers; i++) nv_col[i] = ncolors >= 16 ? c16[i] : (short)(i + 1);
        need = notes_need(vu_W, vu_H, nv_planes);
        nv_mem = (unsigned short *)Malloc(need + 8);     /* + un mot de garde de chaque cote */
        if ((long)nv_mem <= 0) nv_mem = 0;
        else { memset(nv_mem, 0, need + 8); nv_mem += 2; }
        if (nv_mem && nv_planes > 1) {
            long cs = (long)NVC_W * 2 * vu_H * nv_planes;
            nvc_std = (unsigned short *)Malloc(2 * cs);
            if ((long)nvc_std <= 0) nvc_std = 0;
            else nvc_dev = nvc_std + cs / 2;
            need += 2 * cs;
        }
        dbg("notes : %d couleur(s), %d plan(s), %ld octets, blitter %d", nv_layers, nv_planes, need, has_blitter);
    }
    {
        short dx, dy, dw, dh;
        wind_get(0, WF_WORKXYWH, &dx, &dy, &dw, &dh);
        kara_ok = kara_init(vh, scr_w, scr_h, dw, work_out[3], work_out[4], ncolors, scr_planes, kara_blit()) == 0;
        dbg("karaoke %d (pixels %dx%d microns, %d plans)", kara_ok, work_out[3], work_out[4], scr_planes);
    }

#ifdef AMP_ACC
    (void)argc; (void)argv; (void)f;
    menu_id = menu_register(app_id, "  Midi Player");
    {
        long t_start = 0;
        int auto_state = auto_quit_ms ? 1 : 0;
        for (;;) {                                  /* un accessoire ne se termine jamais */
            event_step(200L);
            if (auto_state == 1) {
                if (!t_start) t_start = now_ms();
                if (now_ms() - t_start > 6000) {    /* laisser le bureau demarrer */
                    acc_first_open = 0;
                    if (open_window() == 0 && vu_want) vu_open();
                    act_play();
                    auto_quit_ms += now_ms();
                    auto_state = 2;
                }
            } else if (auto_state == 2 && now_ms() > auto_quit_ms) {
                { extern long k_tscroll, k_nscroll; dbg("KARA copies %ld en %ld ms", k_nscroll, k_tscroll * 5); } dbg("KARA images %ld (%ld ms), glissement %ld (%ld ms), max %ld ms", ks_frames, ks_tsum, ks_anim, ks_tanim, ks_tmax); dbg("AUTO-FIN notes %ld images %ld ms (calcul %ld, images avec colonnes %ld, images completes %ld ms)", nv_frames, nv_tsum, nv_tstep, nv_fdn, nv_tfull);
                act_stop();
                vu_close();
                close_main_window();
                save_settings();
                write_log();
                auto_state = 3;
            }
        }
    }
#else
    old_term = (long)Setexc(0x102, (void (*)(void))term_entry);
    if (open_window()) { alert(1, tr(A_NOWIN)); goto out_term; }
    if (vu_want) vu_open();
    event_step(10L);                            /* dessiner les fenetres avant la question */
    first_run_wizard();

    /* fichier passe en parametre (double-clic sur un .MID avec l'application installee) */
    if (argc > 1 && argv[1][0]) {
        char full[PL_PATH + 16];
        int i, idx = -1;
        if (argv[1][1] == ':') strcpy(full, argv[1]);
        else { get_cwd(full); path_join(full, full, argv[1]); }
        if (strlen(full) < PL_PATH) {
            pl_add(full);
            for (i = 0; i < pl_n; i++) if (!strcmp(pl[i].path, full)) { idx = i; break; }
            if (idx >= 0) { update_slider(); start_fresh(idx); }
        }
    }

    if (auto_quit_ms) auto_quit_ms += now_ms();
    if (ps == PS_STOP && pl_n > 0) act_play();      /* liste chargee : lancer le premier morceau */

    while (!g_quit) {
        if (auto_quit_ms && now_ms() > auto_quit_ms) { { extern long k_tscroll, k_nscroll; dbg("KARA copies %ld en %ld ms", k_nscroll, k_tscroll * 5); } dbg("KARA images %ld (%ld ms), glissement %ld (%ld ms), max %ld ms", ks_frames, ks_tsum, ks_anim, ks_tanim, ks_tmax); dbg("AUTO-FIN notes %ld images %ld ms (calcul %ld, images avec colonnes %ld, images completes %ld ms)", nv_frames, nv_tsum, nv_tstep, nv_fdn, nv_tfull); g_quit = 1; }
        if (event_step(200L)) g_quit = 1;
    }

    stop_all();
    save_settings();
    write_log();
    vu_close();
    close_main_window();
out_term:
    (void)Setexc(0x102, (void (*)(void))old_term);
    (void)f;
#endif
out_vdi:
    v_clsvwk(vh);
    appl_exit();
    return 0;
}
