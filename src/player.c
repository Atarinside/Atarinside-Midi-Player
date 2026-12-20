/* Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE) */
/* Atarinside Midi Player - moteur de lecture sous interruption (voir player.h)
 *
 * Le Timer A tourne a 1024 Hz mais ne fait qu'un decompte (amp_wait).
 * Quand le compte tombe a zero, amp_tick() (en C, a IPL 5) :
 *   - avance le temps du morceau du nombre de tours ecoules,
 *   - envoie les evenements dus dans la file de sortie,
 *   - calcule combien de tours attendre avant le prochain evenement.
 * La file est videe par l'interruption d'emission de l'ACIA (irq.S).
 *
 * Tout ce qui est appele depuis amp_tick() tourne en interruption :
 * pas d'appel systeme, pas d'allocation, peu de pile.
 * Le programme principal ne touche pas aux donnees de lecture : il depose une
 * commande (cmd) et force un passage de l'interruption (sv_poke).
 */
#include <string.h>
#include <mint/osbind.h>
#include "player.h"
#include "mem.h"

#define QSIZE 2048
#define QMASK (QSIZE - 1)

#define MFP_TACR   (*(volatile u8 *)0xfffffa19L)
#define ACIA_CTRL  (*(volatile u8 *)0xfffffc04L)
#define HZ200      (*(volatile u32 *)0x4baL)
#define VEC_TIMERA 77                   /* 0x134 / 4 */
#define VEC_ACIA   70                   /* 0x118 / 4 */
#define INT_TIMERA 13                   /* numero d'interruption MFP */

#define WBIG   0x40000000UL             /* valeur de amp_wait pendant le C (irq.S) */
#define WIDLE  0x3FFFFFFFUL             /* arret : rien a faire avant des jours */
#define PLAN_MAX 2048                   /* tours prevus d'un coup au maximum */
#define DMAX     127                    /* ticks MIDI prevus d'un coup au maximum */
#define FBITS    24                     /* temps en virgule fixe 8.24 */
#define FMASK    0xFFFFFFUL

/* ---------------------------------------------------------------- partage avec irq.S */
typedef struct {
    volatile u16 head;
    volatile u16 tail;
    u8 buf[QSIZE];
} outq_t;

extern outq_t amp_q;
extern volatile u32 amp_txcount, amp_wait;
extern volatile u8  amp_tx_on, amp_poll;
extern void *amp_old_timera, *amp_old_midisys, *amp_old_acia;
extern void amp_timera(void);
extern void amp_midisys(void);
extern void amp_acia(void);
extern void amp_kick(void);
extern void amp_poll_one(void);
void amp_tick(void);

typedef struct {                        /* Kbdvbase() */
    void *midivec, *vkbderr, *vmiderr, *statvec, *mousevec, *clockvec, *joyvec;
    void *midisys, *ikbdsys;
} kbdv_t;

pstat_t pstat;

/* ---------------------------------------------------------------- commandes */
#define C_NONE   0
#define C_STOP   1
#define C_START  2
#define C_PAUSE  3
#define C_RESUME 4
#define C_VOL    5
#define C_XLATE  6

static volatile u8  cmd;
static volatile u16 cmd_arg;
static volatile u32 amp_cut;            /* tours retires du decompte par sv_poke */

/* ---------------------------------------------------------------- temps */
static u32  n_set = WIDLE;              /* decompte arme au dernier passage */
static u32  pending;                    /* tours ecoules pendant le C       */
static u32  isr_n;                      /* tours depuis le debut            */
static u32  cur, frac;                  /* tick MIDI courant + fraction (24 bits) */
static u32  inc;                        /* ticks par tour, virgule fixe 8.24      */
static u32  nmax;                       /* tours prevus au maximum (n * inc < 2^31) */
static u32  fut_cur, fut_frac;          /* etat prevu apres n_set tours     */
static u8   fut_ok;
static volatile u32 ptick;              /* tours de lecture (position)      */
static u16  div_;
static u32  fixed_tempo;

/* ---------------------------------------------------------------- lecture */
static seq_t       seq;
static seq_trk_t  *trkmem;
static const song_t *song;
static u8   last_out;                   /* running status en sortie   */
static u8   master = 100;
static u8   cc7[16];
static u16  vol_pend;                   /* canaux dont le CC7 est a renvoyer */
static u16  chan_seen;
static u8   noteon[16][16];             /* notes tenues (bits)        */
static const u8 *pend_p;                /* SysEx long en cours d'envoi */
static u32  pend_n;
static u8   pend_end;                   /* le bloc se termine par F7  */
static u8   gate;                       /* 0, 1 = attend vidage, 2 = attend delai */
static u32  gate_t;
static u16  sx_delay;                   /* en tours de 1/1024 s       */
static u8   panic;                      /* 1 = CC, 2 = notes          */
static u8   panic_ch, panic_n;
static u16  stall;                      /* detection : l'ACIA n'emet pas */

/* ---------------------------------------------------------------- traduction GM -> MT-32 */
static u8   xl_on;                      /* traduction active */
static u8   xl_ch[16];                  /* canal de sortie (0xFF : canal coupe) */
static u8   xl_sec[16];                 /* canal ramene sur un autre : notes seulement */
static u8   xl_rng[16];                 /* plage du pitch bend demandee par le fichier (demi-tons) */
static u8   xl_rpn[16][2];              /* RPN selectionne (MSB, LSB) */
static u8   xl_sxskip;                  /* SysEx en cours ignore (suite F7) */
static const u8 *xl_prog, *xl_drum;     /* tables programme et batterie */
static u16  prog_seen;                  /* canaux (d'entree) dont le programme est connu */
static u16  prog_pend;                  /* programmes a renvoyer (bascule en cours de lecture) */
static u16  last_tail;

/* ---------------------------------------------------------------- file */
static int q_free(void)
{
    return (int)((amp_q.tail - amp_q.head - 1) & QMASK);
}

static void put(u8 c)
{
    u16 h = amp_q.head;
    amp_q.buf[h] = c;
    amp_q.head = (h + 1) & QMASK;
}

static void q_note_max(void)
{
    u16 used = (u16)((amp_q.head - amp_q.tail) & QMASK);
    if (used > pstat.qmax) pstat.qmax = used;
}

static int q_empty(void) { return amp_q.head == amp_q.tail; }

/* file chargee : revenir quand il ne reste qu'environ 64 octets a emettre
   (un octet MIDI = 0,32 ms, soit environ 3 octets par tour) */
static u32 drain_wait(void)
{
    u16 used = (u16)((amp_q.head - amp_q.tail) & QMASK);
    u32 n = used > 96 ? (u32)(used - 64) / 3 : 1;
    return n > PLAN_MAX ? PLAN_MAX : n;
}

/* ---------------------------------------------------------------- tempo */
/* un tour = 15625/16 us ; ticks par tour = 15625 * div / (16 * tempo) */
static void set_tempo(u32 tempo)
{
    unsigned long long x;
    if (!tempo) tempo = 500000UL;
    x = ((unsigned long long)(15625UL * div_) << FBITS) / (16ULL * tempo);
    if (x > 0x7F000000ULL) x = 0x7F000000ULL;   /* plus de 127 ticks par tour : absurde */
    if (!x) x = 1;
    inc = (u32)x;
    nmax = 0x7F000000UL / inc;
    if (nmax > PLAN_MAX) nmax = PLAN_MAX;
    if (!nmax) nmax = 1;
}

/* avance le temps du morceau de n tours */
static void advance(u32 n, int exact)
{
    if (exact && fut_ok) {
        cur = fut_cur;
        frac = fut_frac;
    } else {
        u32 k = n;
        while (k) {
            u32 m = k > nmax ? nmax : k, t = frac + m * inc;
            cur += t >> FBITS;
            frac = t & FMASK;
            k -= m;
        }
    }
    ptick += n;
}

/* combien de tours avant d'atteindre le tick "due" ? (calcul exact, plafonne) */
static u32 plan(u32 due)
{
    u32 d, need, n, t;
    if (due <= cur) { d = 0; n = 1; }
    else {
        d = due - cur;
        if (d > DMAX) d = DMAX;
        need = (d << FBITS) - frac;
        n = (need + inc - 1) / inc;
        if (n > nmax) n = nmax;
        if (!n) n = 1;
    }
    t = frac + n * inc;
    fut_cur = cur + (t >> FBITS);
    fut_frac = t & FMASK;
    return n;
}

/* fin du passage : armer le decompte (fut = l'etat prevu est valable) */
static void arm(u32 n, int fut)
{
    u32 nested;
    short sr;
    __asm__ volatile ("move.w %%sr,%0; or.w #0x0700,%%sr" : "=d"(sr));
    nested = WBIG - amp_wait;           /* tours arrives pendant le C */
    if (nested) {
        pending += nested;
        n = 1;
        fut = 0;
    }
    n_set = n;
    fut_ok = (u8)fut;
    amp_wait = n;
    __asm__ volatile ("move.w %0,%%sr" : : "d"(sr));
}

/* ---------------------------------------------------------------- envoi */
static void flush_pend(void)
{
    int f = q_free();
    while (f-- > 0 && pend_n) {
        put(*pend_p++);
        pend_n--;
    }
    if (!pend_n && pend_end && sx_delay) gate = 1;
    q_note_max();
    amp_kick();
}

static void lyric(const u8 *p, u32 len)
{
    u16 h = pstat.lyr_head;
    if (((h + 1) & (LYR_MAX - 1)) == pstat.lyr_tail) return;   /* plein : on perd */
    pstat.lyr_p[h] = p;
    pstat.lyr_len[h] = (u16)(len > 255 ? 255 : len);
    pstat.lyr_head = (h + 1) & (LYR_MAX - 1);
}

/* traduction d'un message de canal : 0 = a ne pas envoyer */
static int xlate(u8 *pst, u8 *pd1, u8 *pd2)
{
    u8 ich = *pst & 0x0F, hi = *pst & 0xF0, d1 = *pd1, d2 = *pd2, oc = xl_ch[ich], sec = xl_sec[ich];
    if (oc == 0xFF) return 0;
    switch (hi) {
    case 0x80: case 0x90:
        if (ich == 9) { d1 = xl_drum[d1 & 0x7F]; if (d1 == 0xFF) return 0; }
        break;
    case 0xC0:
        if (sec || ich == 9) return 0;  /* batterie : un seul jeu sur le MT-32 */
        d1 = xl_prog[d1 & 0x7F];
        break;
    case 0xB0:
        if (sec) return 0;              /* canal ramene : aucun controleur (volume, pedale, coupures...) */
        switch (d1) {
        case 101: xl_rpn[ich][0] = d2; return 0;
        case 100: xl_rpn[ich][1] = d2; return 0;
        case 6:                         /* RPN 0 : plage du pitch bend (le MT-32 ancien l'ignore) */
            if (!xl_rpn[ich][0] && !xl_rpn[ich][1]) xl_rng[ich] = d2 > 24 ? 24 : d2;
            return 0;
        case 38: case 98: case 99: case 0: case 32: case 91: case 93:
            return 0;                   /* NRPN, banques, effets : inconnus du MT-32 */
        case 10:
            d2 = (u8)(127 - d2);        /* panoramique inverse sur MT-32 */
            break;
        }
        break;
    case 0xE0:
        if (sec) return 0;
        {                               /* MT-32 : plage de 12 demi-tons ; mise a l'echelle */
            short v = (short)(((u16)d2 << 7 | d1) - 8192);
            v = (short)((long)v * xl_rng[ich] / 12);
            if (v > 8191) v = 8191;
            if (v < -8192) v = -8192;
            v += 8192;
            d1 = (u8)(v & 0x7F);
            d2 = (u8)(v >> 7);
        }
        break;
    case 0xA0: case 0xD0:
        if (sec) return 0;
        break;
    }
    *pst = (u8)(hi | oc);
    *pd1 = d1;
    *pd2 = d2;
    return 1;
}

static int emit(const smf_ev_t *e)
{
    u8 st = e->status;

    if (st < 0xF0) {
        u8 ich = st & 0x0F, d1 = e->d1, d2 = e->d2, ch, hi, od2;
        int need;
        if ((st & 0xF0) == 0xC0) { pstat.program[ich] = d1; prog_seen |= (u16)(1u << ich); }
        if ((st & 0xF0) == 0xB0 && d1 == 0) pstat.bank[ich] = d2;
        if ((st & 0xF0) == 0x90 && d2 && d2 > pstat.level[ich]) pstat.level[ich] = d2;
        if (xl_on && !xlate(&st, &d1, &d2)) return 1;
        ch = st & 0x0F; hi = st & 0xF0; od2 = d2;
        need = e->len3 - (st == last_out);
        if (q_free() < need) return 0;
        if (hi == 0xB0 && d1 == 7) {
            cc7[ch] = d2;
            od2 = (u8)((u16)d2 * master / 100);
            vol_pend &= ~(1u << ch);
        }
        if (st != last_out) { put(st); last_out = st; }
        put(d1);
        if (e->len3 == 3) put(od2);
        chan_seen |= (u16)(1u << ch);
        switch (hi) {
        case 0x90:
            if (d2) {
                noteon[ch][d1 >> 3] |= (u8)(1 << (d1 & 7));
                break;
            }
            /* velocite 0 = note off */
        case 0x80:
            noteon[ch][d1 >> 3] &= (u8)~(1 << (d1 & 7));
            break;
        case 0xB0:
            if (d1 == 120 || d1 == 123) memset(noteon[ch], 0, 16);
            break;
        }
        q_note_max();
        amp_kick();
        return 1;
    }
    if (st == 0xF0 || st == 0xF7) {
        if (xl_on) {                    /* traduction : seuls les SysEx Roland MT-32 passent */
            if (st == 0xF0) xl_sxskip = !(e->len >= 3 && e->data[0] == 0x41 && e->data[2] == 0x16);
            if (xl_sxskip) return 1;
        }
        if (st == 0xF0) {
            if (q_free() < 1) return 0;
            put(0xF0);
        }
        last_out = 0;
        pend_p = e->data;
        pend_n = e->len;
        pend_end = (e->len && e->data[e->len - 1] == 0xF7);
        flush_pend();
        return 1;
    }
    /* meta-evenements */
    if (e->meta == 0x51 && e->len == 3 && !fixed_tempo)
        set_tempo(((u32)e->data[0] << 16) | ((u32)e->data[1] << 8) | e->data[2]);
    else if (e->meta == 0x05 && e->len)
        lyric(e->data, e->len);
    else if (e->meta == 0x01 && e->len && (song->types & SMF_T_KAR) && e->data[0] != '@')
        lyric(e->data, e->len);
    return 1;
}

/* coupe le son : CC64 = 0 et CC123 sur chaque canal, puis note off une par une */
static void do_panic(void)
{
    while (panic == 1) {
        u8 c = panic_ch;
        if (q_free() < 6) goto out;
        put(0xB0 | c); put(64); put(0);
        put(0xB0 | c); put(123); put(0);
        if (++panic_ch == 16) { panic = 2; panic_ch = 0; panic_n = 0; last_out = 0; }
    }
    while (panic == 2) {
        u8 c = panic_ch, n = panic_n;
        if (noteon[c][n >> 3] & (1 << (n & 7))) {
            int need = 2 + ((0x80 | c) != last_out);
            if (q_free() < need) goto out;
            if ((0x80 | c) != last_out) { put(0x80 | c); last_out = 0x80 | c; }
            put(n); put(0);
            noteon[c][n >> 3] &= (u8)~(1 << (n & 7));
        }
        if (++panic_n == 128) {
            panic_n = 0;
            if (++panic_ch == 16) panic = 0;
        }
    }
out:
    q_note_max();
    amp_kick();
}

static void send_vol(void)
{
    u8 c;
    for (c = 0; c < 16 && vol_pend; c++) {
        if (!(vol_pend & (1u << c))) continue;
        if (q_free() < 3) break;
        put(0xB0 | c); put(7); put((u8)((u16)cc7[c] * master / 100));
        last_out = 0xB0 | c;
        vol_pend &= ~(1u << c);
    }
    amp_kick();
}

/* bascule de la traduction en cours de lecture : renvoyer les programmes */
static void send_prog(void)
{
    u8 c;
    for (c = 0; c < 16 && prog_pend; c++) {
        u8 st, d1, d2 = 0;
        if (!(prog_pend & (1u << c))) continue;
        if (q_free() < 2) break;
        prog_pend &= ~(1u << c);
        st = (u8)(0xC0 | c);
        d1 = pstat.program[c];
        if (xl_on && !xlate(&st, &d1, &d2)) continue;
        put(st); put(d1);
        last_out = st;
    }
    amp_kick();
}

static void start_panic(void)
{
    panic = 1;
    panic_ch = 0;
    last_out = 0;
    pend_n = 0;
    gate = 0;
}

static void do_cmd(void)
{
    switch (cmd) {
    case C_STOP:
        if (pstat.state == PS_PLAY || pstat.state == PS_PAUSE) start_panic();
        pstat.state = PS_STOP;
        break;
    case C_START:
        pstat.state = PS_PLAY;
        break;
    case C_PAUSE:
        if (pstat.state == PS_PLAY) { pstat.state = PS_PAUSE; start_panic(); }
        break;
    case C_RESUME:
        if (pstat.state == PS_PAUSE) pstat.state = PS_PLAY;
        break;
    case C_VOL:
        master = (u8)cmd_arg;
        vol_pend = chan_seen;
        break;
    case C_XLATE:
        if (xl_on != (u8)cmd_arg) {
            if (pstat.state == PS_PLAY || pstat.state == PS_PAUSE) start_panic();
            xl_on = (u8)cmd_arg;
            prog_pend = prog_seen;
            vol_pend = chan_seen;
        }
        break;
    }
    cmd = C_NONE;
}

/* ---------------------------------------------------------------- interruption */
static void tick_body(void)
{
    u32 el;
    int exact;
    u16 n;
    u8 was_play = (pstat.state == PS_PLAY);

    /* tours ecoules depuis le dernier passage */
    el = n_set - amp_cut + pending;
    exact = (amp_cut == 0 && pending == 0);
    amp_cut = 0;
    pending = 0;
    isr_n += el;

    /* l'ACIA n'emet pas alors qu'il le pourrait : passer en mode de secours */
    if (amp_poll)
        amp_poll_one();
    else if (!amp_txcount && amp_tx_on && !q_empty() && amp_q.tail == last_tail
             && (ACIA_CTRL & 2)) {
        if (++stall > 8) {
            amp_poll = 1;
            amp_tx_on = 0;
            ACIA_CTRL = 0x95;
        }
    } else
        stall = 0;
    last_tail = amp_q.tail;

    if (cmd) do_cmd();
    if (panic) { do_panic(); arm(panic ? drain_wait() : 1, 0); return; }
    if (pstat.state != PS_PLAY) {
        arm((amp_poll && !q_empty()) ? 1 : WIDLE, 0);
        return;
    }
    if (!was_play) { el = 0; exact = 0; }   /* reprise : l'arret ne compte pas */

    if (pend_n) flush_pend();
    if (vol_pend) send_vol();
    if (prog_pend && !panic) send_prog();

    /* delai apres SysEx (MT-32 ancien) : le temps du morceau est fige */
    if (gate == 1) {
        if (!q_empty() || amp_tx_on) { arm(drain_wait(), 0); return; }
        gate = 2;
        gate_t = isr_n + sx_delay;
    }
    if (gate == 2) {
        if ((s32)(isr_n - gate_t) < 0) { arm(gate_t - isr_n, 0); return; }
        gate = 0;
        exact = 0;
        el = 0;                         /* le delai ne compte pas dans le morceau */
    }

    advance(el, exact);

    if (pend_n) { pstat.late++; arm(drain_wait(), 0); return; }
    for (n = 0; n < 64; n++) {
        if (!seq_peek(&seq)) {          /* fin du morceau */
            pstat.state = PS_END;
            start_panic();
            arm(1, 0);
            return;
        }
        if (seq.ev.tick > cur) {
            /* plus rien de du : prevoir le prochain passage */
            if (vol_pend || (amp_poll && !q_empty()) || (!amp_txcount && !q_empty()))
                arm(1, 0);
            else
                arm(plan(seq.ev.tick), 1);
            return;
        }
        if (!emit(&seq.ev)) { pstat.late++; arm(drain_wait(), 0); return; }
        seq_commit(&seq);
        if (pend_n || gate) { arm(drain_wait(), 0); return; }
    }
    arm(1, 0);                          /* encore des evenements : au prochain tour */
}

/* appelee par irq.S quand le decompte tombe a zero */
void amp_tick(void)
{
    tick_body();
}

/* ---------------------------------------------------------------- superviseur */
static long sv_hz200(void) { return (long)HZ200; }

u32 player_hz200(void) { return (u32)Supexec(sv_hz200); }

static long sv_timera_busy(void) { return (MFP_TACR & 0x0F) ? 1 : 0; }

/* force un passage de l'interruption au prochain tour */
static long sv_poke(void)
{
    short sr;
    __asm__ volatile ("move.w %%sr,%0; or.w #0x0700,%%sr" : "=d"(sr));
    if (amp_wait > 1 && amp_wait < WBIG) {
        amp_cut += amp_wait - 1;
        amp_wait = 1;
    }
    __asm__ volatile ("move.w %0,%%sr" : : "d"(sr));
    return 0;
}

static long sv_install(void)
{
    kbdv_t *kv = (kbdv_t *)Kbdvbase();
    amp_old_midisys = kv->midisys;
    kv->midisys = (void *)amp_midisys;
    amp_old_acia = (void *)Setexc(VEC_ACIA, (long)amp_acia);
    return 0;
}

/* retire un gestionnaire d'une chaine XBRA (meme si d'autres se sont mis devant) */
static void xbra_remove(int vec, void (*h)(void), void **oldp)
{
    long *v = (long *)((long)vec * 4);
    long c = *v;
    if (c == (long)h) { *v = (long)*oldp; return; }
    while (c && !(c & 1)) {
        long *x = (long *)(c - 12);     /* "XBRA", id, ancien vecteur */
        if (x[0] != 0x58425241L) break;
        if (x[2] == (long)h) { x[2] = (long)*oldp; return; }
        c = x[2];
    }
}

static long sv_remove(void)
{
    kbdv_t *kv = (kbdv_t *)Kbdvbase();
    short sr;
    __asm__ volatile ("move.w %%sr,%0; or.w #0x0700,%%sr" : "=d"(sr));
    ACIA_CTRL = 0x95;
    amp_tx_on = 0;
    if (kv->midisys == (void *)amp_midisys) kv->midisys = amp_old_midisys;
    xbra_remove(VEC_ACIA, amp_acia, &amp_old_acia);
    xbra_remove(VEC_TIMERA, amp_timera, &amp_old_timera);
    __asm__ volatile ("move.w %0,%%sr" : : "d"(sr));
    return 0;
}

static long sv_kick(void) { amp_kick(); return 0; }

static int installed;

int player_active(void) { return installed; }
int player_txmode(void) { return amp_poll ? 1 : 0; }

/* fin brutale du programme (etv_term) : tout arreter et rendre les vecteurs, en superviseur */
long player_kill_sv(void)
{
    if (!installed) return 0;
    MFP_TACR = 0;
    *(volatile u8 *)0xfffffa07L &= ~0x20;   /* IERA : Timer A */
    *(volatile u8 *)0xfffffa13L &= ~0x20;   /* IMRA */
    sv_remove();
    installed = 0;
    return 0;
}

static int wait_cmd(u8 c, u16 arg)
{
    u32 t0;
    cmd_arg = arg;
    cmd = c;
    Supexec(sv_poke);
    t0 = player_hz200();
    while (cmd) {
        if (player_hz200() - t0 > 100) { cmd = C_NONE; return -1; }   /* 0,5 s */
    }
    return 0;
}

int player_init(void)
{
    if (installed) return PL_OK;
    if (Supexec(sv_timera_busy)) return PL_E_TIMERA;
    memset(&pstat, 0, sizeof(pstat));
    memset(cc7, 100, sizeof(cc7));
    amp_q.head = amp_q.tail = 0;
    amp_tx_on = amp_poll = 0;
    amp_cut = 0;
    pending = 0;
    inc = 1; nmax = 1;
    n_set = WIDLE;
    amp_wait = WIDLE;
    Supexec(sv_install);
    amp_old_timera = (void *)Setexc(VEC_TIMERA, -1L);
    Xbtimer(0, 7, 12, amp_timera);      /* /200, 12 : 2457600 / 2400 = 1024 Hz */
    installed = 1;
    return PL_OK;
}

void player_exit(void)
{
    u32 t0;
    if (!installed) return;
    player_stop();
    t0 = player_hz200();                /* laisser partir les notes off (1 s maxi) */
    while ((panic || !q_empty()) && player_hz200() - t0 < 200)
        ;
    Xbtimer(0, 0, 0, amp_timera);       /* arret du Timer A */
    (void)Jdisint(INT_TIMERA);
    Supexec(sv_remove);                 /* remet aussi les vecteurs $118 et $134 */
    installed = 0;
    if (trkmem) { mem_put(trkmem); trkmem = 0; }
    pstat.state = PS_STOP;
}

int player_start(const song_t *s)
{
    wait_cmd(C_STOP, 0);
    if (trkmem) { mem_put(trkmem); trkmem = 0; }
    trkmem = (seq_trk_t *)mem_get(SEQ_MEM(s->ntrk));
    if (!trkmem) return PL_E_MEM;
    song = s;
    seq_init(&seq, s, trkmem);
    div_ = s->div;
    fixed_tempo = s->fixed_tempo;
    set_tempo(fixed_tempo ? fixed_tempo : 500000UL);
    frac = 0;
    cur = 0;
    ptick = 0;
    pstat.lyr_head = pstat.lyr_tail = 0;
    memset((void *)pstat.level, 0, 16);
    memset((void *)pstat.program, 0, 16);
    memset((void *)pstat.bank, 0, 16);
    memset(cc7, 100, sizeof(cc7));
    pend_n = 0;
    gate = 0;
    chan_seen = s->chan_used;
    vol_pend = (master != 100) ? s->chan_used : 0;  /* volume reduit : l'appliquer des le debut */
    memset(xl_rng, 2, sizeof(xl_rng));              /* GM : 2 demi-tons par defaut */
    memset(xl_rpn, 0x7F, sizeof(xl_rpn));
    xl_sxskip = 0;
    prog_seen = prog_pend = 0;
    return wait_cmd(C_START, 0) ? PL_E_TIMERA : PL_OK;
}

u32 player_pos_ms(void)
{
    u32 t = ptick;                      /* tours de 1/1024 s */
    u32 w = amp_wait, n = n_set;
    if (pstat.state == PS_PLAY && w <= n && n < WIDLE)
        t += n - w;                     /* tours deja ecoules du decompte en cours */
    return (t >> 10) * 1000UL + ((t & 1023) * 1000UL >> 10);
}

/* position dans le morceau en ticks MIDI (affichage des notes) :
   tick courant + part ecoulee du decompte en cours (pas pendant un delai apres SysEx) */
u32 player_pos_tick(void)
{
    u32 c, f, w, n, i;
    int k;
    for (k = 0; k < 4; k++) {
        c = *(volatile u32 *)&cur;
        f = *(volatile u32 *)&frac;
        i = *(volatile u32 *)&inc;
        w = amp_wait;
        n = n_set;
        if (c == *(volatile u32 *)&cur) break;      /* pas d'interruption entre les lectures */
    }
    if (pstat.state == PS_PLAY && !gate && w <= n && n < WIDLE && n <= nmax)
        f += (n - w) * i;
    return c + (f >> FBITS);
}

/* traduction GM -> MT-32 : tables a fournir lecteur arrete ; on : bascule (aussi en cours de lecture) */
void player_xlate_setup(const u8 *chmap, const u8 *secondary, const u8 *prog, const u8 *drum)
{
    memcpy(xl_ch, chmap, 16);
    memcpy(xl_sec, secondary, 16);
    xl_prog = prog;
    xl_drum = drum;
}

void player_xlate(int on)
{
    on = on && xl_prog;
    if (!installed) { xl_on = (u8)on; return; }
    wait_cmd(C_XLATE, (u16)on);
}

void player_stop(void)   { if (installed) wait_cmd(C_STOP, 0); }
void player_pause(int on){ if (installed) wait_cmd(on ? C_PAUSE : C_RESUME, 0); }

void player_volume(int v)
{
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    if (!installed) { master = (u8)v; return; }     /* applique au prochain morceau */
    wait_cmd(C_VOL, (u16)v);
}

void player_sysex_delay(int ms)
{
    sx_delay = (u16)(((u32)ms * 1024 + 999) / 1000);
}

/* envoi direct (lecteur arrete) : reset, SysEx de bascule mt32-pi... */
void player_send(const u8 *msg, int len)
{
    u32 t0;
    if (!installed) return;             /* interruptions absentes : rien ne viderait la file */
    t0 = player_hz200();
    while (panic && player_hz200() - t0 < 200)  /* la coupure des notes doit finir avant */
        ;
    while (len > 0) {
        if (q_free() > 0) {             /* seul producteur quand la lecture est arretee */
            put(*msg++);
            len--;
        } else
            Supexec(sv_kick);
    }
    last_out = 0;
    Supexec(sv_kick);
}
