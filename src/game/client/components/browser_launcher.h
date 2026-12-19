#ifndef GAME_CLIENT_COMPONENTS_BROWSER_LAUNCHER_H
#define GAME_CLIENT_COMPONENTS_BROWSER_LAUNCHER_H

#include <base/vmath.h>

#include <engine/console.h>

#include <game/client/component.h>

#include <vector>

// In-game quick launcher: opens Firefox (or the default browser) without leaving the game.
// Toggle with Ctrl+Shift+8, or use the console command `firefox [url]`.
class CBrowserLauncher : public CComponent
{
public:
	enum EAction
	{
		ACTION_NONE = -1,
		ACTION_FIREFOX = 0,
		ACTION_FIREFOX_PRIVATE,
		ACTION_DEFAULT_BROWSER,
		ACTION_MINI_BROWSER,
		ACTION_LINK_GOOGLE,
		ACTION_LINK_YOUTUBE,
		ACTION_LINK_GITHUB,
		ACTION_LINK_DDNET,
		ACTION_TOGGLE_VIGNETTE,
		ACTION_TOGGLE_SPEEDLINES,
		ACTION_TOGGLE_MOTES,
		ACTION_CLOSE,
	};

private:
	struct SButton
	{
		float m_X, m_Y, m_W, m_H;
		int m_Action;
		const char *m_pLabel;
	};

	bool m_Active = false;
	vec2 m_Mouse = vec2(0.0f, 0.0f);
	int m_Hover = ACTION_NONE;
	char m_aStatus[128] = "";
	int64_t m_StatusTime = 0;

	void LayoutButtons(std::vector<SButton> &vButtons) const;
	int HitTest(const std::vector<SButton> &vButtons) const;
	void SetStatus(const char *pText);
	void RunAction(int Action);

	bool LaunchFirefox(const char *pUrl, bool Private);
	void OpenDefaultBrowser(const char *pUrl);

	static void ConFirefox(IConsole::IResult *pResult, void *pUserData);
	static void ConToggleLauncher(IConsole::IResult *pResult, void *pUserData);

public:
	int Sizeof() const override { return sizeof(*this); }
	void OnConsoleInit() override;
	void OnReset() override;
	void OnRelease() override;
	bool OnInput(const IInput::CEvent &Event) override;
	bool OnCursorMove(float x, float y, IInput::ECursorType CursorType) override;
	void OnRender() override;

	// Only plain http(s) links without whitespace, quotes or control characters are ever handed to a process.
	static bool IsSafeUrl(const char *pUrl);
	bool IsActive() const { return m_Active; }
};

#endif
