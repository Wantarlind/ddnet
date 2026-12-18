#ifndef GAME_CLIENT_COMPONENTS_SCREEN_FX_H
#define GAME_CLIENT_COMPONENTS_SCREEN_FX_H

#include <base/vmath.h>

#include <game/client/component.h>

// Purely cosmetic screen-space effects: a breathing edge glow in the interface color,
// speed streaks while the local tee moves fast, and slowly drifting glowing motes.
class CScreenFx : public CComponent
{
	vec2 m_LastPos = vec2(0.0f, 0.0f);
	bool m_HasLastPos = false;
	int64_t m_LastTime = 0;
	float m_Speed = 0.0f; // smoothed, world units per second

	void UpdateSpeed();
	void RenderVignette(float Width, float Height, float Time);
	void RenderSpeedLines(float Width, float Height, float Time);
	void RenderMotes(float Width, float Height, float Time);

public:
	int Sizeof() const override { return sizeof(*this); }
	void OnReset() override;
	void OnRender() override;
};

#endif
