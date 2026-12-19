#ifndef GAME_CLIENT_COMPONENTS_WEBVIEW_HOST_H
#define GAME_CLIENT_COMPONENTS_WEBVIEW_HOST_H

// Thin wrapper around Microsoft Edge WebView2. It lives in its own translation unit and deliberately
// includes no DDNet headers, because the Windows headers needed for WebView2 clash with DDNet's IStorage.
// On builds without WebView2 every call is a harmless no-op and Supported() returns false.
class CWebViewHost
{
	struct SImpl;
	SImpl *m_pImpl = nullptr;

public:
	CWebViewHost() = default;
	CWebViewHost(const CWebViewHost &) = delete;
	CWebViewHost &operator=(const CWebViewHost &) = delete;
	~CWebViewHost() { Shutdown(); }

	static bool Supported();

	// Starts creating the browser view (asynchronously) the first time it is called.
	void Ensure();
	bool IsReady() const;
	bool HasFailed() const;
	const char *Error() const;
	const char *Title() const;

	void Navigate(const char *pUtf8Url);
	void GoBack();
	void GoForward();
	void Reload();

	// Places the page inside the given rectangle (game UI units, UiW x UiH is the whole UI screen).
	// A page that goes fullscreen (YouTube) stays inside this rectangle.
	void Update(float X, float Y, float W, float H, float UiW, float UiH, bool Visible);

	// Mouse position over the game window in UI units. False if unknown.
	bool CursorUi(float UiW, float UiH, float *pX, float *pY) const;
	bool LeftButtonDown() const;
	// Gives the keyboard focus back to the game window.
	void FocusGame();

	// Cursor position in pixels of the game window's client area, and moving it.
	bool CursorPx(int *pX, int *pY) const;
	void WarpCursorPx(int X, int Y);
	bool ClientSize(int *pW, int *pH) const;
	// True while the game window is the active window of the system.
	bool GameForeground() const;
	// 0..100 percent, applied to the page's media elements (YouTube resets it for new videos, so it is re-applied).
	void SetVolume(int Percent);
	// Ctrl+Shift+6/7 pressed while the page has the keyboard focus (the game never sees those keys then).
	// Returns '6' or '7', or 0 when nothing was pressed.
	int TakeHotkey();

	void Shutdown();
};

#endif
