.8086
DGROUP GROUP _DATA, _BSS
_DATA SEGMENT WORD PUBLIC 'DATA'
_DATA ENDS
_BSS SEGMENT WORD PUBLIC 'BSS'
_BSS ENDS
_TEXT SEGMENT WORD PUBLIC 'CODE'
ASSUME CS:_TEXT, DS:DGROUP

EXTRN _pex_start:FAR
PUBLIC _pex_datatable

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
        call _pex_start
        add sp,6
        pop ds
        pop bp
        retf
pexentry ENDP

_pex_datatable PROC FAR
        mov ax,offset datatable
        mov dx,cs
        retf
_pex_datatable ENDP

functable dd 229 dup(0)
datatable dd 21 dup(0)

PUBLIC _l_mul
_l_mul PROC FAR
        call dword ptr cs:functable+0
        retf
_l_mul ENDP

PUBLIC _l_div
_l_div PROC FAR
        call dword ptr cs:functable+4
        retf
_l_div ENDP

PUBLIC _l_mod
_l_mod PROC FAR
        call dword ptr cs:functable+8
        retf
_l_mod ENDP

PUBLIC _ul_div
_ul_div PROC FAR
        call dword ptr cs:functable+12
        retf
_ul_div ENDP

PUBLIC _ul_mod
_ul_mod PROC FAR
        call dword ptr cs:functable+16
        retf
_ul_mod ENDP

PUBLIC _l_shl
_l_shl PROC FAR
        call dword ptr cs:functable+20
        retf
_l_shl ENDP

PUBLIC _l_shr
_l_shr PROC FAR
        call dword ptr cs:functable+24
        retf
_l_shr ENDP

PUBLIC _ul_shl
_ul_shl PROC FAR
        call dword ptr cs:functable+28
        retf
_ul_shl ENDP

PUBLIC _ul_shr
_ul_shr PROC FAR
        call dword ptr cs:functable+32
        retf
_ul_shr ENDP

PUBLIC _fopen
_fopen PROC FAR
        call dword ptr cs:functable+36
        retf
_fopen ENDP

PUBLIC _freopen
_freopen PROC FAR
        call dword ptr cs:functable+40
        retf
_freopen ENDP

PUBLIC _fseek
_fseek PROC FAR
        call dword ptr cs:functable+44
        retf
_fseek ENDP

PUBLIC _ftell
_ftell PROC FAR
        call dword ptr cs:functable+48
        retf
_ftell ENDP

PUBLIC _fgets
_fgets PROC FAR
        call dword ptr cs:functable+52
        retf
_fgets ENDP

PUBLIC _fgetc
_fgetc PROC FAR
        call dword ptr cs:functable+56
        retf
_fgetc ENDP

PUBLIC _fflush
_fflush PROC FAR
        call dword ptr cs:functable+60
        retf
_fflush ENDP

PUBLIC _fclose
_fclose PROC FAR
        call dword ptr cs:functable+64
        retf
_fclose ENDP

PUBLIC _fputs
_fputs PROC FAR
        call dword ptr cs:functable+68
        retf
_fputs ENDP

PUBLIC _getc
_getc PROC FAR
        call dword ptr cs:functable+72
        retf
_getc ENDP

PUBLIC _getchar
_getchar PROC FAR
        call dword ptr cs:functable+76
        retf
_getchar ENDP

PUBLIC _gets
_gets PROC FAR
        call dword ptr cs:functable+80
        retf
_gets ENDP

PUBLIC _fputc
_fputc PROC FAR
        call dword ptr cs:functable+84
        retf
_fputc ENDP

PUBLIC _putc
_putc PROC FAR
        call dword ptr cs:functable+88
        retf
_putc ENDP

PUBLIC _putchar
_putchar PROC FAR
        call dword ptr cs:functable+92
        retf
_putchar ENDP

PUBLIC _puts
_puts PROC FAR
        call dword ptr cs:functable+96
        retf
_puts ENDP

PUBLIC _fread
_fread PROC FAR
        call dword ptr cs:functable+100
        retf
_fread ENDP

PUBLIC _fwrite
_fwrite PROC FAR
        call dword ptr cs:functable+104
        retf
_fwrite ENDP

PUBLIC _printf
_printf PROC FAR
        call dword ptr cs:functable+108
        retf
_printf ENDP

PUBLIC _fprintf
_fprintf PROC FAR
        call dword ptr cs:functable+112
        retf
_fprintf ENDP

PUBLIC _vfprintf
_vfprintf PROC FAR
        call dword ptr cs:functable+116
        retf
_vfprintf ENDP

PUBLIC _vprintf
_vprintf PROC FAR
        call dword ptr cs:functable+120
        retf
_vprintf ENDP

PUBLIC _sprintf
_sprintf PROC FAR
        call dword ptr cs:functable+124
        retf
_sprintf ENDP

PUBLIC _vsprintf
_vsprintf PROC FAR
        call dword ptr cs:functable+128
        retf
_vsprintf ENDP

PUBLIC _setbuf
_setbuf PROC FAR
        call dword ptr cs:functable+132
        retf
_setbuf ENDP

PUBLIC _setvbuf
_setvbuf PROC FAR
        call dword ptr cs:functable+136
        retf
_setvbuf ENDP

PUBLIC _rename
_rename PROC FAR
        call dword ptr cs:functable+140
        retf
_rename ENDP

PUBLIC _rewind
_rewind PROC FAR
        call dword ptr cs:functable+144
        retf
_rewind ENDP

PUBLIC _clearerr
_clearerr PROC FAR
        call dword ptr cs:functable+148
        retf
_clearerr ENDP

PUBLIC _feof
_feof PROC FAR
        call dword ptr cs:functable+152
        retf
_feof ENDP

PUBLIC _isalnum
_isalnum PROC FAR
        call dword ptr cs:functable+156
        retf
_isalnum ENDP

PUBLIC _isalpha
_isalpha PROC FAR
        call dword ptr cs:functable+160
        retf
_isalpha ENDP

PUBLIC _iscntrl
_iscntrl PROC FAR
        call dword ptr cs:functable+164
        retf
_iscntrl ENDP

PUBLIC _isdigit
_isdigit PROC FAR
        call dword ptr cs:functable+168
        retf
_isdigit ENDP

PUBLIC _isgraph
_isgraph PROC FAR
        call dword ptr cs:functable+172
        retf
_isgraph ENDP

PUBLIC _islower
_islower PROC FAR
        call dword ptr cs:functable+176
        retf
_islower ENDP

PUBLIC _isprint
_isprint PROC FAR
        call dword ptr cs:functable+180
        retf
_isprint ENDP

PUBLIC _ispunct
_ispunct PROC FAR
        call dword ptr cs:functable+184
        retf
_ispunct ENDP

PUBLIC _isspace
_isspace PROC FAR
        call dword ptr cs:functable+188
        retf
_isspace ENDP

PUBLIC _isupper
_isupper PROC FAR
        call dword ptr cs:functable+192
        retf
_isupper ENDP

PUBLIC _isxdigit
_isxdigit PROC FAR
        call dword ptr cs:functable+196
        retf
_isxdigit ENDP

PUBLIC _toupper
_toupper PROC FAR
        call dword ptr cs:functable+200
        retf
_toupper ENDP

PUBLIC _tolower
_tolower PROC FAR
        call dword ptr cs:functable+204
        retf
_tolower ENDP

PUBLIC _int86
_int86 PROC FAR
        call dword ptr cs:functable+208
        retf
_int86 ENDP

PUBLIC _int86x
_int86x PROC FAR
        call dword ptr cs:functable+212
        retf
_int86x ENDP

PUBLIC _intdos
_intdos PROC FAR
        call dword ptr cs:functable+216
        retf
_intdos ENDP

PUBLIC _intdosx
_intdosx PROC FAR
        call dword ptr cs:functable+220
        retf
_intdosx ENDP

PUBLIC _dos_findfirst
_dos_findfirst PROC FAR
        call dword ptr cs:functable+224
        retf
_dos_findfirst ENDP

PUBLIC _dos_findnext
_dos_findnext PROC FAR
        call dword ptr cs:functable+228
        retf
_dos_findnext ENDP

PUBLIC _read
_read PROC FAR
        call dword ptr cs:functable+232
        retf
_read ENDP

PUBLIC _write
_write PROC FAR
        call dword ptr cs:functable+236
        retf
_write ENDP

PUBLIC _open
_open PROC FAR
        call dword ptr cs:functable+240
        retf
_open ENDP

PUBLIC _creat
_creat PROC FAR
        call dword ptr cs:functable+244
        retf
_creat ENDP

PUBLIC _close
_close PROC FAR
        call dword ptr cs:functable+248
        retf
_close ENDP

PUBLIC _unlink
_unlink PROC FAR
        call dword ptr cs:functable+252
        retf
_unlink ENDP

PUBLIC _remove
_remove PROC FAR
        call dword ptr cs:functable+256
        retf
_remove ENDP

PUBLIC _chsize
_chsize PROC FAR
        call dword ptr cs:functable+260
        retf
_chsize ENDP

PUBLIC _dup
_dup PROC FAR
        call dword ptr cs:functable+264
        retf
_dup ENDP

PUBLIC _dup2
_dup2 PROC FAR
        call dword ptr cs:functable+268
        retf
_dup2 ENDP

PUBLIC _lseek
_lseek PROC FAR
        call dword ptr cs:functable+272
        retf
_lseek ENDP

PUBLIC _access
_access PROC FAR
        call dword ptr cs:functable+276
        retf
_access ENDP

PUBLIC _filesize
_filesize PROC FAR
        call dword ptr cs:functable+280
        retf
_filesize ENDP

PUBLIC _filelength
_filelength PROC FAR
        call dword ptr cs:functable+284
        retf
_filelength ENDP

PUBLIC _isatty
_isatty PROC FAR
        call dword ptr cs:functable+288
        retf
_isatty ENDP

PUBLIC _atoi
_atoi PROC FAR
        call dword ptr cs:functable+292
        retf
_atoi ENDP

PUBLIC _atol
_atol PROC FAR
        call dword ptr cs:functable+296
        retf
_atol ENDP

PUBLIC _strtol
_strtol PROC FAR
        call dword ptr cs:functable+300
        retf
_strtol ENDP

PUBLIC _rand
_rand PROC FAR
        call dword ptr cs:functable+304
        retf
_rand ENDP

PUBLIC _srand
_srand PROC FAR
        call dword ptr cs:functable+308
        retf
_srand ENDP

PUBLIC _calloc
_calloc PROC FAR
        call dword ptr cs:functable+312
        retf
_calloc ENDP

PUBLIC _free
_free PROC FAR
        call dword ptr cs:functable+316
        retf
_free ENDP

PUBLIC _malloc
_malloc PROC FAR
        call dword ptr cs:functable+320
        retf
_malloc ENDP

PUBLIC _realloc
_realloc PROC FAR
        call dword ptr cs:functable+324
        retf
_realloc ENDP

PUBLIC _getenv
_getenv PROC FAR
        call dword ptr cs:functable+328
        retf
_getenv ENDP

PUBLIC _bsearch
_bsearch PROC FAR
        call dword ptr cs:functable+332
        retf
_bsearch ENDP

PUBLIC _qsort
_qsort PROC FAR
        call dword ptr cs:functable+336
        retf
_qsort ENDP

PUBLIC _abs
_abs PROC FAR
        call dword ptr cs:functable+340
        retf
_abs ENDP

PUBLIC _labs
_labs PROC FAR
        call dword ptr cs:functable+344
        retf
_labs ENDP

PUBLIC _memcpy
_memcpy PROC FAR
        call dword ptr cs:functable+348
        retf
_memcpy ENDP

PUBLIC _memmove
_memmove PROC FAR
        call dword ptr cs:functable+352
        retf
_memmove ENDP

PUBLIC _strcpy
_strcpy PROC FAR
        call dword ptr cs:functable+356
        retf
_strcpy ENDP

PUBLIC _strncpy
_strncpy PROC FAR
        call dword ptr cs:functable+360
        retf
_strncpy ENDP

PUBLIC _strcat
_strcat PROC FAR
        call dword ptr cs:functable+364
        retf
_strcat ENDP

PUBLIC _strncat
_strncat PROC FAR
        call dword ptr cs:functable+368
        retf
_strncat ENDP

PUBLIC _memcmp
_memcmp PROC FAR
        call dword ptr cs:functable+372
        retf
_memcmp ENDP

PUBLIC _strcmp
_strcmp PROC FAR
        call dword ptr cs:functable+376
        retf
_strcmp ENDP

PUBLIC _strncmp
_strncmp PROC FAR
        call dword ptr cs:functable+380
        retf
_strncmp ENDP

PUBLIC _memchr
_memchr PROC FAR
        call dword ptr cs:functable+384
        retf
_memchr ENDP

PUBLIC _strchr
_strchr PROC FAR
        call dword ptr cs:functable+388
        retf
_strchr ENDP

PUBLIC _strcspn
_strcspn PROC FAR
        call dword ptr cs:functable+392
        retf
_strcspn ENDP

PUBLIC _strpbrk
_strpbrk PROC FAR
        call dword ptr cs:functable+396
        retf
_strpbrk ENDP

PUBLIC _strrchr
_strrchr PROC FAR
        call dword ptr cs:functable+400
        retf
_strrchr ENDP

PUBLIC _strspn
_strspn PROC FAR
        call dword ptr cs:functable+404
        retf
_strspn ENDP

PUBLIC _strstr
_strstr PROC FAR
        call dword ptr cs:functable+408
        retf
_strstr ENDP

PUBLIC _strtok
_strtok PROC FAR
        call dword ptr cs:functable+412
        retf
_strtok ENDP

PUBLIC _memset
_memset PROC FAR
        call dword ptr cs:functable+416
        retf
_memset ENDP

PUBLIC _strlen
_strlen PROC FAR
        call dword ptr cs:functable+420
        retf
_strlen ENDP

PUBLIC _memicmp
_memicmp PROC FAR
        call dword ptr cs:functable+424
        retf
_memicmp ENDP

PUBLIC _stpcpy
_stpcpy PROC FAR
        call dword ptr cs:functable+428
        retf
_stpcpy ENDP

PUBLIC _strcmpl
_strcmpl PROC FAR
        call dword ptr cs:functable+432
        retf
_strcmpl ENDP

PUBLIC _strnicmp
_strnicmp PROC FAR
        call dword ptr cs:functable+436
        retf
_strnicmp ENDP

PUBLIC _strdup
_strdup PROC FAR
        call dword ptr cs:functable+440
        retf
_strdup ENDP

PUBLIC _strlwr
_strlwr PROC FAR
        call dword ptr cs:functable+444
        retf
_strlwr ENDP

PUBLIC _strupr
_strupr PROC FAR
        call dword ptr cs:functable+448
        retf
_strupr ENDP

PUBLIC _strnset
_strnset PROC FAR
        call dword ptr cs:functable+452
        retf
_strnset ENDP

PUBLIC _strrev
_strrev PROC FAR
        call dword ptr cs:functable+456
        retf
_strrev ENDP

PUBLIC _strset
_strset PROC FAR
        call dword ptr cs:functable+460
        retf
_strset ENDP

PUBLIC _swab
_swab PROC FAR
        call dword ptr cs:functable+464
        retf
_swab ENDP

PUBLIC _clock
_clock PROC FAR
        call dword ptr cs:functable+468
        retf
_clock ENDP

PUBLIC _time
_time PROC FAR
        call dword ptr cs:functable+472
        retf
_time ENDP

PUBLIC _mktime
_mktime PROC FAR
        call dword ptr cs:functable+476
        retf
_mktime ENDP

PUBLIC _asctime
_asctime PROC FAR
        call dword ptr cs:functable+480
        retf
_asctime ENDP

PUBLIC _ctime
_ctime PROC FAR
        call dword ptr cs:functable+484
        retf
_ctime ENDP

PUBLIC _localtime
_localtime PROC FAR
        call dword ptr cs:functable+488
        retf
_localtime ENDP

PUBLIC _gmtime
_gmtime PROC FAR
        call dword ptr cs:functable+492
        retf
_gmtime ENDP

PUBLIC _strftime
_strftime PROC FAR
        call dword ptr cs:functable+496
        retf
_strftime ENDP

PUBLIC _sleep
_sleep PROC FAR
        call dword ptr cs:functable+500
        retf
_sleep ENDP

PUBLIC _usleep
_usleep PROC FAR
        call dword ptr cs:functable+504
        retf
_usleep ENDP

PUBLIC _msleep
_msleep PROC FAR
        call dword ptr cs:functable+508
        retf
_msleep ENDP

PUBLIC _form
_form PROC FAR
        call dword ptr cs:functable+512
        retf
_form ENDP

PUBLIC _MemAvail
_MemAvail PROC FAR
        call dword ptr cs:functable+516
        retf
_MemAvail ENDP

PUBLIC _SetColor
_SetColor PROC FAR
        call dword ptr cs:functable+520
        retf
_SetColor ENDP

PUBLIC _MenuFunction
_MenuFunction PROC FAR
        call dword ptr cs:functable+524
        retf
_MenuFunction ENDP

PUBLIC _WaitKey
_WaitKey PROC FAR
        call dword ptr cs:functable+528
        retf
_WaitKey ENDP

PUBLIC _WaitKeys
_WaitKeys PROC FAR
        call dword ptr cs:functable+532
        retf
_WaitKeys ENDP

PUBLIC _Input
_Input PROC FAR
        call dword ptr cs:functable+536
        retf
_Input ENDP

PUBLIC _Log
_Log PROC FAR
        call dword ptr cs:functable+540
        retf
_Log ENDP

PUBLIC _HangUp
_HangUp PROC FAR
        call dword ptr cs:functable+544
        retf
_HangUp ENDP

PUBLIC _PostMessage
_PostMessage PROC FAR
        call dword ptr cs:functable+548
        retf
_PostMessage ENDP

PUBLIC _ReadMsgArea
_ReadMsgArea PROC FAR
        call dword ptr cs:functable+552
        retf
_ReadMsgArea ENDP

PUBLIC _MsgEd
_MsgEd PROC FAR
        call dword ptr cs:functable+556
        retf
_MsgEd ENDP

PUBLIC _AddTime
_AddTime PROC FAR
        call dword ptr cs:functable+560
        retf
_AddTime ENDP

PUBLIC _TimeLeft
_TimeLeft PROC FAR
        call dword ptr cs:functable+564
        retf
_TimeLeft ENDP

PUBLIC _TimeOnline
_TimeOnline PROC FAR
        call dword ptr cs:functable+568
        retf
_TimeOnline ENDP

PUBLIC _CheckAccess
_CheckAccess PROC FAR
        call dword ptr cs:functable+572
        retf
_CheckAccess ENDP

PUBLIC _SuspendTimer
_SuspendTimer PROC FAR
        call dword ptr cs:functable+576
        retf
_SuspendTimer ENDP

PUBLIC _RestartTimer
_RestartTimer PROC FAR
        call dword ptr cs:functable+580
        retf
_RestartTimer ENDP

PUBLIC _InstallHandler
_InstallHandler PROC FAR
        call dword ptr cs:functable+584
        retf
_InstallHandler ENDP

PUBLIC _EnableStop
_EnableStop PROC FAR
        call dword ptr cs:functable+588
        retf
_EnableStop ENDP

PUBLIC _DisableStop
_DisableStop PROC FAR
        call dword ptr cs:functable+592
        retf
_DisableStop ENDP

PUBLIC _Stopped
_Stopped PROC FAR
        call dword ptr cs:functable+596
        retf
_Stopped ENDP

PUBLIC _IO_SendByte
_IO_SendByte PROC FAR
        call dword ptr cs:functable+600
        retf
_IO_SendByte ENDP

PUBLIC _IO_ReadByte
_IO_ReadByte PROC FAR
        call dword ptr cs:functable+604
        retf
_IO_ReadByte ENDP

PUBLIC _IO_Carrier
_IO_Carrier PROC FAR
        call dword ptr cs:functable+608
        retf
_IO_Carrier ENDP

PUBLIC _IO_ByteReady
_IO_ByteReady PROC FAR
        call dword ptr cs:functable+612
        retf
_IO_ByteReady ENDP

PUBLIC _IO_BufEmpty
_IO_BufEmpty PROC FAR
        call dword ptr cs:functable+616
        retf
_IO_BufEmpty ENDP

PUBLIC _IO_StartBreak
_IO_StartBreak PROC FAR
        call dword ptr cs:functable+620
        retf
_IO_StartBreak ENDP

PUBLIC _IO_StopBreak
_IO_StopBreak PROC FAR
        call dword ptr cs:functable+624
        retf
_IO_StopBreak ENDP

PUBLIC _IO_DTR
_IO_DTR PROC FAR
        call dword ptr cs:functable+628
        retf
_IO_DTR ENDP

PUBLIC _PostInfo
_PostInfo PROC FAR
        call dword ptr cs:functable+632
        retf
_PostInfo ENDP

PUBLIC _ShowHotkeyFile
_ShowHotkeyFile PROC FAR
        call dword ptr cs:functable+636
        retf
_ShowHotkeyFile ENDP

PUBLIC _ShowHotkeyANSIFile
_ShowHotkeyANSIFile PROC FAR
        call dword ptr cs:functable+640
        retf
_ShowHotkeyANSIFile ENDP

PUBLIC _PlayMusic
_PlayMusic PROC FAR
        call dword ptr cs:functable+644
        retf
_PlayMusic ENDP

PUBLIC _AdjustTime
_AdjustTime PROC FAR
        call dword ptr cs:functable+648
        retf
_AdjustTime ENDP

PUBLIC _ReadUser
_ReadUser PROC FAR
        call dword ptr cs:functable+652
        retf
_ReadUser ENDP

PUBLIC _WriteUser
_WriteUser PROC FAR
        call dword ptr cs:functable+656
        retf
_WriteUser ENDP

PUBLIC _ReadMessage
_ReadMessage PROC FAR
        call dword ptr cs:functable+660
        retf
_ReadMessage ENDP

PUBLIC _WriteMSGTMP
_WriteMSGTMP PROC FAR
        call dword ptr cs:functable+664
        retf
_WriteMSGTMP ENDP

PUBLIC _AppendMSGTMP
_AppendMSGTMP PROC FAR
        call dword ptr cs:functable+668
        retf
_AppendMSGTMP ENDP

PUBLIC _ShowMessage
_ShowMessage PROC FAR
        call dword ptr cs:functable+672
        retf
_ShowMessage ENDP

PUBLIC _CreateMessageText
_CreateMessageText PROC FAR
        call dword ptr cs:functable+676
        retf
_CreateMessageText ENDP

PUBLIC _FirstMessage
_FirstMessage PROC FAR
        call dword ptr cs:functable+680
        retf
_FirstMessage ENDP

PUBLIC _NextMessage
_NextMessage PROC FAR
        call dword ptr cs:functable+684
        retf
_NextMessage ENDP

PUBLIC _DeleteMessage
_DeleteMessage PROC FAR
        call dword ptr cs:functable+688
        retf
_DeleteMessage ENDP

PUBLIC _PostNetmail
_PostNetmail PROC FAR
        call dword ptr cs:functable+692
        retf
_PostNetmail ENDP

PUBLIC _MarkMessage
_MarkMessage PROC FAR
        call dword ptr cs:functable+696
        retf
_MarkMessage ENDP

PUBLIC _ReadMarkedMessages
_ReadMarkedMessages PROC FAR
        call dword ptr cs:functable+700
        retf
_ReadMarkedMessages ENDP

PUBLIC _ListMarkedMessages
_ListMarkedMessages PROC FAR
        call dword ptr cs:functable+704
        retf
_ListMarkedMessages ENDP

PUBLIC _UnMarkAllMessages
_UnMarkAllMessages PROC FAR
        call dword ptr cs:functable+708
        retf
_UnMarkAllMessages ENDP

PUBLIC _Ask
_Ask PROC FAR
        call dword ptr cs:functable+712
        retf
_Ask ENDP

PUBLIC _PeekChar
_PeekChar PROC FAR
        call dword ptr cs:functable+716
        retf
_PeekChar ENDP

PUBLIC _ScanKey
_ScanKey PROC FAR
        call dword ptr cs:functable+720
        retf
_ScanKey ENDP

PUBLIC _InitLineCounter
_InitLineCounter PROC FAR
        call dword ptr cs:functable+724
        retf
_InitLineCounter ENDP

PUBLIC _LineCounter
_LineCounter PROC FAR
        call dword ptr cs:functable+728
        retf
_LineCounter ENDP

PUBLIC _ReadFileArea
_ReadFileArea PROC FAR
        call dword ptr cs:functable+732
        retf
_ReadFileArea ENDP

PUBLIC _CreateMessageTextString
_CreateMessageTextString PROC FAR
        call dword ptr cs:functable+736
        retf
_CreateMessageTextString ENDP

PUBLIC _FuzzySearch
_FuzzySearch PROC FAR
        call dword ptr cs:functable+740
        retf
_FuzzySearch ENDP

PUBLIC _RemoveHandler
_RemoveHandler PROC FAR
        call dword ptr cs:functable+744
        retf
_RemoveHandler ENDP

PUBLIC _ExternalInput
_ExternalInput PROC FAR
        call dword ptr cs:functable+748
        retf
_ExternalInput ENDP

PUBLIC _GotoXY
_GotoXY PROC FAR
        call dword ptr cs:functable+752
        retf
_GotoXY ENDP

PUBLIC _SetFullColor
_SetFullColor PROC FAR
        call dword ptr cs:functable+756
        retf
_SetFullColor ENDP

PUBLIC _putenv
_putenv PROC FAR
        call dword ptr cs:functable+760
        retf
_putenv ENDP

PUBLIC _ErrorLevel
_ErrorLevel PROC FAR
        call dword ptr cs:functable+764
        retf
_ErrorLevel ENDP

PUBLIC _ClrEol
_ClrEol PROC FAR
        call dword ptr cs:functable+768
        retf
_ClrEol ENDP

PUBLIC _GetIniVar
_GetIniVar PROC FAR
        call dword ptr cs:functable+772
        retf
_GetIniVar ENDP

PUBLIC _SetIniVar
_SetIniVar PROC FAR
        call dword ptr cs:functable+776
        retf
_SetIniVar ENDP

PUBLIC _NumMsgAreas
_NumMsgAreas PROC FAR
        call dword ptr cs:functable+780
        retf
_NumMsgAreas ENDP

PUBLIC _NumFileAreas
_NumFileAreas PROC FAR
        call dword ptr cs:functable+784
        retf
_NumFileAreas ENDP

PUBLIC _GetLastRead
_GetLastRead PROC FAR
        call dword ptr cs:functable+788
        retf
_GetLastRead ENDP

PUBLIC _SetLastRead
_SetLastRead PROC FAR
        call dword ptr cs:functable+792
        retf
_SetLastRead ENDP

PUBLIC _ReadHandler
_ReadHandler PROC FAR
        call dword ptr cs:functable+796
        retf
_ReadHandler ENDP

PUBLIC _RestoreHandler
_RestoreHandler PROC FAR
        call dword ptr cs:functable+800
        retf
_RestoreHandler ENDP

PUBLIC _ParseStringVars
_ParseStringVars PROC FAR
        call dword ptr cs:functable+804
        retf
_ParseStringVars ENDP

PUBLIC _LocalDisplay
_LocalDisplay PROC FAR
        call dword ptr cs:functable+808
        retf
_LocalDisplay ENDP

PUBLIC _ShowRIPscrip
_ShowRIPscrip PROC FAR
        call dword ptr cs:functable+812
        retf
_ShowRIPscrip ENDP

PUBLIC _RIP
_RIP PROC FAR
        call dword ptr cs:functable+816
        retf
_RIP ENDP

PUBLIC _RemoteDisplay
_RemoteDisplay PROC FAR
        call dword ptr cs:functable+820
        retf
_RemoteDisplay ENDP

PUBLIC _MsgNum
_MsgNum PROC FAR
        call dword ptr cs:functable+824
        retf
_MsgNum ENDP

PUBLIC _MsgId
_MsgId PROC FAR
        call dword ptr cs:functable+828
        retf
_MsgId ENDP

PUBLIC _HighMsg
_HighMsg PROC FAR
        call dword ptr cs:functable+832
        retf
_HighMsg ENDP

PUBLIC _NumMsgs
_NumMsgs PROC FAR
        call dword ptr cs:functable+836
        retf
_NumMsgs ENDP

PUBLIC _TimeUntilEvent
_TimeUntilEvent PROC FAR
        call dword ptr cs:functable+840
        retf
_TimeUntilEvent ENDP

PUBLIC _ResetInactivity
_ResetInactivity PROC FAR
        call dword ptr cs:functable+844
        retf
_ResetInactivity ENDP

PUBLIC _mkdir
_mkdir PROC FAR
        call dword ptr cs:functable+848
        retf
_mkdir ENDP

PUBLIC _rmdir
_rmdir PROC FAR
        call dword ptr cs:functable+852
        retf
_rmdir ENDP

PUBLIC _chdir
_chdir PROC FAR
        call dword ptr cs:functable+856
        retf
_chdir ENDP

PUBLIC _GetTaggedFiles
_GetTaggedFiles PROC FAR
        call dword ptr cs:functable+860
        retf
_GetTaggedFiles ENDP

PUBLIC _PutTaggedFiles
_PutTaggedFiles PROC FAR
        call dword ptr cs:functable+864
        retf
_PutTaggedFiles ENDP

PUBLIC _AddTaggedFile
_AddTaggedFile PROC FAR
        call dword ptr cs:functable+868
        retf
_AddTaggedFile ENDP

PUBLIC _RemoveTaggedFile
_RemoveTaggedFile PROC FAR
        call dword ptr cs:functable+872
        retf
_RemoveTaggedFile ENDP

PUBLIC _ClearTaggedFiles
_ClearTaggedFiles PROC FAR
        call dword ptr cs:functable+876
        retf
_ClearTaggedFiles ENDP

PUBLIC _IsTagged
_IsTagged PROC FAR
        call dword ptr cs:functable+880
        retf
_IsTagged ENDP

PUBLIC _SetUser
_SetUser PROC FAR
        call dword ptr cs:functable+884
        retf
_SetUser ENDP

PUBLIC _IO_SendBlock
_IO_SendBlock PROC FAR
        call dword ptr cs:functable+888
        retf
_IO_SendBlock ENDP

PUBLIC _IO_ReadBlock
_IO_ReadBlock PROC FAR
        call dword ptr cs:functable+892
        retf
_IO_ReadBlock ENDP

PUBLIC _getdisk
_getdisk PROC FAR
        call dword ptr cs:functable+896
        retf
_getdisk ENDP

PUBLIC _getcurdir
_getcurdir PROC FAR
        call dword ptr cs:functable+900
        retf
_getcurdir ENDP

PUBLIC _dos_getftime
_dos_getftime PROC FAR
        call dword ptr cs:functable+904
        retf
_dos_getftime ENDP

PUBLIC _dos_setftime
_dos_setftime PROC FAR
        call dword ptr cs:functable+908
        retf
_dos_setftime ENDP

PUBLIC _fileno
_fileno PROC FAR
        call dword ptr cs:functable+912
        retf
_fileno ENDP

_TEXT ENDS

; a stack segment after _BSS, so the linker counts _BSS in the memory the
; PEX needs (MZ minimum allocation) - the PEX runs on ProBoard's stack
STACK SEGMENT PARA STACK 'STACK'
        db 16 dup(?)
STACK ENDS
END start
