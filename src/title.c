/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - titre d'un fichier MIDI pour la liste de lecture
 *
 * Lit seulement le debut du fichier (4 Ko) : nom de la premiere piste (meta 03)
 * ou titre karaoke (@T dans un evenement texte). Texte en Latin-1 converti
 * dans le jeu de caracteres Atari.
 */
#include <string.h>
#include <mint/osbind.h>
#include "title.h"
#include "charset.h"

static unsigned char tbuf[4096];        /* tampon statique : rien a reserver (accessoire) */

static unsigned long be32(const unsigned char *p)
{
    return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) | ((unsigned long)p[2] << 8) | p[3];
}

static const unsigned char *vlq(const unsigned char *p, const unsigned char *e, unsigned long *v)
{
    unsigned long r = 0;
    int i;
    for (i = 0; i < 4 && p < e; i++) {
        unsigned char c = *p++;
        r = (r << 7) | (c & 0x7F);
        if (!(c & 0x80)) { *v = r; return p; }
    }
    return 0;
}

/* nom generique sans interet ("Track 1", "Untitled"...) */
static int useless(const char *s)
{
    static const char *bad[] = { "track", "untitled", "sequence", "piste", "copyright", "(c)", 0 };
    char low[24];
    int i;
    for (i = 0; s[i] && i < 23; i++) low[i] = (char)((s[i] >= 'A' && s[i] <= 'Z') ? s[i] + 32 : s[i]);
    low[i] = 0;
    if (!low[0]) return 1;
    for (i = 0; bad[i]; i++) if (!strncmp(low, bad[i], strlen(bad[i]))) return 1;
    return 0;
}

static unsigned long le32(const unsigned char *p)
{
    return ((unsigned long)p[3] << 24) | ((unsigned long)p[2] << 16) | ((unsigned long)p[1] << 8) | p[0];
}

/* .RMI : bloc "LIST" "INFO" (souvent a la fin du fichier) : INAM titre, IART artiste ;
 * renvoie la position et la taille du bloc "data" (le fichier MIDI) */
static void rmi_info(short fh, char *title, int tmax, char *artist, int amax, long *dpos, long *dlen)
{
    unsigned char h[12];
    long pos = 12, size = Fseek(0L, fh, 2);
    int guard = 0;
    *dpos = 0; *dlen = size;
    while (pos + 8 <= size && guard++ < 32) {
        unsigned long cl;
        Fseek(pos, fh, 0);
        if (Fread(fh, 12, h) < 8) break;
        cl = le32(h + 4);
        if (!memcmp(h, "data", 4) && !*dpos) { *dpos = pos + 8; *dlen = (long)cl; }
        else if (!memcmp(h, "LIST", 4) && cl >= 4 && !memcmp(h + 8, "INFO", 4)) {
            long n = (cl - 4 > sizeof(tbuf)) ? (long)sizeof(tbuf) : (long)(cl - 4), q = 0;
            n = Fread(fh, n, tbuf);
            while (q + 8 <= n) {
                unsigned long sl = le32(tbuf + q + 4);
                if (sl > (unsigned long)(n - q - 8)) sl = (unsigned long)(n - q - 8);
                if (!memcmp(tbuf + q, "INAM", 4) && sl > 1) latin1_to_atari_n(tbuf + q + 8, (long)sl, title, tmax);
                else if (!memcmp(tbuf + q, "IART", 4) && sl > 1) latin1_to_atari_n(tbuf + q + 8, (long)sl, artist, amax);
                q += 8 + (long)sl + (long)(sl & 1);
            }
        }
        pos += 8 + (long)cl + (long)(cl & 1);
    }
}

/* paroles : on lit le debut (1 Ko) de chaque piste et on compte les paroles (FF 05),
 * les lignes karaoke (texte commencant par / ou \\) et l'en-tete @KMIDI */
static int lyr_probe(short fh, long pos, long end)
{
    int trk, n5 = 0, n1 = 0;
    for (trk = 0; trk < 24 && pos + 8 <= end; trk++) {
        unsigned long l, v;
        long n;
        const unsigned char *p, *e;
        unsigned char rs = 0;
        Fseek(pos, fh, 0);
        if (Fread(fh, 8, tbuf) != 8 || memcmp(tbuf, "MTrk", 4)) break;
        l = be32(tbuf + 4);
        n = l > 1024UL ? 1024L : (long)l;
        n = Fread(fh, n, tbuf);
        if (n <= 0) break;
        p = tbuf; e = tbuf + n;
        while (p < e) {
            unsigned char st;
            if (!(p = vlq(p, e, &v)) || p >= e) break;
            st = *p;
            if (st & 0x80) p++; else if (rs) st = rs; else break;
            if (st == 0xFF) {
                unsigned char t;
                if (p >= e) break;
                t = *p++;
                if (!(p = vlq(p, e, &v)) || v > (unsigned long)(e - p)) break;
                if (t == 0x05 && v) n5++;
                else if (t == 0x01 && v >= 6 && !memcmp(p, "@KMIDI", 6)) return 1;
                else if (t == 0x01 && v && (p[0] == '/' || p[0] == '\\')) n1++;
                else if (t == 0x2F) break;
                p += v;
            } else if (st == 0xF0 || st == 0xF7) {
                if (!(p = vlq(p, e, &v)) || v > (unsigned long)(e - p)) break;
                p += v;
                rs = 0;
            } else if (st >= 0x80 && st < 0xF0) {
                rs = st;
                p += ((st & 0xF0) == 0xC0 || (st & 0xF0) == 0xD0) ? 1 : 2;
            } else break;
            if (n5 >= 3 || n1 >= 3) return 1;
        }
        pos += 8 + (long)l;
    }
    return 2;
}

/* titre (et artiste) : karaoke @T (1re ligne titre, 2e artiste), sinon nom de la premiere
 * piste ; .RMI : bloc INFO. Toutes les pistes contenues dans les 4 premiers Ko sont lues. */
int title_read(const char *path, char *out, int max, char *artist, int amax, int *karo)
{
    long fh, n, dpos = 0, dlen = 0, mthd = -1, mlen = 0;
    const unsigned char *p, *e, *te;
    unsigned long l, i;
    char name[64], rt[64];
    int kar = 0, ntt = 0, trk;

    out[0] = 0; artist[0] = 0; rt[0] = 0;
    *karo = 0;
    fh = Fopen(path, 0);
    if (fh < 0) return -1;
    n = Fread((short)fh, 12, tbuf);
    if (n == 12 && !memcmp(tbuf, "RIFF", 4) && !memcmp(tbuf + 8, "RMID", 4))
        rmi_info((short)fh, rt, sizeof(rt), artist, amax, &dpos, &dlen);
    else dlen = Fseek(0L, (short)fh, 2);
    Fseek(dpos, (short)fh, 0);
    n = Fread((short)fh, sizeof(tbuf), tbuf);
    if (n < 22) goto done;
    p = tbuf; e = tbuf + n;
    for (i = 0; i + 4 < (unsigned long)n && i < 256 && memcmp(tbuf + i, "MThd", 4); i++) ;
    p = tbuf + i;
    if (p + 22 > e || memcmp(p, "MThd", 4)) goto done;
    l = be32(p + 4);
    if (l > (unsigned long)(e - p) - 16) goto done;     /* en-tete corrompu */
    mthd = dpos + (long)(p - tbuf);
    mlen = (long)l;
    p += 8 + l;
    name[0] = 0;
    for (trk = 0; trk < 16 && p + 8 <= e && !memcmp(p, "MTrk", 4); trk++) {
        unsigned char rs = 0;
        const unsigned char *next;
        l = be32(p + 4);
        p += 8;
        te = (l < (unsigned long)(e - p)) ? p + l : e;
        next = te;
        while (p < te) {
            unsigned char st;
            if (!(p = vlq(p, te, &l))) break;
            if (p >= te) break;
            st = *p;
            if (st & 0x80) p++; else st = rs;
            if (st == 0xFF) {
                unsigned char t;
                if (p >= te) break;
                t = *p++;
                if (!(p = vlq(p, te, &l)) || p + l > te) break;
                if (t == 0x03 && trk == 0 && !name[0] && l) {
                    latin1_to_atari_n(p, (long)l, name, sizeof(name));
                } else if (t == 0x01 && l >= 6 && !memcmp(p, "@KMIDI", 6)) {
                    kar = 1;
                } else if (t == 0x01 && kar && l > 2 && p[0] == '@' && p[1] == 'T') {
                    if (ntt == 0) { latin1_to_atari_n(p + 2, (long)l - 2, out, max); if (!useless(out)) ntt = 1; else out[0] = 0; }
                    else if (ntt == 1) { latin1_to_atari_n(p + 2, (long)l - 2, artist, amax); if (artist[0]) ntt = 2; }
                } else if (t == 0x2F) break;
                p += l;
            } else if (st == 0xF0 || st == 0xF7) {
                if (!(p = vlq(p, te, &l)) || p + l > te) break;
                p += l;
            } else if (st >= 0x80 && st < 0xF0) {
                rs = st;
                p += ((st & 0xF0) == 0xC0 || (st & 0xF0) == 0xD0) ? 1 : 2;
                if ((st & 0xF0) == 0x90 && (ntt == 2 || (!kar && trk > 0))) break;   /* notes : plus de texte d'en-tete */
            } else break;
        }
        if (ntt == 2) break;
        p = next;
    }
done:
    if (mthd >= 0) *karo = kar ? 1 : lyr_probe((short)fh, mthd + 8 + mlen, dpos + dlen);
    Fclose((short)fh);
    if (!out[0] && rt[0]) { strncpy(out, rt, max - 1); out[max - 1] = 0; }
    if (!out[0] && name[0] && !useless(name)) { strncpy(out, name, max - 1); out[max - 1] = 0; }
    if (useless(artist)) artist[0] = 0;
    return out[0] ? 0 : -1;
}
