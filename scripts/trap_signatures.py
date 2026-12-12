"""Pascal stack signatures of the Toolbox traps Operation Intercept calls.

    name -> (bytes of arguments the trap pops, bytes of function result)

A Toolbox trap (0xA800 and up) receives its arguments on the 68k stack and
removes them before returning; a function result is left in a slot the caller
reserved beneath the arguments. OS traps (below 0xA800) use registers and are
not listed.

Transcribed from the Inside Macintosh declarations. Used by the differential
harness so that stubbed traps keep the stack balanced, and intended as the
starting point for real host implementations. Each entry is unverified until
a host implementation has been checked against the call sites
(`python scripts/lift68k.py traps` lists them). Traps that dispatch on a
selector (_Pack4, _Pack7, _QDExtensions, _PMgrDispatch) are deliberately
absent.
"""

SIGNATURES = {
    # QuickDraw: ports, pen, colour
    "_InitGraf": (4, 0), "_OpenPort": (4, 0), "_ClosePort": (4, 0), "_OpenCPort": (4, 0),
    "_SetPort": (4, 0), "_GetPort": (4, 0), "_ClipRect": (4, 0), "_BackPat": (4, 0),
    "_PenSize": (4, 0), "_ForeColor": (4, 0), "_BackColor": (4, 0),
    "_PmForeColor": (2, 0), "_PmBackColor": (2, 0),
    "_MoveTo": (4, 0), "_Move": (4, 0), "_LineTo": (4, 0), "_Line": (4, 0),
    # QuickDraw: text
    "_TextFont": (2, 0), "_TextFace": (2, 0), "_TextMode": (2, 0), "_TextSize": (2, 0),
    "_DrawChar": (2, 0), "_DrawString": (4, 0), "_CharWidth": (2, 2), "_StringWidth": (4, 2),
    # QuickDraw: rectangles, regions, pictures
    "_SetRect": (12, 0), "_InsetRect": (8, 0), "_PtInRect": (8, 2),
    "_FrameRect": (4, 0), "_PaintRect": (4, 0), "_EraseRect": (4, 0), "_FillRect": (8, 0),
    "_FrameRoundRect": (8, 0),
    "_NewRgn": (0, 4), "_DisposRgn": (4, 0), "_CopyRgn": (8, 0), "_RectRgn": (8, 0), "_UnionRgn": (12, 0),
    "_CopyBits": (22, 0), "_GetPicture": (2, 4), "_DrawPicture": (8, 0),
    # Cursor, events, misc
    "_InitCursor": (0, 0), "_SetCursor": (4, 0), "_ShowCursor": (0, 0), "_HideCursor": (0, 0),
    "_TickCount": (0, 4), "_Button": (0, 2), "_GetMouse": (4, 0), "_GetKeys": (4, 0), "_Random": (0, 2),
    "_ExitToShell": (0, 0), "_InitFonts": (0, 0), "_TEInit": (0, 0),
    # Resources
    "_GetResource": (6, 4), "_ReleaseResource": (4, 0), "_UseResFile": (2, 0), "_CurResFile": (0, 2),
    "_OpenResFile": (4, 2), "_ChangedResource": (4, 0), "_AddResource": (14, 0), "_WriteResource": (4, 0),
    # Windows, menus, dialogs
    "_InitWindows": (0, 0), "_GetNewWindow": (10, 4), "_GetNewCWindow": (10, 4), "_CloseWindow": (4, 0),
    "_ShowWindow": (4, 0), "_SelectWindow": (4, 0), "_MoveWindow": (10, 0), "_SizeWindow": (10, 0),
    "_FrontWindow": (0, 4), "_CalcVis": (4, 0), "_CalcVBehind": (8, 0), "_PaintOne": (8, 0), "_PaintBehind": (8, 0),
    "_InitMenus": (0, 0), "_DrawMenuBar": (0, 0), "_HiliteMenu": (2, 0),
    "_InitDialogs": (4, 0), "_GetNewDialog": (10, 4), "_DisposDialog": (4, 0), "_ModalDialog": (8, 0),
    "_Alert": (6, 2), "_ParamText": (16, 0), "_GetDItem": (18, 0), "_SetDItem": (16, 0),
    # Colour and palettes
    "_GetMainDevice": (0, 4), "_SetGDevice": (4, 0), "_GetCTable": (2, 4),
    "_NewPalette": (10, 4), "_SetPalette": (10, 0), "_ActivatePalette": (4, 0),
    # Sound
    "_SndNewChannel": (14, 2), "_SndDisposeChannel": (6, 2), "_SndDoCommand": (10, 2),
    "_SndDoImmediate": (8, 2), "_SndPlay": (10, 2),
}
