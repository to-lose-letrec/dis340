; boingi18.s -- boingi.c's list by hand for the J18: word(), grid(),
; ball() and rim(), as pcc's caller expects them. boingi.c is compiled
; with BOING_BY_HAND, which leaves all of its own out but boingi()
; itself, and makes global what these share with it: AT and END, the
; list's next word and its limit, and the tables of boingtab.h.
;
; The first two words of arguments come in R0 and R1 and the rest on
; the stack; R2 to R5 are kept. Each of grid(), ball() and rim() holds
; the list's next word in R4 and puts it back in AT as it leaves.
;
; The numbers below are boingtab.h's, by hand, and so are the
; brightnesses in the first word of each point. Numbers are octal, or
; decimal with a point after.

	.GLOBL WORD
	.GLOBL GRID
	.GLOBL BALL
	.GLOBL RIM

WALL_L=152.		; the wall, in screen units
WALL_R=872.
WALL_B=232.
WALL_T=808.
CELL=48.		; from one of its lines to the next
UPDOTS=144.		; dots four units apart in an upright
ACDOTS=180.		; and in a line across
FAN=4			; words to a floor line in BOING_FAN
ACROSS=15.		; words in BOING_ACROSS
REACH=124.		; the grid is cut this far from the ball's centre
RADIUS=116.
RIMLEN=142.		; words to a row of BOING_RIM
HALF=29.		; rows of dots above the ball's middle
PITCH=4			; units from a dot to the next

;	void word(boing_word w)
;
; One word onto the list, if there is room.
WORD:	MOVE R1,AT
	CAMLU R1,END		; skips when there is room
	 POP R6,{PC}
	MOVEM R0,(R1)+
	MOVEM R1,AT
	POP R6,{PC}

;	void grid(int x0, int y0)
;
; The wall's lines, each cut where the ball at x0,y0 is in front of it,
; the far part drawn from the far end inward so that its dots stay put
; as the ball moves; and the floor, which the ball never covers. All of
; it or none, if there is not room for all.
GRID:	PUSH R6,{R2,R3,R4,R5}
	MOVEM R0,CX
	MOVEM R1,CY
	MOVE R4,AT
	MOVE R0,END
	SUB R0,R4
	CAMGE R0,#400.
	 JRST GRID1

; The uprights, left to right, each with the floor line from its foot
	MOVE R5,#8.		; steps along y
	MOVE R0,#WALL_L
	MOVEM R0,LINE
	MOVE R0,#BOING_FAN
	MOVEM R0,FANP
UP:	MOVE R0,LINE
	SUB R0,CX
	MOVM R0,R0		; how far to the side of the ball it is
	CAML R0,#REACH
	 JRST UPALL
	PUSHJ R6,CHORD
	MOVE R0,CY
	SUB R0,#WALL_B
	CAMG R0,R2		; skips when the ball leaves some below it
	 JRST UP1
	ADD R0,#2
	SUB R0,R3
	LSH R0,#-2
	MOVE R2,R0
	MOVE R0,LINE
	MOVE R1,#WALL_B
	MOVE R3,#200000		; lit, upward
	PUSHJ R6,SEG
UP1:	MOVE R0,#WALL_T
	SUB R0,CY
	CAMG R0,DOWN		; and some above
	 JRST UP2
	ADD R0,#1
	SUB R0,DOWN
	LSH R0,#-2
	MOVE R2,R0
	MOVE R0,LINE
	MOVE R1,#WALL_T
	MOVE R3,#300000		; lit, downward
	PUSHJ R6,SEG
	JRST UP2
UPALL:	MOVE R0,LINE
	MOVE R1,#WALL_B
	MOVE R2,#UPDOTS
	MOVE R3,#200000
	PUSHJ R6,SEG
UP2:	MOVE R0,FANP
	MOVE R1,R4
	ADD R4,#FAN
	BLT R0,-1(R4)
	MOVEM R0,FANP
	MOVE R0,#CELL
	ADDM R0,LINE
	MOVE R0,LINE
	CAMG R0,#WALL_R
	 JRST UP

; The lines across, bottom to top
	MOVE R5,#0		; steps along x
	MOVE R0,#WALL_B
	MOVEM R0,LINE
AC:	MOVE R0,LINE
	SUB R0,CY
	MOVM R0,R0
	CAML R0,#REACH
	 JRST ACALL
	PUSHJ R6,CHORD
	MOVE R0,CX
	SUB R0,#WALL_L
	CAMG R0,R2		; skips when the ball leaves some to its left
	 JRST AC1
	ADD R0,#2
	SUB R0,R3
	LSH R0,#-2
	MOVE R2,R0
	MOVE R0,#WALL_L
	MOVE R1,LINE
	MOVE R3,#200000		; lit, rightward
	PUSHJ R6,SEG
AC1:	MOVE R0,#WALL_R
	SUB R0,CX
	CAMG R0,DOWN		; and some to its right
	 JRST AC2
	ADD R0,#1
	SUB R0,DOWN
	LSH R0,#-2
	MOVE R2,R0
	MOVE R0,#WALL_R
	MOVE R1,LINE
	MOVE R3,#200200		; lit, leftward
	PUSHJ R6,SEG
	JRST AC2
ACALL:	MOVE R0,#WALL_L
	MOVE R1,LINE
	MOVE R2,#ACDOTS
	MOVE R3,#200000
	PUSHJ R6,SEG
AC2:	MOVE R0,#CELL
	ADDM R0,LINE
	MOVE R0,LINE
	CAMG R0,#WALL_T
	 JRST AC

; The lines across the floor
	MOVE R0,#BOING_ACROSS
	MOVE R1,R4
	ADD R4,#ACROSS
	BLT R0,-1(R4)
	MOVEM R4,AT
GRID1:	POP R6,{R2,R3,R4,R5,PC}

; Half the stretch the ball hides of a line R0 units to its side, R0
; under REACH: rounded down in R2 and in DOWN, rounded up in R3. The
; tables are of bytes. Spoils R1.
CHORD:	MOVE R1,#[BOING_CHORD_DOWN*2]
	ADD R1,R0
	LDB R2,(R1)
	MOVEM R2,DOWN
	MOVE R1,#[BOING_CHORD_UP*2]
	ADD R1,R0
	LDB R3,(R1)
	POP R6,{PC}

; A lit line of R2 dots four units apart, from R0,R1: a point, and one
; vector word or two. R5 is 0 for a line along x and 8 for one along y,
; and R3 is a vector word with no count in it: lit, and the bit for
; steps backward. No dots, no line. Spoils R0 to R2.
SEG:	JUMPLE R2,SEG2
	IOR R1,#220000		; y, and another point word next
	MOVEM R1,1(R4)
	IOR R0,#100000		; x, unlit, and vectors next
	MOVEM R0,2(R4)
	MOVE R0,#20153		; scale 2, brightness 3, a point next
	MOVEM R0,(R4)
	ADD R4,#3
	CAMGE R2,#127.		; skips when one word cannot count them
	 JRST SEG1
	MOVE R0,R2
	LSH R0,#-1
	SUB R2,R0
	LSH R0,R5
	IOR R0,R3
	MOVEM R0,(R4)+		; half of them, and
SEG1:	LSH R2,R5
	IOR R2,R3
	IOR R2,#400000		; the rest, which escapes
	MOVEM R2,(R4)+
SEG2:	POP R6,{PC}

;	void ball(int x0, int y0, int spin)
;
; The ball's dots, turned by spin: 4000 is one square. Each row is a
; point at its first lit dot and then increments, in stretches that
; are all lit or all dark, as far as its last lit dot. A dot's entry
; in BOING_FILL and the turn, added, have bit 11 set where it is dark
; on the ball, which is lit on the screen.
;
; Four instructions a dot. In the row:
;	R0 dots left, the one at hand among them
;	R1 the dot at hand, and scratch
;	R2 the next dot's entry in BOING_FILL
;	R3 one past the entry the stretch began at, and scratch
;	R4 the list
;	R5 the turn
BALL:	PUSH R6,{R2,R3,R4,R5}
	MOVEM R0,CX
	SUB R1,#[HALF*PITCH]
	MOVEM R1,ROWY		; the bottom row's
	MOVE R5,5(R6)		; past four registers and the return
	MOVE R4,AT
	MOVE R2,#BOING_FILL
	MOVE R1,#BOING_HALF
	MOVEM R1,HP

ROW:	MOVE R1,HP
	MOVE R0,(R1)		; the dots either side of the middle one
	JUMPL R0,NEXT		; a row with none
	MOVE R1,R0
	ADD R1,#1
	LSH R1,#2
	ADD R1,CX
	MOVEM R1,PAST		; x a dot past the row's last
	LSH R0,#1
	ADD R0,#1		; the dots in the row
	MOVE R1,END
	SUB R1,R4
	CAML R1,#[2*HALF+4]	; skips unless there is room for the longest
	 JRST LEAD
	ADD R2,R0
	JRST NEXT

; Dark dots before the first lit one are passed over.
LEAD:	MOVE R1,(R2)+
	ADD R1,R5
	TDNE R1,#4000		; skips while dark
	 JRST POINT
	SOJG R0,LEAD
	JRST NEXT		; nothing lit in the row

; The first lit dot is a point; the rest of the row is increments.
POINT:	MOVE R1,#20154		; scale 2, brightness 4, a point next
	MOVEM R1,(R4)+
	MOVE R1,ROWY
	IOR R1,#220000		; y, and another point word next
	MOVEM R1,(R4)+
	MOVE R1,R0
	LSH R1,#2
	MOVN R1,R1
	ADD R1,PAST		; x: R0 dots back from past the end
	IOR R1,#142000		; lit, and increments next
	MOVEM R1,(R4)+
	MOVEM R4,FIRST
	SOJLE R0,FIN		; the point was the row's last dot
	MOVEA R3,1(R2)		; a stretch begins at the next
	MOVE R1,(R2)
	ADD R1,R5
	TDNN R1,#4000		; skips if it is lit
	 JRST DARK

LIT:	MOVE R1,(R2)+
	ADD R1,R5
	TDNN R1,#4000		; skips while lit
	 JRST LITEND
	SOJG R0,LIT
	SUB R3,#1		; lit to the row's end: its last dot counts
LITEND:	MOVE R1,R2
	SUB R1,R3		; the dots in the stretch
	MOVE R3,BOING_LIT_FIRST(R1)
	MOVEM R3,(R4)+		; a word with the odd ones
	MOVE R1,BOING_LIT_MORE(R1)
	MOVE R3,#304200
	JUMPA LITS(R1)		; and as many as it takes of three
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
LITS:	MOVE R3,R2		; a dark stretch begins with the dot at hand
	SOJLE R0,FIN

DARK:	MOVE R1,(R2)+
	ADD R1,R5
	TDNE R1,#4000		; skips while dark
	 JRST DRKEND
	SOJG R0,DARK
	JRST FIN		; dark to the row's end: not drawn
DRKEND:	MOVE R1,R2
	SUB R1,R3
	MOVE R3,BOING_DARK_FIRST(R1)
	MOVEM R3,(R4)+
	MOVE R1,BOING_DARK_MORE(R1)
	MOVE R3,#104210
	JUMPA DARKS(R1)		; as many as it takes of four
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
	MOVEM R3,(R4)+
DARKS:	MOVE R3,R2		; a lit stretch begins with the dot at hand
	SOJG R0,LIT
	SUB R3,#1		; which was the row's last
	JRST LITEND

; A row's end. The last word written was for a lit dot.
FIN:	MOVE R1,-1(R4)
	CAMN R4,FIRST		; skips when increments followed the point
	 JRST ALONE
	IOR R1,#400000		; the last of them escapes
	JRST LAST
ALONE:	AND R1,#637777		; a point by itself: parameters next
LAST:	MOVEM R1,-1(R4)
NEXT:	MOVE R1,#PITCH
	ADDM R1,ROWY
	AOS HP
	MOVE R1,HP
	CAME R1,#[BOING_HALF+2*HALF+1]
	 JRST ROW
	MOVEM R4,AT
	POP R6,{R2,R3,R4,R5,PC}

;	void rim(int x0, int y0)
;
; The ball's edge, in dots two units apart: a point at its rightmost
; dot, then one of four runs of increments made ready in BOING_RIM,
; by whether that point falls on an odd or an even dot each way.
RIM:	PUSH R6,{R2,R3,R4}
	ADD R0,#[RADIUS+1]
	ADD R1,#1
	MOVE R2,R0
	AND R2,#1
	LSH R2,#1
	MOVE R3,R1
	AND R3,#1
	IOR R2,R3		; which of the four
	MOVE R3,BOING_RIM_N(R2)	; and its length
	MOVE R4,END
	SUB R4,AT
	SUB R4,#3
	CAMGE R4,R3		; room for the point and the run?
	 JRST RIM1
	MOVE R4,AT
	AND R1,#777776		; the point is on an even dot
	IOR R1,#220000
	MOVEM R1,1(R4)
	AND R0,#777776
	IOR R0,#142000		; lit, and increments next
	MOVEM R0,2(R4)
	MOVE R0,#20137		; scale 1, brightness 7, a point next
	MOVEM R0,(R4)
	ADD R4,#3
	MOVE R0,R2
	IMUL R0,#RIMLEN
	ADD R0,#BOING_RIM	; from the run
	MOVE R1,R4		; to the list
	ADD R4,R3
	MOVEM R4,AT
	BLT R0,-1(R4)
RIM1:	POP R6,{R2,R3,R4,PC}

CX:	.BLKW 1			; the ball's centre
CY:	.BLKW 1
LINE:	.BLKW 1			; the grid line at hand: its x, or its y
FANP:	.BLKW 1			; its floor line in BOING_FAN
DOWN:	.BLKW 1			; half the stretch of it hidden, rounded down
ROWY:	.BLKW 1			; the row of dots at hand: its y,
PAST:	.BLKW 1			; x a dot past its last,
HP:	.BLKW 1			; its entry in BOING_HALF,
FIRST:	.BLKW 1			; and the list just past its point
