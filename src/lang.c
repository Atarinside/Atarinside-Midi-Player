/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - textes de l'interface, lus dans les fichiers de langue
 *
 * AMPLANG\XX.TXT a cote des reglages (XX = code de la langue, affiche sur le bouton).
 * Lignes CLE=texte ; # ou ; en debut de ligne = commentaire ; "texte" garde ses espaces.
 * Codage reconnu tout seul : UTF-8, Latin-1 ou jeu Atari (comme les paroles).
 * EN.TXT est charge d'abord : une cle absente de la langue choisie garde le texte anglais.
 * Un texte dont les %... ou les boutons d'alerte ne correspondent pas a l'anglais est refuse
 * (sinon sprintf ou form_alert planteraient).
 * Aucun texte d'interface dans le programme : sans fichier, les cles s'affichent telles quelles.
 */
#include <string.h>
#include <mint/osbind.h>
#include "lang.h"
#include "charset.h"

#define LBUF    24000                   /* textes convertis (anglais + langue choisie) */
#define FBUF    16384                   /* fichier lu */
#define NLANG   16
#define DIRMAX  140

static const char *const keys[S_COUNT] = {
    "S_LOADING", "S_PAUSED", "S_PLAYING", "S_STOPPED", "S_EMPTYLIST", "S_HINT1", "S_HINT2",
    "S_REP0", "S_REP1", "S_REP2", "S_SHUF", "B_L_ADDF", "B_L_ADDD", "B_L_DEL", "B_L_CLR",
    "B_L_LOAD", "B_L_SAVE", "A_CANTPLAY_FMT", "S_ERRNEXT", "FS_ADDFILE", "FS_ADDDIR", "S_FILES_FMT",
    "S_STOPFIRST", "A_CLEAR", "FS_OPEN", "A_CANTREAD", "S_TRACKS_FMT", "FS_SAVE", "S_DEFLIST",
    "A_CANTWRITE", "S_SAVED", "A_INFO_FMT", "A_NOMEM", "A_NOWIN", "A_TIMERA", "E_OPEN", "E_MEM",
    "E_READ", "E_FORMAT", "E_EMPTY", "E_TOOBIG", "S_INFO_FMT", "A_FIRSTRUN_FMT", "S_VU_TITLE",
    "S_TX_IRQ", "S_TX_POLL", "S_SYNTH_FMT", "S_ROLL_TITLE", "S_STAFF_TITLE", "S_NONOTES", "S_XL_ON",
    "S_XL_OFF", "S_XL_NA", "S_GM2MT", "S_ALLCH", "A_DIR_READ", "A_DIR_LOOP", "A_DIR_FULL",
    "S_K_HINT", "S_K_HINT2", "S_K_NOLYR", "S_K_STOP", "S_K_PAUSE", "S_K_NONE", "S_K_HINT3",
    "A_ABOUT_FMT", "A_CREDITS",
};

static char  lbuf[LBUF];
static long  lpos;
static const char *tab[L_COUNT];
static char  fbuf[FBUF + 1];
static char  ldir[DIRMAX];
static char  codes[NLANG][9];
static int   ncodes, cur = -1;
static const char *const no_alert = "[1][?][ OK ]";

const char *tr(int id)
{
    if (id < 0 || id >= L_COUNT) return "";
    if (tab[id]) return tab[id];
    if (id < S_COUNT) return keys[id][0] == 'A' ? no_alert : keys[id];   /* pas de fichier de langue */
    return "";
}

const char *lang_code(void) { return cur >= 0 ? codes[cur] : "--"; }

static int up(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }

int lang_scan(const char *dir)
{
    char pat[DIRMAX + 16];
    _DTA *old = Fgetdta(), dta;
    long r;
    int n = (int)strlen(dir);
    if (n > DIRMAX - 12) n = DIRMAX - 12;
    memcpy(ldir, dir, n);
    if (n && ldir[n - 1] != '\\') ldir[n++] = '\\';
    strcpy(ldir + n, "AMPLANG\\");
    strcpy(pat, ldir);
    strcat(pat, "*.TXT");
    ncodes = 0;
    Fsetdta(&dta);
    for (r = Fsfirst(pat, 0); r == 0 && ncodes < NLANG; r = Fsnext()) {
        char *d = codes[ncodes];
        const char *s = dta.dta_name;
        int i = 0, j, k;
        while (s[i] && s[i] != '.' && i < 8) { d[i] = (char)up(s[i]); i++; }
        d[i] = 0;
        if (!i) continue;
        for (j = 0; j < ncodes; j++) if (strcmp(codes[j], d) > 0) break;   /* tri alphabetique */
        if (j < ncodes) {
            char t[9];
            strcpy(t, d);
            for (k = ncodes; k > j; k--) strcpy(codes[k], codes[k - 1]);
            strcpy(codes[j], t);
        }
        ncodes++;
    }
    Fsetdta(old);
    return ncodes;
}

/* 2 = UTF-8, 1 = Latin-1, 0 = jeu Atari */
static int enc_of(const unsigned char *b, long n)
{
    long i, at = 0, la = 0, u8 = 0, bad = 0;
    if (n >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF) return 2;
    for (i = 0; i < n; i++) {
        unsigned char c = b[i];
        if (c < 0x80) continue;
        if ((c & 0xE0) == 0xC0 && i + 1 < n && (b[i + 1] & 0xC0) == 0x80) { u8++; i++; continue; }
        if ((c & 0xF0) == 0xE0 && i + 2 < n && (b[i + 1] & 0xC0) == 0x80 && (b[i + 2] & 0xC0) == 0x80) { u8++; i += 2; continue; }
        bad++;
        if (c < 0xC0) at++; else la++;      /* lettres accentuees : 0x80-0xBF Atari, 0xC0-0xFF Latin-1 */
    }
    if (u8 && !bad) return 2;
    return at > la ? 0 : 1;
}

/* suite des formats %... d'un texte */
static int fmt_sig(const char *s, char *sig, int max)
{
    int n = 0;
    while (*s) {
        if (*s++ != '%') continue;
        if (*s == '%') { s++; continue; }
        while (*s && strchr("-+ #0123456789.l", *s)) s++;
        if (!*s) break;
        if (n < max - 1) sig[n++] = *s;
        s++;
    }
    sig[n] = 0;
    return n;
}

static int nbuttons(const char *s)
{
    const char *b = strrchr(s, '[');
    int n = 1;
    if (!b) return 0;
    while (*++b) if (*b == '|') n++;
    return n;
}

/* le texte peut-il remplacer celui de reference ? */
static int compatible(int id, const char *v)
{
    char a[16], b[16];
    const char *ref = tab[id];
    if (id >= S_COUNT) return 1;
    if (keys[id][0] == 'A') {               /* alerte GEM : [n][texte][boutons] */
        if (v[0] != '[' || v[2] != ']' || v[3] != '[' || !strchr(v + 4, ']') || v[strlen(v) - 1] != ']') return 0;
        if (ref && nbuttons(v) != nbuttons(ref)) return 0;
    }
    fmt_sig(v, a, sizeof(a));
    if (ref) { fmt_sig(ref, b, sizeof(b)); return strcmp(a, b) == 0; }
    return 1;                               /* sans anglais : pas de reference */
}

static int key_id(const char *k, int n)
{
    int i;
    if (n == 5 && k[0] == 'G' && k[1] == 'M' && k[2] >= '0' && k[2] <= '9') {
        i = (k[2] - '0') * 100 + (k[3] - '0') * 10 + (k[4] - '0');
        return i >= 1 && i <= 128 ? L_GM + i - 1 : -1;
    }
    if (n == 4 && !memcmp(k, "KIT", 3) && k[3] >= '0' && k[3] <= '9') return L_KIT + k[3] - '0';
    if (n == 9 && !memcmp(k, "DRUM_MT32", 9)) return L_DRUM32;
    for (i = 0; i < S_COUNT; i++)
        if ((int)strlen(keys[i]) == n && !memcmp(keys[i], k, n)) return i;
    return -1;
}

/* lit AMPLANG\code.TXT ; check : verifier contre les textes deja charges (anglais) */
static int load_file(const char *code, int check)
{
    char path[DIRMAX + 16];
    long fh, n, i;
    int enc;
    strcpy(path, ldir);
    strcat(path, code);
    strcat(path, ".TXT");
    fh = Fopen(path, 0);
    if (fh < 0) return -1;
    n = Fread((short)fh, FBUF, fbuf);
    Fclose((short)fh);
    if (n <= 0) return -1;
    fbuf[n] = 0;
    enc = enc_of((const unsigned char *)fbuf, n);
    for (i = 0; i < n; ) {
        long s = i, e, ks, ke, vs, ve;
        int id;
        while (i < n && fbuf[i] != '\n' && fbuf[i] != '\r') i++;
        e = i;
        while (i < n && (fbuf[i] == '\n' || fbuf[i] == '\r')) i++;
        while (s < e && (fbuf[s] == ' ' || fbuf[s] == '\t')) s++;
        if (s >= e || fbuf[s] == '#' || fbuf[s] == ';') continue;
        if (enc == 2 && s == 0 && e - s >= 3 && (unsigned char)fbuf[0] == 0xEF) s += 3;   /* BOM */
        ks = s;
        while (s < e && fbuf[s] != '=') s++;
        if (s >= e) continue;
        ke = s;
        while (ke > ks && (fbuf[ke - 1] == ' ' || fbuf[ke - 1] == '\t')) ke--;
        vs = s + 1; ve = e;
        while (vs < ve && (fbuf[vs] == ' ' || fbuf[vs] == '\t')) vs++;
        while (ve > vs && (fbuf[ve - 1] == ' ' || fbuf[ve - 1] == '\t')) ve--;
        if (ve - vs >= 2 && fbuf[vs] == '"' && fbuf[ve - 1] == '"') { vs++; ve--; }
        id = key_id(fbuf + ks, (int)(ke - ks));
        if (id < 0) continue;
        {
            char *d = lbuf + lpos;
            int room = (int)(LBUF - lpos);
            if (room < 2) break;
            if (room > 255) room = 255;
            if (enc == 2) utf8_to_atari_n((const unsigned char *)fbuf + vs, ve - vs, d, room);
            else if (enc == 1) latin1_to_atari_n((const unsigned char *)fbuf + vs, ve - vs, d, room);
            else {
                long m = ve - vs;
                if (m > room - 1) m = room - 1;
                memcpy(d, fbuf + vs, m);
                d[m] = 0;
            }
            if (check && !compatible(id, d)) continue;
            if (!check && !compatible(id, d) && id < S_COUNT && keys[id][0] == 'A') continue;
            tab[id] = d;
            lpos += (long)strlen(d) + 1;
        }
    }
    return 0;
}

int lang_load(const char *code)
{
    char c[9];
    int i, r;
    for (i = 0; i < 8 && code[i]; i++) c[i] = (char)up(code[i]);
    c[i] = 0;
    for (i = 0; i < ncodes; i++) if (!strcmp(codes[i], c)) break;
    if (i >= ncodes) return -1;
    memset(tab, 0, sizeof(tab));
    lpos = 0;
    r = load_file("EN", 0);
    if (strcmp(c, "EN")) r = load_file(c, r == 0);
    if (r) return -1;
    cur = i;
    return 0;
}

int lang_next(void)
{
    int i;
    for (i = 1; i <= ncodes; i++) {
        int k = (cur + i) % ncodes;
        if (lang_load(codes[k]) == 0) return 0;
    }
    return -1;
}
