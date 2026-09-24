"""The one place this tool names its game.

Tools/Smb3Index is a fork of Tools/Smb2uIndex (docs/SMB3_PORT_PLAN.md,
P0.0). Everything game-specific the SMB2U tool hard-coded is here, so the
two can later be merged into one game-parameterised tool by diffing this
file against the other's constants -- a merge that waits on the SMB2U
session's own in-flight changes to Tools/Smb2uIndex landing first.
"""

import os

GAME = "SMB3"
LISTING = "Routine_Macros_SMB3.asm"
# asmlib's table covers SMB1/SMBLL/SMAS/Global; the game's own maps are
# appended at runtime so Tools/SmbllAlign stays untouched.
DEFINE_FILES = [
    (GAME, "RAM_Map_SMB3.asm"),
    (GAME, "Misc_Defines_SMB3.asm"),
]
PLAN = "docs/SMB3_PORT_PLAN.md"

# Label names that carry an address. SMB3's listing adds `ADDR_` (code the
# disassembly found unreferenced) and `UNK_` (data of unknown purpose) to
# the prefixes SMB2U uses; without them those labels were namespaced like
# local names and never compared with the ROM.
ADDR_PREFIXES = "CODE|DATA|UNUSED|UNREACHABLE|PTR16|PTR24|POINTER|ADDR|UNK"
TOOL = "Tools/Smb3Index"

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
GENERATED_DEFS = os.path.join(REPO, "Source", "Games", GAME, "Generated", "Defs.h")


def listing_path(disasm):
    return os.path.join(disasm, GAME, LISTING)
