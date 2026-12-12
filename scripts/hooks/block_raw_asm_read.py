#!/usr/bin/env python3
"""
PreToolUse hook: block whole-file Reads of disassembly .asm listings.

The CODE_N.asm files are 200-380KB (~50-100k tokens). Reading one whole both
burns the context window and invites transcription hallucinations. This hook
denies a Read of disassembly/**.asm unless it is windowed (offset/limit with
limit <= 250 lines), and points the agent at scripts/asmq.py instead.

Wired in .claude/settings.json under hooks.PreToolUse (matcher "Read").
Exit 2 = block (stderr is shown to the agent); exit 0 = allow.
"""
import json
import re
import sys

try:
    data = json.load(sys.stdin)
except Exception:
    sys.exit(0)  # malformed input: never break unrelated Reads

tool_input = data.get("tool_input") or {}
path = str(tool_input.get("file_path") or "").replace("\\", "/").lower()

if re.search(r"/disassembly/.*\.asm$", path) or path.startswith("disassembly/"):
    if path.endswith(".asm"):
        limit = tool_input.get("limit")
        if not isinstance(limit, (int, float)) or limit > 250:
            sys.stderr.write(
                "Blocked: don't Read disassembly .asm files whole (200-380KB). "
                "Use `python scripts/asmq.py fn|classify|stores|reads|table|find <target>` "
                "(see CLAUDE.md 'Token-Efficient Workflow'). If you truly need the "
                "annotated listing, re-Read with offset= and limit<=250.\n"
            )
            sys.exit(2)

sys.exit(0)
