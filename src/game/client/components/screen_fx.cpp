#include "screen_fx.h"

#include <base/time.h>

#include <engine/graphics.h>
#include <engine/shared/config.h>

#include <game/client/gameclient.h>
#include <game/client/ui.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
constexpr float PI = 3.14159265358979323846f;

float Fract(float Value)
{
	return Value - std::floor(Value);
}

ColorRGBA ThemeColor()
{
	return color_cast<ColorRGBA>(ColorHSLA(g_Config.m_UiColor, true));
}
} // namespace

void CScreenFx::OnReset()
{
	m_HasLastPos = false;
	m_Speed = 0.0f;
}

void CScreenFx::UpdateSpeed()
{
	const int64_t Now = time_get();
	const float Dt = std::clamp((float)(Now - m_LastTime) / (float)time_freq(), 0.0f, 0.25f);
	m_LastTime = Now;

	const int LocalId = GameClient()->m_Snap.m_LocalClientId;
	if(LocalId < 0 || LocalId >= MAX_CLIENTS || !GameClient()->m_Snap.m_pLocalCharacter || Dt <= 0.0001f)
	{
		m_HasLastPos = false;
		m_Speed = std::max(0.0f, m_Speed - 4000.0f * Dt);
		return;
	}

	const vec2 Pos = GameClient()->m_aClients[LocalId].m_RenderPos;
	float Target = 0.0f;
	if(m_HasLastPos)
	{
		const float Distance = length(Pos - m_LastPos);
		// Ignore teleports and respawns: no tee really moves 400 units in one frame.
		if(Distance < 400.0f)
			Target = Distance / Dt;
	}
	m_LastPos = Pos;
	m_HasLastPos = true;
	m_Speed += (Target - m_Speed) * std::min(1.0f, Dt * 6.0f);
}

void CScreenFx::OnRender()
{
	const int State = Client()->State();
	if(State != IClient::STATE_ONLINE && State != IClient::STATE_DEMOPLAYBACK)
		return;

	UpdateSpeed();

	if(GameClient()->m_Menus.IsActive())
		return;
	if(!g_Config.m_ClVfxVignette && !g_Config.m_ClVfxSpeedLines && !g_Config.m_ClVfxMotes)
		return;

	const float Time = (float)(time_get() % (time_freq() * 100000)) / (float)time_freq();

	Ui()->MapScreen();
	const CUIRect *pScreen = Ui()->Screen();
	const float Width = pScreen->w;
	const float Height = pScreen->h;

	if(g_Config.m_ClVfxVignette)
		RenderVignette(Width, Height, Time);
	if(g_Config.m_ClVfxSpeedLines)
		RenderSpeedLines(Width, Height, Time);
	if(g_Config.m_ClVfxMotes)
		RenderMotes(Width, Height, Time);

	Graphics()->BlendNormal();
}

void CScreenFx::RenderVignette(float Width, float Height, float Time)
{
	const float Intensity = g_Config.m_ClVfxIntensity / 100.0f;
	const float Breathe = 0.85f + 0.15f * std::sin(Time * 1.3f);
	const ColorRGBA Theme = ThemeColor();
	const ColorRGBA Edge(Theme.r, Theme.g, Theme.b, std::clamp(0.30f * Intensity * Breathe, 0.0f, 0.8f));
	const ColorRGBA Clear(Theme.r, Theme.g, Theme.b, 0.0f);
	const float Thickness = 70.0f + 25.0f * Intensity;

	Graphics()->BlendNormal();
	Graphics()->TextureClear();
	Graphics()->QuadsBegin();

	// Top, bottom, left, right; each fades from the theme color at the border to transparent.
	Graphics()->SetColor4(Edge, Edge, Clear, Clear);
	const IGraphics::CQuadItem Top(0.0f, 0.0f, Width, Thickness);
	Graphics()->QuadsDrawTL(&Top, 1);

	Graphics()->SetColor4(Clear, Clear, Edge, Edge);
	const IGraphics::CQuadItem Bottom(0.0f, Height - Thickness, Width, Thickness);
	Graphics()->QuadsDrawTL(&Bottom, 1);

	Graphics()->SetColor4(Edge, Clear, Edge, Clear);
	const IGraphics::CQuadItem Left(0.0f, 0.0f, Thickness, Height);
	Graphics()->QuadsDrawTL(&Left, 1);

	Graphics()->SetColor4(Clear, Edge, Clear, Edge);
	const IGraphics::CQuadItem Right(Width - Thickness, 0.0f, Thickness, Height);
	Graphics()->QuadsDrawTL(&Right, 1);

	Graphics()->QuadsEnd();
}

void CScreenFx::RenderSpeedLines(float Width, float Height, float Time)
{
	// Starts to show up around 900 units/s and is at full strength around 2200 units/s.
	const float Strength = std::clamp((m_Speed - 900.0f) / 1300.0f, 0.0f, 1.0f);
	if(Strength <= 0.01f)
		return;

	const float Intensity = g_Config.m_ClVfxIntensity / 100.0f;
	const ColorRGBA Theme = ThemeColor();
	const float CenterX = Width * 0.5f;
	const float CenterY = Height * 0.5f;
	const float MaxRadius = std::sqrt(CenterX * CenterX + CenterY * CenterY) * 1.05f;

	constexpr int NUM_LINES = 34;
	std::vector<IGraphics::CLineItem> vLines;
	vLines.reserve(NUM_LINES);

	Graphics()->TextureClear();
	Graphics()->BlendAdditive();
	Graphics()->LinesBegin();
	for(int i = 0; i < NUM_LINES; ++i)
	{
		const float Angle = Fract((float)i * 0.6180339887f + 0.31f) * 2.0f * PI;
		const float Phase = Fract(Time * (1.1f + 0.9f * Fract((float)i * 0.37f)) + (float)i * 0.173f);
		const float Inner = MaxRadius * (0.50f + 0.40f * Phase);
		const float Length = MaxRadius * (0.05f + 0.10f * Fract((float)i * 0.71f)) * (0.6f + 0.8f * Strength);
		const float Fade = std::sin(Phase * PI);
		const float Alpha = std::clamp(0.34f * Strength * Intensity * Fade, 0.0f, 0.7f);
		const float Dx = std::cos(Angle);
		const float Dy = std::sin(Angle);

		Graphics()->SetColor(ColorRGBA(0.55f + 0.45f * Theme.r, 0.55f + 0.45f * Theme.g, 0.55f + 0.45f * Theme.b, Alpha));
		const IGraphics::CLineItem Line(CenterX + Dx * Inner, CenterY + Dy * Inner, CenterX + Dx * (Inner + Length), CenterY + Dy * (Inner + Length));
		Graphics()->LinesDraw(&Line, 1);
	}
	Graphics()->LinesEnd();
}

void CScreenFx::RenderMotes(float Width, float Height, float Time)
{
	const float Intensity = g_Config.m_ClVfxIntensity / 100.0f;
	const ColorRGBA Theme = ThemeColor();

	constexpr int NUM_MOTES = 26;
	Graphics()->TextureClear();
	Graphics()->BlendAdditive();
	Graphics()->QuadsBegin();
	for(int i = 0; i < NUM_MOTES; ++i)
	{
		const float Rise = 0.012f + 0.016f * Fract((float)i * 0.37f);
		const float Life = Fract(Time * Rise + (float)i * 0.3183f);
		const float X = Fract((float)i * 0.6180339887f + 0.137f) * Width + std::sin(Time * 0.45f + (float)i) * 16.0f;
		const float Y = Height * (1.05f - 1.10f * Life);
		const float Size = 1.4f + 2.4f * Fract((float)i * 0.83f);
		const float Alpha = std::sin(Life * PI) * 0.45f * Intensity;

		Graphics()->SetColor(ColorRGBA(Theme.r, Theme.g, Theme.b, std::clamp(Alpha * 0.18f, 0.0f, 1.0f)));
		Graphics()->DrawCircle(X, Y, Size * 3.2f, 14);
		Graphics()->SetColor(ColorRGBA(0.75f + 0.25f * Theme.r, 0.75f + 0.25f * Theme.g, 0.75f + 0.25f * Theme.b, std::clamp(Alpha, 0.0f, 1.0f)));
		Graphics()->DrawCircle(X, Y, Size, 10);
	}
	Graphics()->QuadsEnd();
}
