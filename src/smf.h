/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - lecture des fichiers MIDI standard (SMF)
 *
 * - formats 0, 1 et 2, nombre de pistes illimite (memoire libre)
 * - enveloppe RIFF RMID (.RMI), fichiers karaoke (.KAR)
 * - division en noires (PPQ) ou SMPTE
 * - tolerant : pistes tronquees, longueurs fausses, octets parasites
 *
 * Le fichier est charge entier en memoire ; rien n'est recopie :
 * les pistes et les evenements pointent dans ce tampon.
 */
#ifndef SMF_H
#define SMF_H

typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned long  u32;
typedef signed long    s32;

/* --- type de fichier detecte (drapeaux) --- */
#define SMF_T_GM     0x01       /* reset GM (F0 7E 7F 09 01 F7)        */
#define SMF_T_GS     0x02       /* reset ou SysEx Roland GS (modele 42) */
#define SMF_T_XG     0x04       /* reset ou SysEx Yamaha XG (modele 4C) */
#define SMF_T_MT32   0x08       /* SysEx Roland MT-32 / CM (modele 16)  */
#define SMF_T_KAR    0x10       /* paroles (karaoke)                    */

/* --- avertissements (le fichier reste jouable) --- */
#define SMF_W_TRUNC  0x01       /* piste plus courte qu'annonce          */
#define SMF_W_BADEV  0x02       /* evenement illisible : fin de piste    */
#define SMF_W_NTRK   0x04       /* nombre de pistes different de l'en-tete */

/* --- erreurs --- */
#define SMF_OK        0
#define SMF_E_OPEN   -1
#define SMF_E_MEM    -2
#define SMF_E_READ   -3
#define SMF_E_FORMAT -4         /* pas un fichier MIDI                  */
#define SMF_E_EMPTY  -5         /* aucune piste exploitable             */

typedef struct {
    const u8 *p;                /* debut des donnees de la piste */
    const u8 *end;              /* fin (bornee a la fin du fichier) */
} smf_track_t;

typedef struct {
    u8  *mem;                   /* tampon alloue (fichier complet)  */
    u32  memlen;
    u16  fmt;                   /* 0, 1 ou 2                         */
    u16  ntrk;                  /* pistes trouvees                   */
    u16  div;                   /* ticks par noire (equivalent)      */
    u32  fixed_tempo;           /* 0, ou tempo impose (SMPTE)        */
    smf_track_t *trk;

    /* resultats du prepassage */
    u32  dur_ms;                /* duree totale                      */
    u32  last_tick;
    u16  types;                 /* SMF_T_*                           */
    u16  warn;                  /* SMF_W_*                           */
    u16  chan_used;             /* canaux utilises (bit 0 = canal 1) */
    u32  nnotes;
    u16  chan_notes[16];         /* notes par canal (plafonne a 65535) */
    u8   kmin, kmax;             /* notes extremes hors canal 10 (kmin > kmax : aucune) */
    u8   ckmin[16], ckmax[16];    /* notes extremes de chaque canal */
    u8   prog0[16];              /* premier programme de chaque canal (0xFF : aucun) */
    u16  nlyrics;
    u16  ntempo;
    char title[64];
    char artist[48];            /* karaoke : 2e ligne @T ; .RMI : bloc INFO IART */
} song_t;

int  smf_load(const char *path, song_t *s);         /* SMF_OK ou SMF_E_* */
int  smf_parse(u8 *buf, u32 len, song_t *s);        /* tampon deja en memoire */
void smf_free(song_t *s);

/* ------------------------------------------------------------------ */
/* lecture sequentielle des evenements, toutes pistes fusionnees       */
/* (utilisee par le prepassage et par l'interruption de lecture)       */
/* ------------------------------------------------------------------ */
typedef struct {
    u32  next;                  /* tick absolu du prochain evenement */
    const u8 *p, *end;
    u8   rs;                    /* running status                    */
    u8   on;                    /* piste encore active               */
    u16  pad;                   /* 16 octets : indexation rapide     */
} seq_trk_t;

typedef struct {
    u32  tick;
    u8   status;                /* 0x80..0xEF, 0xF0, 0xF7 ou 0xFF    */
    u8   meta;                  /* type de meta-evenement (si 0xFF)  */
    u8   d1, d2;                /* donnees d'un message de canal     */
    u8   len3;                  /* 2 ou 3 octets (message de canal)  */
    const u8 *data;             /* SysEx / meta : donnees            */
    u32  len;
    const u8 *next;             /* position apres l'evenement        */
    u8   newrs;
} smf_ev_t;

typedef struct {
    u32  k;                     /* tick du prochain evenement de la piste */
    u16  i;                     /* numero de piste                        */
    u16  pad;
} seq_hent_t;

typedef struct {
    seq_trk_t *t;
    seq_hent_t *heap;           /* pistes actives, tas trie par prochain evenement */
    u16  hn;
    u16  n;                     /* nombre de pistes                  */
    u16  fmt;
    u16  cur;                   /* format 2 : piste en cours         */
    s32  best;                  /* piste du prochain evenement, -1 = fin */
    u16  warn;
    smf_ev_t ev;                /* evenement en attente (peek)       */
    u8   ev_ok;
} seq_t;

/* memoire a fournir a seq_init pour n pistes */
#define SEQ_MEM(n) ((u32)(n) * (sizeof(seq_trk_t) + sizeof(seq_hent_t)))

void seq_init(seq_t *q, const song_t *s, void *mem);
int  seq_peek(seq_t *q);        /* 1 = q->ev est rempli, 0 = fin du morceau */
void seq_commit(seq_t *q);      /* consomme q->ev                     */

#endif
