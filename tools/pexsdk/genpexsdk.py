#!/usr/bin/env python3
"""Generate pexsdk.asm: PEX header, entry, function table and one stub per
ProBoard 2.22 PEX function (slot order from src/pex/pex_functions.inc),
so ProBoard SDK C sources build with Open Watcom instead of Turbo C."""
import re, sys, os
inc = os.path.join(os.path.dirname(__file__), '..', '..', 'src', 'pex', 'pex_functions.inc')
names = re.findall(r'"([^"]+)"', open(inc).read())
out = ['.8086', 'DGROUP GROUP _DATA, _BSS',
       "_DATA SEGMENT WORD PUBLIC 'DATA'", '_DATA ENDS', "_BSS SEGMENT WORD PUBLIC 'BSS'", '_BSS ENDS',
       "_TEXT SEGMENT WORD PUBLIC 'CODE'", 'ASSUME CS:_TEXT, DS:DGROUP', '',
       'EXTRN _pex_start:FAR', 'PUBLIC _pex_datatable', '',
       '; ---- PEX header: the loader finds it 16 bytes before CS:IP',
       '        dd 0              ; destructors (header-8)',
       '        dd 0              ; constructors (header-4)',
       'header  dw 4250h', '        dd pexentry', '        dd functable', '        dd datatable', '        dw 215',
       'start:  mov ax,4C01h      ; run under DOS: just exit', '        int 21h', '',
       'pexentry PROC FAR', '        push bp', '        mov bp,sp', '        push ds',
       '        mov ax,DGROUP', '        mov ds,ax',
       '        push word ptr [bp+10]', '        push word ptr [bp+8]', '        push word ptr [bp+6]',
       '        call _pex_start', '        add sp,6', '        pop ds', '        pop bp', '        retf',
       'pexentry ENDP', '',
       '_pex_datatable PROC FAR', '        mov ax,offset datatable', '        mov dx,cs', '        retf', '_pex_datatable ENDP', '',
       f'functable dd {len(names)} dup(0)', 'datatable dd 21 dup(0)', '']
for i, n in enumerate(names):
    out += [f'PUBLIC _{n}', f'_{n} PROC FAR', f'        call dword ptr cs:functable+{i * 4}', '        retf', f'_{n} ENDP', '']
out += ['_TEXT ENDS', '',
        '; a stack segment after _BSS, so the linker counts _BSS in the memory the',
        '; PEX needs (MZ minimum allocation) - the PEX runs on ProBoard\'s stack',
        "STACK SEGMENT PARA STACK 'STACK'", '        db 16 dup(?)', 'STACK ENDS', 'END start']
open(sys.argv[1] if len(sys.argv) > 1 else 'pexsdk.asm', 'w').write('\n'.join(out) + '\n')
print(len(names), 'functions')
