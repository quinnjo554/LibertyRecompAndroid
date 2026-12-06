"""Applies the hand edits the Android build needs to freshly generated code.
Run after every code generation (idempotent).

  sub_8297CE78: a freed child object in its child table crashed the game
  (2026-10-09, 2026-12-06). Both child pointer loads (`lwzx r24,r10,r11` and
  `lwzx r27,r10,r11`) are checked by GTA4_StaleChildGuard
  (src/android/android_stale_object_guard.cpp); see CHILD_LOADS.

  Memory barriers: code generated before the codegen lowered sync, lwsync,
  eieio and isync (src/codegen/builders/system.cpp) has only their comments.
  Each gets its REX_PPC_* fence (gta4_init.h) on the next line.

usage: apply_generated_patches.py <generated dir>
"""
import glob
import os
import re
import sys

gen = sys.argv[1]
DECL = ('#if defined(__ANDROID__)\n'
        'extern "C" bool GTA4_StaleChildGuard(uint32_t child);\n'
        '#endif\n')
BARRIERS = {"sync": "REX_PPC_SYNC", "lwsync": "REX_PPC_LWSYNC", "eieio": "REX_PPC_EIEIO",
            "isync": "REX_PPC_ISYNC"}
BARRIER_COMMENT = re.compile(r"^\t// (sync|lwsync|eieio|isync)\b[^\n]*\n(?!\tREX_PPC_)", re.M)

fenced = 0
for path in glob.glob(os.path.join(gen, "gta4_recomp.*.cpp")):
    text = open(path, encoding="utf-8").read()
    text, n = BARRIER_COMMENT.subn(lambda m: m.group(0) + "\t%s();\n" % BARRIERS[m.group(1)], text)
    if n:
        open(path, "w", encoding="utf-8", newline="").write(text)
        fenced += n
print(f"memory barriers: {fenced} fences added")

# Each child-table load in sub_8297CE78: (index register, loaded register,
# fallback, why). The load follows `addi r10,<index>,162` / `rlwinm`; each
# register may be in ctx or a local (volatile_as_local makes r10/r11 locals).
CHILD_LOADS = [
    # 0x8297D250: the title null-checks r27 next (beq 0x8297d410), so a stale
    # child is treated as absent. Crashed on a Retroid Pocket 5 with
    # child=000000E2 (fault at guest 0x146), 2026-12-06.
    ("r25", "r27", "0", "a stale child is treated as absent (the null check below)"),
    # 0x8297D520: no null check follows; take the empty-table path (r24 = r11).
    ("r22", "r24", None, "a freed child takes the\n\t// title's empty-table path below (r24 = r11)"),
]

applied = 0
for path in glob.glob(os.path.join(gen, "gta4_recomp.*.cpp")):
    text = open(path, encoding="utf-8").read()
    start = text.find("DEFINE_REX_FUNC(sub_8297CE78)")
    if start < 0:
        continue
    end = text.find("\nDEFINE_REX_FUNC(", start + 1)
    end = len(text) if end < 0 else end
    body = text[start:end]
    changed = False
    for index, loaded, fallback, why in CHILD_LOADS:
        pattern = re.compile(
            rf"(\t// addi r10,{index},162\n[^\n]*\n\t// rlwinm r10,r10,2,0,29\n[^\n]*\n"
            rf"\t// lwzx {loaded},r10,r11\n\t((?:ctx\.)?{loaded})\.u64 = "
            r"REX_LOAD_U32\((?:ctx\.)?r10\.u32 \+ ((?:ctx\.)?r11)\.u32\);\n)")
        matches = list(pattern.finditer(body))
        if len(matches) != 1:
            sys.exit(f"sub_8297CE78: expected one {loaded} child-table load, found {len(matches)}")
        match = matches[0]
        reg = match.group(2)
        if body.startswith("#if defined(__ANDROID__)\n", match.end()):
            print(f"{os.path.basename(path)}: sub_8297CE78 {reg} already guarded")
            continue
        value = fallback if fallback is not None else f"{match.group(3)}.u64"
        guard = ("#if defined(__ANDROID__)\n"
                 f"\t// Hand edit (tools/apply_generated_patches.py): {why}\n"
                 "\t// instead of faulting at +100.\n"
                 f"\tif (!GTA4_StaleChildGuard({reg}.u32)) {reg}.u64 = {value};\n"
                 "#endif\n")
        body = body[:match.end()] + guard + body[match.end():]
        changed = True
        print(f"{os.path.basename(path)}: sub_8297CE78 guard applied ({reg})")
    applied += 1
    if not changed:
        continue
    text = text[:start] + body + text[end:]
    first = text.index("\n") + 1  # after #include "gta4_init.h"
    if "GTA4_StaleChildGuard(uint32_t" not in text:
        text = text[:first] + DECL + text[first:]
    open(path, "w", encoding="utf-8", newline="").write(text)
if not applied:
    sys.exit("sub_8297CE78 not found")
