/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - mode karaoke plein ecran
 *
 * Les paroles du morceau (evenements texte des .KAR, ou paroles FF 05 des fichiers MIDI)
 * sont decoupees en syllabes datees puis en lignes a la largeur de l'ecran. L'affichage
 * remplit une fenetre sans bordure de la taille du bureau : la ligne chantee au milieu,
 * les mots qui changent de couleur au moment de les chanter, les lignes passees au-dessus
 * et les suivantes en dessous. Au changement de ligne, tout glisse vers le haut.
 *
 * Dessin par le VDI seulement (copies raster) : tous les modes d'ecran et toutes les
 * cartes graphiques. Les copies raster ne tenant pas compte du rectangle de decoupe,
 * chaque copie est decoupee ici.
 */
#ifndef KARA_H
#define KARA_H
#include <gem.h>
#include "smf.h"

typedef struct {
    const char *title;          /* titre affiche (jeu Atari) */
    u32  tick;                  /* position du morceau (ticks MIDI) */
    u32  pos_ms, dur_ms;
    long now_ms;                /* horloge (animations) */
    int  state;                 /* 0 arret, 1 lecture, 2 pause */
    const u8 *vu;               /* vumetre : niveau des 16 canaux (0..127) ; 0 : rien */
    const char *const *vu_nm;   /* vumetre : nom de l'instrument de chaque canal (jeu Atari) */
} kinfo_t;

/* au demarrage (memoire reservee ici : accessoire) ; dw = largeur du bureau */
/* blitter : 1 = present (memoire ST pour le VDI), 2 = glissement par le blitter */
int  kara_init(short vh, short scr_w, short scr_h, short dw, short pixw, short pixh, short ncolors, short planes, int blitter);
void kara_palette(int on);              /* couleurs du plein ecran (1) ou celles d'avant (0) */
void kara_texts(const char *hint, const char *hint2, const char *hint3, const char *nolyr, const char *stopped, const char *paused);

/* paroles du morceau charge (memoire du morceau) ; 0 = pas de paroles */
int  kara_song(const song_t *s);
void kara_free(void);
int  kara_has(void);
int  kara_dos(void);                    /* paroles dans le jeu DOS / Atari */
int  kara_nsyl(void);
int  kara_nlines(void);

/* affichage : zone de la fenetre, redessin complet decoupe, image suivante */
void kara_vu(int on);                   /* vumetre sous les paroles (pris en compte par kara_begin) */
void kara_begin(short x, short y, short w, short h);
void kara_draw(const GRECT *clip, const kinfo_t *in);
int  kara_frame(const kinfo_t *in);     /* fenetre entierement visible ; 1 = animation en cours */
int  kara_idle(const kinfo_t *in);      /* 1 = rien a redessiner */
void kara_fast(void *scr, long bpl);    /* ecran standard : glissement par copie directe (0 : VDI) */

#endif
