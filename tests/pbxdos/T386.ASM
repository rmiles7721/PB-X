org 100h
        mov dx, hello
        mov ah, 9
        int 21h                 ; 8086 code first (runs on cpu86)
        mov eax, 12345678h
        shl eax, 4              ; 23456780
        call hex32
        mov ebx, 0FFFFFFFEh
        movzx ecx, bl           ; 000000FE
        mov eax, ecx
        call hex32
        mov eax, 1000h
        imul eax, eax, 1000h    ; 01000000
        call hex32
        mov eax, 0AABBCCDDh
        mov edx, 11223344h
        shld eax, edx, 8        ; BBCCDD11
        call hex32
        mov eax, 80h
        bsf ecx, eax            ; 7
        mov eax, ecx
        call hex32
        xor eax, eax
        cmp ecx, 7
        sete al                 ; 1
        call hex32
        mov ax, 0B800h
        mov fs, ax
        mov dword [fs:0], 41424344h
        mov eax, [fs:0]         ; 41424344
        call hex32
        push dword 0DEADBEEFh
        pop eax
        call hex32              ; DEADBEEF
        mov ecx, 3
        xor eax, eax
lp:     add eax, 10000000h
        loop lp
        call hex32              ; 30000000
        mov ax, 4C07h
        int 21h
hex32:  pushad
        mov cx, 8
.l:     rol eax, 4
        mov ebx, eax
        and bx, 0Fh
        mov dl, [digits+bx]
        push eax
        mov ah, 2
        int 21h
        pop eax
        loop .l
        mov dl, 13
        mov ah, 2
        int 21h
        mov dl, 10
        int 21h
        popad
        ret
digits  db '0123456789ABCDEF'
hello   db 'T386 start', 13, 10, '$'
