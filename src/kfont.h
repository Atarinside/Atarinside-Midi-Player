/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - polices bitmap du mode karaoke (Latin-1, 1 bit) */
#ifndef KFONT_H
#define KFONT_H

typedef struct {
    unsigned char h;                    /* hauteur des glyphes (lignes) */
    unsigned char asc;                  /* ligne de base */
    const unsigned short *off;          /* debut des donnees de chaque glyphe (codes 32..255) */
    const unsigned char *w;             /* largeur dessinee (0 : vide) */
    const unsigned char *adv;           /* avance */
    const unsigned char *bear;          /* decalage du dessin */
    const unsigned char *bits;          /* lignes, (w + 7) / 8 octets chacune */
} kfont_t;

extern const kfont_t kf_small, kf_big, kf_tiny;

#endif
