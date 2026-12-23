; prints a line, then spins without reading keys or the modem (LOTF-like)
org 100h
        mov dx, msg
        mov ah, 9
        int 21h
spin:   sti
        jmp spin
msg     db 'SPIN running', 13, 10, '$'
