# Functions in SLICKS_UNPACKED.EXE

Generated from `re/data/names/*.json` plus the final Ghidra signatures. Columns: entry | size | confidence | signature | description.
Signatures print far pointers as `T *` (they are 4 bytes).

| entry | size | conf | signature | description |
|---|---|---|---|---|
| 1000:0000 | 343 | high | `undefined entry()` | Borland C0 startup: saves DOS version/PSP (DS:007b) /env, sizes DS/stack, frees extra DOS memory, zeroes BSS, saves int vectors, runs #pragma startup procs, calls main(_argc,_argv,_envp) then exit(). |
| 1000:0157 | 19 | high | `void _cleanup(void)` | Borland c0: runs #pragma exit procedures (via Cleanup loop 1000:0231). |
| 1000:016a | 1 | high | `void _checknull(void)` | Borland c0: null-pointer-assignment check (empty in this build). |
| 1000:016b | 18 | high | `void _terminate(int exitcode)` | Borland c0: terminates process with INT 21h AH=4Ch. Decompilation overlaps following code. |
| 1000:017d | 67 | high | `void __SaveVectors(void)` | Borland c0 SaveVectors: saves INT 0,4,5,6 vectors (DS:005b..0069) and installs divide-error handler. |
| 1000:01c0 | 45 | high | `void _restorezero(void)` | Borland c0: restores interrupt vectors 0,4,5,6 saved at startup. |
| 1000:01ed | 68 | high | `void __StartupProcs(void)` | Borland c0 Initialize: runs #pragma startup table entries (6-byte records, SI..DI) in ascending priority order. |
| 1000:0231 | 65 | high | `void __ExitProcs(void)` | Borland c0 Cleanup: runs #pragma exit table entries (SI..DI) in descending priority order. |
| 1000:0272 | 8 | high | `void __ErrorDisplay(void)` | Borland c0 ErrorDisplay: writes message (DS:DX, len CX) to stderr via INT 21h AH=40h. |
| 1000:027a | 72 | high | `void abort(void)` | Prints 'Abnormal program termination' (DS:0030) and calls _exit(3). |
| 1000:02c2 | 32 | high | `uint _dos_getfileattr(char * path, uint * attrib)` | INT 21h AX=4300h; stores attributes (CX) in *attrib, returns 0 or DOS error via __DOSerror. |
| 1000:02e2 | 29 | medium | `uint _dos_setfileattr(char * path, uint attrib)` | INT 21h AX=4301h set file attributes; returns 0 or DOS error via __DOSerror. |
| 1000:02ff | 1 | medium | `void __exit_nop(void)` | Empty default handler (dummy _exitbuf/_exitfopen/_exitopen stub) used by __exit. |
| 1000:0300 | 87 | high | `void __exit(int errcode, int dontexit, int quick)` | Borland exit core: if !quick runs atexit table (DS:6fd0, count DS:2348), _cleanup and _exitbuf; restores vectors; if !dontexit calls _exitfopen/_exitopen and _terminate(errcode). |
| 1000:0357 | 15 | high | `void exit(int status)` | exit(status): __exit(status,0,0). |
| 1000:0366 | 18 | high | `void _exit(int status)` | _exit(status): quick exit without atexit/stream cleanup. |
| 1000:0392 | 23 | high | `long __LXMUL__(void)` | Borland F_LXMUL@ helper: long multiply DX:AX * CX:BX -> DX:AX (register args). |
| 1000:03a9 | 28 | high | `void __SCOPY__(void * src, void * dst)` | Borland F_SCOPY@ struct copy: copies CX bytes from src to dst (callee pops). |
| 1000:03c5 | 19 | high | `void getdate(date * datep)` | INT 21h AH=2Ah; fills struct date {int da_year; char da_day; char da_mon;}. |
| 1000:03d8 | 19 | high | `void gettime(dostime * timep)` | INT 21h AH=2Ch; fills struct time {min,hour,hund,sec}. |
| 1000:03eb | 15 | high | `void * getvect(int intno)` | INT 21h AH=35h; returns interrupt vector ES:BX. |
| 1000:03fa | 17 | high | `void setvect(int intno, void * isr)` | INT 21h AH=25h; sets interrupt vector. |
| 1000:040b | 128 | high | `int getw(FILE * fp)` | Reads a 16-bit word (two getc's, using _fgetc 1000:2ca3 on buffer empty) from a FILE; EOF (-1) on failure. |
| 1000:048b | 3 | high | `long __N_LDIV__(long dividend, long divisor)` | Borland N_LDIV@: near-call entry for signed long division; falls into F_LDIV@. |
| 1000:048e | 4 | high | `long __LDIV__(long dividend, long divisor)` | Borland F_LDIV@: signed long division (CX=0 mode into common routine 1000:04a8). |
| 1000:049a | 8 | high | `long __N_LMOD__(long dividend, long divisor)` | Borland N_LMOD@: near-call entry for signed long modulo (CX=2 mode). |
| 1000:04a8 | 145 | high | `long __LDIV_common__(long a, long b)` | Borland long div/mod common routine; CX bit0=unsigned, bit1=modulo. Callee pops 8 bytes. |
| 1000:0539 | 3 | high | `long __N_LXLSH__(void)` | Borland N_LXLSH@: near entry for long shift left DX:AX <<= CL; falls into F_LXLSH@. |
| 1000:053c | 30 | high | `long __LXLSH__(void)` | Borland F_LXLSH@: long shift left DX:AX by CL (register args). |
| 1000:055d | 29 | high | `long __LXRSH__(void)` | Borland F_LXRSH@: signed (arithmetic) long shift right DX:AX by CL. |
| 1000:057d | 30 | high | `ulong __LXURSH__(void)` | Borland F_LXURSH@: unsigned long shift right DX:AX by CL. |
| 1000:059b | 77 | medium | `void * __PADD__(void)` | Borland huge-pointer add helper (PADD@): DX:AX + CX:BX, normalized far pointer. Register args. |
| 1000:05fb | 40 | medium | `long __PSBP__(void)` | Borland PSBP@: huge pointer subtraction (DX:AX - CX:BX) -> long byte difference. |
| 1000:0623 | 57 | high | `int __IOerror(int doserror)` | Maps DOS error (or negated errno) to errno (DS:007f) and _doserrno (DS:2616) via table DS:2618; returns -1. |
| 1000:065c | 18 | high | `int __DOSerror(int doserror)` | Calls __IOerror and returns the DOS error code. |
| 1000:066e | 17 | high | `int isatty(int handle)` | IOCTL get device info (INT 21h AX=4400h); returns DX & 0x80 (character device). |
| 1000:067f | 130 | high | `char * __longtoa(char hexStyle, char maybeSigned, int radix, char * strP, long value)` | Converts long to string in given radix (2..36); hexStyle is 'a' or 'A'. |
| 1000:0701 | 32 | high | `char * __utoa(char * buf, uint value)` | Unsigned to decimal string via __longtoa('a',0,10). |
| 1000:0721 | 41 | high | `long lseek(int handle, long offset, int fromwhere)` | INT 21h AH=42h; clears _O_EOF in _openfd[handle] (DS:25ea). |
| 1000:074a | 93 | high | `char * __mkname(uint num, char * prefix, char * buf)` | Builds temp file name prefix+num+'.$$$' (defaults 'TMP' DS:2672, buffer DS:7050). |
| 1000:07a7 | 89 | high | `char * __tmpnam(uint * numP, char * s)` | Generates unique temp file name, incrementing *numP until _dos_getfileattr fails. |
| 1000:0800 | 23 | high | `long __N_LXMUL__(void)` | Borland N_LXMUL@: near long multiply DX:AX * CX:BX (register args). |
| 1000:0817 | 33 | medium | `int __N_PCMP__(void)` | Borland huge pointer compare helper (N_PCMP@), sets flags; used by __brk/__sbrk. Register args. |
| 1000:0838 | 17 | high | `void srand(uint seed)` | Sets rand seed (DS:267c/267e). |
| 1000:0849 | 38 | high | `int rand(void)` | Seed = Seed*0x015A4E35+1; returns (Seed>>16)&0x7fff. |
| 1000:086f | 47 | high | `int _read(int handle, void * buf, uint len)` | Low-level read INT 21h AH=3Fh; fails with EACCES if handle opened write-only (_openfd DS:25ea). |
| 1000:089e | 24 | high | `int remove(char * path)` | Deletes a file (INT 21h AH=41h); 0 or -1. Game uses it for 'DEL_THIS.$$$' etc. |
| 1000:08b6 | 21 | high | `void setdate(date * datep)` | INT 21h AH=2Bh set DOS date. |
| 1000:08cb | 21 | high | `void settime(dostime * timep)` | INT 21h AH=2Dh set DOS time. |
| 1000:099a | 64 | high | `int stime(long * tp)` | Sets system date/time from time_t via unixtodos, setdate, settime. |
| 1000:09da | 88 | high | `long time(long * timer)` | Returns current time_t via getdate/gettime/dostounix; stores to *timer if non-NULL. |
| 1000:0a32 | 44 | high | `int toupper(int c)` | Uses _ctype table (DS:234a) lowercase bit 8; EOF passes through. |
| 1000:0a5e | 24 | high | `int unlink(char * path)` | INT 21h AH=41h delete file; used by fclose for temp files. |
| 1000:0a76 | 7 | medium | `void __vprinter_hex4(void)` | __vprinter internal: writes AX as 4 hex digits at ES:DI (for %p). |
| 1000:0a7d | 9 | medium | `void __vprinter_hex2(void)` | __vprinter internal: writes AL as 2 hex digits at ES:DI. |
| 1000:0a86 | 8 | medium | `void __vprinter_hex1(void)` | __vprinter internal: converts low nibble of AL to hex char (DAS trick) and stores at ES:DI. |
| 1000:0a8e | 26 | high | `int __vprinter(void * argP, char * formP, void * outP, void * putter)` | Borland printf engine entry: sets up frame then runs format loop (1000:0af2). putter is a near output callback called with (outP, len, buf). |
| 1000:0aa8 | 13 | medium | `int __vprinter_strlen(void)` | __vprinter internal: scasb strlen of ES:DI. |
| 1000:0ab5 | 9 | medium | `void __vprinter_putc(void)` | __vprinter internal: stores AL in the 80-byte output buffer, flushing through putter when full. |
| 1000:0abe | 52 | medium | `void __vprinter_flush(void)` | __vprinter internal: flushes the local output buffer via the putter callback, updates total count. |
| 1000:0af2 | 1071 | high | `int __vprinter_body(void)` | __vprinter format-parsing loop (shares the frame of __vprinter 1000:0a8e): flags, width, precision, %d/%u/%x/%o/%s/%c/%n/%p/%e/%f (float via __realcvt, not linked). |
| 1000:0f51 | 37 | high | `void * __vptr(int y, int x)` | conio: returns far pointer into video RAM (seg DS:26f9) for 1-based (x,y) using screen width DS:26f4. |
| 1000:0f76 | 122 | high | `void __vram_direct(int len, void * src, void * dst)` | conio: copies len words to/from video RAM, waiting for CGA retrace (port 3DAh) when snow check flag DS:26f6 set. |
| 1000:0ff0 | 52 | high | `char * stpcpy(char * dest, char * src)` | Copies src to dest (strlen+memcpy) and returns pointer to the terminating NUL in dest. |
| 1000:1024 | 41 | high | `void clrscr(void)` | conio: scrolls/clears current text window (DS:26ec..26ef) with attribute DS:26f0 and homes cursor. |
| 1000:1062 | 25 | high | `void textbackground(int newcolor)` | conio: sets background bits of text attribute DS:26f0. |
| 1000:107b | 11 | high | `void textattr(int newattr)` | conio: sets text attribute DS:26f0. |
| 1000:1099 | 292 | high | `int __cputn(void * fp, int n, char * s)` | conio: writes n chars to text window handling BEL/BS/LF/CR, wrapping and scrolling; direct video when enabled (DS:26fb). |
| 1000:11e7 | 34 | high | `int cputs(char * s)` | conio: writes string to text window via __cputn. |
| 1000:1209 | 45 | medium | `int __crt_farcmp(char * s1, char * s2)` | crtinit helper: returns 1 if s1 is a prefix of s2 (used to detect COMPAQ ROM signature at F000:FFEA). |
| 1000:1236 | 14 | medium | `int __egainstalled(void)` | conio: INT 10h AH=12h BL=10h EGA presence check. |
| 1000:1244 | 139 | high | `int __VideoInt(void)` | conio: INT 10h wrapper (AX in register) with special handling for mode 0x40 (C4350) and get-mode. |
| 1000:12ec | 194 | high | `void __crtinit(uchar newmode)` | conio: sets video mode, fills _video struct (mode DS:26f2, rows DS:26f3, cols DS:26f4, graphics DS:26f5, snow DS:26f6, segment DS:26f9, window DS:26ec..26ef). |
| 1000:13ae | 28 | high | `void __realcvt_notlinked(void)` | Default float formatting stub: prints 'print scanf : floating point formats not linked' (DS:2704) and aborts. |
| 1000:13cd | 1 | medium | `void __delay_nop(void)` | Empty I/O delay helper used between PIT port accesses. |
| 1000:13ce | 26 | high | `uint __readtimer(void)` | Latches and reads PIT channel 0 counter (ports 43h/40h), returns inverted count. |
| 1000:1409 | 97 | high | `void delay(uint milliseconds)` | Busy-waits the given milliseconds using the PIT counter. |
| 1000:1476 | 99 | medium | `void __farheap_free_last_block(void)` | Far heap internal: releases the last heap block (DX=seg) back to DOS via __brk, updating __first/__last/__rover (CS:146a/146c/146e). |
| 1000:14d9 | 113 | medium | `void __farheap_free_inner_block(void)` | Far heap internal: marks block free and merges with adjacent free blocks. |
| 1000:154a | 41 | medium | `void __farheap_pull_free_block(void)` | Far heap internal: unlinks a block from the free list (rover CS:146e). |
| 1000:1573 | 55 | medium | `void __farheap_insert_free_block(void)` | Far heap internal: inserts a block into the circular free list. |
| 1000:15aa | 41 | high | `void free(void * block)` | Far heap free (also farfree in large model). |
| 1000:15d3 | 100 | medium | `int __farheap_create_heap(void)` | Far heap internal: creates first heap block via __sbrk (AX=paragraphs). |
| 1000:1637 | 90 | medium | `int __farheap_extend_heap(void)` | Far heap internal: grows heap with __sbrk for a new block of AX paragraphs. |
| 1000:1691 | 35 | medium | `int __farheap_allocate_partial_block(void)` | Far heap internal: splits a larger free block, returning the tail part. |
| 1000:16b4 | 10 | high | `void * malloc(uint size)` | Large-model malloc: allocates size bytes from the far heap (shares code with farmalloc). |
| 1000:16be | 125 | high | `void * farmalloc(ulong nbytes)` | Allocates nbytes (<1MB) from the far heap; returns NULL on failure. |
| 1000:173b | 124 | medium | `void * __farheap_grow_block(void)` | farrealloc internal: allocates new block, copies data, frees old one. |
| 1000:17b7 | 100 | medium | `void * __farheap_shrink_block(void)` | farrealloc internal: shrinks block in place, freeing the remainder. |
| 1000:181b | 7 | high | `void * realloc(void * block, uint size)` | Large-model realloc (size_t). |
| 1000:1822 | 122 | high | `void * farrealloc(void * block, ulong nbytes)` | Resizes far heap block. |
| 1000:189c | 118 | medium | `int __setbrk(void * addr)` | brk/sbrk internal: resizes the program's DOS memory block (setblock on _psp DS:007b, heaptop DS:0091) in 1KB steps, sets _brklvl (DS:008b/008d). |
| 1000:1912 | 63 | medium | `int __brk(void * addr)` | Sets the heap break to addr (checks against heap limits, resizes DOS block via __brk_setblock 1000:189c); returns 0 or -1. |
| 1000:1951 | 139 | medium | `void * __sbrk(long incr)` | Grows/shrinks the far heap break by incr bytes (break at DS:008b/008d); returns old break or -1L. |
| 1000:19dc | 80 | high | `ulong farcoreleft(void)` | Returns free far-heap memory (bytes between heap top and DOS block end), rounded down to 16 bytes. |
| 1000:1a2c | 25 | high | `int getch(void)` | Reads a key without echo via DOS INT21; returns pending ungetch char (DS:273c flag / DS:273d char) first. |
| 1000:1a8a | 73 | high | `void gotoxy(int x, int y)` | Moves the text cursor to (x,y) relative to the conio window (DS:26ec..26ef) via BIOS video. |
| 1000:1ad3 | 86 | high | `int gettext(int left, int top, int right, int bottom, void * destin)` | conio gettext: copies a screen rectangle into a buffer of char/attr words. |
| 1000:1b29 | 86 | high | `int puttext(int left, int top, int right, int bottom, void * source)` | conio puttext: copies a buffer of char/attr words onto a screen rectangle. |
| 1000:1b7f | 18 | medium | `void harderr(void * handler)` | Installs a DOS critical-error (INT 24h) handler; wrapper over __harderr_install. Game calls it with 2963:0008. |
| 1000:1b91 | 14 | medium | `void hardresume(int axret)` | Critical-error handler return to DOS with action code axret. |
| 1000:1b9f | 14 | medium | `void hardretn(int retn)` | Critical-error handler return directly to the application with error code retn. |
| 1000:1c01 | 44 | medium | `void __harderr_install(void * handler)` | Stores handler at DS:7064, clears mode flag DS:705e, and hooks INT 24h with the RTL stub 1000:1bad via setvect. |
| 1000:1c2d | 44 | medium | `void _harderr(void * handler)` | MS-style _harderr: stores handler at DS:7060, sets mode flag DS:705e=1, hooks INT 24h with stub 1000:1bad. |
| 1000:1c59 | 23 | low | `long __hardresume_impl(int seg, int axret)` | Internal for hardresume: unwinds to the saved INT24 frame (SP saved at DS:7068) and returns axret to DOS. |
| 1000:1c74 | 89 | low | `long __hardretn_impl(int seg, int retn)` | Internal for hardretn: resets DOS state (bdos 0x54), sets carry in saved INT24 frame flags and returns error code to the program. |
| 1000:1cd3 | 41 | high | `int ioctl(int handle, int func)` | DOS IOCTL (INT21 AH=44h); for func 0 returns device info word (DX). |
| 1000:1cfc | 18 | high | `int kbhit(void)` | Returns nonzero if a key is waiting (ungetch buffer DS:273c or DOS INT21 AH=0Bh). |
| 1000:1d0e | 157 | high | `int movetext(int left, int top, int right, int bottom, int destleft, int desttop)` | conio movetext: copies a screen rectangle to another screen position, handling overlap. |
| 1000:1dab | 23 | high | `int putch(int c)` | conio putch: writes one character to the text window via __cputn. |
| 1000:1dc2 | 4 | low | `void __realcvt_thunk(void)` | Indirect jump through function pointer DS:2798 (floating-point conversion hook used by __vprinter for %e/%f/%g). |
| 1000:1dc6 | 56 | medium | `uint __vram_ptr_to_xy(void * p)` | Converts a video RAM pointer offset to (row<<8\|col) using screen width DS:26f4. |
| 1000:1dfe | 52 | medium | `void __vram_advance_cursor(int * curpos, int * pos)` | Positions BIOS cursor at *pos if it differs from *curpos, then advances *pos one column (wrapping to next row at DS:26f4). |
| 1000:1e32 | 202 | medium | `void __vram_bios_copy(int count, ushort * src, ushort * dst)` | Copies count char/attr cells between memory and screen using BIOS video calls (when direct video is disabled); detects screen segment DS:26f9. |
| 1000:1efc | 60 | medium | `void __vram(int count, ushort * src, ushort * dst)` | Copies count char/attr words to/from video memory: direct (1000:0f76) if directvideo DS:26fb set and no snow DS:26f5, else via BIOS (1000:1e32). |
| 1000:1f38 | 85 | medium | `int __validatexy(int bottom, int right, int top, int left)` | Returns 1 if the rectangle is within screen bounds (cols DS:26f4, rows DS:26f3) and well-ordered, else 0. |
| 1000:1f8d | 34 | medium | `void __fill_blank_line(int right, int left, ushort * buf)` | Fills buf with blank cells (space + textattr DS:26f0) for columns left..right. |
| 1000:1faf | 364 | high | `void __scroll(char lines, char bottom, char right, char top, char left, char dir)` | conio window scroll: for 1-line scrolls with direct video uses movetext/gettext/puttext, otherwise BIOS INT10 scroll (dir 6=up, 7=down). |
| 1000:2246 | 28 | high | `int setblock(uint segx, uint newsize)` | DOS resize memory block (INT21 AH=4Ah); returns -1 on success or max available paragraphs on failure. |
| 1000:22ba | 105 | high | `void sleep(uint seconds)` | Busy-waits the given number of seconds using gettime (1000:03d8). |
| 1000:2323 | 44 | high | `void sound(uint frequency)` | Starts PC speaker tone at frequency Hz (PIT channel 2, port 61h). |
| 1000:234f | 7 | high | `void nosound(void)` | Turns off the PC speaker (clears port 61h bits 0-1). |
| 1000:2356 | 10 | medium | `uint __wherexy(void)` | Returns BIOS cursor position (row<<8\|col) from video interrupt. |
| 1000:2360 | 15 | high | `int wherex(void)` | Returns cursor x relative to the conio window (DS:26ec). |
| 1000:236f | 19 | high | `int wherey(void)` | Returns cursor y relative to the conio window (DS:26ed). |
| 1000:2382 | 117 | high | `long atol(char * s)` | Converts a decimal string (skipping whitespace, optional sign) to long; uses ctype table DS:234b. |
| 1000:23f7 | 17 | high | `int atoi(char * s)` | atoi: calls atol and returns low word. |
| 1000:2408 | 16 | high | `int bdos(int dosfun, uint dosdx, uint dosal)` | Invokes DOS INT21 function dosfun with DX/AL; returns AX. |
| 1000:2418 | 29 | high | `int _chmod(char * path, int func)` | Get (func 0) or set (func 1, extra attrib arg) file attributes via INT21 AH=43h. |
| 1000:2435 | 40 | high | `int close(int handle)` | Closes a file handle: validates against _nfile DS:25e8, clears _openfd[handle] (DS:25ea) and calls _close. |
| 1000:245d | 30 | high | `int _close(int handle)` | DOS close handle (INT21 AH=3Eh); clears _openfd entry. |
| 1000:247b | 119 | high | `int eof(int handle)` | Returns 1 if file position is at end of file (via lseek), 0 if not, -1 on error. |
| 1000:24f2 | 184 | high | `int fclose(FILE * fp)` | Closes a stream: flushes, frees its buffer, closes handle, removes temp file if istemp. |
| 1000:25aa | 203 | high | `int fflush(FILE * fp)` | Flushes a stream's output buffer (or all streams via flushall when fp is NULL). |
| 1000:2677 | 156 | high | `char * fgets(char * s, int n, FILE * fp)` | Reads a line (up to n-1 chars, including newline) from stream into s. |
| 1000:2713 | 51 | high | `int findfirst(char * pathname, ffblk * ffblk, int attrib)` | DOS find first file (sets DTA to ffblk, INT21 AH=4Eh, restores DTA); returns 0 or -1. |
| 1000:2746 | 45 | high | `int findnext(ffblk * ffblk)` | DOS find next file (INT21 AH=4Fh with DTA=ffblk); returns 0 or -1. |
| 1000:2773 | 66 | high | `int flushall(void)` | Flushes all open streams in _streams (DS:2458, 20-byte FILE structs); returns count. |
| 1000:27b5 | 188 | medium | `int __getfmode(int * pmode, uint * oflag, char * mode)` | Parses an fopen mode string into open flags (*oflag) and permission (*pmode); returns stream flags; sets exit hook DS:2450 to _xfclose. |
| 1000:2871 | 209 | high | `FILE * __openfp(uint shflag, char * mode, char * path, FILE * fp)` | Opens path into the given FILE struct per mode: opens handle, sets tty flag, installs buffer via setvbuf; returns fp or NULL. |
| 1000:2942 | 74 | high | `FILE * __getfp(void)` | Returns the first free FILE slot in _streams (fd<0), or NULL. |
| 1000:298c | 53 | high | `FILE * fopen(char * path, char * mode)` | Opens a stream: finds free FILE via __getfp and calls __openfp. |
| 1000:29c1 | 74 | high | `int fputs(char * s, FILE * fp)` | Writes string s to stream; returns last char written or -1. |
| 1000:2a0b | 130 | medium | `int __fnlcount(FILE * fp)` | Returns number of buffered bytes in stream adjusted for newlines in text mode (helper for ftell/fseek). |
| 1000:2a8d | 128 | high | `int fseek(FILE * fp, long offset, int whence)` | Repositions a stream: flushes, adjusts for buffered data, lseeks the handle. |
| 1000:2b0d | 224 | high | `long ftell(FILE * fp)` | Returns current stream position (lseek of handle adjusted by buffered byte count). |
| 1000:2bed | 62 | medium | `void __flushterm(void)` | Flushes all line-buffered terminal streams (flags & 0x300 == 0x300) among the 20 _streams. |
| 1000:2c2b | 120 | medium | `int __ffill(FILE * fp)` | Refills a stream's input buffer via read(); sets EOF/error flags; returns 0 or -1. |
| 1000:2ca3 | 21 | high | `int _fgetc(FILE * fp)` | getc() slow path: re-increments level and calls fgetc. |
| 1000:2cbb | 236 | high | `int fgetc(FILE * fp)` | Reads one character from a stream (unbuffered via 1-byte read into DS:706a, or from buffer, refilling with __ffill). |
| 1000:2db5 | 112 | high | `char * getenv(char * name)` | Looks up name in environment array (far pointer at DS:274e); returns value after '=' or NULL. |
| 1000:2e25 | 36 | high | `void * memcpy(void * dest, void * src, uint n)` | Copies n bytes (word-wise) from src to dest; returns dest. |
| 1000:2e49 | 36 | high | `void setmem(void * dest, uint length, char value)` | Fills length bytes at dest with value. |
| 1000:2e6d | 31 | high | `void * memset(void * s, int c, uint n)` | memset via setmem; returns s. |
| 1000:2e8c | 82 | high | `void movmem(void * src, void * dest, uint length)` | Overlap-safe memory move (copies backwards when dest > src). |
| 1000:2ede | 33 | high | `void * memmove(void * dest, void * src, uint n)` | memmove via movmem; returns dest. |
| 1000:2eff | 27 | medium | `int __creat(int attrib, char * path)` | DOS create file (INT21 AH=3Ch) helper used by open() with O_CREAT; returns handle or -1. |
| 1000:2f1a | 18 | medium | `void __trunc(int handle)` | Truncates file at current position (INT21 AH=40h write 0 bytes); used by open() with O_TRUNC. |
| 1000:2f2c | 367 | high | `int open(char * path, uint access, uint mode)` | POSIX-style open: handles O_CREAT/O_EXCL/O_TRUNC, text/binary default (_fmode DS:2612, _notUmask DS:2614), records flags in _openfd DS:25ea. |
| 1000:309b | 79 | high | `int _open(char * path, uint oflag)` | DOS open file (INT21 AH=3Dh); stores flags in _openfd[handle]. |
| 1000:30ea | 27 | high | `int printf(char * format)` | printf to stdout (DS:246c) via __vprinter (1000:0a8e) with __fputn as output function (variadic). |
| 1000:3105 | 28 | high | `int _fputc(int c, FILE * fp)` | putc() slow path: decrements level then calls fputc. |
| 1000:3121 | 399 | high | `int fputc(int c, FILE * fp)` | Writes a character to a stream (buffered, line-buffered or unbuffered; LF->CRLF for unbuffered text). Uses DS:706c as temp. |
| 1000:32b6 | 20 | high | `int fputchar(int c)` | Writes a character to stdout (DS:246c) via fputc. |
| 1000:32ca | 510 | high | `int __fputn(FILE * fp, uint n, char * s)` | Writes n bytes from s to stream, honouring buffering mode; returns n or 0 on error. Output routine for printf. |
| 1000:34cd | 220 | high | `int putenv(char * name)` | Adds or replaces a NAME=value entry in the environment array (DS:274e), growing it if needed. |
| 1000:35a9 | 88 | high | `int puts(char * s)` | Writes string plus newline to stdout (DS:246c). |
| 1000:3601 | 209 | high | `int read(int handle, void * buf, uint len)` | Reads from handle via _read; in text mode strips CR and stops at Ctrl-Z. |
| 1000:36d2 | 29 | high | `int rename(char * oldname, char * newname)` | Renames a file (INT21 AH=56h); returns 0 or -1. |
| 1000:36ef | 282 | high | `int setvbuf(FILE * fp, void * buf, int type, uint size)` | Sets stream buffering (allocates buffer if buf NULL); sets exit flush hook DS:244c to _xfflush. |
| 1000:380c | 63 | high | `char * strcat(char * dest, char * src)` | Appends src to dest. |
| 1000:384b | 48 | high | `int strcmp(char * s1, char * s2)` | Compares two strings. |
| 1000:387b | 41 | high | `char * strcpy(char * dest, char * src)` | Copies src to dest. |
| 1000:38a4 | 65 | high | `int stricmp(char * s1, char * s2)` | Case-insensitive string compare (ASCII a-z folded). |
| 1000:38e5 | 31 | high | `uint strlen(char * s)` | Returns string length (0 for NULL). |
| 1000:3904 | 49 | high | `char * strncpy(char * dest, char * src, int maxlen)` | Copies at most maxlen chars, zero-padding the rest. |
| 1000:3935 | 298 | high | `long dostounix(date * d, dostime * t)` | Converts DOS struct date/time to Unix time (seconds since 1970), applying timezone DS:2786 and DST. |
| 1000:3a5f | 516 | high | `void unixtodos(long time, date * d, dostime * t)` | Converts Unix time to DOS struct date and struct time, applying timezone and DST; uses month table DS:2758. |
| 1000:3c63 | 494 | high | `void tzset(void)` | Parses TZ environment variable into timezone (DS:2786), daylight (DS:278a) and tzname[] (DS:277e/2782); defaults to EST5EDT. |
| 1000:3e51 | 223 | medium | `int __isDST(int year, uint month, uint yday, uint hour)` | Returns 1 if the given time falls in US daylight saving time (year is years since 1970); uses cumulative day table DS:2764. |
| 1000:3f30 | 337 | high | `int __write(int handle, void * buf, uint len)` | write(): handles append mode and LF->CRLF translation for text-mode handles via a 128-byte buffer, calling _write. |
| 1000:4081 | 60 | high | `int _write(int handle, void * buf, uint len)` | DOS write (INT21 AH=40h); fails with EACCES if handle is read-only; sets _openfd changed flag. |
| 1000:40bd | 61 | high | `void _xfclose(void)` | Exit hook: closes all open streams in _streams. |
| 1000:40fa | 56 | high | `void _xfflush(void)` | Exit hook: flushes the first 4 standard streams. |
| 1413:0002 | 27 | medium | `long get_time_ms(void)` | Returns time(NULL) multiplied (via LXMUL helper) into a millisecond-ish long counter; used by menu idle timer in 1fcc:26e0 (2000 -> start demo). |
| 1413:001d | 145 | medium | `void show_text_screen(char * name, int row)` | Opens a resource from the data archive (265a:0006) and copies char/attr pairs into the 80-column text screen buffer at DS:22a8 starting at row, until '@' or EOF; then gotoxy to the end position. |
| 1413:00ae | 529 | medium | `void read_player_joystick(char player, char dt)` | For players using a joystick/gamepad (device in DS:0584[player]) polls the stick (2e39:0004) at an interval counter (DS:0682) and sets the 5 control flags DS:4d27[player*5]; then computes key-press edge flags DS:62a1 from previous state DS:62b1. |
| 1413:02bf | 179 | medium | `void build_player_color_gradients(void)` | For 4 players interpolates 5 RGB shades between two colors (DS:296e/2971 tables) and writes them into the palette buffer pointed to by DS:628d. |
| 1413:0384 | 163 | medium | `void load_fonts(void)` | Loads the three fonts (/KIRJ.@F etc.) into DS:061f/0623/0627 (fatal 'load error' if first fails), small images DS:4484/4488/448c and a palette into DS:628d. |
| 1413:0427 | 697 | medium | `void load_game_graphics(void)` | Allocates 4x17 car sprite buffers (DS:48e7) and the 64000-byte track surface map (DS:4504), then loads palettes, images and sprites from the data archive (/PartII, /tune_ind.@16, ...) while advancing the loading progress bar (1fcc:3157). |
| 1413:06e0 | 159 | high | `void load_samples(void)` | Opens '=/samples' in the archive and loads up to 27 sound samples into DS:44e6; on failure shows 'UNABLE TO LOAD SAMPLE (OUT OF MEMORY)' if sound is enabled. |
| 1413:077f | 110 | medium | `void draw_track_object_preview(int x, int y, uint obj, char variant)` | Fetches track object image #obj (variant) from XMS (base handle DS:4d8f, count DS:4d93) into a temp 30000-byte buffer and draws it scaled down 1:5 at x,y (track thumbnail). |
| 1413:07ed | 152 | medium | `void shuffle_start_positions(char reassign)` | Optionally assigns sequential grid slots to active players (DS:4427), then randomly swaps the start-grid slot byte (DS:28c9 + player*0x36) between players. |
| 1413:08a2 | 428 | medium | `bool draw_track_preview(char * name, int x, int y)` | Opens a track file and draws a 1:5 scaled thumbnail of its objects at x,y; prints 'OLD TRACK!' and returns 1 if the version byte is not 2. Aborts early on keypress (DS:22a2). |
| 1413:0af0 | 75 | medium | `void draw_dither_rect(int x1, int y1, int x2, int y2, char color)` | Fills a rectangle with a checkerboard (every other pixel) of color on the screen buffer DS:1d6d. No known callers. |
| 1413:0b3b | 43 | high | `void opl_silence_channels(void)` | Writes AdLib/OPL registers 0xB0-0xB3 and 0xA0-0xA3 to key-off/clear the first 4 FM channels (engine sounds). |
| 1413:0b66 | 387 | high | `bool top10_load(char * path)` | Reads the TOP10 table (11 records of 0x1d bytes at DS:4656, time at +0x14) and checksums from the track file; fatal 'TOP10 error' on checksum mismatch, clears table if not version 2. |
| 1413:0ce9 | 332 | high | `bool top10_save(char * path)` | Writes the TOP10 table (DS:4656, 11x0x1d bytes) with checksums back into the track file at offset 8. |
| 1413:0ef8 | 100 | medium | `void keyboard_to_controls(void)` | Keyboard event hook: matches last scancode DS:22a2 (bit7 = release) against player key bindings DS:4d3b[4][5] and sets/clears control flags DS:4d27. |
| 1413:0f5c | 786 | medium | `void draw_top10_list(int x, int y)` | Draws the TOP10 table at x,y: highlights rows reached by players (DS:442f), prints rank, name, time and car/tuning info for each record. |
| 1413:126e | 426 | medium | `void smooth_track_edges(void)` | Anti-aliases the 320x190 track image (buffer DS:1d6f) by replacing edge pixels according to a 5x6 color table at DS:068b. |
| 1413:1418 | 126 | medium | `byte track_map_get(int x, int y, char surface)` | Reads the track collision map: if surface==0 returns byte>>3 of DS:4504 map (height/zone), otherwise the 5-bit surface type from low 3 bits plus 2 bits in packed map DS:4508. |
| 1413:1496 | 164 | low | `void precompute_line_of_sight(void)` | For each route point (DS:4e0b/5063, count DS:4e09) and each special object 0x44/0x45 (DS:2ee0/2ef4, count DS:2ea3), traces a line (1413:2d26) and records up to 30 unobstructed pairs in DS:2ea4/2ec2. |
| 1413:153a | 123 | medium | `void track_map_set(int x, int y, byte surface, char height)` | Writes the collision map: DS:4504[y*320+x] = height*8 + (surface&7) and the 2 high surface bits into packed map DS:4508. |
| 1413:15b5 | 387 | low | `void track_stamp_object_mask(int x, int y, int obj, int variant, int flags)` | (Decompile failed) Fetches object mask from XMS and writes its surface values into the collision map via track_map_get/track_map_set while building a track. |
| 1413:17d9 | 2327 | high | `int load_track(char * name)` | Loads a track file: version/checksum checks, name/author strings DS:47a5/47e6, objects drawn to DS:1d6f, route points, start positions, collision map; loads TOP10. Returns 0 ok, 1 old/bad, 2 too new. |
| 1413:20f2 | 723 | medium | `void load_slicks_dat(void)` | Loads SLICKS.DAT track objects and /masks into XMS (handles DS:4d8f/4d91, counts DS:4d93/4d97), caches special objects in DS:2dd4, and locates the data offset DS:1da2; fatal errors on XMS/memory problems. |
| 1413:23c5 | 295 | medium | `void reset_players_race_state(void)` | Clears per-player race state for 4 players (player struct DS:2899 stride 0x36, laps, damage, timers DS:4da9=60000, DS:4467=30000, etc.). |
| 1413:24ec | 133 | medium | `void recolor_car_sprite(char player, byte * sprite)` | Remaps sprite pixels 1-5 to the player's color range (player*5+c) and 0xff to 0x19. Sprite header: byte0=width/4, byte1=height. |
| 1413:2571 | 264 | medium | `void find_car_sprite_markers(char player, char frame, char * sprite)` | Scans a car sprite frame for marker pixels 0xff/0xfe, stores up to 2 marker coordinates in DS:4548/45c8[player*0x20+i*0x10+frame], and replaces them with normal colors. |
| 1413:2679 | 322 | low | `void build_car_shadow_sprite(int player)` | Builds a square sprite in the player's 17th sprite buffer (DS:4927+player*0x44) sized from DS:4867/486b[player], filled with a dithered color 0x25 pattern. |
| 1413:27bb | 27 | low | `void sprite_transform_swapped(byte * dst, byte * src)` | Wrapper: calls 2aa3:0005(src, dst, 1) (sprite rotate/copy). No known callers. |
| 1413:27d6 | 40 | high | `int apply_sign(int value, int sign)` | Returns -value if sign < 0, else value. |
| 1413:27fe | 111 | medium | `uint is_track_solid(int x, int y, char player, char layer)` | Gets surface type at x,y (track_map_get, layer taken from player DS:4d6b if player>=0) and dispatches via a 6-entry switch table at DS:2881 to decide if the point blocks movement. |
| 1413:2899 | 1011 | medium | `void player_wall_hit_snap(int cell_x, int cell_y, char player)` | Called when a car's movement trace hits a wall: checks the 4 neighbouring cells via tile_is_blocked (1413:27fe), recomputes/damps the velocity longs (DS:6211/6221) and heading (DS:28ad, 0x36-byte player struct), and snaps position (DS:4d6f/4d7f, fixed-point x100) to the cell centre. Sets DS:0661 if speed (DS:6231) > 300. |
| 1413:2c8c | 154 | medium | `char find_player_near_point(int x, int y, char exclude_player, char layer)` | Scans the 4 players (active flag DS:4427, layer DS:4d6b) for one other than exclude_player whose position (DS:4d6f/4d7f /100) is within 5 units of (x,y). Returns player index+1, or 0 if none. |
| 1413:2d26 | 504 | medium | `char trace_line_collision(int x1, int y1, int x2, int y2, int * out_x, int * out_y, char scale, char check_player, char player, char layer)` | Bresenham-style walk from (x1,y1) to (x2,y2) testing tiles (1413:27fe) and optionally other players (1413:2c8c). On wall hit writes last free point*scale to out_x/out_y, calls player_wall_hit_snap and returns 0xff; on player hit returns player+1; 0 if line is clear. Also used by AI shortcut precomputation (1413:1496). |
| 1413:2f1e | 1280 | medium | `int load_player_car(char player, char car_type)` | If player's car (DS:442b[player]) changed, opens the 'car_<n>' data (string DS:071b) via the SLICKS.DAT loader, reads ~30 car stat bytes into per-player arrays DS:4867..48e3 and DS:479d, loads 16 car sprite frames (DS:48e7+player*0x44) and builds rotated/masked images. Returns 1 on load failure, else 0. |
| 1413:341e | 799 | high | `char load_saved_game(char * filename)` | Reads a .SSS saved game: checks header bytes 'S',8, restores the track list (DS:05ca, count DS:144c, current DS:05c8) matched against loaded tracks, then 4 players' car, active flag, money (DS:6209), points (DS:4457) and 13 equipment/weapon values (DS:6320). Errors: WRONG FILE VERSION / TRACK NOT FOUND / CANNOT FIND HUMAN PLAYER. Returns 0 ok, 1/2 on error. |
| 1413:373d | 439 | high | `char save_game_file(char * filename)` | Writes a .SSS saved game (header 'S',8, track list, current track index, per-player name/car/active/color/money/points/equipment) – mirror of load_saved_game. Returns 1 if file cannot be opened, else 0. |
| 1413:38f4 | 428 | medium | `char savegame_file_dialog(char * out_filename, char * pattern, char save_mode)` | Lists files matching pattern (*.SSS) and shows a pick menu with LOAD,DELETE (or SAVE,SAVE AS..,DELETE when save_mode). Handles 'NO FILES TO LOAD..', name entry ('SAVING FILE:') and deletion confirmation. Copies chosen name into out_filename; returns 1 if cancelled/empty. |
| 1413:3aa0 | 61 | high | `int menu_load_game(void)` | Menu callback: runs savegame_file_dialog in load mode, appends extension and calls load_saved_game. Returns 1 on cancel. |
| 1413:3add | 61 | high | `int menu_save_game(void)` | Menu callback: runs savegame_file_dialog in save mode, appends extension and calls save_game_file. Returns 1 on cancel. |
| 1413:3b1a | 868 | medium | `void draw_player_hud_bars(char player)` | Draws the player's small status bars in the bottom HUD (x=player*0x3c+..): current weapon ammo bar + icon, fuel bar (DS:28c5 vs tank) and damage bar (DS:28b1), on both video pages (DS:1d6d/1d6f). Colors cached at DS:62c1..62c3/0737. |
| 1413:3e7e | 535 | medium | `void draw_player_hud(char player)` | Draws a player's HUD panel background (DS:4433 image), lap counter or finishing position (DS:442f) and lap/race time, then calls draw_player_hud_bars. |
| 1413:4095 | 342 | low | `void dialog_adjust_value_0580(void)` | Small popup that displays and lets the user adjust the global DS:0580 (clamped 50..200) via a key jump table at DS:4211. Reached through a function-pointer table (no direct callers). |
| 1413:4258 | 569 | medium | `void ai_steer_to_target(char player, int waypoint)` | Computer-player steering: target is waypoint (DS:576b/59c3) or, if waypoint<0, the per-player target DS:62e8/62f0. Compares direction to target with heading (DS:61ff/0x4b0) and velocity, and sets control flags (DS:4d27 accel, 4d28 brake, 4d29/4d2a turn; 5 bytes per player). |
| 1413:4491 | 529 | low | `int popup_list_select(char selected, char count)` | Draws a popup list of count entries (string far pointers at DS:44be) with highlight on selected and handles keys via jump table at DS:473f; returns the result of the key handler. |
| 1413:494c | 190 | high | `char find_nearest_opponent(char player)` | Returns the index of the active player (DS:4427) closest (Manhattan distance of positions DS:4d6f/4d7f /100) to the given player. |
| 1413:4a0a | 83 | high | `char next_weapon_with_ammo(char player, char current)` | Cycles weapon slots 0..7 after current (wrapping) and returns the first with ammo >1 in the player's equipment array (DS:632a+player*0x1a), or -1 if none. |
| 1413:4a5d | 407 | medium | `char ai_target_in_line_of_fire(char player)` | AI fire decision (every ~11 frames, counter DS:62c4): if the current weapon (DS:280e) has ammo, steps along the car heading for the weapon's range and returns 1 if another active car is within 7 units; 2 if no ammo; else 0. |
| 1413:4bf6 | 238 | medium | `void damage_player(char player, long amount)` | If damage is enabled (DS:2888, DS:2f08) scales amount by car armour (DS:48e3) and adds it to the player's damage values (DS:28b1.., capped at 999); randomly picks spin direction DS:28b9. |
| 1413:4ce4 | 185 | medium | `void spawn_explosion_sprites(int x, int y, char count)` | Creates count animated effect sprites at (x,y): first one centred (sprite set DS:2866), others with random offsets (DS:285a); sets their lifetime in the sprite table at DS:2226. |
| 1413:4d9d | 271 | low | `void explosion_blast(int x, int y, long force, int damage)` | Applies an explosion at (x,y) to every active car within distance 0x33: pushes velocity (DS:6211/6221) scaled by distance and calls damage_player with damage/distance. Called via pointer/table (no direct callers). |
| 1413:4eac | 1622 | medium | `void ai_update_player(char player, char dt)` | Computer-player brain: state machine DS:6308 (0=follow waypoints DS:62e0, 1=go to target/pit/shortcut DS:62e8/62f0, 2=reverse/unstick with timers DS:62f8/6300), stuck detection (DS:62c8/62d0/62d8), fuel/damage based pit decision (DS:6314), fire flag DS:2812 via ai_target_in_line_of_fire; uses ai_steer_to_target. |
| 1413:5502 | 13535 | medium | `void race_main_loop(void)` | Huge (13.5KB) in-race frame loop (decompile failed): input, car physics, wall/player collisions via trace_line_collision, weapons/explosions, AI (ai_update_player), damage, HUD redraw, sounds; runs until the race ends. Called from play_race. |
| 1413:969d | 1240 | medium | `char intermission_menu(int best_time)` | Between-races screen (plays /intermed.wav): shows per-player money (DS:6209), names, best lap marker, next track and 'track N/M', and the menu CHANGE CARS / SAVE GAME / NEXT TRACK / END MATCH (key table DS:9be8). Returns nonzero if the match should end. |
| 1413:9f82 | 3456 | medium | `int play_race(char * track_name, int track_index)` | Runs one race: allocates HUD images, loads car sprites, loads the track (1413:17d9, shows OLD TRACK/format errors), places sprites/objects, start-light sequence (/lahto1), calls race_main_loop, then awards money/points, updates top10 (DS:4656, 0x1d-byte records), and shows intermission_menu / final results. |
| 1413:ad02 | 111 | medium | `void print_colored_text_line(char * text)` | Text-mode output of a string where \x01<c> sets textcolor and '\|' moves the cursor to the next line (gotoxy); finishes with a newline (cputs/puts). |
| 1413:ad71 | 255 | medium | `void print_exit_order_info(void)` | At exit of the unregistered version prints the colored ordering/shareware info screen (strings DS:0b88..0fb7) using print_colored_text_line. |
| 1413:ae70 | 118 | high | `void check_free_memory(uint conv_required, uint xms_required_kb)` | Prints 'Memory status after loading EXE' (conventional via coreleft-like 1000:057d, XMS via 2f7c:0033) and exits with an error message if either is below the required amount (main calls it with 350, 500). |
| 1413:aee6 | 3179 | high | `int main(int argc, char * * argv)` | Program entry: prints banner, opens SLICKS.000 data, checks XMS/CPU/memory, reads SLICKS.REK registration name, parses args, loads config/tracks/players, shows start images and trial notice, runs the main menu loop calling play_race for each track of the match, then end screens, palette fade and shareware info. |
| 1413:bb5a | 36 | high | `int rnd(int n)` | Returns a random number 0..n-1 computed as (long)rand()*n/0x8000 (inlined Borland random() macro). |
| 1413:bb7e | 20 | high | `void randomize_seed(void)` | srand((unsigned)time(NULL)) – the expansion of Borland's randomize() macro. |
| 1fcc:0037 | 109 | medium | `int car_free_weapon_capacity(char player, char part)` | Base capacity of the player's car (table DS:0132 indexed by car DS:4423[player]) minus capacity used by installed weapon-type parts (flag 2 in DS:16aa, levels in DS:6320[player*13]) and the candidate part; clamped at 0. |
| 1fcc:00a4 | 48 | medium | `void top10_clear_and_save(char * filename)` | Clears the 11 top-10 records (stride 0x1d at DS:466a), resets DS:4795 and writes the record file via FUN_1413_0ce9(filename). |
| 1fcc:0340 | 86 | low | `void frag_1fcc_0340(void)` | Mis-disassembled code fragment (uses caller's BP frame and registers); part of a larger function, not a real entry point. |
| 1fcc:0396 | 45 | high | `int tracklist_find(int track)` | Searches the race track playlist (far int array DS:05ca, count DS:144c) for a track index; returns position or -1. |
| 1fcc:03c3 | 87 | high | `void tracklist_add(int track)` | Appends a track to the playlist DS:05ca if not already present; track<0 adds all tracks (DS:464c total). |
| 1fcc:041a | 76 | high | `void tracklist_remove(int track)` | Removes a track from the playlist DS:05ca, shifting the rest down; track<0 clears the playlist. |
| 1fcc:0466 | 33 | high | `void tracklist_toggle(int track)` | Toggles a track in/out of the race playlist. |
| 1fcc:0487 | 46 | high | `void tracklist_select_all(void)` | Fills the playlist DS:05ca with all tracks 0..DS:464c-1 in order. |
| 1fcc:04b5 | 91 | high | `void tracklist_shuffle(void)` | Randomly shuffles the race playlist (swap with random(DS:144c)). |
| 1fcc:13d5 | 196 | high | `void profile_copy(int dst, int src)` | Copies a player profile: name (21 bytes DS:2f0b), keys (9 bytes DS:403b), DS:43bf, stats (10 words DS:386b), colours (6 bytes DS:0159), flags DS:373f and car DS:3807. |
| 1fcc:1499 | 84 | medium | `int profile_find_next(int index, char dir)` | Steps from a profile index in direction dir to the next profile that is not already assigned to a player slot (DS:03b1[4]) or is a shared one (flag 2 in DS:373f); returns original index if none. |
| 1fcc:2291 | 85 | medium | `void mainmenu_init(void)` | Prepares the main menu: loads background image into buffer DS:4504, blits it to both screen pages and plays /mainmenu.wav. |
| 1fcc:22e6 | 853 | medium | `void mainmenu_draw(char selected)` | Draws the main menu frame: 7 menu items (strings ptrs DS:44a2) with the selected one highlighted, player type icons, track counts, enabled weapon icons, pulsing colour and REGISTERED tag; flips page. |
| 1fcc:263c | 119 | medium | `void load_car_images(void)` | Counts available cars (DS:4512) by probing FUN_1413_2f1e and loads /carimage16 images into far pointer array DS:4827. |
| 1fcc:26b3 | 18 | medium | `void title_show_help(void)` | Shows the help viewer (FUN_2afd_0da5) for the title topic and sets help-shown flag DS:1798; called from main on F1/Y keypress at the title. |
| 1fcc:26c5 | 27 | high | `void copy_settings_block(GameSettings * dst, GameSettings * src)` | memcpy(dst, src, 0x6a); used to restore the game settings block at DS:144c from backup DS:63f7. |
| 1fcc:26e0 | 317 | medium | `int mainmenu_loop(void)` | Main menu loop: restores saved settings if DS:1799, redraws menu, reads keys and dispatches via jump table at DS:29b7 (12 keys); idle timeout triggers key 0x58. |
| 1fcc:29e7 | 946 | medium | `void show_race_results(int * points)` | Sorts the 4 players by score, draws result table with names and points, increments race count and win count in profile stats (DS:386f/3871), waits for key with palette fades. |
| 1fcc:2d99 | 46 | low | `bool player_has_upgrade_over4(char player)` | Returns true if either of the player's first two parts (DS:6320[player*13+0..1]) is above level 4. |
| 1fcc:2dc7 | 326 | medium | `int tuning_part_price(char player, char part)` | Returns the price of the next upgrade of a part for a player: -1 if unavailable (player absent, weapon disabled, unregistered), 0 if maxed (DS:16de max level), else cost from DS:16c4 (scaled per level) or DS:0105. |
| 1fcc:2f0d | 88 | high | `void profiles_init_defaults(void)` | Initialises the three built-in profiles: <NONE>, COMPUTER and DEFAULT with default flags/car/values. |
| 1fcc:2f65 | 194 | medium | `void draw_time_value(int x, int y, int value, void * font, char color, char flag)` | Converts a tick value (value*9/0x1000 style scaling) to an 'SS.HH' string and draws it with the given font/colour. |
| 1fcc:3027 | 177 | medium | `void draw_track_name_and_record(void)` | Draws the current track's name (list DS:4648, playlist index DS:05c8) and, if present, the record time DS:4687. |
| 1fcc:30d8 | 127 | low | `void init_player_offsets(char player)` | Computes ten per-player word values (DS:4db9..4e01) as constants minus DS:479d[player]; likely sprite/code offset setup. |
| 1fcc:3157 | 187 | medium | `void draw_loading_progress(int percent)` | Draws the loading progress bar (extends from previous position DS:179a) with colour by progress and the version string '1.30D'. |
| 1fcc:3212 | 797 | high | `void save_config(void)` | If config dirty flag DS:065f is set, writes SLICKS.CFG (settings, keys, players, volumes, track dir DS:0588) and SLICKS.PLR (user profiles from index 3). |
| 1fcc:352f | 465 | high | `void load_config(void)` | Reads SLICKS.CFG (magic 0x0e, language check) into settings globals (DS:0583, 2894, 0580, 05c6, 4d3b keys, 144e, 03b1 slots, track dir DS:0588) and applies sound volume. |
| 1fcc:3700 | 67 | high | `void load_language(char lang)` | Builds '/langN.txt' from template and loads the language text file; fatal error if it fails. |
| 1fcc:3743 | 102 | high | `int wait_key_or_joystick(void)` | Waits for a new keypress (scancode DS:22a2) or joystick button on port 0x201 (returns 0x39 space); optional timeout when DS:05c4 set; waits for key release. |
| 1fcc:393c | 388 | high | `void load_profiles(void)` | Loads user player profiles from SLICKS.PLR (magic 0x97) after the 3 built-in ones; sets DS:2f09 profile count. |
| 1fcc:3ac0 | 360 | medium | `void setup_race_players(char no_computer, char car_mode)` | For the 4 slots (profiles DS:03b1) sets player type DS:4427 (-1 human, 1 computer, 0 none), colours DS:296e, car DS:4423 (fixed or random), loads car data, counts players DS:4477 and builds human list DS:4453. |
| 1fcc:3c28 | 155 | medium | `void apply_game_mode_rules(void)` | Sets weapon-enable and rules globals (DS:2882..2892) from game mode DS:1466: preset bitmasks or custom values for mode 4. |
| 1fcc:3cc3 | 81 | medium | `void init_default_settings(void)` | Resets settings to defaults: volume 0, one track, profiles slots =1, weapons disabled, etc. |
| 1fcc:3d14 | 363 | high | `char select_language_menu(void)` | Text-mode menu listing available /langN.txt files (first line of each); arrow keys select; returns 1-based language number. |
| 1fcc:3e7f | 87 | high | `int scan_tracks(char * dir)` | Scans the track directory into the name list DS:4648 and allocates the playlist array DS:05ca; returns track count. |
| 1fcc:3ed6 | 53 | high | `void read_current_date(void)` | Gets current date into DS:4797 (day), DS:4799 (month), DS:479b (year); day=0 if year<1997. |
| 1fcc:3f0b | 262 | high | `void parse_command_line(int argc, char * * argv)` | Parses argv: '-'/'/' switches via jump table DS:40b7, '-ejvb'/'-wpns' flags DS:012f/0130; other arg is the track directory copied to DS:0588 with trailing backslash. |
| 1fcc:40df | 212 | high | `void sort_track_names(void)` | Bubble-sorts the track name list DS:4648 alphabetically. |
| 1fcc:41b3 | 57 | medium | `char tuning_nth_available_part(char n)` | Returns the index of the n-th tuning part that is available for purchase (price>=0), or 0xff. |
| 1fcc:41ec | 215 | medium | `void ai_buy_upgrades(void)` | Computer players spend their money DS:4457 on random affordable upgrades (DS:6320). |
| 1fcc:42c3 | 843 | medium | `char tuning_draw_columns(char sel_col, char sel_row, char only_player, char only_row, char rows, char hl_color, char bar_color)` | Redraws tuning shop columns: per-player money, part prices, levels and level bars, highlighting the cursor; returns slot index of selected column. |
| 1fcc:460e | 71 | high | `char tuning_next_human(char cur, char dir)` | Finds the next/previous human player slot (DS:4427<0) from cur in direction dir; returns cur if none. |
| 1fcc:4655 | 1300 | high | `char tuning_shop(void)` | Tuning/upgrade shop screen: loads /tuning.@I, draws part list and players, AI buys, then key loop via jump table DS:4d51. |
| 1fcc:4d85 | 507 | high | `int tracklist_file_read(int index, char * * names_out)` | Reads SLICKS.TRK (magic 'SSTr'); index<0 allocates and returns all list names (21 bytes each), else loads list #index into the playlist; returns list count. |
| 1fcc:4f80 | 570 | high | `int tracklist_file_write(int del_index, char * new_name)` | Rewrites SLICKS.TRK via DEL_THIS.$$$ temp, omitting list del_index, and appends the current playlist under new_name if non-null. |
| 1fcc:51ba | 305 | high | `void tracklist_menu(int x, int y)` | LOAD/SAVE/DELETE/EXIT menu for saved track lists (SLICKS.TRK); prompts for NEW TRACK LIST name or delete confirmation. |
| 1fcc:58dc | 191 | medium | `void calc_player_car_stats(char player)` | Computes 7 car performance values for a player into DS:6388[player*7] by interpolating tables by tuning level (DS:6320). |
| 1fcc:599b | 19 | high | `int parse_int(char * s)` | Thin wrapper around atoi (FUN_1000_2382). |
| 2566:000e | 81 | medium | `int detect_cpu_type(void)` | Returns CPU class (Ghidra folded the detection code down to a constant 4, i.e. 486+); main warns or quits if it is below 4 or 3. |
| 256c:0000 | 211 | medium | `void x_put_pbm_region(uint x, int y, uint rx, int ry, int rw, char rh, byte * bitmap, uint page_offs)` | Mode X: draws only the sub-rectangle (rx,ry,rw,rh) of a planar bitmap at (x+rx, y+ry) on the page at page_offs (uses ScrnLogicalByteWidth DS:1d61). |
| 2579:0004 | 93 | high | `int x_rect_fill_clipped(int x0, int y0, int x1, int y1, byte color, uint page_offs)` | XLIB x_rect_fill_clipped: fills a rectangle with a colour, clipped to the clip rectangle at DS:1d73-1d79. Returns 1 if fully clipped. |
| 2579:0061 | 131 | high | `int x_rect_fill(int x0, int y0, int x1, int y1, byte color, uint page_offs)` | XLIB x_rect_fill: Mode X rectangle fill using the plane masks at DS:1b3c/1b40 (left/right edges). |
| 2579:00e4 | 100 | high | `int x_rect_pattern_clipped(int x0, int y0, int x1, int y1, byte * pattern, uint page_offs)` | XLIB x_rect_pattern_clipped: fills a clipped rectangle with a 4x4 pattern, using latches (pattern copied into VRAM at 0xfffc). |
| 2579:0148 | 208 | high | `int x_rect_pattern(int x0, int y0, int x1, int y1, byte * pattern, uint page_offs)` | XLIB x_rect_pattern: fills a rectangle with a 4x4 pattern using VGA latches. |
| 2579:0218 | 196 | medium | `int x_cp_vid_rect(int src_x0, int src_y0, int src_x1, int src_y1, int dest_x, int dest_y, int src_width, uint dest_width, uint src_page_offs, uint dest_page_offs)` | XLIB x_cp_vid_rect: VRAM-to-VRAM rectangle copy via latches between two pages/bitmaps of given widths. |
| 2579:02dc | 154 | low | `int x_shift_rect(int src_left, int src_top, int src_right, int src_bottom, int dest_left, int dest_top, uint screen_offs)` | XLIB x_shift_rect: latch copy of a rectangle to another position on the same page (decompilation is mangled; parameter list follows XLIB). |
| 25b0:0006 | 146 | medium | `void x_put_masked_pbm_behind(uint x, int y, byte * bitmap, byte max_bg_color, uint page_offs)` | Mode X masked planar-bitmap blit that only writes a pixel where the existing screen pixel is <= max_bg_color (depth/priority test; reads via the GC read map). |
| 25b9:0084 | 118 | high | `void x_put_masked_pbm(uint x, int y, byte * bitmap, uint page_offs)` | XLIB x_put_masked_pbm: draws a planar bitmap (width/4,height header) skipping colour-0 pixels. |
| 25b9:00fa | 118 | high | `void x_put_pbm(uint x, int y, byte * bitmap, uint page_offs)` | XLIB x_put_pbm: draws an opaque planar bitmap at (x,y) on the given page. |
| 25b9:0170 | 125 | high | `void x_flip_pbm(uint x, int y, byte * bitmap, int mirror, uint page_offs)` | XLIB x_flip_pbm: draws an opaque planar bitmap, horizontally mirrored if mirror != 0. |
| 25b9:01ed | 157 | high | `void x_get_pbm(uint x, int y, int width, byte height, byte * bitmap, uint page_offs)` | XLIB x_get_pbm: captures a screen rectangle into a planar bitmap buffer (writes width/4,height header). |
| 25e1:000a | 20 | high | `uint x_set_write_plane(byte x)` | Selects the write-plane mask for pixel column x (Sequencer map mask, port 3c4 index 2). |
| 25e1:001e | 33 | high | `void x_put_pix_noplane(uint x, int y, byte color, uint page_offs)` | Writes one pixel byte at (x,y) without setting the plane; the caller must call x_set_write_plane first. |
| 25e1:003f | 17 | high | `uint x_set_read_plane(byte x)` | Selects the read plane for pixel column x (GC read map select, port 3ce index 4). |
| 25e1:0050 | 33 | high | `byte x_get_pix_noplane(uint x, int y, uint page_offs)` | Reads one pixel at (x,y) without setting the read plane. |
| 25e8:0002 | 48 | high | `void x_put_pix(uint x, int y, byte color, uint page_offs)` | XLIB x_put_pix: sets the plane mask and writes one pixel (this build takes the colour before page_offs). |
| 25e8:0032 | 45 | high | `byte x_get_pix(uint x, int y, uint page_offs)` | XLIB x_get_pix: selects the read plane and returns the pixel at (x,y). |
| 25ee:0000 | 98 | medium | `void x_set_logical_width_internal(void)` | Internal XLIB helper: register params (CX=requested width, BX=fallback). Programs the CRTC offset (3d4/13) and recomputes ScrnLogicalByteWidth DS:1d61, LogicalPixelWidth 1d63, LogicalHeight 1d65, MaxScroll 1d67/1d69 and clip bounds 1d73-1d79. |
| 25ee:0062 | 37 | medium | `void x_clear_vram_vsync(void)` | Internal XLIB helper: enables all planes, waits for vertical retrace, then clears the whole 64K VGA segment. |
| 25ee:0087 | 254 | high | `int x_set_mode(int mode, int width)` | XLIB x_set_mode: sets one of the Mode X modes (0..13) from the CRTC table at DS:1d28, clears VRAM, initialises globals at DS:1d44.. (CurrXMode 1d44) and the mouse (int 33h). Returns -1 for an invalid mode. |
| 25ee:0185 | 28 | high | `uint x_select_default_plane(byte plane)` | XLIB x_select_default_plane: sets both the write map mask and the read map to the given plane. |
| 25ee:01a1 | 203 | high | `uint x_set_splitscreen(int line)` | XLIB x_set_splitscreen: enables a split screen at a scanline (CRTC line compare). Moves Page0 offset DS:1d59 below the split area. |
| 25ee:026c | 212 | high | `uint x_page_flip(uint x, int y)` | XLIB x_page_flip: swaps the visible/hidden pages (double or triple buffer, DS:1d6d/1d6f/1d71) and sets the CRTC start address with pel panning at (x,y). Only sets the start address when no buffering is active. |
| 25ee:035d | 118 | high | `uint x_hide_splitscreen(void)` | XLIB x_hide_splitscreen: moves the line compare to the bottom so the split screen is hidden. |
| 25ee:03d3 | 121 | high | `uint x_show_splitscreen(void)` | XLIB x_show_splitscreen: restores the line compare to SplitScrnScanLine DS:1d53. |
| 25ee:044c | 126 | high | `void x_adjust_splitscreen(int line)` | XLIB x_adjust_splitscreen: moves the split-screen start line (it must not be above the original split line). |
| 25ee:04ca | 104 | high | `int x_set_doublebuffer(uint page_height)` | XLIB x_set_doublebuffer: splits VRAM into two pages of page_height lines and sets VisiblePageOffs/HiddenPageOffs (DS:1d6f/1d6d). Flag at DS:1d4f. |
| 25ee:0532 | 124 | high | `int x_set_triplebuffer(uint page_height)` | XLIB x_set_tripplebuffer: sets up three pages for triple buffering (DS:1d51 flag, WaitingPageOffs 1d71). |
| 25ee:05ae | 41 | high | `void x_set_cliprect(int left, int top, int right, int bottom)` | XLIB x_set_cliprect: sets the clip rectangle at DS:1d77 (left, in 4-pixel units), 1d73 (top), 1d79 (right) and 1d75 (bottom), normalising the order. |
| 25ee:05d7 | 14 | high | `void x_text_mode(void)` | XLIB x_text_mode: clears VRAM and returns to text mode via int 10h. |
| 25ee:05e5 | 16 | high | `void x_wait_vsync(void)` | XLIB x_wait_vsync: waits for the start of vertical retrace (port 3da bit 3). |
| 264d:0017 | 32 | medium | `void vesa_next_bank(void)` | VESA: advances the current video memory window by the granularity step and calls the VBE window function (variables live in the code segment). Used for SVGA PCX display. |
| 264d:0037 | 159 | medium | `int vesa_init_mode(int vesa_mode, char * info_buf)` | VESA: int 10h AX=4F00/4F01/4F02 check for the 'VESA' signature, then sets the mode (0x101/0x103/0x107) and stores the window granularity, step and window function pointer. Returns 0 on success. |
| 265a:0006 | 1114 | medium | `FILE * res_fopen(char * name)` | Opens a data file either directly or from the packed archive ("MF\x1a" header, 19-byte directory entries of 15-char name + 24-bit offset, count DS:1d9c, base DS:1d9e). 'name/' opens the archive; a '+' or '=' prefix uses the saved position DS:1da2. Returns the FILE* positioned at the entry (mode string at DS:1def). |
| 265a:0460 | 61 | medium | `long res_init_archive(char * name)` | Calls res_fopen (main passes "SLICKS.000"-style archive name) to load the archive directory, then returns the ftell position and closes the file. |
| 26a3:000d | 40 | medium | `long long_abs(long value)` | Returns the absolute value of a 32-bit integer (callers pass x, x>>15). |
| 26a3:0035 | 62 | medium | `int isqrt_long(long n)` | Integer square root: counts up while i*i <= n (uses the long multiply helper). |
| 26a3:0073 | 1379 | medium | `int atan2_dist(int dx, int dy, uint * dist)` | Computes the angle of the vector (dx,dy) in tenths of a degree (0..3599) using a piecewise approximation, and writes an approximate vector length to *dist. |
| 26a3:05d6 | 55 | medium | `int angle_diff_to(int dx, int dy, int cur_angle, uint * dist)` | Returns atan2_dist(dx,dy) - cur_angle normalised to -1800..1800 (tenths of a degree); used for steering. |
| 2703:000d | 90 | medium | `int bios_date_checksum(void)` | Hashes the digit pairs of the BIOS date string at F000:FFF5 ("MM/DD/YY"). blaster.cfg stores this value to check the cfg was written on this machine. |
| 2709:0007 | 280 | high | `int save_bmp_screenshot(char * filename)` | Writes the current Mode X page (DS:1d6d) as a 320x200 8-bit BMP: header bytes from DS:1df3, palette via a get-palette call, then pixels bottom-up. Returns 1 on open failure. |
| 2709:011f | 218 | medium | `int take_screenshot(char * name_prefix)` | Screenshot hotkey handler: builds "SCREEN00.BMP" (with a 6-char prefix), finds the first unused number 00-98 and calls save_bmp_screenshot. Enabled by the flag at DS:1df2; waits for the key release on port 60h. |
| 2728:0009 | 519 | high | `byte * font_load(char * filename, byte flags)` | Loads a bitmap font file (magic 0xC3) through res_fopen into a malloc'd block (header: count, spacing, height, ..., palette, char map, widths, glyph bitmaps). Returns a far pointer, or NULL on failure. |
| 2728:0210 | 17 | medium | `byte font_set_color(char color, byte * font, char index)` | Sets font palette entry 'index' to color (index < 0 sets the shadow colour at DS:1e42 instead). Returns the old value. |
| 2728:0221 | 51 | low | `byte font_set_color_body(void)` | Second entry into the body of font_set_color, reached with register params (AX=index, CL=color, DL=index) and the caller's BP frame. Probably a Ghidra mis-split. |
| 2728:0254 | 63 | high | `int font_find_glyph(byte ch, byte * font)` | Looks up character ch in the font's character map. Returns the glyph index, or -1 if not found. |
| 2728:0293 | 264 | high | `void font_draw_glyph(int x, int y, byte * font, uint page_offs, int glyph)` | Draws glyph number 'glyph' of a font column by column using x_set_write_plane/x_put_pix_noplane, mapping pixel values through the font palette. |
| 2728:039b | 210 | high | `int font_draw_char(int x, int y, byte ch, byte * font, char shadow, uint page_offs)` | Draws one character, first as a shadow offset by DS:1e44/1e45 in the shadow colour DS:1e42 if requested. Returns the glyph index. |
| 2728:046d | 182 | high | `int font_text_width(char * str, byte * font, int x)` | Returns the pixel width of a string (up to CR/LF/NUL) in the given font, with tab stops DS:1e40 and extra spacing DS:1e46. |
| 2728:0523 | 240 | high | `int font_print(int x, int y, char * str, byte * font, byte flags, uint page_offs)` | Prints a string with a bitmap font. flags&3: 1 = centred, 2 = right-aligned; flags&4 = shadow. Handles newlines and returns the width drawn. |
| 2728:0613 | 157 | high | `void font_print_int(int x, int y, int value, byte * font, byte flags, uint page_offs)` | Converts a signed integer to decimal text and prints it with font_print. |
| 2728:06b0 | 13 | medium | `byte gus_io_delay(void)` | Reads port 300h seven times as a short I/O delay; used during the GUS reset. |
| 2793:000d | 67 | high | `uint gus_poke(ulong addr, byte value)` | GUS: writes a byte to on-board DRAM at a 20-bit address (regs 43h/44h, data port base+107h; base at DS:1e85). |
| 2793:0050 | 64 | high | `byte gus_peek(ulong addr)` | GUS: reads a byte from on-board DRAM at a 20-bit address. |
| 2793:0090 | 98 | medium | `ulong gus_peek_addr(ulong addr)` | GUS: reads a 3-byte little-endian value (a stored DRAM address) from GUS memory. |
| 2793:00f2 | 83 | medium | `void gus_poke_addr(ulong addr, ulong value)` | GUS: writes a 3-byte little-endian value (a DRAM address) into GUS memory. |
| 2793:0145 | 23 | high | `byte gus_select_voice(byte voice)` | GUS: selects the active voice (port base+102h, written 3 times as a delay). |
| 2793:015c | 181 | high | `uint gus_set_volume(char channel, byte volume)` | GUS: sets the voice volume (0-255 scaled by the master volume DS:1e5c) through a log table, register 9. |
| 2793:0211 | 46 | high | `void gus_set_pan(char channel, byte pan)` | GUS: sets the voice pan position (register 0Ch). |
| 2793:023f | 387 | high | `void gus_start_voice(int sample, char voice, byte priority, byte mode)` | GUS: programs start, loop and end addresses for sample (address table at DS:6514) on a voice and starts it. Records the priority in DS:1e63[voice] and the sample in DS:64d2. |
| 2793:03c2 | 161 | high | `uint gus_stop_voice(char voice)` | GUS: stops a voice and sets its current position to the end address. |
| 2793:0463 | 172 | high | `void gus_reset(void)` | GUS: resets the card and initialises all 32 voices (zero volume, centred pan), active voices DS:1e88. |
| 2793:050f | 95 | high | `void gus_poll_voices(void)` | GUS: marks voices whose playback has stopped as free (clears DS:1e63[voice]). |
| 2793:056e | 285 | high | `void gus_detect(void)` | Detects a Gravis UltraSound from the ULTRASND env var (port DS:1e85), probes DRAM banks (count DS:1e87), resets the card and sets the flag DS:1e84. Prints "GUS detected." |
| 2793:068b | 158 | high | `void gus_set_frequency(char channel, uint freq)` | GUS: converts a playback rate in Hz to the frequency-control value for the active voice count (table at DS:1eb9) and writes register 1. |
| 2793:0729 | 598 | high | `int gus_upload_sample(FILE * fp, ulong length, int rate, byte flags)` | GUS: picks the DRAM bank with the most free space (DS:1e89/1e8b), uploads 8-bit sample data from the file (converted to signed), sets loop points (flags 2/4) and records rate DS:646e. Returns 0 on success. |
| 2793:097f | 36 | high | `void gus_free_all_samples(void)` | GUS: resets the DRAM bank allocation pointers and the sample count DS:1e61. |
| 2793:09a3 | 52 | high | `void adlib_write(byte reg, byte value)` | Writes an OPL2/AdLib register (ports 388h/389h) with the required delays, if FM is enabled (DS:1e5e). |
| 2793:09d7 | 29 | high | `uint sb_dsp_wait_write(void)` | Sound Blaster: waits (with timeout) until the DSP write port (DS:1edf) is ready. |
| 2793:09f4 | 19 | high | `void sb_speaker_on(void)` | Sound Blaster: sends DSP command D1h (speaker on). |
| 2793:0a07 | 19 | high | `void sb_speaker_off(void)` | Sound Blaster: sends DSP command D3h (speaker off). |
| 2793:0a1a | 87 | high | `uint sb_set_sample_rate(uint rate)` | Sound Blaster: sets the time constant (DSP 40h) for the rate and selects the DMA command (DS:1ee4) for normal or high speed. |
| 2793:0aa6 | 44 | high | `byte snd_init(uint mix_rate)` | Clamps the mixing rate to 4100..44100 (DS:1e5a) and initialises the sound system if enabled (DS:1e59). Main calls it with 15000. |
| 2793:0ad2 | 415 | high | `int snd_load_sample_data(FILE * fp, ulong length, int rate, byte flags, byte volume)` | Loads raw 8-bit sample data from an open file into a malloc'd far buffer (table DS:1ef9) for SB mixing, scaled by volume, or uploads it to the GUS. Returns the sample handle (DS:1e61), or a negative value on error. |
| 2793:0c71 | 806 | high | `int snd_load_wav(char * filename, byte flags)` | Opens a sound file with res_fopen, parses a RIFF/WAVE header (or the alternative 'tS' header) for length and rate, and calls snd_load_sample_data. Returns the sample handle, or -1. |
| 2793:0f97 | 189 | high | `void sb_start_dma(byte page, uint offset, uint length)` | Sound Blaster: programs the 8- or 16-bit DMA controller (channel DS:1ee3) for a transfer and starts DSP output. |
| 2793:127f | 20 | high | `uint sb_reset_dsp(void)` | Sound Blaster: resets the DSP (base+6, 1 then 0 with a delay loop). |
| 2793:12e7 | 220 | high | `void sb_parse_blaster_env(void)` | Parses the BLASTER env var (A/I/D/... handlers via a jump table at DS:1466), computes the DMA ports and IRQ vector/PIC values, and disables SB if the IRQ is already unmasked. |
| 2793:147e | 68 | high | `void snd_set_master_volume(byte volume)` | Sets the master volume 0-100 (DS:1e5c) and rebuilds the SB 8-bit volume table at DS:1ef5. |
| 2793:14c2 | 604 | medium | `void sb_init(void)` | Initialises the sound hardware: loads blaster.cfg/BLASTER, resets the DSP, allocates the DMA buffer, installs the IRQ, sets the rate and volume, and detects GUS. (Decompilation failed.) |
| 2793:171e | 30 | high | `void snd_set_channel_pan(char channel, char pan)` | Sets a channel's pan (-128..127 mapped to 0..15) on the GUS. |
| 2793:173c | 230 | high | `void snd_set_channel_freq(char channel, uint freq)` | Sets a channel's playback rate: computes the SB mixing step (DS:66b6/6656/6696) or calls gus_set_frequency. |
| 2793:1822 | 36 | high | `void snd_set_channel_volume(char channel, byte percent)` | Sets a channel's volume in percent (0-100), converted to 0-255. |
| 2793:1846 | 81 | high | `void snd_pause(void)` | Mutes all sound: saves the master volume to DS:1f02, sets it to 0 and sets the paused flag DS:1f03. |
| 2793:1897 | 75 | high | `void snd_resume(void)` | Restores the master volume saved by snd_pause and clears the paused flag DS:1f03. |
| 2793:18e2 | 58 | high | `int snd_stop_channel(char channel)` | Stops a playing channel. Returns 1 if it was active. |
| 2793:191c | 54 | high | `int snd_stop_all(void)` | Stops all channels, resumes the volume and returns the number of channels stopped. |
| 2793:1952 | 123 | high | `int snd_free_sample(char handle)` | Frees an SB sample buffer (table DS:1ef9) and shrinks the sample count DS:1e61. Returns 1 for an invalid handle. |
| 2793:19cd | 67 | high | `int snd_free_all_samples(void)` | Frees all loaded samples (SB) or resets GUS memory. |
| 2793:1a10 | 484 | high | `int snd_play_sample(int sample, byte flags, char priority)` | Plays a sample on a free (or lower-priority) channel. flags&1 = loop, flags&2 = do not restart if the same priority is already playing. Returns the channel number, or 0. |
| 2793:1bf4 | 275 | high | `void snd_load_blaster_cfg(void)` | Reads blaster.cfg (validated against bios_date_checksum): enable flag, port DS:1edf, IRQ DS:1ee1 and DMA DS:1ee3. Sets DS:1f04 and clears the BLASTER/ULTRASND env vars. |
| 2963:0042 | 15 | medium | `void install_critical_error_handler(void)` | Calls harderr(2963:0008) to install a DOS critical-error (INT 24h) handler; called from main. |
| 2971:0000 | 1228 | medium | `int sprite_load(char * filename, void * * dest, uchar flags)` | Loads a planar (Mode X) sprite from a data file (opened via 265a:0006), optionally RLE/'tI\x1a' header, allocating *dest if needed (flag 2 forces alloc, 4 = linear, 1 passed to opener via DS:1da8). Optionally remaps colors to current palette DS:2014. Returns nonzero on error; stores file pos in DS:1da2. |
| 2971:04cc | 46 | medium | `void * sprite_load_alloc(char * filename)` | Wrapper: loads a sprite via sprite_load into a newly allocated buffer and returns its far pointer (NULL on error). |
| 29c0:000a | 62 | high | `uchar char_toupper_intl(uchar c)` | Converts a-z to uppercase and CP437 lowercase å/ä/ö/é to uppercase Å/Ä/Ö/É. |
| 29c4:0008 | 214 | medium | `long exe_get_image_size(char * filename)` | Opens a file (mode string DS:2034), checks 'MZ' header and computes the EXE load image size from page counts; used to find data appended to the executable. Returns 0 if not an EXE. |
| 29d1:000e | 336 | high | `void palette_fade(int from_pct, int to_pct, int duration, uchar * palette)` | Fades the VGA palette from from_pct to to_pct brightness over duration (1/100 s, scaled by timer rate DS:2066 and tick counter DS:69e0), waiting vsync each step; then copies palette into current palette buffer DS:66dc (ptr DS:66d8). |
| 29e6:000e | 126 | medium | `int sprite_load_multi(char * filename, void * * dests, int count, uchar flags, char clear_first)` | Loads count consecutive sprites from one file into the array dests (continuing reads via filename DS:2040 after the first). Optionally NULLs entries first. Returns nonzero on error. |
| 29ee:000c | 406 | medium | `int palette_load(char * filename, uchar * * dest, uchar flags)` | Loads a 768-byte palette from a data file into *dest (flag 2 allocates, flag 4 also programs the VGA DAC, negative = auto). Returns 0 ok, 1 file error, 2 out of memory. |
| 29ee:01a2 | 54 | medium | `int palette_load_into(char * filename, uchar * buffer)` | Loads a palette file into the given buffer via palette_load; returns 2 if buffer is NULL. |
| 2a1b:0001 | 27 | high | `void vga_set_palette_entry(uchar index, uchar r, uchar g, uchar b)` | Writes one VGA DAC color via ports 3C8h/3C9h. |
| 2a1b:001c | 36 | high | `void vga_get_palette_entry(uchar index, uchar * r, uchar * g, uchar * b)` | Reads one VGA DAC color via ports 3C7h/3C9h. |
| 2a1b:0040 | 130 | high | `uchar palette_find_nearest(char r, char g, char b, uchar * palette)` | Returns the palette index (1..255) whose RGB is closest (sum of abs differences) to r,g,b. |
| 2a27:0002 | 198 | medium | `void build_tint_remap(uchar * palette, uchar * remap, int r, int g, int b, char percent)` | Builds a 256-entry color remap table mixing every palette color toward (r,g,b) by percent, using palette_find_nearest. |
| 2a27:00c8 | 170 | high | `void remap_screen_rect(int x1, int y1, int x2, int y2, uchar * remap, int page)` | Applies a color remap table to a rectangle of the Mode X screen at A000:page, plane by plane (stride DS:1d61). |
| 2a27:0172 | 166 | medium | `void tint_screen_rect(int x1, int y1, int x2, int y2, int r, int g, int b, char percent, uchar * palette, int page)` | Tints/darkens a screen rectangle toward an RGB color: builds remap table (reading DAC if palette NULL) and applies it with remap_screen_rect. Used for dialog/window shading. |
| 2a27:0218 | 203 | medium | `void remap_sprite_shadow(int x, int y, uchar * sprite, uchar * remap, int page)` | Applies a color remap table to screen pixels under the non-zero pixels of a planar sprite (shadow/tint effect) in Mode X. |
| 2a55:0003 | 205 | high | `int direction16_from_vector(int dx, int dy)` | Converts a vector to one of 16 compass directions (0..15) using slope thresholds (approx atan2). |
| 2a62:0005 | 490 | medium | `int text_input_dialog(int x, int y, char * prompt, char * buffer, char maxlen, void * font, uint flags)` | Draws a shaded box with prompt text (saving background unless flag 0x100), runs line editor 30bc:000a into buffer, restores background. Returns 1 if input empty/cancelled. |
| 2a80:00bd | 61 | high | `void delay_ms(uint ms)` | Busy-waits ms milliseconds using the BIOS tick counter (far ptr DS:22a4, 55 ms ticks). |
| 2a80:0103 | 190 | high | `void timer_set_rate(int hz)` | Programs PIT channel 0 to hz; for hz>=100 installs own INT 8 handler (2a80:0057, old vector saved in DS:69dc) and resets tick counters DS:69e0/69e4; for <100 restores the BIOS handler. Rate saved in DS:2066. |
| 2a9c:0001 | 116 | medium | `void copy_screen_page(int src_page, int dst_page)` | Copies a whole screen page line by line via a temp buffer (get_image 25b9:01ed / put_image 25b9:00fa), width DS:1d63, height DS:1d65. |
| 2aa3:0005 | 647 | medium | `void sprite_transform(uchar * src, uchar * dst, uchar mode)` | Rotates a planar sprite into dst: mode 1 = 90°, 2 = 180°, 3 = 270°, 0 = plain copy (memcpy). |
| 2acb:000c | 551 | medium | `void draw_sprite_rotated_scaled(int x, int y, uchar * sprite, uchar rotation, uchar step, int page)` | Draws a sprite pixel by pixel with putpixel (25e8:0002), rotated by 90° steps and downscaled by sampling every step-th pixel; skips color 0. |
| 2aee:0003 | 34 | medium | `void music_stop(void)` | Stops and frees the currently loaded music module (handle DS:2084, voice DS:69ec) via the 2793 player. |
| 2aee:0025 | 86 | medium | `char music_load_play(char * filename, uchar volume)` | If no music loaded, loads a music module (2793:0c71) and starts it at volume*2.5 (DS:1efd); returns handle DS:2084. |
| 2af5:000b | 61 | high | `uchar sprite_get_pixel(int x, int y, uchar * sprite)` | Returns pixel (x,y) of a planar sprite (header: width/4, height; 4 planes follow). |
| 2af5:0048 | 62 | high | `void sprite_set_pixel(int x, int y, uchar color, uchar * sprite)` | Sets pixel (x,y) of a planar sprite. |
| 2afd:0006 | 38 | high | `void help_init(char * helpfile, void * font)` | Stores help file name (strcpy to 3102:0000) and help font pointer DS:2096. |
| 2afd:002c | 55 | medium | `void help_copy_link_name(char * dst, char * src, int maxlen)` | Copies a help link/topic name up to '>' or control char (max maxlen) and NUL-terminates. |
| 2afd:0063 | 172 | medium | `void help_decode_markup(char * text)` | In-place converts help markup: '<<' -> '<', '<>' -> 0x0C, '<' -> 0x0B tag marker; removes newlines. Errors 'help: #7' if too long (DS:6dbd). |
| 2afd:010f | 37 | medium | `int help_skip_tag(char * text, int pos)` | Returns position after the end of a markup tag ('>' or control char). |
| 2afd:0134 | 82 | medium | `int help_parse_number(char * text, int pos, int * out)` | Parses a decimal number at pos (skipping leading spaces) into *out via atoi; returns position after it. |
| 2afd:0186 | 201 | medium | `int help_draw_text_segment(char * text, int len, int x, int y, int link_id)` | Draws len chars of help text at x,y with help font (centered if DS:6d60), highlighting background if it is the selected link (DS:6d5e). Returns new x. |
| 2afd:024f | 388 | medium | `int help_draw_line(char * line, int y)` | Clears and renders one help text line, handling 0x0B markup tags via jump table at DS:0680 (colors, links, centering). Returns next y. |
| 2afd:06a8 | 245 | medium | `int help_load_page(char * filename, long offset)` | Opens help file, seeks to offset and reads a topic until '<e'/'<E'/'<!'/EOF into buffer DS:69ee, then decodes markup. Fatal errors 'Help: load #2', 'Help #8', 'Help: #6'. |
| 2afd:079d | 356 | medium | `void help_render_page(int subpage)` | Renders the help window: header lines (DS:6d6c), then the given subpage (0x0C-separated) of the loaded topic text, setting page count DS:6dc3. |
| 2afd:0901 | 23 | high | `void help_index_putc(uchar b)` | Appends a byte to the help index buffer (far ptr DS:6d62, length DS:6d68). |
| 2afd:0918 | 314 | medium | `void help_index_add_entry(char type, FILE * fp)` | Adds an index entry: type 0 = anchor name read from file (uppercased), 1 = topic start / 2 = page break with 24-bit file offset. Grows buffer (realloc) and tracks max topic size DS:6dbd. |
| 2afd:0a52 | 442 | medium | `int help_build_index(char * filename)` | Scans the help file: reads up to 20 '!' header lines (DS:6d6c), then indexes topics '<e', anchors '<#', and page breaks for later lookup. Fatal 'Help: load #1'. |
| 2afd:0c0c | 409 | medium | `int help_find_topic(char * name, long * offset, int * subpage, int * link)` | Looks up a topic/anchor name (uppercased) in the help index; on match returns file offset, page and link index. Returns 1 if not found. |
| 2afd:0da5 | 1757 | high | `int help_show(char * topic)` | Main help viewer: builds index, allocates buffers, saves screen to XMS, displays the given topic and handles keys (Esc/F10 exit, F1 index, PgUp/PgDn, arrows/Tab links, Enter follow, Backspace back with 100-entry history). Restores screen afterwards. |
| 2c45:0002 | 44 | high | `int fread_word_be(FILE * fp)` | Reads two bytes with fgetc and returns them as a big-endian 16-bit word. |
| 2c45:002e | 45 | high | `void fwrite_word_be(int value, FILE * fp)` | Writes a 16-bit value as two bytes (high byte first) with fputc. |
| 2c4a:00de | 1084 | high | `byte * pcx_decode_body(FILE * fp, char nplanes)` | Decodes an open PCX file (header already partly read). nplanes 1 = 8-bit image -> mode-X planar sprite {w/4,h,data}; nplanes 3 = 24-bit -> 16-bit hicolor image (header 00 B1 w h). Reads the 256-colour palette into the trailer and stores the file position in DS:1da2. Errors: 'PCX [!8bit]', 'loadPCX: too large image', 'OoM [PCX]', 'PCX: palette error'. |
| 2c4a:051a | 111 | high | `byte * pcx_load_sprite(char * filename)` | Opens a PCX file (via 265a:0006 data-file open), checks the 0x0A signature and decodes it as an 8-bit planar sprite with pcx_decode_body(fp,1). Returns NULL if the file cannot be opened. |
| 2ca2:0009 | 421 | high | `Image16 * load_image16(char * filename, byte flags)` | Loads a 16-bit (hicolor) image: either the custom 't' B1 1A raw format (big-endian w,h) or a 24-bit PCX (decoded with 3 planes). flags bit0 is passed to the file-open mode (DS:1da8); bit1 is ORed into the format byte. Errors 'Load16: FileMode?', 'OoM [16bmp]', 'Load16: unknown file'. |
| 2ca2:01ae | 552 | high | `void put_image16(int x, int y, Image16 * img, int page)` | Draws a 16-bit image: maps each pixel to the nearest palette colour (2a1b:0040) and plots it; at the same time converts the image in place to a cached 8-bit planar sprite (format byte B2). Images already in B2 format are drawn as normal sprites (25b9:0084). Errors 'put16: format'. |
| 2cdf:0006 | 205 | medium | `void draw_sprite_zmasked(int x, int y, byte * sprite, byte depth, byte * zbuf, char direct, int page)` | Draws a planar sprite pixel by pixel, plotting only where the depth/height map (zbuf, 320 wide; read through XMS helper 2af5:000b or directly when direct!=0) is <= depth. Used by sprite_draw for sprites behind scenery. |
| 2cec:0003 | 351 | medium | `void draw_bevel_panel(int x, int y, int w, int h, char r, char g, char b, int page)` | Draws a rounded, shaded button/panel using three shades of the RGB colour (lighter on top, darker at the bottom) with horizontal lines (2579:0004). |
| 2d02:0002 | 102 | medium | `bool far_realloc_ptr(void * * pptr, ulong size)` | *pptr = (*pptr==NULL) ? farmalloc(size) : farrealloc(*pptr,size). Returns nonzero (1) if the allocation failed. |
| 2d08:0008 | 309 | medium | `int build_file_list(char * pattern, char * * list, char strip_ext, int max)` | Uses findfirst/findnext on pattern to build a growable buffer of filename entries (9 bytes each without extension when strip_ext, else 13). Stores the buffer in *list and returns the number of files (0 on out of memory). |
| 2d08:013d | 21 | medium | `char * file_list_entry(char * list, int index)` | Returns the address of entry index in a 9-byte-per-entry name list (list + index*9), e.g. the track list at DS:4648. |
| 2d1d:0002 | 209 | high | `void sprite_set(int id, int x, int y, int vx, int vy, int ax, int ay, char anim_delay, byte frame, int lifetime, char depth, char active, char layer)` | Sets the state of a sprite in the 64-byte sprite table (far ptr DS:2226, capacity DS:2216): position (x,y stored *64 at +0/+2), velocity +1b/+1d, acceleration +1f/+21, animation delay +23, current frame +24, lifetime +3e, depth +3b, active +1a, layer +25. The frame image is looked up in the image table DS:6dce. |
| 2d1d:00d3 | 39 | low | `void sprite_init_screen(void)` | Prepares the sprite system's screen setup: calls 25ee:04ca(200), sets up pages DS:1d6d/1d6f via 2a9c:0001 and sets the clip height DS:221c to the screen height DS:1d65 if it is 0. |
| 2d1d:00fa | 87 | high | `int sprite_register_image(void * img)` | Finds img in the sprite image table (far pointers at DS:6dce, count DS:221a, max 100) or appends it. Returns its index, or -1 if the table is full. |
| 2d1d:0151 | 62 | high | `void sprite_alloc_table(void)` | Allocates the sprite table ((DS:2216+1)*64 bytes) into DS:2226 if it is not allocated yet. Fatal 'OoM [sprite#0]' on failure. |
| 2d1d:018f | 495 | high | `int sprite_create(byte * img)` | Allocates a free sprite slot (reusing inactive ones, else bumping DS:2218), initialises it with sprite_set and registers img as frame 0. Allocates two background-save buffers (+10,+14), one per page. If img[0]==0xFF the sprite is a single pixel with no buffers. Returns the sprite id, or 0 on failure. |
| 2d1d:037e | 82 | high | `int sprite_create_pixel(byte color)` | Creates a single-pixel sprite (dummy image 0xFF) of the given colour; background slots are initialised to 0x100 (nothing saved). Returns the sprite id. |
| 2d1d:03d0 | 465 | high | `bool sprite_add_frame(int id, void * img)` | Appends an animation frame image to a sprite (max 20 frames, count at +3a) and grows its background-save buffers if the new frame is larger. Returns 1 on success; frees the sprite on out-of-memory. |
| 2d1d:05a1 | 94 | high | `int sprite_create_anim(void * * frames, int nframes)` | Creates a sprite from frames[0] and adds frames[1..nframes-1] as animation frames. Returns the sprite id or 0. |
| 2d1d:05ff | 66 | medium | `void sprite_add_frame_index(int id, byte img_index)` | Appends an already-registered image-table index as the next animation frame of a sprite (max 20). Has no callers. |
| 2d1d:0641 | 159 | high | `void sprite_free(int id)` | Deactivates a sprite and frees its two background-save buffers. |
| 2d1d:06e0 | 31 | high | `void sprite_free_all(void)` | Frees all sprites 1..DS:2218-1 and resets the used count DS:2218 to 1. |
| 2d1d:06ff | 543 | high | `void sprite_draw(int id)` | Draws one sprite on the back page DS:1d6f at its position for the current page (DS:221e). Pixel sprites are plotted directly; image sprites use a normal, masked (25b0:0006) or depth-buffered (draw_sprite_zmasked with depth map DS:2222) blit depending on depth +3b. |
| 2d1d:091e | 1630 | medium | `void sprites_update_and_draw(char no_flip)` | Per-frame sprite manager: moves sprites (velocity and acceleration), steps animations and lifetimes, saves the background under each sprite, draws them by layer within the screen bounds, flips or swaps pages (DS:1d6d/1d6f, page toggle DS:221e), restores old backgrounds and handles dying sprites (negative active state). |
| 2e14:000c | 120 | low | `char kbd_get_key(int mode)` | Keyboard module: returns the current key or scan code (0 if none) for menu handling; callers match the result against key jump tables. Ghidra cannot decompile it because it reads the BIOS tick counter at 0040:006C. The meaning of mode (2 or 3) is unclear. |
| 2e14:0086 | 125 | medium | `int kbd_wait_key(int timeout)` | Waits for a key press. Without the custom INT 9 handler it uses BIOS INT 16h; otherwise it polls the last scancode DS:22a2 (0x80 = none) and gives up after timeout (BIOS ticks via far ptr DS:22a4 -> 0040:006C, timeout/5). Returns the key, or 0 on timeout. timeout 0 = wait forever. |
| 2e14:0215 | 63 | high | `void kbd_install_handler(void)` | Saves the old INT 9 vector in DS:223a (getvect), installs the game keyboard ISR at 2e14:0103 (setvect), clears the key-state table and sets the last key DS:22a2=0x80. |
| 2e39:0004 | 576 | medium | `void joystick_read(char stick)` | Reads joystick input. stick 0/1 = game port 0x201 stick A/B (timed axis read, scaled using the centre calibration at DS:2253/6f5e and the dead zone DS:2257). stick >=2 = parallel-port joystick on LPT port DS:2252. Stores X in DS:6f62[stick], Y in DS:6f68[stick] (-100..100) and the buttons in DS:6f6e. |
| 2e39:0244 | 10 | medium | `int mouse_detect(void)` | INT 33h reset (AX=0): returns AX & BX, i.e. the number of mouse buttons if a driver is present, else 0. |
| 2e5d:0049 | 10 | low | `void mouse_int33(void)` | Thin INT 33h mouse-driver call wrapper; registers are set up by the caller. Has no direct callers. |
| 2e5d:0053 | 219 | medium | `void mouse_set_cursor(byte * img)` | Sets the mouse cursor sprite: hides the old cursor (restores the background at DS:6f76), stores img in DS:6f7e, computes its size (DS:2289/228b), reallocates the background buffer DS:6f7a and detects the mouse if not done yet (DS:22c4==-2). Fatal 'OoM [mouse]'. |
| 2ea1:000b | 342 | medium | `int xms_store_converted_image(byte * img, char mode)` | Converts/recolours an image into a temporary buffer (2aa3:0005 with mode), then appends it to the XMS image store: writes the directory entry {offset,w,h} and the data, and advances DS:22d2. Returns the new slot number (DS:22cc) or 0. |
| 2ea1:0161 | 200 | medium | `int xms_copy_image_converted(int slot, char mode)` | Loads image slot from the XMS store into a temporary buffer and stores a converted copy as a new slot with xms_store_converted_image. Returns the new slot or 0. |
| 2ec3:0009 | 313 | medium | `int draw_menu_items(char * items, int x, int y, void * font, char selected, byte sel_color)` | Draws a comma-separated item string (e.g. 'LOAD,SAVE,DELETE,EXIT') one item per line, highlighting the selected item. If selected<0 it only measures. Returns max_width + item_count*256. |
| 2ec3:0142 | 2245 | low | `int list_select_dialog(int x1, int y1, int x2, int y2, char * menu, char * list, int visible, int count, int sel, void * font, int flags)` | Modal scrolling list or file selector with a side menu of buttons (e.g. track LOAD/SAVE/DELETE/EXIT). Saves and restores the background. Returns the selected list index, or >=0x1000 plus a menu-button code; negative = cancelled. Decompile failed; parameters inferred from the call in 1fcc:51ba. |
| 2f7a:0008 | 15 | high | `void vga_wait_retrace_end(void)` | Busy-waits while the VGA vertical-retrace bit (port 3DAh bit 3) is set. |
| 2f7c:0033 | 21 | high | `uint xms_query_free(void)` | XMS function 08h through the driver entry DS:6f84 (if present, DS:22c6): returns the largest free block in KB (0 if no XMS). Error code in DS:22c8. |
| 2f7c:0048 | 30 | high | `uint xms_alloc(uint size_kb)` | XMS function 09h: allocates an extended-memory block of size_kb KB and returns its handle (DX), 0 on failure. |
| 2f7c:0066 | 36 | medium | `int xms_realloc(uint handle, uint size_kb)` | XMS function 0Fh: resizes an extended-memory block. Returns AX (nonzero = success). |
| 2f7c:008a | 26 | low | `byte xms_free(uint handle)` | Probably XMS function 0Ah (free block) through DS:6f84; returns 2 if no XMS driver. The only caller (help screen 2afd:0da5) passes an image slot number. Exact function not confirmed. |
| 2f7c:00a4 | 32 | medium | `bool xms_move_raw(XmsMove * move)` | XMS function 0Bh (move extended memory block) with the given EMM move structure. |
| 2f7c:00c4 | 96 | high | `bool xms_move(ulong length, uint src_handle, ulong src_offset, uint dst_handle, ulong dst_offset)` | Builds an XMS move structure (length rounded up to even) and calls xms_move_raw. Handle 0 means the offset is a real-mode far pointer. Returns 0 if no XMS. |
| 2f8e:0016 | 174 | high | `byte xms_store_reserve(ulong bytes)` | Makes sure the XMS image store (handle DS:6f8a, write pointer DS:22d2, capacity DS:22ce) can take 'bytes' more: allocates or reallocates the EMB with 30000 bytes of slack. Returns 0 on success, 1 if alloc failed, 2 if realloc failed. |
| 2f8e:00c4 | 84 | medium | `void xms_image_get_size(int slot, int * w, int * h)` | Reads the directory entry of an XMS image slot and returns its width (in pixels, planes*4) and height; returns 0,0 for an invalid slot. The pointer types may really be far pointers. |
| 2f8e:0118 | 335 | high | `int xms_save_screen_rect(int x, int y, int w, uint h)` | Copies a rectangle of the mode-X screen (page DS:1d6d, A000h, all 4 planes) into a new XMS image slot. Returns the slot number or 0 (e.g. 'help: Out of XMS memory'). |
| 2f8e:0267 | 351 | high | `int xms_put_image(int slot, int x, int y, int src_x, int src_y, int src_x2, int src_y2, int page)` | Blits (part of) an XMS image slot straight to planar VGA memory at (x,y) on the given page offset. src_x2 and src_y2 of 0 mean full width and height. Returns 1 for an invalid slot, 0 on success. |
| 2f8e:03c6 | 202 | medium | `int xms_free_slots_from(int slot)` | Discards XMS image slot 'slot' and every later slot by rewinding the store write pointer DS:22d2 and the slot count DS:22cc. Returns 1 if slot is out of range. Has no callers. |
| 2f8e:0417 | 1 | low | `char input_query_2f8e_0417(void)` | Broken disassembly (1 byte, bad instruction). Called from the player-control reader 1fcc:2dc7 with (player, control); returns a signed value, probably a joystick or key state. Most likely a mis-identified entry point. |
| 2f8e:0491 | 287 | medium | `int xms_load_image_file(char * filename, char mode)` | Loads an image from a data file (2971:0000) and appends it to the XMS image store. Returns the slot number or 0. Callers pass 3 stack words, e.g. ('SLICKS.DAT', 2). |
| 2f8e:05b0 | 154 | high | `int xms_get_image(byte * dst, int slot)` | Copies XMS image slot into a conventional-memory buffer (header w,h + data). Returns 0 on success, 1 for a bad slot, 2 for a NULL buffer. |
| 2ff2:000a | 216 | high | `void xms_draw_image(int slot, int x, int y, int page)` | Loads an XMS image slot into a temporary buffer and draws it as a sprite (25b9:0084) at (x,y) on page, then frees the buffer. Calls 1fcc:0340 for an invalid slot. |
| 3000:0002 | 387 | high | `byte message_popup(char * text, int cx, int cy, void * font, byte flags)` | Draws a framed message box centred on (cx,cy) with text in the font (flags bit2 selects the draw mode). Unless flags bit0 is set it saves the background, waits for a key (kbd_wait_key) and restores. Returns the key. |
| 3060:000e | 46 | high | `void fatal_error(char * msg)` | Switches back to text mode (INT 10h mode 3) if needed, prints msg with printf(DS:2304,...) and exits the program. |
| 3063:000c | 784 | high | `int pcx_show_svga(char * filename)` | Displays an 8-bit PCX full screen in an SVGA VESA mode chosen by width (640->101h, 800->103h, 1024->107h via 264d:0037), decoding straight to A000 with bank switching (264d:0017) and setting the palette. Returns 0 on success or an error code 1..6. Used for the start image /SPB_640.PCX. |
| 3094:000c | 113 | medium | `void gfx_reset_mode(int mode, int height)` | Blacks out the palette, clears VGA (A000) and text (B800) memory, waits, then sets the game video mode via 25ee:0087(mode,height) and 25ee:04ca(screen height DS:1d65). |
| 309b:000d | 307 | high | `int load_language_file(char * filename, char * * strings, int max)` | Reads text lines (fgets), strips ';' comments and trailing whitespace, and strdup's each non-empty line into strings[] (up to max). Returns 0 OK, 1 cannot open, 2 too few lines. Fatal 'Out of memory [lang]'. |
| 30af:0000 | 218 | medium | `void show_busy_icon(char show)` | Shows or hides a small 8x7 busy/disk-activity indicator in the top-left corner, saving and restoring the background in DS:6f8c. State is in DS:2334 and the colour cycles with DS:2335. |
| 30bc:000a | 1101 | medium | `void text_input_line(int x, int y, char * buf, char maxlen, void * font, uint flags)` | Interactive single-line text editor used by the input dialog 2a62:0005: lets the user edit buf (up to maxlen chars) at (x,y) in the font with a cursor. Decompile failed; parameters inferred from the caller. |
