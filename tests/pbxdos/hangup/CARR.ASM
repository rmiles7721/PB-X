; prints a line, then watches the carrier (FOSSIL status) and exits 7 when it drops
org 100h
        mov dx, msg
        mov ah, 9
        int 21h
again:  mov ah, 3
        xor dx, dx
        int 14h
        test al, 80h
        jnz again
        mov ax, 4C07h
        int 21h
msg     db 'CARR running', 13, 10, '$'
