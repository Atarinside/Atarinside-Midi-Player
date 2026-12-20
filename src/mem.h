/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - memoire des morceaux
 *
 * Programme : memoire du systeme (Mxalloc, TT-RAM acceptee), rendue apres chaque morceau.
 * Accessoire : un accessoire ne doit rien reserver apres son demarrage (la memoire
 * appartiendrait au programme en cours et disparaitrait avec lui). Il reserve donc
 * une reserve fixe au demarrage, reutilisee pour chaque morceau.
 */
#ifndef MEM_H
#define MEM_H

int   mem_pool(unsigned long size);     /* accessoire : reserve la reserve (0 = ok) */
unsigned long mem_pool_size(void);      /* 0 = pas de reserve */
void  mem_reset(void);                  /* reserve : tout liberer (aucun morceau en cours) */
void *mem_get(unsigned long size);
void  mem_put(void *p);

#endif
