/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - conversion de texte vers le jeu de caracteres Atari ST */
#ifndef CHARSET_H
#define CHARSET_H

int  uni_to_atari(unsigned long cp);
void utf8_to_atari(char *s);
void utf8_to_atari_n(const unsigned char *src, long len, char *dst, int dmax);
void latin1_to_atari_n(const unsigned char *src, long len, char *dst, int dmax);
void utf16_to_atari_n(const unsigned char *src, long len, int big, char *dst, int dmax);

#endif
