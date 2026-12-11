**************************************************************
* AOOP.ASM - NBA JAM Recomp alley-oop service module.
*
* New code, linked after everything else so that no other address moves
* (tools/romhack/build_patch.sh makes the patch a Lua mod applies at start).
*
* plyr_main (PLYR.ASM) calls aoop_tick once for each player each frame, in
* that player's own process (A13 = his PROC) in place of its first
* "MOVE @HALT,A0". A Lua mod writes a command and a player number into the
* mailbox below; the player it names does the command in his own process:
*
*   aoop_cmd   0 nothing   1 start a jump (plyr_startjmp, as the shoot
*              button does)   2 play the sequence aoop_arg (plyr_setseq,
*              turned the way he faces)
*   aoop_pnum  the player 0-3
*   aoop_arg   the sequence number for command 2
*
* The command is cleared when it is taken.
**************************************************************
	.option	b,d,l,t
	.mnolist

	.include	"gsp.equ"
	.include	"shawn.hdr"

; two fields of the player process (PLYR.EQU, bit offsets from his PROC; PLYR.EQU itself holds
; tables, so it is not included here)
plyr_num	.equ	100h
plyr_dir	.equ	3d0h

	.def	aoop_tick,aoop_cmd,aoop_pnum,aoop_arg
	.ref	plyr_setseq,plyr_startjmp
	.ref	HALT

aoop_cmd	.usect	"aoopvars",16
aoop_pnum	.usect	"aoopvars",16
aoop_arg	.usect	"aoopvars",16

	.sect	"aoopcode"
	.even

aoop_tick
	PUSH	a0,a1,a2,a3,a4,a5,a6,a7
	move	@aoop_cmd,a0
	jrz	aoop_done
	move	*a13(plyr_num),a1
	move	@aoop_pnum,a2
	cmp	a1,a2
	jrnz	aoop_done			;another player's command
	clr	a1
	move	a1,@aoop_cmd		;taken
	subk	1,a0
	jrz	aoop_jump
	subk	1,a0
	jrnz	aoop_done
	move	@aoop_arg,a0		;2: a sequence
	move	*a13(plyr_dir),a7
	calla	plyr_setseq
	jruc	aoop_done
aoop_jump
	calla	plyr_startjmp
aoop_done
	PULL	a0,a1,a2,a3,a4,a5,a6,a7
	move	@HALT,a0
	rets
