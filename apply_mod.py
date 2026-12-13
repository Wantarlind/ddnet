"""Applies the parts of the mod that are inserted by text search (robust against line shifts).
Fails loudly if any anchor is missing, so a green build always contains the globe."""
import sys

def replace_once(path, old, new):
    with open(path, encoding="utf-8", newline="") as f:
        text = f.read()
    crlf = "\r\n" in text
    if crlf:
        text = text.replace("\r\n", "\n")
    if text.count(old) != 1:
        sys.exit(f"ERROR: anchor found {text.count(old)} times (need exactly 1) in {path}:\n{old}")
    text = text.replace(old, new, 1)
    if crlf:
        text = text.replace("\n", "\r\n")
    with open(path, "w", encoding="utf-8", newline="") as f:
        f.write(text)

GC = "src/game/client/gameclient.cpp"

# include
replace_once(GC, '#include "components/ghost.h"\n',
             '#include "components/ghost.h"\n#include "components/globe_overlay.h"\n')
# render stack (last = drawn on top)
replace_once(GC, "&m_MenuBackground});",
             "&m_MenuBackground,\n\t\t\t\t\t      &m_GlobeOverlay});")
# input stack (before special binds so Ctrl+Shift+9 is seen first)
replace_once(GC, "&m_KeyBinder, // this will take over all input when we want to bind a key\n",
             "&m_KeyBinder, // this will take over all input when we want to bind a key\n\t\t\t\t\t\t  &m_GlobeOverlay,\n")

# tee effects hook in players.cpp
replace_once("src/game/client/components/players.cpp",
             "\t\tGameClient()->m_Effects.SparkleTrail(BodyPos, Alpha);\n\t}\n\n\tif(ClientId < 0)\n\t\treturn;\n",
             "\t\tGameClient()->m_Effects.SparkleTrail(BodyPos, Alpha);\n\t}\n\n"
             "\t// purely cosmetic: trail, landing dust and hook sparks\n"
             "\tGameClient()->m_Effects.PlayerMotion(\n"
             "\t\tClientId, Position, Vel, InAir, Local, RenderInfo.m_ColorBody, Alpha,\n"
             "\t\tPlayer.m_HookState == HOOK_GRABBED && Player.m_HookedPlayer == -1,\n"
             "\t\tvec2(Player.m_HookX, Player.m_HookY));\n\n"
             "\tif(ClientId < 0)\n\t\treturn;\n")
print("apply_mod.py: all anchors found and applied")
