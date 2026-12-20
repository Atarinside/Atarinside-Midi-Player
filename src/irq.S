| Copyright (c) 2026 Atarinside.com - GPL v2 ou ulterieure / GPL v2 or later (voir/see LICENSE)
| Atarinside Midi Player - routines d'interruption
|
| _amp_timera : Timer A du MFP (1024 Hz). Decompte seulement (environ 120 cycles) ;
|   quand le compte tombe a zero : traitement en C (_amp_tick) a IPL 5, pour
|   laisser passer clavier, souris, MIDI et Timer C pendant ce temps.
|
| _amp_acia : interruption des ACIA (vecteur $118, clavier + MIDI).
|   Voie rapide : l'ACIA MIDI est pret a emettre, rien d'autre n'est en attente :
|   envoie l'octet suivant de la file et ressort. Sinon : gestionnaire du systeme.
| _amp_midisys : remplace Kbdvbase->midisys, appele par le gestionnaire du
|   systeme : meme travail, puis gestionnaire MIDI d'origine (reception).
| _amp_kick : active l'interruption d'emission (file non vide).
|
| File de sortie _amp_q : .w tete (ecrite par le Timer A), .w queue (ecrite ici),
| puis 2048 octets. Un seul producteur, un seul consommateur, index sur des mots :
| pas besoin de verrou.

ACIA_KCTL = 0xfffffc00          | ACIA clavier : etat
ACIA_CTRL = 0xfffffc04          | ACIA MIDI : etat / controle
ACIA_DATA = 0xfffffc06
MFP_GPIP  = 0xfffffa01
MFP_ISRA  = 0xfffffa0f
MFP_ISRB  = 0xfffffa11
CTRL_IDLE = 0x95                | reception en interruption, 8N1, /16 (valeur du TOS)
CTRL_TX   = 0xb5                | idem + interruption d'emission
QMASK     = 2047

	.text
	.even

| ================================================================ Timer A
| _amp_wait : nombre d'interruptions avant le prochain travail (prepare par le C).
| Pendant le traitement C, il vaut WBIG : les interruptions qui arrivent quand
| meme le decrementent, et le C les compte a la fin (rien n'est perdu).
WBIG = 0x40000000
	.ascii	"XBRAAMPL"
	.globl	_amp_old_timera
_amp_old_timera:
	.long	0
	.globl	_amp_timera
_amp_timera:
	bclr	#5,MFP_ISRA		| fin d'interruption Timer A
	subq.l	#1,_amp_wait
	bne.s	9f			| rien a faire ce tour-ci
	move.l	#WBIG,_amp_wait
	movem.l	%d0-%d2/%a0-%a2,-(%sp)
	move.w	#0x2500,%sr		| IPL 5 : les autres interruptions passent
	jsr	_amp_tick
	move.w	#0x2600,%sr
	movem.l	(%sp)+,%d0-%d2/%a0-%a2
9:	rte

| ================================================================ ACIA ($118)
	.ascii	"XBRAAMPL"
	.globl	_amp_old_acia
_amp_old_acia:
	.long	0
	.globl	_amp_acia
_amp_acia:
	tst.b	_amp_tx_on
	beq.s	9f
	movem.l	%d0/%a0,-(%sp)
	move.b	ACIA_CTRL,%d0
	btst	#0,%d0			| octet MIDI recu : laisser faire le systeme
	bne.s	8f
	btst	#1,%d0			| registre d'emission libre ?
	beq.s	8f
	lea	_amp_q,%a0
	move.w	2(%a0),%d0
	cmp.w	(%a0),%d0
	beq.s	3f
	move.b	4(%a0,%d0.w),ACIA_DATA
	addq.w	#1,%d0
	and.w	#QMASK,%d0
	move.w	%d0,2(%a0)
	addq.l	#1,_amp_txcount
	bra.s	4f
3:	move.b	#CTRL_IDLE,ACIA_CTRL	| file vide : plus d'interruption d'emission
	sf	_amp_tx_on
4:	btst	#4,MFP_GPIP		| ligne relachee = rien d'autre en attente
	beq.s	8f
	bclr	#6,MFP_ISRB		| fin d'interruption ACIA
	addq.l	#1,_amp_dbg_fast
	movem.l	(%sp)+,%d0/%a0
	rte
8:	movem.l	(%sp)+,%d0/%a0
9:	addq.l	#1,_amp_dbg_chain
	move.l	_amp_old_acia,-(%sp)	| gestionnaire du systeme
	rts

| ================================================================ midisys
	.ascii	"XBRAAMPL"
	.globl	_amp_old_midisys
_amp_old_midisys:
	.long	0
	.globl	_amp_midisys
_amp_midisys:
	movem.l	%d0/%a0,-(%sp)
	move.b	ACIA_CTRL,%d0
	btst	#1,%d0			| TDRE : registre d'emission libre ?
	beq.s	9f
	tst.b	_amp_tx_on
	beq.s	8f
	lea	_amp_q,%a0
	move.w	2(%a0),%d0
	cmp.w	(%a0),%d0
	beq.s	8f
	move.b	4(%a0,%d0.w),ACIA_DATA
	addq.w	#1,%d0
	and.w	#QMASK,%d0
	move.w	%d0,2(%a0)
	addq.l	#1,_amp_txcount
	bra.s	9f
8:	move.b	#CTRL_IDLE,ACIA_CTRL	| rien a envoyer : plus d'interruption d'emission
	sf	_amp_tx_on
9:	movem.l	(%sp)+,%d0/%a0
	move.l	_amp_old_midisys,-(%sp)	| gestionnaire d'origine (reception)
	rts

| ================================================================ relance
| a appeler en superviseur
	.globl	_amp_kick
_amp_kick:
	move.w	%sr,%d1
	or.w	#0x0700,%sr
	tst.b	_amp_tx_on
	bne.s	1f
	tst.b	_amp_poll
	bne.s	1f
	st	_amp_tx_on
	move.b	#CTRL_TX,ACIA_CTRL
1:	move.w	%d1,%sr
	rts

| ================================================================ mode de secours
| envoi d'un octet si l'ACIA est libre (appele depuis le Timer A)
	.globl	_amp_poll_one
_amp_poll_one:
	move.b	ACIA_CTRL,%d0
	btst	#1,%d0
	beq.s	1f
	lea	_amp_q,%a0
	move.w	2(%a0),%d0
	cmp.w	(%a0),%d0
	beq.s	1f
	move.b	4(%a0,%d0.w),ACIA_DATA
	addq.w	#1,%d0
	and.w	#QMASK,%d0
	move.w	%d0,2(%a0)
	addq.l	#1,_amp_txcount
1:	rts

| ================================================================ donnees
	.bss
	.even
	.globl	_amp_q
_amp_q:		.space	4+2048
	.globl	_amp_txcount, _amp_wait
_amp_txcount:	.space	4
_amp_wait:	.space	4		| interruptions avant le prochain travail
	.globl	_amp_dbg_fast, _amp_dbg_chain
_amp_dbg_fast:	.space	4
_amp_dbg_chain:	.space	4
	.globl	_amp_tx_on, _amp_poll
_amp_tx_on:	.space	1
_amp_poll:	.space	1
	.even

