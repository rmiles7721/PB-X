org 100h
w:      mov dx, 3FDh
        in al, dx
        test al, 1
        jz w
        mov dx, 3F8h
        in al, dx
        out dx, al
        mov ax, 4C00h
        int 21h
