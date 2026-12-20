/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - liste de lecture */
#ifndef PLAYLIST_H
#define PLAYLIST_H
#include <mint/osbind.h>

#define PL_MAX   300
#define PL_PATH  128
#define PL_DISP  64

typedef struct {
    char path[PL_PATH];
    char disp[PL_DISP];     /* titre lu dans le fichier MIDI, sinon vide */
    char tagged;            /* 1 = titre deja cherche */
    char kar;               /* paroles (karaoke) : 0 inconnu, 1 oui, 2 non */
} pl_item_t;

extern pl_item_t *pl;
extern int        pl_n;

int         pl_init(void);
int         pl_add(const char *path);           /* 0 ok, -1 plein, 1 deja present */
void        pl_remove(int i);
void        pl_clear(void);
int         pl_add_dir(const char *dir);        /* renvoie le nombre de fichiers ajoutes ; voir pl_dir_err */
#define PLD_OK   0                              /* dossier lu en entier */
#define PLD_READ 1                              /* erreur du systeme pendant la lecture */
#define PLD_LOOP 2                              /* lecture anormale (boucle, trop longue) : arretee */
#define PLD_FULL 3                              /* liste pleine (PL_MAX morceaux) */
extern int  pl_dir_err;
extern long pl_dir_code;
extern _DTA *pl_dta;                            /* DTA en memoire ST */
int         pl_load_m3u(const char *file);
int         pl_save_m3u(const char *file);
const char *pl_basename(const char *path);
int         pl_is_audio(const char *name);      /* .MID .KAR .RMI .SMF */

/* ordre aleatoire */
void        pl_shuffle_build(int first);
int         pl_shuffle_pos(int idx);
int         pl_shuffle_at(int pos);

#endif
