#ifndef GAME_CLIENT_COMPONENTS_BROWSER_WINDOW_H
#define GAME_CLIENT_COMPONENTS_BROWSER_WINDOW_H

#include <base/vmath.h>

#include <engine/console.h>

#include <game/client/component.h>

#include "webview_host.h"

// A small floating browser window inside the game (Windows, Microsoft Edge WebView2).
// The window frame with macOS-style traffic lights is drawn by the game, the page itself
// is a WebView2 child window of the game window placed inside that frame.
//
// The window never gets in the way of playing: normally the mouse belongs to the game.
// Ctrl+Shift+7 opens the window and switches the mouse between "game" and "normal cursor" mode
// (a click outside of the window also goes back to the game). Ctrl+Shift+6 hides/shows the window,
// a hidden window keeps playing sound. Console: `browser_window [url]`, `browser_close`.
class CBrowserWindow : public CComponent
{
	CWebViewHost m_WebView;

	enum EHit
	{
		HIT_NONE = 0,
		HIT_CLOSE,
		HIT_MINIMIZE,
		HIT_MAXIMIZE,
		HIT_BACK,
		HIT_FORWARD,
		HIT_RELOAD,
		HIT_HOME,
		HIT_VOLUME,
		HIT_OPACITY,
		HIT_TITLE,
		HIT_CONTENT,
		HIT_RESIZE,
	};

	enum EEdge
	{
		EDGE_LEFT = 1,
		EDGE_RIGHT = 2,
		EDGE_TOP = 4,
		EDGE_BOTTOM = 8,
	};

	enum EDrag
	{
		DRAG_NONE = 0,
		DRAG_MOVE,
		DRAG_RESIZE,
		DRAG_VOLUME,
		DRAG_OPACITY,
	};

	bool m_Open = false;
	bool m_Hidden = false;
	bool m_Shaded = false; // "minimized": only the title bar stays visible
	bool m_Maximized = false;
	bool m_NeedsHomeNavigation = true;
	bool m_WasButtonDown = false;
	int m_WheelNotches = 0; // mouse wheel steps to forward to the page
	bool m_CursorMode = false; // the normal system cursor is active (instead of aiming)

	float m_X = 24.0f;
	float m_Y = 70.0f;
	float m_W = 460.0f;
	float m_H = 300.0f;
	float m_aRestore[4] = {24.0f, 70.0f, 460.0f, 300.0f};

	int m_Drag = DRAG_NONE;
	int m_ResizeEdges = 0;
	vec2 m_DragStartMouse = vec2(0.0f, 0.0f);
	float m_aDragStartRect[4] = {0.0f, 0.0f, 0.0f, 0.0f};

	vec2 m_Mouse = vec2(-1.0f, -1.0f); // UI units
	ivec2 m_MousePx = ivec2(0, 0); // client pixels of the game window
	bool m_MouseValid = false;
	int m_Hover = HIT_NONE;
	char m_aTitle[128] = "";
	char m_aStatus[160] = "";

	bool ManagedElsewhere() const;
	void GetVolumeSlider(float *pX, float *pW) const;
	void GetOpacitySlider(float *pX, float *pW) const;
	void SetOpacityFromMouse();
	int HitTest(vec2 Pos, int *pEdges) const;
	void ClampToScreen();
	void SetCursorMode(bool CursorMode);
	void HandleHotkey(int Key);
	void SetHidden(bool Hidden);
	void ToggleMaximize();
	void ToggleShade();
	void UpdateMouse();
	void UpdateWebViewBounds();
	void Navigate(const char *pUrl);
	void HandlePress();
	void SetVolumeFromMouse();
	void ApplyCursor(int Hit, int Edges);

	static void ConBrowserWindow(IConsole::IResult *pResult, void *pUserData);
	static void ConBrowserClose(IConsole::IResult *pResult, void *pUserData);

public:
	int Sizeof() const override { return sizeof(*this); }
	void OnConsoleInit() override;
	void OnReset() override;
	void OnShutdown() override;
	bool OnInput(const IInput::CEvent &Event) override;
	void OnRender() override;

	void Open(const char *pUrl);
	void Close();
	bool IsOpen() const { return m_Open; }
};

#endif
