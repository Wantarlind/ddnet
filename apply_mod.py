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

  p.m_EndSize = 0.0f;
  p.m_Rot = random_angle();
  p.m_Rotspeed = random_float(-pi, pi);
  p.m_Gravity = 300.0f;
  p.m_Friction = 0.85f;
  p.m_FlowAffected = 0.0f;
  p.m_Collides = false;
  p.m_UseAlphaFading = true;
  p.m_StartAlpha = 0.9f * Alpha;
  p.m_EndAlpha = 0.0f;
  p.m_Color = ColorRGBA(1.0f, 0.9f, 0.55f, 1.0f);
  GameClient()->m_Particles.Add(CParticles::GROUP_EXTRA, &p);
 }
}

void CEffects::ExplosionShockwave(vec2 Pos, float Alpha)
{
 const float Intensity = VfxIntensity();
 for(int i = 0; i < 24; i++)
 {
  CParticle p;
  p.SetDefault();
  p.m_Spr = SPRITE_PART_BALL;
  p.m_Pos = Pos;
  p.m_Vel = direction(2.0f * pi * i / 24) * (380.0f * Intensity);
  p.m_LifeSpan = 0.35f;
  p.m_StartSize = 14.0f;
  p.m_EndSize = 0.0f;
  p.m_Friction = 0.88f;
  p.m_FlowAffected = 0.0f;
  p.m_Collides = false;
  p.m_UseAlphaFading = true;
  p.m_StartAlpha = 0.8f * Alpha;
  p.m_EndAlpha = 0.0f;
  p.m_Color = ColorRGBA(1.0f, 0.78f, 0.35f, 1.0f);
  GameClient()->m_Particles.Add(CParticles::GROUP_EXPLOSIONS, &p);
 }
 const int NumSparks = std::clamp((int)(14.0f * Intensity), 4, 28);
 for(int i = 0; i < NumSparks; i++)
 {
  CParticle p;
  p.SetDefault();
  p.m_Spr = SPRITE_PART_SPARKLE;
  p.m_Pos = Pos;
  p.m_Vel = random_direction() * random_float(200.0f, 700.0f);
  p.m_LifeSpan = random_float(0.3f, 0.7f);
  p.m_StartSize = random_float(14.0f, 26.0f);
  p.m_EndSize = 0.0f;
  p.m_Rot = random_angle();
  p.m_Rotspeed = random_float(-pi, pi);
  p.m_Gravity = 500.0f;
  p.m_Friction = 0.9f;
  p.m_FlowAffected = 0.0f;
  p.m_Collides = false;
  p.m_UseAlphaFading = true;
  p.m_StartAlpha = Alpha;
  p.m_EndAlpha = 0.0f;
  p.m_Color = ColorRGBA(1.0f, 0.85f, 0.5f, 1.0f);
  GameClient()->m_Particles.Add(CParticles::GROUP_EXTRA, &p);
 }
}

void CEffects::PlayerMotion(int ClientId, vec2 Pos, vec2 Vel, bool InAir, bool Local, const ColorRGBA &BodyColor, float Alpha, bool HookGrabbed, vec2 HookPos)
{
 if(!in_range(ClientId, MAX_CLIENTS - 1)  GameClient()->IsWorldPaused()  GameClient()->IsDemoPlaybackPaused())
  return;
 if(g_Config.m_ClVfxTrail > 0 && (Local || g_Config.m_ClVfxTrailOthers))
  TeeTrail(Pos, length(Vel), BodyColor, Alpha);
 if(g_Config.m_ClVfxLandingDust)
 {
  if(m_aWasInAir[ClientId] && !InAir && m_aLastVelY[ClientId] > 6.0f)
   LandingDust(Pos, m_aLastVelY[ClientId], Alpha);
  if(InAir)
   m_aLastVelY[ClientId] = Vel.y;
  m_aWasInAir[ClientId] = InAir;
 }
 if(g_Config.m_ClVfxHookSparks)
 {
  if(HookGrabbed && !m_aHookWasGrabbed[ClientId])
   HookSparks(HookPos, true, Alpha);
  else if(HookGrabbed && m_Add5hz)
   HookSparks(HookPos, false, Alpha);
  m_aHookWasGrabbed[ClientId] = HookGrabbed;
 }
}

void CEffects::OnRender()'''
)

replace_once(
    "src/game/client/components/players.cpp",
    "if(ClientId < 0)\n\t\treturn;",
    "GameClient()->m_Effects.PlayerMotion(ClientId, Position, Vel, InAir, Local, RenderInfo.m_ColorBody, Alpha, Player.m_HookState == HOOK_GRABBED && Player.m_HookedPlayer == -1, vec2(Player.m_HookX, Player.m_HookY));\n\n\tif(ClientId < 0)\n\t\treturn;"
)
print("Step 2 OK")
