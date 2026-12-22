org 100h
        mov ax, 250Ch           ; hook IRQ 4 (INT 0Ch)
        mov dx, isr
        int 21h
        mov dx, 3FBh            ; LCR: 8N1, DLAB on, 38400
        mov al, 83h
        out dx, al
        mov dx, 3F8h
        mov al, 3
        out dx, al
        inc dx
        xor al, al
        out dx, al
        mov dx, 3FBh
        mov al, 03h
        out dx, al
        mov dx, 3FAh            ; FIFO on
        mov al, 0C7h
        out dx, al
        in al, dx               ; IIR: C0 = 16550
        mov [iir], al
        mov dx, 3F9h            ; IER: receive
        mov al, 1
        out dx, al
        mov dx, 3FCh            ; MCR: DTR RTS OUT2
        mov al, 0Bh
        out dx, al
        in al, 21h              ; unmask IRQ 4
        and al, 0EFh
        out 21h, al
        sti
        mov si, msg
        call puts
        mov eax, 1              ; 386 from here
main:   mov bx, [tail]
        cmp bx, [head]
        je main
        mov al, [buf+bx]
        inc bx
        and bx, 63
        mov [tail], bx
        cmp al, 'q'
        je done
        call putc
        jmp main
done:   mov si, bye
        call puts
        mov al, [iir]
        and al, 0C0h
        mov ah, 4Ch
        cmp al, 0C0h
        mov al, 1               ; errorlevel 1 = FIFO seen
        je .x
        mov al, 0
.x:     int 21h
putc:   push dx                 ; wait for THRE, send AL
        push ax
        mov dx, 3FDh
.w:     in al, dx
        test al, 20h
        jz .w
        pop ax
        mov dx, 3F8h
        out dx, al
        pop dx
        ret
puts:   lodsb
        or al, al
        jz .r
        call putc
        jmp puts
.r:     ret
isr:    push ax
        push bx
        push dx
        mov dx, 3FAh
        in al, dx               ; IIR
        mov dx, 3F8h
        in al, dx               ; RBR
        mov bx, [cs:head]
        mov [cs:buf+bx], al
        inc bx
        and bx, 63
        mov [cs:head], bx
        mov al, 20h             ; EOI
        out 20h, al
        pop dx
        pop bx
        pop ax
        iret
head    dw 0
tail    dw 0
iir     db 0
msg     db 'UART door ready', 13, 10, 0
bye     db 13, 10, 'bye', 13, 10, 0
buf     times 64 db 0
