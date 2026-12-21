.8086
DGROUP GROUP _DATA, _BSS

_TEXT SEGMENT WORD PUBLIC 'CODE'
ASSUME CS:_TEXT, DS:DGROUP

EXTRN _pbxmain:FAR
PUBLIC _datatable_ptr

; ---- PEX header: the loader finds it 16 bytes before CS:IP
        dd 0              ; destructors (header-8)
        dd 0              ; constructors (header-4)
header  dw 4250h
        dd pexentry
        dd functable
        dd datatable
        dw 215
start:  mov ax,4C01h      ; run under DOS: just exit
        int 21h

pexentry PROC FAR
        push bp
        mov bp,sp
        push ds
        mov ax,DGROUP
        mov ds,ax
        push word ptr [bp+10]
        push word ptr [bp+8]
        push word ptr [bp+6]
        call _pbxmain
        add sp,6
        pop ds
        pop bp
        retf
pexentry ENDP

functable dd 229 dup(0)

PUBLIC _PB_printf
_PB_printf PROC FAR
        call dword ptr cs:functable+108
        retf
_PB_printf ENDP

PUBLIC _PB_FirstMessage
_PB_FirstMessage PROC FAR
        call dword ptr cs:functable+680
        retf
_PB_FirstMessage ENDP

PUBLIC _PB_ShowMessage
_PB_ShowMessage PROC FAR
        call dword ptr cs:functable+672
        retf
_PB_ShowMessage ENDP

PUBLIC _PB_MarkMessage
_PB_MarkMessage PROC FAR
        call dword ptr cs:functable+696
        retf
_PB_MarkMessage ENDP

PUBLIC _PB_ListMarkedMessages
_PB_ListMarkedMessages PROC FAR
        call dword ptr cs:functable+704
        retf
_PB_ListMarkedMessages ENDP

PUBLIC _PB_ReadMarkedMessages
_PB_ReadMarkedMessages PROC FAR
        call dword ptr cs:functable+700
        retf
_PB_ReadMarkedMessages ENDP

PUBLIC _PB_MsgEd
_PB_MsgEd PROC FAR
        call dword ptr cs:functable+556
        retf
_PB_MsgEd ENDP

PUBLIC _PB_PostMessage
_PB_PostMessage PROC FAR
        call dword ptr cs:functable+548
        retf
_PB_PostMessage ENDP

PUBLIC _PB_WaitKey
_PB_WaitKey PROC FAR
        call dword ptr cs:functable+528
        retf
_PB_WaitKey ENDP

PUBLIC _PB_CreateMessageTextString
_PB_CreateMessageTextString PROC FAR
        call dword ptr cs:functable+736
        retf
_PB_CreateMessageTextString ENDP

PUBLIC _PB_HighMsg
_PB_HighMsg PROC FAR
        call dword ptr cs:functable+832
        retf
_PB_HighMsg ENDP

PUBLIC _PB_strlen
_PB_strlen PROC FAR
        call dword ptr cs:functable+420
        retf
_PB_strlen ENDP

_TEXT ENDS

_DATA SEGMENT WORD PUBLIC 'DATA'
datatable dd 21 dup(0)
_datatable_ptr dd datatable
_DATA ENDS

_BSS SEGMENT WORD PUBLIC 'BSS'
_BSS ENDS

STACK SEGMENT PARA STACK 'STACK'
        db 2048 dup(?)
STACK ENDS

END start
