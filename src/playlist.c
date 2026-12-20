/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - liste de lecture (fichiers, dossiers, M3U) - repris de CEMPLAY */
#include <string.h>
#include <stdlib.h>
#include <mint/osbind.h>
#include "playlist.h"

pl_item_t *pl;
int        pl_n;
static char *pl_scratch;                   /* 24 Ko alloues au demarrage (accessoire : pas de malloc ensuite) */
#define SCRATCH 24576L
static short order[PL_MAX];

/* zone d'echange des recherches de fichiers (DTA) en memoire ST : sur TT, le programme
   est charge en TT-RAM, que le DMA du disque (ACSI) ne peut pas atteindre ; certains
   pilotes (CosmosEx) y ecrivent directement */
_DTA *pl_dta;

int pl_init(void)
{
    long d = (long)Mxalloc(sizeof(_DTA) + 16, 0);       /* 0 : memoire ST seulement */
    if (d == -32L) d = (long)Malloc(sizeof(_DTA) + 16); /* TOS 1.x : Mxalloc inconnu, tout est en ST */
    pl_dta = d > 0 ? (_DTA *)d : 0;
    pl = (pl_item_t *)malloc(sizeof(pl_item_t) * PL_MAX);
    pl_scratch = (char *)malloc(SCRATCH);
    pl_n = 0;
    return (pl && pl_scratch && pl_dta) ? 0 : -1;
}

const char *pl_basename(const char *path)
{
    const char *b = path, *p;
    for (p = path; *p; p++)
        if (*p == '\\' || *p == ':') b = p + 1;
    return b;
}

static int upc(int c) { return (c >= 'a' && c <= 'z') ? c - 32 : c; }

int pl_is_audio(const char *name)
{
    static const char *ext[] = { "MID", "KAR", "RMI", "SMF", 0 };
    const char *dot = 0, *p;
    char e[4];
    int i;
    for (p = name; *p; p++) if (*p == '.') dot = p;
    if (!dot) return 0;
    for (i = 0; i < 3 && dot[1 + i]; i++) e[i] = (char)upc(dot[1 + i]);
    e[i] = 0;
    for (i = 0; ext[i]; i++) if (strcmp(e, ext[i]) == 0) return 1;
    return 0;
}

static int same_path(const char *a, const char *b)
{
    while (*a && *b) { if (upc(*a) != upc(*b)) return 0; a++; b++; }
    return *a == *b;
}

int pl_add(const char *path)
{
    int i;
    if (!path || !path[0]) return -1;
    for (i = 0; i < pl_n; i++) if (same_path(pl[i].path, path)) return 1;
    if (pl_n >= PL_MAX) return -1;
    strncpy(pl[pl_n].path, path, PL_PATH - 1);
    pl[pl_n].path[PL_PATH - 1] = 0;
    pl[pl_n].disp[0] = 0;
    pl[pl_n].tagged = 0;
    {
        const char *e = strrchr(pl[pl_n].path, '.');     /* .KAR : karaoke d'office */
        pl[pl_n].kar = (e && (e[1] == 'K' || e[1] == 'k') && (e[2] == 'A' || e[2] == 'a') && (e[3] == 'R' || e[3] == 'r') && !e[4]) ? 1 : 0;
    }
    pl_n++;
    return 0;
}

void pl_remove(int i)
{
    if (i < 0 || i >= pl_n) return;
    memmove(&pl[i], &pl[i + 1], sizeof(pl_item_t) * (pl_n - i - 1));
    pl_n--;
}

void pl_clear(void) { pl_n = 0; }

static int cmp_names(const void *a, const void *b)
{
    return strcmp((const char *)a, (const char *)b);
}

int  pl_dir_err;                        /* compte rendu de la derniere lecture de dossier */
long pl_dir_code;                       /* code d'erreur du systeme */

static long hz_sv(void) { return *(volatile long *)0x4BAL; }

/* un dossier et ses sous-dossiers (8 niveaux au plus) ; noms lus dans le tampon a partir de buf,
   le niveau suivant se sert de la suite du tampon */
#define PLD_DEPTH 8
static int add_dir_rec(const char *dir, char (*buf)[14], int cap, int depth)
{
    char mask[PL_PATH + 8], last[14];
    int nf = 0, nd = 0, i, added = 0, same = 0;
    long r, seen = 0, t0;

    if (cap < 2) { if (pl_dir_err == PLD_OK) pl_dir_err = PLD_FULL; return 0; }
    strcpy(mask, dir);
    i = (int)strlen(mask);
    if (i && mask[i - 1] != '\\') strcat(mask, "\\");
    strcat(mask, "*.*");
    Fsetdta(pl_dta);
    last[0] = 0;
    t0 = Supexec(hz_sv);
    r = Fsfirst(mask, 0x10);                    /* fichiers et dossiers */
    if (r != 0 && r != -33L && r != -49L && pl_dir_err == PLD_OK) { pl_dir_err = PLD_READ; pl_dir_code = r; }   /* -33, -49 : vide */
    while (r == 0) {
        const char *nm = pl_dta->dta_name;
        /* garde-fous : nom qui revient en boucle, trop d'entrees, lecture interminable (20 s) */
        if (!strcmp(last, nm)) { if (++same > 3) { pl_dir_err = PLD_LOOP; break; } }
        else same = 0;
        strncpy(last, nm, 13); last[13] = 0;
        if (++seen > 5000L || Supexec(hz_sv) - t0 > 4000L) { pl_dir_err = PLD_LOOP; break; }
        if (pl_dta->dta_attribute & 0x10) {     /* sous-dossier : rang par la fin du tampon */
            if (nm[0] != '.' && depth < PLD_DEPTH && nf + nd < cap) {
                nd++;
                strncpy(buf[cap - nd], nm, 13); buf[cap - nd][13] = 0;
            }
        } else if (pl_is_audio(nm) && nf < PL_MAX - pl_n && nf + nd < cap) {
            strncpy(buf[nf], nm, 13); buf[nf][13] = 0;
            nf++;
        }
        r = Fsnext();
    }
    if (r != 0 && r != -33L && r != -49L && pl_dir_err == PLD_OK) { pl_dir_err = PLD_READ; pl_dir_code = r; }   /* erreur en cours de lecture */
    qsort(buf, nf, 14, cmp_names);
    for (i = 0; i < nf; i++) {
        char full[PL_PATH + 16];
        strcpy(full, dir);
        if (full[0] && full[strlen(full) - 1] != '\\') strcat(full, "\\");
        strcat(full, buf[i]);
        if (strlen(full) < PL_PATH && pl_add(full) == 0) added++;
        else if (pl_n >= PL_MAX && pl_dir_err == PLD_OK) pl_dir_err = PLD_FULL;
    }
    if (nd) {                                   /* sous-dossiers, dans l'ordre, apres les fichiers */
        char (*dirs)[14] = buf + cap - nd;
        qsort(dirs, nd, 14, cmp_names);
        for (i = 0; i < nd && pl_n < PL_MAX && pl_dir_err != PLD_LOOP; i++) {
            char sub[PL_PATH + 16];
            strcpy(sub, dir);
            if (sub[0] && sub[strlen(sub) - 1] != '\\') strcat(sub, "\\");
            strcat(sub, dirs[i]);
            if (strlen(sub) + 14 >= PL_PATH) continue;
            /* le niveau suivant prend le tampon libre entre les fichiers deja ajoutes et les dossiers restants */
            added += add_dir_rec(sub, buf, cap - (nd - i), depth + 1);
        }
        if (pl_n >= PL_MAX && i < nd && pl_dir_err == PLD_OK) pl_dir_err = PLD_FULL;
    }
    return added;
}

int pl_add_dir(const char *dir)
{
    _DTA *old = Fgetdta();
    int added;
    if (!pl_scratch) return 0;
    pl_dir_err = PLD_OK;
    pl_dir_code = 0;
    added = add_dir_rec(dir, (char (*)[14])pl_scratch, (int)(SCRATCH / 14), 0);
    Fsetdta(old);
    return added;
}

int pl_load_m3u(const char *file)
{
    long fh, len;
    char *buf, *p, *e;
    char base[PL_PATH];
    int added = 0;

    fh = Fopen(file, 0);
    if (fh < 0) return -1;
    buf = pl_scratch;
    if (!buf) { Fclose((short)fh); return -1; }
    len = Fread((short)fh, SCRATCH - 1, buf);
    Fclose((short)fh);
    if (len < 0) len = 0;
    buf[len] = 0;

    /* dossier du fichier M3U pour les chemins relatifs */
    strncpy(base, file, PL_PATH - 1); base[PL_PATH - 1] = 0;
    p = (char *)pl_basename(base); *p = 0;

    p = buf;
    {
    char extinf[PL_DISP];
    extinf[0] = 0;
    while (*p) {
        e = p;
        while (*e && *e != '\r' && *e != '\n') e++;
        if (*e) *e++ = 0;
        while (*p == ' ' || *p == '\t') p++;
        if (!strncmp(p, "#EXTINF:", 8)) {            /* #EXTINF:duree,Artiste - Titre */
            char *c = strchr(p, ',');
            if (c) { strncpy(extinf, c + 1, PL_DISP - 1); extinf[PL_DISP - 1] = 0; }
        }
        if (*p && *p != '#') {
            char full[PL_PATH * 2];
            char *q;
            for (q = p; *q; q++) if (*q == '/') *q = '\\';
            if (p[1] == ':' || p[0] == '\\') {
                if (p[0] == '\\') { full[0] = base[0]; full[1] = ':'; strcpy(full + 2, p); }
                else strcpy(full, p);
            } else {
                strcpy(full, base);
                strcat(full, p);
            }
            if (strlen(full) < PL_PATH && pl_add(full) == 0) {
                added++;
                if (extinf[0]) {
                    strcpy(pl[pl_n - 1].disp, extinf);
                    pl[pl_n - 1].tagged = 1;
                }
            }
            extinf[0] = 0;
        }
        p = e;
    }
    }
    return added;
}

int pl_save_m3u(const char *file)
{
    long fh;
    int i;
    fh = Fcreate(file, 0);
    if (fh < 0) return -1;
    Fwrite((short)fh, 9, "#EXTM3U\r\n");
    for (i = 0; i < pl_n; i++) {
        if (pl[i].disp[0]) {                        /* titre memorise : affichage immediat au chargement */
            Fwrite((short)fh, 11, "#EXTINF:-1,");
            Fwrite((short)fh, strlen(pl[i].disp), pl[i].disp);
            Fwrite((short)fh, 2, "\r\n");
        }
        Fwrite((short)fh, strlen(pl[i].path), pl[i].path);
        Fwrite((short)fh, 2, "\r\n");
    }
    Fclose((short)fh);
    return 0;
}

/* ------------------------------------------------------------------ */
static unsigned long rnd_state = 12345;

static int rnd(int n)
{
    rnd_state = rnd_state * 1103515245UL + 12345UL;
    return (int)((rnd_state >> 16) % (unsigned long)n);
}

void pl_shuffle_build(int first)
{
    int i, j;
    short t;
    rnd_state ^= (unsigned long)Random() ^ (unsigned long)pl_n;   /* XBIOS Random */
    for (i = 0; i < pl_n; i++) order[i] = (short)i;
    for (i = pl_n - 1; i > 0; i--) {
        j = rnd(i + 1);
        t = order[i]; order[i] = order[j]; order[j] = t;
    }
    if (first >= 0 && first < pl_n) {                 /* la piste en cours devient la premiere */
        for (i = 0; i < pl_n; i++) if (order[i] == first) break;
        if (i < pl_n) { t = order[0]; order[0] = order[i]; order[i] = t; }
    }
}

int pl_shuffle_pos(int idx)
{
    int i;
    for (i = 0; i < pl_n; i++) if (order[i] == idx) return i;
    return -1;
}

int pl_shuffle_at(int pos)
{
    if (pos < 0 || pos >= pl_n) return -1;
    return order[pos];
}
