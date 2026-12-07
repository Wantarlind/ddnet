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
print("Block 3 of 5 OK")

LeftView.HSplitTop(MarginSmall, nullptr, &LeftView);
  const float TrailModeWidth = Button.w / (float)std::size(apTrailModes);
  for(int Mode = 0; Mode < (int)std::size(apTrailModes); ++Mode)
  {
   CUIRect ModeButton;
   Button.VSplitLeft(TrailModeWidth, &ModeButton, &Button);
   const int Corners = Mode == 0 ? IGraphics::CORNER_L : (Mode == (int)std::size(apTrailModes) - 1 ? IGraphics::CORNER_R : IGraphics::CORNER_NONE);
   if(DoButton_MenuTab(&s_aTrailModeIds[Mode], apTrailModes[Mode], g_Config.m_ClVfxTrail == Mode, &ModeButton, Corners, nullptr, nullptr, nullptr, nullptr, 4.0f))
    g_Config.m_ClVfxTrail = Mode;
  }
  DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_ClVfxTrailOthers, Localize("Show trail for other players"), &g_Config.m_ClVfxTrailOthers, &LeftView, LineSize);
  DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_ClVfxLandingDust, Localize("Landing dust"), &g_Config.m_ClVfxLandingDust, &LeftView, LineSize);
  DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_ClVfxExplosion, Localize("Explosion shockwave and sparks"), &g_Config.m_ClVfxExplosion, &LeftView, LineSize);
  DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_ClVfxHookSparks, Localize("Hook attach sparks"), &g_Config.m_ClVfxHookSparks, &LeftView, LineSize);
  LeftView.HSplitTop(LineSize, &Button, &LeftView);
  Ui()->DoScrollbarOption(&g_Config.m_ClVfxIntensity, &g_Config.m_ClVfxIntensity, &Button, Localize("Effect intensity"), 25, 200, &CUi::ms_LinearScrollbarScale, 0u, "%");

  Ui()->DoLabel_AutoLineSize(Localize("Menu theme"), HeadlineFontSize, TEXTALIGN_ML, &RightView, HeadlineHeight);
  RightView.HSplitTop(MarginSmall, nullptr, &RightView);
  struct SThemePreset { const char *m_pName; unsigned m_Color; };
  const SThemePreset aThemePresets[] = {{Localize("Classic"), 0xE4A046AFU}, {Localize("Ocean"), 0xE48CA078U}, {Localize("Sunset"), 0xE40CD080U}, {Localize("Forest"), 0xE4558066U}, {Localize("Neon"), 0xE4CDFF70U}, {Localize("Mono"), 0xE4000070U}};
  static CButtonContainer s_aThemePresetIds[std::size(aThemePresets)];
  for(size_t FirstInRow = 0; FirstInRow < std::size(aThemePresets); FirstInRow += 3)
  {
   CUIRect PresetRow;
   RightView.HSplitTop(LineSize, &PresetRow, &RightView);
   RightView.HSplitTop(MarginSmall, nullptr, &RightView);
   const float PresetWidth = PresetRow.w / 3.0f;
   for(size_t i = FirstInRow; i < std::min(FirstInRow + 3, std::size(aThemePresets)); ++i)
   {
    CUIRect PresetButton, PresetButtonInner;
    PresetRow.VSplitLeft(PresetWidth, &PresetButton, &PresetRow);
    PresetButton.VMargin(2.0f, &PresetButtonInner);
    const ColorRGBA PresetColor = color_cast<ColorRGBA>(ColorHSLA(aThemePresets[i].m_Color, true)).WithAlpha(0.7f);
    if(DoButton_Menu(&s_aThemePresetIds[i], aThemePresets[i].m_pName, g_Config.m_UiColor == aThemePresets[i].m_Color, &PresetButtonInner, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, PresetColor))
     g_Config.m_UiColor = aThemePresets[i].m_Color;
   }
  }
  static CButtonContainer s_ThemeUiColorResetId;
  DoLine_ColorPicker(&s_ThemeUiColorResetId, ColorPickerLineSize, ColorPickerLabelSize, ColorPickerLineSpacing, &RightView, Localize("UI Color"), &g_Config.m_UiColor, color_cast<ColorRGBA>(ColorHSLA(0xE4A046AFU, true)), false, nullptr, true);
  RightView.HSplitTop(LineSize, &Button, &RightView);
  Ui()->DoScrollbarOption(&g_Config.m_UiThemeTint, &g_Config.m_UiThemeTint, &Button, Localize("Menu tint"), 0, 100, &CUi::ms_LinearScrollbarScale, 0u, "%");
  DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_UiThemeGradient, Localize("Gradient overlay"), &g_Config.m_UiThemeGradient, &RightView, LineSize);
  DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_UiThemeCycle, Localize("Cycle theme color"), &g_Config.m_UiThemeCycle, &RightView, LineSize);
 }'''
)
print("Block 4 of 5 OK")

{
 if(!m_Active) return;
 Ui()->MapScreen();
 const float H = 600.0f, W = H * Graphics()->ScreenAspect(), CX = W * 0.5f, CY = H * 0.5f, R = std::min(H * 0.345f, W * 0.31f);
 Graphics()->BlendNormal(); Graphics()->TextureClear(); Graphics()->QuadsBegin();
 Graphics()->SetColor4(ColorRGBA(0.006f, 0.018f, 0.060f, 0.91f), ColorRGBA(0.005f, 0.050f, 0.085f, 0.91f), ColorRGBA(0.008f, 0.006f, 0.030f, 0.93f), ColorRGBA(0.004f, 0.012f, 0.045f, 0.93f));
 const IGraphics::CQuadItem Bg(0.0f, 0.0f, W, H);
 Graphics()->QuadsDrawTL(&Bg, 1); Graphics()->QuadsEnd();

 Graphics()->BlendAdditive(); Graphics()->TextureClear(); Graphics()->QuadsBegin();
 for(int i = 0; i < 92; ++i)
 {
  const float X = std::fmod((float)i * 0.6180339887f + 0.137f, 1.0f) * W;
  const float Y = std::fmod((float)i * 0.7548776662f + 0.293f, 1.0f) * H;
  const float S = i % 13 == 0 ? 2.2f : (i % 4 == 0 ? 1.4f : 0.8f);
  Graphics()->SetColor(ColorRGBA(0.18f, 0.72f, 1.0f, i % 7 == 0 ? 0.65f : 0.28f));
  const IGraphics::CQuadItem Star(X, Y, S, S);
  Graphics()->QuadsDrawTL(&Star, 1);
 }
 Graphics()->QuadsEnd(); Graphics()->BlendNormal();

 std::vector<IGraphics::CLineItem> avLines[GLOBE_LINE_GROUPS];
 for(int M = 0; M < 16; ++M)
 {
  const float Lon = 2.0f * PI * M / 16;
  SGlobeVertex Prev = ProjectSpherePoint(Lon, -PI * 0.5f, m_Yaw, m_Pitch, CX, CY, R);
  for(int S = 1; S <= 64; ++S)
  {
   SGlobeVertex Cur = ProjectSpherePoint(Lon, -PI * 0.5f + PI * S / 64, m_Yaw, m_Pitch, CX, CY, R);
   AddGlobeSegment(avLines, Prev, Cur); Prev = Cur;
  }
 }
 for(int B = 1; B <= 9; ++B)
 {
  const float Lat = -PI * 0.5f + PI * B / 10;
  SGlobeVertex Prev = ProjectSpherePoint(0.0f, Lat, m_Yaw, m_Pitch, CX, CY, R);
  for(int S = 1; S <= 72; ++S)
  {
   SGlobeVertex Cur = ProjectSpherePoint(2.0f * PI * S / 72, Lat, m_Yaw, m_Pitch, CX, CY, R);
   AddGlobeSegment(avLines, Prev, Cur); Prev = Cur;
  }
 }
 const ColorRGBA aGlow[4] = {ColorRGBA(0.68f, 0.22f, 1.0f, 0.11f), ColorRGBA(0.14f, 0.50f, 1.0f, 0.11f), ColorRGBA(1.0f, 0.16f, 0.82f, 0.17f), ColorRGBA(0.08f, 0.64f, 1.0f, 0.17f)};
 const ColorRGBA aCore[4] = {ColorRGBA(0.62f, 0.20f, 0.78f, 0.42f), ColorRGBA(0.14f, 0.38f, 0.80f, 0.42f), ColorRGBA(1.0f, 0.24f, 0.86f, 0.94f), ColorRGBA(0.18f, 0.66f, 1.0f, 0.94f)};
 Graphics()->BlendAdditive(); Graphics()->LinesBegin();
 for(int G = 0; G < 4; ++G) { DrawLineGroup(Graphics(), avLines, G, aGlow[G], -1, 0); DrawLineGroup(Graphics(), avLines, G, aGlow[G], 1, 0); DrawLineGroup(Graphics(), avLines, G, aGlow[G], 0, -1); DrawLineGroup(Graphics(), avLines, G, aGlow[G], 0, 1); }
 Graphics()->LinesEnd(); Graphics()->BlendNormal();
 Graphics()->LinesBegin();
 for(int G = 0; G < 4; ++G) DrawLineGroup(Graphics(), avLines, G, aCore[G]);
 Graphics()->LinesEnd();
 Ui()->MapScreen();
}
''')
print("Block 5 of 5 OK - ALL DONE!")
