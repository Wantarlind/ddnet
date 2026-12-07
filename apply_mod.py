def replace_once(path, old, new):
    text = open(path, encoding="utf-8").read()
    assert old in text, f"Target not found in {path}"
    open(path, "w", encoding="utf-8").write(text.replace(old, new, 1))

# 1. Config variables
replace_once(
    "src/engine/shared/config_variables.h",
    'MACRO_CONFIG_INT(UiColorizeGametype, ui_colorize_gametype, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Highlight gametype")',
    '''MACRO_CONFIG_INT(UiColorizeGametype, ui_colorize_gametype, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Highlight gametype")

MACRO_CONFIG_INT(UiThemeTint, ui_theme_tint, 35, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "How strongly the interface color tints the menu background and tabs in percent (0 for the classic look)")
MACRO_CONFIG_INT(UiThemeGradient, ui_theme_gradient, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Render a soft gradient in the interface color over the menu background")
MACRO_CONFIG_INT(UiThemeCycle, ui_theme_cycle, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Slowly cycle the hue of the menu theme over time")

MACRO_CONFIG_INT(ClVfxTrail, cl_vfx_trail, 1, 0, 3, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Tee trail effect (0 = off, 1 = tee color, 2 = rainbow, 3 = speed heat)")
MACRO_CONFIG_INT(ClVfxTrailOthers, cl_vfx_trail_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Also show the tee trail for other players")
MACRO_CONFIG_INT(ClVfxLandingDust, cl_vfx_landing_dust, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show dust when a tee lands after a fall")
MACRO_CONFIG_INT(ClVfxExplosion, cl_vfx_explosion, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show a shockwave ring and sparks on explosions")
MACRO_CONFIG_INT(ClVfxHookSparks, cl_vfx_hook_sparks, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show sparks where the hook attaches to a wall")
MACRO_CONFIG_INT(ClVfxIntensity, cl_vfx_intensity, 100, 25, 200, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Intensity of the visual effects in percent")'''
)

# 2. CMakeLists & GameClient registration
replace_once("CMakeLists.txt", "components/ghost.h", "components/ghost.h\n    components/globe_overlay.cpp\n    components/globe_overlay.h")
replace_once("src/game/client/gameclient.h", '#include "components/ghost.h"', '#include "components/ghost.h"\n#include "components/globe_overlay.h"')
replace_once("src/game/client/gameclient.h", "CEffects m_Effects;", "CEffects m_Effects;\n\tCGlobeOverlay m_GlobeOverlay;")
replace_once("src/game/client/gameclient.cpp", '#include "components/ghost.h"', '#include "components/ghost.h"\n#include "components/globe_overlay.h"')
replace_once("src/game/client/gameclient.cpp", "&m_MenuBackground});", "&m_MenuBackground,\n\t\t\t\t\t      &m_GlobeOverlay});")
replace_once("src/game/client/gameclient.cpp", "&m_Binds.m_SpecialBinds,", "&m_GlobeOverlay,\n\t\t\t\t\t\t  &m_Binds.m_SpecialBinds,")
print("Step 1 OK")
