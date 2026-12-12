# Startup colour-window public ownership

The colour controller at CODE 5 0x244E passes WIND ID 128, NIL storage and
front insertion (0xFFFFFFFF) to AA46 at 0x24FA. Its result is stored at
A5-0x2C94. SetPort and SelectWindow precede GetMainDevice; SizeWindow,
MoveWindow and ShowWindow follow palette setup. The original makes no NIL
check before SetPort. The diagnostic window failure return must not silently
continue into an unowned port.

The untouched app fork contains WIND 128 (26 bytes): global content bounds
0,0,480,640; procID 4; invisible; no close box; refCon 0; Pascal title
"Traffic". There is no auto-position WORD. Matching wctb 128 contains five
raw colour specifications. The app contains no WDEF resource. These facts
come from the original fork, decoded independently on the two sides.

GetNewCWindow uses the matching window resource and colour table, with a
System definition procedure as needed. NIL storage requests an application
heap record; missing window/definition resources can return NIL. Front
insertion has Window Manager activation/event effects.
[Apple GetNewCWindow](https://dev.os9.ca/techpubs/mac/Toolbox/Toolbox-225.html).

MacColourWindowModel owns a 156-byte CWindowRecord whose prefix is a mapped
108-byte CGrafPort, plus separate Macintosh master pointers for the Pascal
title and raw colour table. The public user-kind, invisible/unhighlighted
flags, absent close/zoom boxes, refCon, title handle and initial NIL control,
next-window and picture links are initialized. strucRgn, contRgn, updateRgn,
windowDefProc, dataHandle and titleWidth remain opaque poison.
[Apple CWindowRecord](https://dev.os9.ca/techpubs/mac/Toolbox/Toolbox-215.html).

OpenCPort public defaults supply the device-linked PixMap and owned port
children. The window content rectangle uses local coordinates with origin
at its global upper-left; device PixMap bounds shift into that coordinate
system. The application font is an explicit supplied WORD.
[Apple NewCWindow](https://dev.os9.ca/techpubs/mac/Toolbox/Toolbox-227.html).

Only the observed invisible noGrowDocProc resource layout is accepted.
Unsupported procedures, flags, positioning, dimensions, title lengths or
insertion/list behavior reject. Missing WIND/WDEF returns NIL before
allocation as explicit host policy; this does not recover original partial
failure heap effects. Missing/default colour tables reject. Raw wctb bytes
are owned without installing an AuxWinRec or interpreting part colours;
System 5/6 and System 7 use different part definitions.
[Apple WIND format](https://dev.os9.ca/techpubs/mac/Toolbox/Toolbox-293.html),
[Apple window colour table](https://dev.os9.ca/techpubs/mac/Toolbox/Toolbox-218.html).

All entries reject authentic before reading input or changing ownership.
Caller storage must own all 156 bytes and avoid device records, port/child
records, peer framebuffers and existing window/title/table records. Allocation
order and stable addresses are host policy. Capacity rejection is preflighted;
an unsupported device can reject after the preceding window allocation.
Neither path claims Macintosh Memory Manager failure semantics.

Run `python scripts/run_asm_diff.py --diagnose-startup-windows`. The original
executes unchanged in Musashi. Its AA46 provider independently reads the
Python fork-parser bank and writes its own heap; native uses the C++ fork
parser and model. A complete A5/2-MiB heap/lowmem/cursor/call comparison at
AA46 return (0x24FC) precedes later controller checkpoints and startup return.
Ownership, ordered Toolbox/draw intent, original preserved registers and live
caller records are compared. Native volatile registers/SR and dead frames
remain outside the contract.

There are 64 standalone creations, 736 guarded inputs and 2112 checks over
varying signed origins, titles, refCon, font inputs, storage and poison.
The composed drive returns 32 times and detects 12 mutations of title,
PixMap link, colour table, refCon, return pointer and allocation cursor,
reporting the first differing checkpoint field. SANE retains 4160 ordered
calls; 256 explicit post-return PIC4 draws and the bounded offscreen paint
comparison remain separate from window rendering.

The System WDEF never executes in this oracle. Definition availability,
InitGraf/GDevice/highlight/font selection, SelectWindow/SizeWindow/MoveWindow/
ShowWindow, regions, activation/events, frame drawing and palette installation
remain supplied boundaries. Window PaintRect/ForeColor effects stay outside
the offscreen paint model rather than rasterizing a fabricated visibility
region. No live window provider is installed; F-35/F-33 remain guarded
preview paths. Startup is not real yet. Natural boot-to-fire, rendering,
sound/timing and persistence release chains remain open.

`scripts/compare_startup_windows.py` requires two equal fresh runs and actual
compiled dependency fingerprints. A match exits 2 INCOMPLETE. The gate records
this under function-diff only; authenticity_eligible remains false.
