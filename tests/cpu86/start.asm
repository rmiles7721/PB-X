; Minimal start-up for cputest: set up DS/SS from DGROUP, call
; test_main_, then exit with INT 21h AH=4Ch.  No C library.
.8086
DGROUP GROUP _DATA, CONST, CONST2, _BSS, STACK

_TEXT  SEGMENT BYTE PUBLIC 'CODE'
       ASSUME CS:_TEXT
       EXTRN test_main_ : FAR
       PUBLIC _start
_start:
       mov  ax, DGROUP
       mov  ds, ax
       mov  ss, ax
       mov  sp, OFFSET DGROUP:stack_top
       call test_main_
       mov  ah, 4Ch
       int  21h
_TEXT  ENDS

_DATA  SEGMENT WORD PUBLIC 'DATA'
_DATA  ENDS
CONST  SEGMENT WORD PUBLIC 'DATA'
CONST  ENDS
CONST2 SEGMENT WORD PUBLIC 'DATA'
CONST2 ENDS
_BSS   SEGMENT WORD PUBLIC 'BSS'
_BSS   ENDS
STACK  SEGMENT PARA STACK 'STACK'
       db 4096 dup(?)
stack_top LABEL WORD
STACK  ENDS

       END _start
