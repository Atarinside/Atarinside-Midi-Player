/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - conversion Unicode / Latin-1 / UTF-8 -> jeu de caracteres Atari ST */
#include "charset.h"

/* Latin-1 0xA0..0xFF -> Atari ; 0 = pas d'equivalent (remplace par une lettre de base ci-dessous) */
static const unsigned char l1[96] = {
    /* A0 */ ' ',  0xad, 0x9b, 0x9c, '?',  0x9d, '|',  0xdd, 0xb9, 0xbd, 0xa6, 0xae, 0xaa, '-',  0xbe, '-',
    /* B0 */ 0xf8, 0xf1, 0xfd, 0xfe, 0xba, 0xe6, 0xbc, 0xfa, ',',  '1',  0xa7, 0xaf, 0xac, 0xab, '?',  0xa8,
    /* C0 */ 0xb6, 'A',  'A',  0xb7, 0x8e, 0x8f, 0x92, 0x80, 'E',  0x90, 'E',  'E',  'I',  'I',  'I',  'I',
    /* D0 */ 'D',  0xa5, 'O',  'O',  'O',  0xb8, 0x99, 'x',  0xb2, 'U',  'U',  'U',  0x9a, 'Y',  'T',  0x9e,
    /* E0 */ 0x85, 0xa0, 0x83, 0xb0, 0x84, 0x86, 0x91, 0x87, 0x8a, 0x82, 0x88, 0x89, 0x8d, 0xa1, 0x8c, 0x8b,
    /* F0 */ 'd',  0xa4, 0x95, 0xa2, 0x93, 0xb1, 0x94, 0xf6, 0xb3, 0x97, 0xa3, 0x96, 0x81, 'y',  't',  0x98
};

int uni_to_atari(unsigned long cp)
{
    if (cp < 0x20) return ' ';
    if (cp < 0x7f) return (int)cp;
    if (cp >= 0xa0 && cp <= 0xff) return l1[cp - 0xa0];
    switch (cp) {
    case 0x152: return 0xb5;            /* OE */
    case 0x153: return 0xb4;            /* oe */
    case 0x2018: case 0x2019: case 0x201a: case 0x2032: return '\'';
    case 0x201c: case 0x201d: case 0x201e: case 0x2033: return '"';
    case 0x2013: case 0x2014: case 0x2212: return '-';
    case 0x2026: return '.';
    case 0x20ac: return 'E';            /* euro */
    }
    return '?';
}

/* decode une chaine UTF-8 (src, len octets ou jusqu'au 0) vers dst (max dmax-1 caracteres) */
void utf8_to_atari_n(const unsigned char *src, long len, char *dst, int dmax)
{
    int o = 0;
    long i = 0;
    while (i < len && src[i] && o < dmax - 1) {
        unsigned long cp;
        unsigned char c = src[i];
        if (c < 0x80) { cp = c; i++; }
        else if ((c & 0xe0) == 0xc0 && i + 1 < len) { cp = ((unsigned long)(c & 0x1f) << 6) | (src[i + 1] & 0x3f); i += 2; }
        else if ((c & 0xf0) == 0xe0 && i + 2 < len) { cp = ((unsigned long)(c & 0x0f) << 12) | ((unsigned long)(src[i + 1] & 0x3f) << 6) | (src[i + 2] & 0x3f); i += 3; }
        else if ((c & 0xf8) == 0xf0 && i + 3 < len) { cp = 0xfffd; i += 4; }
        else { cp = 0xfffd; i++; }
        dst[o++] = (char)uni_to_atari(cp);
    }
    dst[o] = 0;
}

void utf8_to_atari(char *s)
{
    char tmp[256];
    utf8_to_atari_n((const unsigned char *)s, 255, tmp, sizeof(tmp));
    {
        int i;
        for (i = 0; tmp[i]; i++) s[i] = tmp[i];
        s[i] = 0;
    }
}

void latin1_to_atari_n(const unsigned char *src, long len, char *dst, int dmax)
{
    int o = 0;
    long i;
    for (i = 0; i < len && src[i] && o < dmax - 1; i++) dst[o++] = (char)uni_to_atari(src[i]);
    dst[o] = 0;
}

/* UTF-16 ; big = 1 pour gros-boutiste */
void utf16_to_atari_n(const unsigned char *src, long len, int big, char *dst, int dmax)
{
    int o = 0;
    long i;
    for (i = 0; i + 1 < len && o < dmax - 1; i += 2) {
        unsigned long cp = big ? ((unsigned long)src[i] << 8) | src[i + 1] : ((unsigned long)src[i + 1] << 8) | src[i];
        if (cp == 0) break;
        if (cp >= 0xd800 && cp <= 0xdfff) { if (cp < 0xdc00) { dst[o++] = '?'; i += 2; } continue; }
        dst[o++] = (char)uni_to_atari(cp);
    }
    dst[o] = 0;
}
