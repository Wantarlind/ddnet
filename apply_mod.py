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
# ---- browser launcher + extra screen effects (new source files live directly in the tree) ----
# config variables
replace_once("src/engine/shared/config_variables.h",
             'MACRO_CONFIG_INT(ClVfxIntensity, cl_vfx_intensity, 100, 25, 200, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Intensity of the visual effects in percent")\n',
             'MACRO_CONFIG_INT(ClVfxIntensity, cl_vfx_intensity, 100, 25, 200, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Intensity of the visual effects in percent")\n'
             'MACRO_CONFIG_INT(ClVfxVignette, cl_vfx_vignette, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Breathing edge glow in the interface color")\n'
             'MACRO_CONFIG_INT(ClVfxSpeedLines, cl_vfx_speed_lines, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Speed streaks on the screen while moving fast")\n'
             'MACRO_CONFIG_INT(ClVfxMotes, cl_vfx_motes, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Slowly drifting glowing particles on the screen")\n'
             'MACRO_CONFIG_STR(ClLauncherUrl, cl_launcher_url, 256, "https://www.google.com", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Page opened by the in-game quick launcher (http/https only)")\n'
             'MACRO_CONFIG_STR(ClBrowserUrl, cl_browser_url, 256, "https://www.youtube.com", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Home page of the in-game mini browser window (http/https only)")\n'
             'MACRO_CONFIG_INT(ClBrowserVolume, cl_browser_volume, 100, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Volume of the in-game mini browser window in percent")\n'
             'MACRO_CONFIG_INT(ClBrowserOpacity, cl_browser_opacity, 100, 30, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Opacity of the in-game mini browser page in percent (see-through mode)")\n'
             'MACRO_CONFIG_INT(ClBrowserComposition, cl_browser_composition, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "See-through mini browser (DirectComposition), 0 = plain child window")\n')

# build system
replace_once("CMakeLists.txt",
             "components/globe_overlay.h\n",
             "components/globe_overlay.h\n    components/browser_launcher.cpp\n    components/browser_launcher.h\n"
             "    components/screen_fx.cpp\n    components/screen_fx.h\n    components/browser_window.cpp\n    components/browser_window.h\n    components/webview_host.cpp\n    components/webview_host.h\n")
# WebView2 (Windows only, the SDK is downloaded by the CI workflow into ./webview2)
replace_once("CMakeLists.txt",
             "  target_link_libraries(game-client ${LIBS_CLIENT})\n",
             "  target_link_libraries(game-client ${LIBS_CLIENT})\n"
             "  if(WIN32 AND EXISTS \"${PROJECT_SOURCE_DIR}/webview2/build/native/include/WebView2.h\")\n"
             "    target_include_directories(game-client PRIVATE \"${PROJECT_SOURCE_DIR}/webview2/build/native/include\")\n"
             "    target_link_libraries(game-client \"${PROJECT_SOURCE_DIR}/webview2/build/native/x64/WebView2LoaderStatic.lib\" advapi32 ole32 shell32 shlwapi user32 version)\n"
             "    target_compile_definitions(game-client PRIVATE DDNET_HAS_WEBVIEW2)\n"
             "  endif()\n")
# members
replace_once("src/game/client/gameclient.h",
             '#include "components/globe_overlay.h"\n',
             '#include "components/globe_overlay.h"\n#include "components/browser_launcher.h"\n#include "components/browser_window.h"\n#include "components/screen_fx.h"\n')
replace_once("src/game/client/gameclient.h",
             "\tCGlobeOverlay m_GlobeOverlay;\n",
             "\tCGlobeOverlay m_GlobeOverlay;\n\tCBrowserLauncher m_BrowserLauncher;\n\tCBrowserWindow m_BrowserWindow;\n\tCScreenFx m_ScreenFx;\n")
# render stack: screen effects below the HUD, the launcher panel on top of everything
replace_once(GC, "&m_Hud,", "&m_ScreenFx,\n\t\t\t\t\t      &m_Hud,")
# input stack (must run before the render-stack edit below, which also contains "&m_GlobeOverlay,"): right behind the globe overlay, before special binds
replace_once(GC, "&m_GlobeOverlay,\n", "&m_GlobeOverlay,\n\t\t\t\t\t\t  &m_BrowserLauncher,\n\t\t\t\t\t\t  &m_BrowserWindow,\n")
replace_once(GC, "&m_GlobeOverlay});", "&m_GlobeOverlay,\n\t\t\t\t\t      &m_BrowserWindow,\n\t\t\t\t\t      &m_BrowserLauncher});")
# ---- console command `stata` (weather in Chisinau) ----
replace_once("CMakeLists.txt",
             "components/globe_overlay.h\n",
             "components/globe_overlay.h\n    components/stata.cpp\n    components/stata.h\n")
replace_once("src/game/client/gameclient.h",
             '#include "components/globe_overlay.h"\n',
             '#include "components/globe_overlay.h"\n#include "components/stata.h"\n')
replace_once("src/game/client/gameclient.h",
             "\tCGlobeOverlay m_GlobeOverlay;\n",
             "\tCGlobeOverlay m_GlobeOverlay;\n\tCStata m_Stata;\n")
replace_once(GC, "&m_Hud,", "&m_Stata,\n\t\t\t\t\t      &m_Hud,")

# ASCII drawings need fixed-width cells, the console font is proportional
CH = "src/game/client/components/console.h"
CC = "src/game/client/components/console.cpp"
replace_once(CH, "\t\t\tsize_t m_Length;\n\t\t\tchar m_aText[1];\n",
             "\t\t\tsize_t m_Length;\n\t\t\tbool m_Art;\n\t\t\tchar m_aText[1];\n")
replace_once(CH, "void PrintLine(const char *pLine, int Len, ColorRGBA PrintColor) REQUIRES(!m_BacklogPendingLock);",
             "void PrintLine(const char *pLine, int Len, ColorRGBA PrintColor, bool Art = false) REQUIRES(!m_BacklogPendingLock);")
replace_once(CH, "\tvoid PrintLine(int Type, const char *pLine);\n",
             "\tvoid PrintLine(int Type, const char *pLine);\n\tvoid PrintArtLine(const char *pLine); // ASCII only, local console\n")
replace_once(CC, "void CGameConsole::CInstance::PrintLine(const char *pLine, int Len, ColorRGBA PrintColor)\n",
             "void CGameConsole::CInstance::PrintLine(const char *pLine, int Len, ColorRGBA PrintColor, bool Art)\n")
replace_once(CC, "\tpEntry->m_Length = Len;\n",
             "\tpEntry->m_Length = Len;\n\tpEntry->m_Art = Art;\n")
replace_once(CC, "\tm_pGameConsole->TextRender()->TextEx(&Cursor, pEntry->m_aText, -1);\n\tpEntry->m_YOffset",
             "\t// an art line is always exactly one row\n"
             "\tm_pGameConsole->TextRender()->TextEx(&Cursor, pEntry->m_Art ? \" \" : pEntry->m_aText, -1);\n\tpEntry->m_YOffset")
replace_once(CC, "\t\t\tTextRender()->TextEx(&EntryCursor, pEntry->m_aText, -1);\n\t\t\tEntryCursor.m_vColorSplits = {};\n",
             "\t\t\tif(pEntry->m_Art)\n"
             "\t\t\t{\n"
             "\t\t\t\t// draw every character centered in its own cell, so the columns line up\n"
             "\t\t\t\tconst float CellWidth = TextRender()->TextWidth(FONT_SIZE, \"0\") * 0.85f;\n"
             "\t\t\t\tfor(int i = 0; pEntry->m_aText[i] != '\\0'; ++i)\n"
             "\t\t\t\t{\n"
             "\t\t\t\t\tif(pEntry->m_aText[i] == ' ')\n"
             "\t\t\t\t\t\tcontinue;\n"
             "\t\t\t\t\tconst char aChar[2] = {pEntry->m_aText[i], '\\0'};\n"
             "\t\t\t\t\tconst float CharWidth = TextRender()->TextWidth(FONT_SIZE, aChar);\n"
             "\t\t\t\t\tTextRender()->Text(i * CellWidth + (CellWidth - CharWidth) / 2.0f, y - OffsetY, FONT_SIZE, aChar);\n"
             "\t\t\t\t}\n"
             "\t\t\t\tEntryCursor.m_CalculateSelectionMode = TEXT_CURSOR_SELECTION_MODE_NONE;\n"
             "\t\t\t}\n"
             "\t\t\telse\n"
             "\t\t\t\tTextRender()->TextEx(&EntryCursor, pEntry->m_aText, -1);\n"
             "\t\t\tEntryCursor.m_vColorSplits = {};\n")
replace_once(CC, "\t\t\tif(pConsole->m_CurSelStart != pConsole->m_CurSelEnd)\n\t\t\t{\n\t\t\t\tif(m_WantsSelectionCopy)",
             "\t\t\tif(!pEntry->m_Art && pConsole->m_CurSelStart != pConsole->m_CurSelEnd)\n\t\t\t{\n\t\t\t\tif(m_WantsSelectionCopy)")
replace_once(CC, "void CGameConsole::PrintLine(int Type, const char *pLine)\n",
             "void CGameConsole::PrintArtLine(const char *pLine)\n{\n"
             "\tm_LocalConsole.PrintLine(pLine, str_length(pLine), TextRender()->DefaultTextColor(), true);\n}\n\n"
             "void CGameConsole::PrintLine(int Type, const char *pLine)\n")

print("apply_mod.py: all anchors found and applied")

# ---- cl_free_mouse: release the mouse so it can move to another monitor ----
replace_once("src/engine/shared/config_variables.h",
             'MACRO_CONFIG_STR(ClLauncherUrl, cl_launcher_url,',
             'MACRO_CONFIG_INT(ClFreeMouse, cl_free_mouse, 0, 0, 1, CFGFLAG_CLIENT, "Release the mouse so it can move to other windows and monitors")\n'
             'MACRO_CONFIG_STR(ClLauncherUrl, cl_launcher_url,')
replace_once(GC, "\t// handle mouse movement\n",
             "\t// cl_free_mouse: checked every frame because menus, console and focus changes grab the mouse again\n"
             "\tstatic bool s_MouseFreed = false;\n"
             "\tif(g_Config.m_ClFreeMouse)\n"
             "\t{\n"
             "\t\tif(Input()->IsMouseGrabbed())\n"
             "\t\t\tInput()->MouseModeAbsolute();\n"
             "\t\ts_MouseFreed = true;\n"
             "\t\t// in menus the orange game cursor follows the system mouse, elsewhere the normal cursor is shown\n"
             "\t\tconst bool GameCursor = m_Menus.IsActive() && !m_GameConsole.IsActive();\n"
             "\t\tInput()->SetSystemCursorVisible(!GameCursor);\n"
             "\t\tif(GameCursor)\n"
             "\t\t\tUi()->SetUpdatedMousePos(Input()->NativeMousePos());\n"
             "\t}\n"
             "\telse if(s_MouseFreed)\n"
             "\t{\n"
             "\t\ts_MouseFreed = false;\n"
             "\t\tInput()->SetSystemCursorVisible(true);\n"
             "\t\tif(!m_GameConsole.IsActive())\n"
             "\t\t\tInput()->MouseModeRelative();\n"
             "\t}\n\n"
             "\t// handle mouse movement\n")

