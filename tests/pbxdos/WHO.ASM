org 100h
        mov es, [2Ch]           ; environment
        xor di, di
.s:     cmp word [es:di], 0     ; find the double NUL
        je .f
        inc di
        jmp .s
.f:     add di, 4               ; skip NUL NUL and the count word
.p:     mov dl, [es:di]
        or dl, dl
        jz .e
        mov ah, 2
        int 21h
        inc di
        jmp .p
.e:     mov ax, 4C00h
        int 21h
