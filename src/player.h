/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - moteur de lecture sous interruption
 *
 * - Timer A du MFP a 1024 Hz : avance le temps et choisit les evenements
 * - file de sortie de 2 Ko videe par l'interruption "emission" de l'ACIA MIDI
 *   (accrochee au gestionnaire systeme midisys de Kbdvbase)
 * - aucune attente active : GEM et les autres programmes continuent de tourner
 */
#ifndef PLAYER_H
#define PLAYER_H
#include "smf.h"

/* etats */
#define PS_STOP   0
#define PS_PLAY   1
#define PS_PAUSE  2
#define PS_END    3                 /* morceau termine (le programme enchaine) */

/* erreurs de player_init */
#define PL_OK        0
#define PL_E_TIMERA -1              /* Timer A deja utilise par un autre programme */
#define PL_E_MEM    -2

#define LYR_MAX 16

typedef struct {
    volatile u8   state;
    volatile u8   level[16];        /* vumetre : derniere velocite (0..127)     */
    volatile u8   program[16];      /* programme en cours par canal             */
    volatile u8   bank[16];         /* banque (CC0)                             */
    volatile u32  bytes;            /* octets envoyes (statistique)             */
    volatile u16  qmax;             /* remplissage maximal de la file           */
    volatile u32  late;             /* interruptions ou la file etait pleine    */
    volatile u16  lyr_head;         /* paroles : file d'evenements texte        */
    const u8     *lyr_p[LYR_MAX];
    u16           lyr_len[LYR_MAX];
    u16           lyr_tail;         /* lu par l'interface                       */
} pstat_t;

extern pstat_t pstat;

int  player_init(void);             /* installe les interruptions */
void player_exit(void);             /* les retire, coupe les notes */

int  player_start(const song_t *s); /* demarre un morceau (arrete le precedent) */
void player_stop(void);             /* arret + coupure des notes */
void player_pause(int on);
void player_volume(int v);          /* 0..100 % (CC7 mis a l'echelle) */
void player_sysex_delay(int ms);    /* pause apres chaque SysEx (MT-32 ancien : 40) */
void player_send(const u8 *msg, int len);   /* envoi direct (arret obligatoire) */

/* traduction GM -> MT-32 a la volee : canal de sortie de chaque canal (0xFF : coupe),
 * canaux ramenes sur un autre (notes seulement), tables programme et batterie (0xFF : coupee) */
void player_xlate_setup(const u8 *chmap, const u8 *secondary, const u8 *prog, const u8 *drum);
void player_xlate(int on);
u32  player_hz200(void);            /* compteur systeme 200 Hz */
u32  player_pos_ms(void);           /* position dans le morceau (ms) */
u32  player_pos_tick(void);         /* position dans le morceau (ticks MIDI) */
int  player_active(void);           /* interruptions installees */
long player_kill_sv(void);          /* arret brutal (fin de programme), en superviseur */
int  player_txmode(void);           /* 0 = interruption d'emission, 1 = scrutation (secours) */

#endif
