# Open Watcom v2 makefile for the Slicks 'N' Slide source reconstruction.
# Use ./build.sh (sets up the Watcom environment), or: wmake [target] [DEBUG=1]
#
# Targets:
#   all (default)  build build/SLICKS.EXE
#   check          compile every module without linking
#   clean          remove build/
#
# Notes:
# - 16-bit DOS, large memory model (-ml) like the original Borland build.
# - Structures are byte packed (-zp1): file formats and asm rely on exact layouts.
# - -ecc makes cdecl the default calling convention for our code, like the
#   original Borland build, so asm (XLIB etc.) interoperates without per-function
#   annotations. The Watcom C library headers pin their own (register) convention,
#   so CRT calls are unaffected (verified: printf_ etc. still link and run).

# Default build is optimised: the game itself refuses to start with less than 350 KB of free
# conventional memory, and the unoptimised debug build is too big for that.
# DEBUG=1 builds an unoptimised build with debug info into build/dbg/ (for wd/wdw debugging
# with a reduced memory check or more free memory).
!ifdef DEBUG
DBGFLAGS = -od -d2
LDDEBUG  = debug all
OBJDIR   = build/dbg
!else
DBGFLAGS = -ox -d0
LDDEBUG  =
OBJDIR   = build
!endif

CC = wcc
AS = wasm
LD = wlink

EXE    = $(OBJDIR)/SLICKS.EXE

CFLAGS = -ml -zp1 -ecc -j -2 -bt=dos -zq -w4 -wcd=202 $(DBGFLAGS) -i=. -i=xlib
AFLAGS = -ml -zq -bt=dos -2 -i=xlib

# ---- modules ---------------------------------------------------------------
# Object names only; sources are found via the search paths below.
# Module layout and function ownership: re/port/modules.tsv. While porting,
# compile single files with ./cc.sh; the full link needs every module present.
C_OBJS = bcompat.obj &
	main.obj controls.obj loadgfx.obj track.obj top10.obj savegame.obj &
	race.obj ai.obj weapons.obj hud.obj &
	tracklist.obj profiles.obj mainmenu.obj config.obj tuning.obj &
	sound.obj music.obj blaster.obj &
	font.obj palette.obj spriteio.obj image.obj vesa.obj screenshot.obj &
	sprite.obj xms.obj xmsimg.obj &
	kbd.obj joymouse.obj timer.obj syslib.obj mathutil.obj resfile.obj &
	help.obj ui.obj lang.obj &
	cpu.obj startup.obj

# XLIB asm modules (xlib/*.asm) - maintained by the XLIB porter.
ASM_OBJS = xmain.obj xrect.obj xpbitmap.obj xpbmbhnd.obj xpbmregn.obj &
	xpoint.obj xplanes.obj vgaretr.obj

OBJS = $(C_OBJS) $(ASM_OBJS)

# ---- search paths / rules ---------------------------------------------------
.EXTENSIONS:
.EXTENSIONS: .exe .obj .c .asm

.c:   .
.asm: xlib;.
.obj: $(OBJDIR)

.c.obj: .AUTODEPEND
	@if not exist $(OBJDIR) mkdir $(OBJDIR)
	$(CC) $(CFLAGS) -fo=$(OBJDIR)/$^. $[@

.asm.obj: .AUTODEPEND
	@if not exist $(OBJDIR) mkdir $(OBJDIR)
	$(AS) $(AFLAGS) -fo=$(OBJDIR)/$^. $[@

# ---- targets ----------------------------------------------------------------
all: $(EXE) .SYMBOLIC

check: $(OBJS) .SYMBOLIC
	@echo all modules compiled

$(EXE): $(OBJS) makefile
	@%create $(OBJDIR)/slicks.lnk
	@%append $(OBJDIR)/slicks.lnk system dos
	@%append $(OBJDIR)/slicks.lnk name $(EXE)
	@%append $(OBJDIR)/slicks.lnk option map=$(OBJDIR)/slicks.map
	@%append $(OBJDIR)/slicks.lnk option stack=8k
	@%append $(OBJDIR)/slicks.lnk option caseexact
	@%append $(OBJDIR)/slicks.lnk option quiet
	@%append $(OBJDIR)/slicks.lnk $(LDDEBUG)
	@for %f in ($(OBJS)) do @%append $(OBJDIR)/slicks.lnk file $(OBJDIR)/%f
	$(LD) @$(OBJDIR)/slicks.lnk

clean: .SYMBOLIC
	@if exist build rm -rf build
