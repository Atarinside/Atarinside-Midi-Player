/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - synthetiseurs : reglages par type et noms des instruments */
#ifndef SYNTH_H
#define SYNTH_H
#include "smf.h"

#define SY_GM    0              /* synthe General MIDI quelconque (GS, XG, clavier GM...) */
#define SY_MT32  1              /* Roland MT-32, CM-32L, CM-64 */
#define SY_PI    2              /* mt32-pi (MT-32 emule ou SoundFont GM) */
#define SY_COUNT 3

const char *synth_label(int sy);        /* libelle court pour le bouton */
const char *synth_name(int sy);         /* nom complet */

/* a appeler avant chaque morceau (lecteur installe et arrete) :
 * choisit le mode, envoie les reglages (canaux MT-32, bascule mt32-pi)
 * et regle le delai apres SysEx. Renvoie 1 si les noms MT-32 s'appliquent.
 * MT-32 + fichier GM : prepare la traduction a la volee (programmes, batterie, canaux,
 * panoramique, pitch bend), activee si xl. */
int synth_prepare(int sy, const song_t *s, int xl);   /* xl : traduire un fichier GM pour le MT-32 */
void synth_set_dir(const char *dir);   /* dossier ou chercher MTGM.MID / GM2MT.SYX (SysEx Roland) */
int  synth_gm2mt_file(void);         /* un de ces fichiers est present */
int  synth_xlatable(int sy, const song_t *s);   /* fichier GM joue sur un MT-32 */
int  synth_gm2mt(void);              /* 1 : SysEx Roland envoye au MT-32 */
void synth_forget(void);                /* le synthe a pu etre eteint : tout renvoyer */

/* nom de l'instrument d'un canal (0..15) */
const char *synth_instr(int mt32names, int ch, int prog, int bank);

#endif
