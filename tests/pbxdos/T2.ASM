org 100h
        mov eax, 1              ; straight into 386 mode
        mov ax, 251Ch           ; hook INT 1Ch (timer)
        mov dx, tick
        int 21h
.w:     cmp word [count], 5     ; wait for 5 ticks
        jb .w
        mov dx, ok1
        mov ah, 9
        int 21h
        mov ax, 2500h           ; hook INT 0 (divide error)
        mov dx, div0
        int 21h
        xor ecx, ecx
        mov eax, 5
        xor edx, edx
        div ecx                 ; -> div0
after:  mov dx, ok3
        mov ah, 9
        int 21h
        fninit                  ; x87 -> should stop (no FPU here)
        mov ax, 4C00h
        int 21h
tick:   inc word [cs:count]
        iret
div0:   mov dx, ok2
        mov ah, 9
        int 21h
        add sp, 6               ; drop the frame, go on after the DIV
        jmp after
count   dw 0
ok1     db 'timer ok', 13, 10, '$'
ok2     db 'div0 ok', 13, 10, '$'
ok3     db 'after ok', 13, 10, '$'
