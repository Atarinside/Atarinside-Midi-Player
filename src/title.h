/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - titre d'un fichier MIDI pour la liste de lecture */
#ifndef TITLE_H
#define TITLE_H

/* 0 = titre trouve ; artist : karaoke (2e ligne @T) ou .RMI (bloc INFO), sinon vide ;
 * kar : 1 = paroles trouvees au debut des pistes (karaoke), 2 = non, 0 = fichier illisible */
int title_read(const char *path, char *out, int max, char *artist, int amax, int *kar);

#endif
