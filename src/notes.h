/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - notes qui defilent : piano roll (vue DAW) et portees
 *
 * Les notes sont lues dans le fichier en memoire, un peu en avance sur la musique,
 * par un deuxieme lecteur d'evenements independant de celui de l'interruption.
 * L'image est faite de plans de bits, comme l'ecran (valeurs de pixel). Elle ne defile pas : une ligne
 * "maintenant" la balaie de gauche a droite (comme un oscilloscope) et seules les
 * colonnes nouvelles, devant elle, sont dessinees puis recopiees a l'ecran : assez
 * leger pour un ST a 8 MHz.
 * L'axe du temps est en ticks MIDI : une noire fait toujours la meme largeur,
 * les barres de mesure tombent juste.
 */
#ifndef NOTES_H
#define NOTES_H
#include "smf.h"

#define NV_ROLL   0             /* piano roll : hauteur = note, longueur = duree */
#define NV_STAFF  1             /* portees (cle de sol et cle de fa), sans rythme */

#define NV_LMAX   6             /* couleurs (tampons) au maximum */

typedef struct {
    unsigned short *bits;       /* NV_LMAX tampons de lstride mots */
    short w, h;                 /* partie visible (pixels) */
    short bufw, wdw;            /* largeur de l'anneau (multiple de 16), en mots */
    long  lstride;              /* mots par tampon */
    short layers;               /* tampons utilises */
    short mode;
    short cur, pcur;            /* ligne "maintenant" : position actuelle et precedente */
    short dx, dn;               /* colonnes changees a la derniere etape (dn = 0 : aucune) */
    short full;                 /* tout l'image a change (a remettre a 0 apres affichage) */
    short y_g, y_f;             /* portees : lignes de sol et de fa (etiquettes) */
    short s;                    /* portees : demi-interligne */
} nview_t;

extern nview_t nv;

/* memoire a fournir pour une vue w x h avec 'layers' couleurs */
long notes_need(int w, int h, int layers);
/* layers : plans de l'image (ceux de l'ecran) ; nc couleurs de notes, pels : leurs valeurs
 * de pixel ; fg : grille et batterie ; bg : fond */
void notes_init(unsigned short *mem, int w, int h, int layers, int nc, const unsigned short *pels,
                unsigned short fg, unsigned short bg);
void notes_mode(int mode);                      /* change de vue (efface) */
void notes_filter(int ch);                      /* canal affiche (-1 : tous) ; puis notes_mode */

/* nouveau morceau (s = 0 : aucun). seqmem : SEQ_MEM(s->ntrk) octets, ou 0 */
void notes_song(const song_t *s, void *seqmem);

/* avance l'image jusqu'au tick donne ; renvoie 1 si l'ecran doit etre mis a jour */
int  notes_step(u32 now_tick);

int  notes_layer(int ch);

/* ecriture directe a l'ecran (plans entrelaces), fenetre entierement visible */
void notes_direct(unsigned short *scr, long bpl, int vx, int vy, int x0, int n, const short *clip);   /* clip : x1 y1 x2 y2 */
void notes_xor(unsigned short *scr, long bpl, int vx, int vy, int x, const short *clip);

#endif
