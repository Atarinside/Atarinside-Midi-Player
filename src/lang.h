/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - textes de l'interface, lus dans les fichiers de langue (AMPLANG) */
#ifndef LANG_H
#define LANG_H

enum {
    S_LOADING, S_PAUSED, S_PLAYING, S_STOPPED, S_EMPTYLIST, S_HINT1, S_HINT2, S_REP0, S_REP1,
    S_REP2, S_SHUF, B_L_ADDF, B_L_ADDD, B_L_DEL, B_L_CLR, B_L_LOAD, B_L_SAVE, A_CANTPLAY_FMT,
    S_ERRNEXT, FS_ADDFILE, FS_ADDDIR, S_FILES_FMT, S_STOPFIRST, A_CLEAR, FS_OPEN, A_CANTREAD,
    S_TRACKS_FMT, FS_SAVE, S_DEFLIST, A_CANTWRITE, S_SAVED, A_INFO_FMT, A_NOMEM, A_NOWIN, A_TIMERA,
    E_OPEN, E_MEM, E_READ, E_FORMAT, E_EMPTY, E_TOOBIG, S_INFO_FMT, A_FIRSTRUN_FMT, S_VU_TITLE,
    S_TX_IRQ, S_TX_POLL, S_SYNTH_FMT, S_ROLL_TITLE, S_STAFF_TITLE, S_NONOTES, S_XL_ON, S_XL_OFF,
    S_XL_NA, S_GM2MT, S_ALLCH, A_DIR_READ, A_DIR_LOOP, A_DIR_FULL, S_K_HINT, S_K_HINT2, S_K_NOLYR,
    S_K_STOP, S_K_PAUSE, S_K_NONE, S_K_HINT3, A_ABOUT_FMT, A_CREDITS,
    S_COUNT
};

/* apres les textes de l'interface : noms des instruments General MIDI, batteries */
#define L_GM      S_COUNT               /* 128 instruments General MIDI (GM001..GM128) */
#define L_KIT     (L_GM + 128)          /* 10 batteries (KIT0..KIT9) */
#define L_DRUM32  (L_KIT + 10)          /* partie batterie du MT-32 (DRUM_MT32) */
#define L_COUNT   (L_DRUM32 + 1)

/* textes lus dans AMPLANG\XX.TXT (XX = code de la langue) ; un texte absent vient de EN.TXT */
const char *tr(int id);
int  lang_scan(const char *dir);        /* liste des langues ; renvoie leur nombre */
int  lang_load(const char *code);       /* 0 : langue chargee */
int  lang_next(void);                   /* langue suivante de la liste ; 0 : chargee */
const char *lang_code(void);            /* code de la langue en cours ("EN"...) */

#endif
