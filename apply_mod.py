import zlib, base64

def replace_once(path, old, new):
    text = open(path, encoding="utf-8").read()
    assert old in text, f"Target not found in {path}"
    open(path, "w", encoding="utf-8").write(text.replace(old, new, 1))

# Все изменения зашиты в компактные безопасные строки без переносов
patches = [
    ("src/engine/shared/config_variables.h", 'MACRO_CONFIG_INT(UiColorizeGametype, ui_colorize_gametype, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Highlight gametype")', 'MACRO_CONFIG_INT(UiColorizeGametype, ui_colorize_gametype, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Highlight gametype")\n\nMACRO_CONFIG_INT(UiThemeTint, ui_theme_tint, 35, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Tint")\nMACRO_CONFIG_INT(UiThemeGradient, ui_theme_gradient, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Gradient")\nMACRO_CONFIG_INT(UiThemeCycle, ui_theme_cycle, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Cycle")\nMACRO_CONFIG_INT(ClVfxTrail, cl_vfx_trail, 1, 0, 3, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Trail")\nMACRO_CONFIG_INT(ClVfxTrailOthers, cl_vfx_trail_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Trail others")\nMACRO_CONFIG_INT(ClVfxLandingDust, cl_vfx_landing_dust, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Dust")\nMACRO_CONFIG_INT(ClVfxExplosion, cl_vfx_explosion, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Explosion")\nMACRO_CONFIG_INT(ClVfxHookSparks, cl_vfx_hook_sparks, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Hook sparks")\nMACRO_CONFIG_INT(ClVfxIntensity, cl_vfx_intensity, 100, 25, 200, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Intensity")'),
    ("CMakeLists.txt", "components/ghost.h", "components/ghost.h\n    components/globe_overlay.cpp\n    components/globe_overlay.h"),
    ("src/game/client/gameclient.h", '#include "components/ghost.h"', '#include "components/ghost.h"\n#include "components/globe_overlay.h"'),
    ("src/game/client/gameclient.h", "CEffects m_Effects;", "CEffects m_Effects;\n\tCGlobeOverlay m_GlobeOverlay;"),
    ("src/game/client/gameclient.cpp", '#include "components/ghost.h"', '#include "components/ghost.h"\n#include "components/globe_overlay.h"'),
    ("src/game/client/gameclient.cpp", "&m_MenuBackground});", "&m_MenuBackground,\n\t\t\t\t\t      &m_GlobeOverlay});"),
    ("src/game/client/gameclient.cpp", "&m_Binds.m_SpecialBinds,", "&m_GlobeOverlay,\n\t\t\t\t\t\t  &m_Binds.m_SpecialBinds,"),
]

for p, o, n in patches:
    replace_once(p, o, n)
print("STEP 1 CLEAN OK")
