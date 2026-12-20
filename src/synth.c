/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - synthetiseurs (voir synth.h)
 *
 * MT-32 : par defaut ses 8 parties ecoutent les canaux 2 a 9 et la batterie le canal 10.
 *   Fichier GM : parties sur les canaux 1 a 8 (zone systeme 10 00 0D, SysEx Roland DT1).
 *   Fichier MT-32 : affectation d'origine remise.
 *   MT-32 de premiere generation (ROM 1.0x) : 40 ms apres chaque SysEx.
 * mt32-pi : F0 7D 03 00 F7 = mode MT-32, F0 7D 03 01 F7 = mode SoundFont (General MIDI).
 *
 * Jeu de caracteres Atari : \x82=e aigu, \x8a=e grave, \x85=a grave, \x88=e circonflexe,
 * \x93=o circonflexe, \x96=u circonflexe, \x8c=i circonflexe, \xb4=oe.
 */
#include <string.h>
#include <mint/osbind.h>
#include "synth.h"
#include "player.h"
#include "mem.h"
#include "lang.h"





/* sons d'origine du MT-32 (128 timbres, liste de la documentation de Polyphone) */
static const char *const mt32_names[128] = {
    "Acoustic Piano 1", "Acoustic Piano 2", "Acoustic Piano 3", "Electric Piano 1",
    "Electric Piano 2", "Electric Piano 3", "Electric Piano 4", "Honkytonk",
    "Electric Organ 1", "Electric Organ 2", "Electric Organ 3", "Electric Organ 4",
    "Pipe Organ 1", "Pipe Organ 2", "Pipe Organ 3", "Accordion",
    "Harpsichord 1", "Harpsichord 2", "Harpsichord 3", "Clavinet 1",
    "Clavinet 2", "Clavinet 3", "Celesta 1", "Celesta 2",
    "Synth Brass 1", "Synth Brass 2", "Synth Brass 3", "Synth Brass 4",
    "Synth Bass 1", "Synth Bass 2", "Synth Bass 3", "Synth Bass 4",
    "Fantasy", "Harmo Pan", "Chorale", "Glasses",
    "Soundtrack", "Atmosphere", "Warm Bell", "Funny Vox",
    "Echo Bell", "Ice Rain", "Oboe 2001", "Echo Pan",
    "Doctor Solo", "School Daze", "Bellsinger", "Square Wave",
    "String Section 1", "String Section 2", "String Section 3", "Pizzicato",
    "Violin 1", "Violin 2", "Cello 1", "Cello 2",
    "Contrabass", "Harp 1", "Harp 2", "Guitar 1",
    "Guitar 2", "Electric Gtr 1", "Electric Gtr 2", "Sitar",
    "Acoustic Bass 1", "Acoustic Bass 2", "Electric Bass 1", "Electric Bass 2",
    "Slap Bass 1", "Slap Bass 2", "Fretless 1", "Fretless 2",
    "Flute 1", "Flute 2", "Piccolo 1", "Piccolo 2",
    "Recorder", "Pan Pipes", "Sax 1", "Sax 2",
    "Sax 3", "Sax 4", "Clarinet 1", "Clarinet 2",
    "Oboe", "English Horn", "Bassoon", "Harmonica",
    "Trumpet 1", "Trumpet 2", "Trombone 1", "Trombone 2",
    "French Horn 1", "French Horn 2", "Tuba", "Brass Section 1",
    "Brass Section 2", "Vibe 1", "Vibe 2", "Synth Mallet",
    "Windbell", "Glock", "Tube Bell", "Xylophone",
    "Marimba", "Koto", "Sho", "Shakuhachi",
    "Whistle 1", "Whistle 2", "Bottleblow", "Breathpipe",
    "Timpani", "Melodic Tom", "Deep Snare", "Elec Perc 1",
    "Elec Perc 2", "Taiko", "Taiko Rim", "Cymbal",
    "Castanets", "Triangle", "Orchestral Hit", "Telephone",
    "Bird Tweet", "One Note Jam", "Water Bells", "Jungle Tune"
};

/* batteries GS (canal 10) : numero de programme -> nom */
static const unsigned char kit_prog[] = { 0, 8, 16, 24, 25, 32, 40, 48, 56, 127 };



/* noms General MIDI et batteries : fichiers de langue ; noms du MT-32 : ceux de Roland (non traduits) */
const char *synth_instr(int mt32names, int ch, int prog, int bank)
{
    (void)bank;
    prog &= 127;
    if (ch == 9) {
        int i, k = 0;
        if (mt32names) return tr(L_DRUM32);
        for (i = 0; i < (int)sizeof(kit_prog); i++) if (prog >= kit_prog[i]) k = i;
        return tr(L_KIT + k);
    }
    if (mt32names) return mt32_names[prog];
    return tr(L_GM + prog);
}

const char *synth_label(int sy)
{
    switch (sy) {
    case SY_MT32: return "MT-32";
    case SY_PI:   return "mt32-pi";
    }
    return "GM";
}

const char *synth_name(int sy)
{
    switch (sy) {
    case SY_MT32: return "Roland MT-32 / CM";
    case SY_PI:   return "mt32-pi";
    }
    return "General MIDI";
}

/* ------------------------------------------------------------------ */
static int pi_mode = -1;                /* 0 = MT-32, 1 = SoundFont, -1 = inconnu */
static void wait_ms(long ms);
static int mt_layout = -1;              /* 0 = canaux d'origine 2-9, 1 = canaux 1-8, -1 = inconnu */

/* ------------------------------------------------------------------ traduction GM -> MT-32 */
/* programmes : table GM -> MT-32 de ScummVM (audio/mididrv.cpp, version 2.0, GPL v2 ou
 * ulterieure). Les sons que ScummVM laisse sans equivalent (effets 119 a 127) sont
 * remplaces au plus proche : cymbale, guitare, souffle, ambiance, taiko. Le piano GM 0
 * va sur le piano acoustique 1 du MT-32 (ScummVM : piano electrique 3). */
static const u8 gm2mt_prog[128] = {
      0,   1,   2,   7,   3,   5,  16,  21,  22, 101, 101,  97, 104, 103, 102,  20,
      8,   9,  11,  12,  14,  15,  87,  15,  59,  60,  61,  62,  67,  44,  79,  23,
     64,  67,  66,  70,  68,  69,  28,  31,  52,  54,  55,  56,  49,  51,  57, 112,
     48,  50,  45,  26,  34,  35,  45, 122,  89,  90,  94,  81,  92,  95,  24,  25,
     80,  78,  79,  78,  84,  85,  86,  82,  74,  72,  76,  77, 110, 107, 108,  76,
     47,  44, 111,  45,  44,  34,  44,  30,  32,  33,  88,  34,  35,  35,  38,  33,
     41,  36, 100,  37,  40,  34,  43,  40,  63,  21,  99, 105, 103,  86,  55,  84,
    101, 103, 100, 120, 117, 113,  99, 119,  59, 111,  37, 124, 123,  37,  37, 116
};

/* batterie GM -> partie rythmique du MT-32 (notes 35 a 75) ; 0xFF = pas d'equivalent */
static u8 gm2mt_drum[128];
static u8 id_tab[128];
static void drum_init(void)
{
    static const u8 subst[][2] = {
        { 31, 37 }, { 52, 49 }, { 53, 51 }, { 55, 49 }, { 57, 49 }, { 58, 73 }, { 59, 51 },
        { 73, 69 }, { 74, 69 }, { 76, 75 }, { 77, 75 }, { 82, 70 }, { 83, 54 }, { 85, 75 },
        { 86, 41 }, { 87, 41 }
    };
    int i;
    for (i = 0; i < 128; i++) { gm2mt_drum[i] = (i >= 35 && i <= 75 && i != 52 && i != 53 && i != 55
                                && i != 57 && i != 58 && i != 59 && i != 73 && i != 74) ? (u8)i : 0xFF;
                                id_tab[i] = (u8)i; }
    for (i = 0; i < (int)(sizeof(subst) / sizeof(subst[0])); i++) gm2mt_drum[subst[i][0]] = subst[i][1];
}

/* canaux : les 8 canaux les plus charges vont sur les 8 parties du MT-32 (canaux 1 a 8),
 * la batterie reste sur le canal 10. Un canal en trop est ramene sur une partie de la meme
 * famille d'instruments (notes seulement), sinon coupe. */
static void xl_plan(const song_t *s, u8 *chmap, u8 *sec)
{
    u8 order[16], slot[8], fam_of[8];
    int n = 0, i, j, c;
    memset(chmap, 0xFF, 16);
    memset(sec, 0, 16);
    memset(slot, 0, sizeof(slot));
    if (s->chan_used & (1u << 9)) chmap[9] = 9;
    for (c = 0; c < 16; c++) if (c != 9 && (s->chan_used & (1u << c)) && s->chan_notes[c]) order[n++] = (u8)c;
    for (i = 1; i < n; i++)                     /* tri par nombre de notes (stable) */
        for (j = i; j > 0 && s->chan_notes[order[j]] > s->chan_notes[order[j - 1]]; j--) {
            u8 t = order[j]; order[j] = order[j - 1]; order[j - 1] = t;
        }
    for (i = 0; i < n && i < 8; i++) {          /* meme numero quand c'est possible */
        c = order[i];
        if (c < 8 && !slot[c]) { slot[c] = 1; chmap[c] = (u8)c; }
    }
    for (i = 0; i < n && i < 8; i++) {
        c = order[i];
        if (chmap[c] != 0xFF) continue;
        for (j = 0; j < 8 && slot[j]; j++) ;
        slot[j] = 1;
        chmap[c] = (u8)j;
    }
    for (j = 0; j < 8; j++) fam_of[j] = 0xFF;
    for (i = 0; i < n && i < 8; i++) {
        c = order[i];
        if (s->prog0[c] != 0xFF) fam_of[chmap[c]] = (u8)(s->prog0[c] >> 3);
    }
    for (i = 8; i < n; i++) {                   /* canaux en trop */
        c = order[i];
        if (s->prog0[c] == 0xFF) continue;
        for (j = 0; j < 8; j++)
            if (fam_of[j] == (s->prog0[c] >> 3)) { chmap[c] = (u8)j; sec[c] = 1; break; }
    }
}

/* SysEx de Roland « MT-32 to General MIDI » (1993) : 64 sons nouveaux ou modifies,
 * batterie GM, parties sur les canaux 1-8 et 10. Fichier MTGM.MID de l'archive Roland
 * (un fichier MIDI qui ne contient que des SysEx), copie tel quel a cote du programme ;
 * ou GM2MT.SYX (SysEx bruts F0 ... F7). */
static char gm2mt_dir[160];
static int  gm2mt_state;                /* 0 a envoyer, 1 envoye, -1 absent */

void synth_set_dir(const char *dir)
{
    size_t l = strlen(dir);
    if (l + 14 >= sizeof(gm2mt_dir)) return;
    strcpy(gm2mt_dir, dir);
    if (l && gm2mt_dir[l - 1] != '\\') strcat(gm2mt_dir, "\\");
}

static void gm2mt_name(char *out, const char *name) { strcpy(out, gm2mt_dir); strcat(out, name); }

int synth_gm2mt_file(void)
{
    char f[176];
    long fh;
    if (!gm2mt_dir[0]) return 0;
    gm2mt_name(f, "MTGM.MID");
    if ((fh = Fopen(f, 0)) >= 0) { Fclose((short)fh); return 1; }
    gm2mt_name(f, "GM2MT.SYX");
    if ((fh = Fopen(f, 0)) >= 0) { Fclose((short)fh); return 1; }
    return 0;
}

static void send_one(const u8 *m, int len)
{
    player_send(m, len);
    wait_ms(len / 3 + 45);              /* emission (3 octets par ms) + 40 ms (MT-32 ancien) */
}

static u32 vlq(const u8 **pp, const u8 *e)
{
    u32 v = 0;
    int k = 0;
    while (*pp < e && k++ < 4) {
        u8 c = *(*pp)++;
        v = (v << 7) | (c & 0x7F);
        if (!(c & 0x80)) break;
    }
    return v;
}

/* fichier MIDI : envoie ses SysEx dans l'ordre (le fichier Roland n'a qu'une piste) */
static int send_mid(const char *f)
{
    long fh, size;
    u8 *buf;
    const u8 *p, *e;
    int sent = 0;
    fh = Fopen(f, 0);
    if (fh < 0) return 0;
    size = Fseek(0L, (short)fh, 2);
    Fseek(0L, (short)fh, 0);
    buf = (size > 14 && size < 200000L) ? (u8 *)mem_get((unsigned long)size) : 0;
    if (!buf) { Fclose((short)fh); return 0; }
    if (Fread((short)fh, size, buf) != size || memcmp(buf, "MThd", 4)) { Fclose((short)fh); mem_put(buf); return 0; }
    Fclose((short)fh);
    p = buf + 8 + ((u32)buf[4] << 24 | (u32)buf[5] << 16 | (u32)buf[6] << 8 | buf[7]);
    e = buf + size;
    while (p + 8 <= e) {                /* pistes */
        u32 tl = (u32)p[4] << 24 | (u32)p[5] << 16 | (u32)p[6] << 8 | p[7];
        const u8 *q = p + 8, *te = (tl > (u32)(e - q)) ? e : q + tl;
        u8 rs = 0;
        int ok = !memcmp(p, "MTrk", 4);
        while (ok && q < te) {
            u8 st;
            vlq(&q, te);
            if (q >= te) break;
            st = *q;
            if (st & 0x80) q++; else if (!(st = rs)) break;
            if (st == 0xF0 || st == 0xF7) {
                u32 l = vlq(&q, te);
                if (l > (u32)(te - q)) break;
                if (st == 0xF0 && l + 1 <= 1024) {
                    static u8 m[1024];
                    m[0] = 0xF0;
                    memcpy(m + 1, q, l);
                    send_one(m, (int)l + 1);
                    sent++;
                }
                q += l;
            } else if (st == 0xFF) {
                u32 l;
                if (q >= te) break;
                q++;
                l = vlq(&q, te);
                if (l > (u32)(te - q)) break;
                q += l;
            } else if (st < 0xF0) {
                rs = st;
                q += ((st & 0xE0) == 0xC0) ? 1 : 2;    /* messages de canal : ignores */
            } else break;
        }
        p = te;
    }
    mem_put(buf);
    return sent > 0;
}

/* SysEx bruts */
static int send_syx(const char *f)
{
    static u8 buf[1024];                /* un message SysEx a la fois */
    u8 chunk[256];
    long fh, n, i;
    int len = 0, in = 0, sent = 0;
    fh = Fopen(f, 0);
    if (fh < 0) return 0;
    while ((n = Fread((short)fh, sizeof(chunk), chunk)) > 0) {
        for (i = 0; i < n; i++) {
            u8 b = chunk[i];
            if (b == 0xF0) { in = 1; len = 0; }
            if (!in) continue;
            if (len < (int)sizeof(buf)) buf[len++] = b;
            if (b == 0xF7) {
                in = 0;
                if (len < (int)sizeof(buf)) { send_one(buf, len); sent++; }
            }
        }
    }
    Fclose((short)fh);
    return sent > 0;
}

static int send_gm2mt(void)
{
    char f[176];
    if (!gm2mt_dir[0]) return 0;
    gm2mt_name(f, "MTGM.MID");
    if (send_mid(f)) return 1;
    gm2mt_name(f, "GM2MT.SYX");
    return send_syx(f);
}

void synth_forget(void) { pi_mode = -1; mt_layout = -1; if (gm2mt_state > 0) gm2mt_state = 0; }

static void wait_ms(long ms)
{
    u32 t0 = player_hz200();
    while ((long)(player_hz200() - t0) * 5 < ms) ;
}

/* affectation des canaux des parties du MT-32 (zone systeme 10 00 0D, 9 octets) */
static void mt32_channels(int gm)
{
    u8 m[19];
    int i, sum = 0x10 + 0x00 + 0x0D;
    if (mt_layout == gm) return;
    m[0] = 0xF0; m[1] = 0x41; m[2] = 0x10; m[3] = 0x16; m[4] = 0x12;
    m[5] = 0x10; m[6] = 0x00; m[7] = 0x0D;
    for (i = 0; i < 8; i++) m[8 + i] = (u8)(gm ? i : i + 1);   /* parties 1-8 : canaux 1-8 ou 2-9 */
    m[16] = 9;                                                 /* batterie : canal 10 */
    for (i = 8; i < 17; i++) sum += m[i];
    m[17] = (u8)((128 - (sum & 127)) & 127);
    m[18] = 0xF7;
    player_send(m, 19);
    wait_ms(60);                        /* MT-32 de premiere generation : laisser digerer */
    mt_layout = gm;
}

int synth_prepare(int sy, const song_t *s, int xl)
{
    int mt32file = (s->types & SMF_T_MT32) != 0;
    static int drums_ok;
    if (!drums_ok) { drum_init(); drums_ok = 1; }
    player_xlate(0);
    switch (sy) {
    case SY_MT32:
        player_sysex_delay(40);
        if (mt32file && gm2mt_state > 0) gm2mt_state = 0;   /* ses propres sons ecrasent ceux de MTGM */
        mt32_channels(!mt32file);
        if (!mt32file) {                /* fichier GM : tables de traduction (servent aussi a la bascule) */
            u8 chmap[16], sec[16];
            if (xl && gm2mt_state == 0) gm2mt_state = send_gm2mt() ? 1 : (synth_gm2mt_file() ? 0 : -1);
            xl_plan(s, chmap, sec);
            player_xlate_setup(chmap, sec, gm2mt_state > 0 ? id_tab : gm2mt_prog, gm2mt_state > 0 ? id_tab : gm2mt_drum);
            if (xl) { player_xlate(1); return 0; }   /* noms GM : instruments d'origine */
        }
        return 1;
    case SY_PI:
        {
            int want = mt32file ? 0 : 1;
            {                                   /* a chaque morceau : le mode a pu etre change sur le mt32-pi */
                u8 m[5] = { 0xF0, 0x7D, 0x03, 0x00, 0xF7 };
                m[3] = (u8)want;
                player_send(m, 5);
                wait_ms(300);           /* le mt32-pi change de synthetiseur */
                pi_mode = want;
                mt_layout = -1;         /* le moteur MT-32 repart avec ses canaux d'origine */
            }
            if (want == 0) {
                player_sysex_delay(40);
                mt32_channels(0);
                return 1;
            }
            player_sysex_delay(0);
            return 0;
        }
    }
    player_sysex_delay(0);
    return 0;
}

int synth_xlatable(int sy, const song_t *s) { return sy == SY_MT32 && !(s->types & SMF_T_MT32); }
int synth_gm2mt(void) { return gm2mt_state > 0; }
