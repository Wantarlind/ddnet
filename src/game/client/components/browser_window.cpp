#include "browser_window.h"

#include <base/log.h>
#include <base/str.h>
#include <base/time.h>

#include <engine/client/keyboard.h>
#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <game/client/gameclient.h>
#include <game/client/ui.h>

#include "browser_launcher.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#if defined(CONF_FAMILY_WINDOWS) && defined(DDNET_HAS_WEBVIEW2)
#define DDNET_BROWSER_WINDOW_ENABLED 1
#include <objbase.h>
#include <windows.h>
#include <wrl.h>

#include <WebView2.h>

#include <string>
#endif

namespace
{
constexpr float BORDER = 5.0f;
constexpr float TITLE_H = 28.0f;
constexpr float MIN_W = 260.0f;
constexpr float MIN_H = 150.0f;
constexpr float LIGHT_R = 6.0f;

ColorRGBA ThemeColor()
{
	return color_cast<ColorRGBA>(ColorHSLA(g_Config.m_UiColor, true));
}
} // namespace

#if defined(DDNET_BROWSER_WINDOW_ENABLED)

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

struct CBrowserWindow::SImpl
{
	HWND m_Parent = nullptr;
	ComPtr<ICoreWebView2Environment> m_Environment;
	ComPtr<ICoreWebView2Controller> m_Controller;
	ComPtr<ICoreWebView2> m_View;
	bool m_Creating = false;
	bool m_Ready = false;
	bool m_Failed = false;
	bool m_Shutdown = false;
	bool m_WebFullscreen = false;
	bool m_VisibleSet = true;
	std::wstring m_PendingUrl;
	char m_aTitle[128] = "";
	char m_aError[160] = "";
	RECT m_LastBounds = {0, 0, 0, 0};
};

namespace
{
std::wstring Widen(const char *pText)
{
	const int Length = MultiByteToWideChar(CP_UTF8, 0, pText, -1, nullptr, 0);
	if(Length <= 1)
		return std::wstring();
	std::wstring Result(Length, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, pText, -1, Result.data(), Length);
	Result.resize(Length - 1);
	return Result;
}

void Narrow(const wchar_t *pText, char *pBuffer, int BufferSize)
{
	if(pText == nullptr || WideCharToMultiByte(CP_UTF8, 0, pText, -1, pBuffer, BufferSize, nullptr, nullptr) == 0)
		pBuffer[0] = '\0';
	pBuffer[BufferSize - 1] = '\0';
}

HWND FindGameWindow()
{
	HWND Window = GetActiveWindow();
	if(Window == nullptr)
		Window = GetForegroundWindow();
	DWORD ProcessId = 0;
	if(Window != nullptr)
		GetWindowThreadProcessId(Window, &ProcessId);
	if(Window == nullptr || ProcessId != GetCurrentProcessId())
	{
		Window = nullptr;
		EnumThreadWindows(
			GetCurrentThreadId(), [](HWND Candidate, LPARAM Param) -> BOOL {
				if(IsWindowVisible(Candidate) && GetParent(Candidate) == nullptr)
				{
					*reinterpret_cast<HWND *>(Param) = Candidate;
					return FALSE;
				}
				return TRUE;
			},
			reinterpret_cast<LPARAM>(&Window));
	}
	return Window;
}
} // namespace

void CBrowserWindow::EnsureWebView()
{
	if(m_pImpl == nullptr)
		m_pImpl = new SImpl();
	SImpl *pImpl = m_pImpl;
	if(pImpl->m_Creating || pImpl->m_Ready || pImpl->m_Failed || pImpl->m_Shutdown)
		return;

	pImpl->m_Parent = FindGameWindow();
	if(pImpl->m_Parent == nullptr)
	{
		pImpl->m_Failed = true;
		str_copy(pImpl->m_aError, "Could not find the game window");
		return;
	}

	// Children must not be painted over by the game's own rendering.
	const LONG_PTR Style = GetWindowLongPtrW(pImpl->m_Parent, GWL_STYLE);
	if((Style & WS_CLIPCHILDREN) == 0)
	{
		SetWindowLongPtrW(pImpl->m_Parent, GWL_STYLE, Style | WS_CLIPCHILDREN);
		SetWindowPos(pImpl->m_Parent, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
	}

	std::wstring UserDataFolder;
	if(const wchar_t *pLocalAppData = _wgetenv(L"LOCALAPPDATA"))
		UserDataFolder = std::wstring(pLocalAppData) + L"\\DDNetMiniBrowser";

	pImpl->m_Creating = true;
	const HRESULT Result = CreateCoreWebView2EnvironmentWithOptions(
		nullptr, UserDataFolder.empty() ? nullptr : UserDataFolder.c_str(), nullptr,
		Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
			[this, pImpl](HRESULT ErrorCode, ICoreWebView2Environment *pEnvironment) -> HRESULT {
				if(pImpl->m_Shutdown)
					return S_OK;
				if(FAILED(ErrorCode) || pEnvironment == nullptr)
				{
					pImpl->m_Creating = false;
					pImpl->m_Failed = true;
					str_copy(pImpl->m_aError, "WebView2 runtime not found (install Microsoft Edge WebView2)");
					return S_OK;
				}
				pImpl->m_Environment = pEnvironment;
				pEnvironment->CreateCoreWebView2Controller(
					pImpl->m_Parent,
					Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
						[this, pImpl](HRESULT ControllerResult, ICoreWebView2Controller *pController) -> HRESULT {
							pImpl->m_Creating = false;
							if(pImpl->m_Shutdown)
								return S_OK;
							if(FAILED(ControllerResult) || pController == nullptr)
							{
								pImpl->m_Failed = true;
								str_copy(pImpl->m_aError, "Could not create the browser view");
								return S_OK;
							}
							pImpl->m_Controller = pController;
							pController->get_CoreWebView2(&pImpl->m_View);
							if(pImpl->m_View == nullptr)
							{
								pImpl->m_Failed = true;
								str_copy(pImpl->m_aError, "Browser view is unavailable");
								return S_OK;
							}

							ComPtr<ICoreWebView2Settings> Settings;
							if(SUCCEEDED(pImpl->m_View->get_Settings(&Settings)) && Settings)
							{
								Settings->put_AreDevToolsEnabled(FALSE);
								Settings->put_IsStatusBarEnabled(FALSE);
								Settings->put_IsZoomControlEnabled(TRUE);
							}

							EventRegistrationToken Token;
							pImpl->m_View->add_DocumentTitleChanged(
								Callback<ICoreWebView2DocumentTitleChangedEventHandler>(
									[pImpl](ICoreWebView2 *pSender, IUnknown *) -> HRESULT {
										LPWSTR pTitle = nullptr;
										if(SUCCEEDED(pSender->get_DocumentTitle(&pTitle)) && pTitle != nullptr)
										{
											Narrow(pTitle, pImpl->m_aTitle, sizeof(pImpl->m_aTitle));
											CoTaskMemFree(pTitle);
										}
										return S_OK;
									})
									.Get(),
								&Token);
							// Links that want a new window are opened in the same mini window.
							pImpl->m_View->add_NewWindowRequested(
								Callback<ICoreWebView2NewWindowRequestedEventHandler>(
									[](ICoreWebView2 *pSender, ICoreWebView2NewWindowRequestedEventArgs *pArgs) -> HRESULT {
										LPWSTR pUri = nullptr;
										if(SUCCEEDED(pArgs->get_Uri(&pUri)) && pUri != nullptr)
										{
											pArgs->put_Handled(TRUE);
											pSender->Navigate(pUri);
											CoTaskMemFree(pUri);
										}
										return S_OK;
									})
									.Get(),
								&Token);
							// The YouTube fullscreen button makes the page fill the whole game window.
							pImpl->m_View->add_ContainsFullScreenElementChanged(
								Callback<ICoreWebView2ContainsFullScreenElementChangedEventHandler>(
									[pImpl](ICoreWebView2 *pSender, IUnknown *) -> HRESULT {
										BOOL Fullscreen = FALSE;
										pSender->get_ContainsFullScreenElement(&Fullscreen);
										pImpl->m_WebFullscreen = Fullscreen != FALSE;
										return S_OK;
									})
									.Get(),
								&Token);

							pImpl->m_Ready = true;
							if(!pImpl->m_PendingUrl.empty())
							{
								pImpl->m_View->Navigate(pImpl->m_PendingUrl.c_str());
								pImpl->m_PendingUrl.clear();
							}
							return S_OK;
						})
						.Get());
				return S_OK;
			})
			.Get());

	if(FAILED(Result))
	{
		pImpl->m_Creating = false;
		pImpl->m_Failed = true;
		str_copy(pImpl->m_aError, "WebView2 runtime not found (install Microsoft Edge WebView2)");
	}
}

void CBrowserWindow::Navigate(const char *pUrl)
{
	if(!CBrowserLauncher::IsSafeUrl(pUrl) || m_pImpl == nullptr)
		return;
	const std::wstring Url = Widen(pUrl);
	if(m_pImpl->m_Ready && m_pImpl->m_View)
		m_pImpl->m_View->Navigate(Url.c_str());
	else
		m_pImpl->m_PendingUrl = Url;
}

void CBrowserWindow::UpdateWebViewBounds()
{
	SImpl *pImpl = m_pImpl;
	if(pImpl == nullptr || !pImpl->m_Ready || !pImpl->m_Controller || pImpl->m_Parent == nullptr)
		return;

	RECT Client;
	GetClientRect(pImpl->m_Parent, &Client);
	if(Client.right <= 0 || Client.bottom <= 0)
		return;

	const CUIRect *pScreen = Ui()->Screen();
	RECT Bounds;
	bool Visible = m_Open && !m_Shaded;
	if(pImpl->m_WebFullscreen && Visible)
	{
		Bounds = Client;
	}
	else
	{
		const float ScaleX = (float)Client.right / pScreen->w;
		const float ScaleY = (float)Client.bottom / pScreen->h;
		Bounds.left = (LONG)std::lround((m_X + BORDER) * ScaleX);
		Bounds.top = (LONG)std::lround((m_Y + TITLE_H) * ScaleY);
		Bounds.right = (LONG)std::lround((m_X + m_W - BORDER) * ScaleX);
		Bounds.bottom = (LONG)std::lround((m_Y + m_H - BORDER) * ScaleY);
	}

	if(Bounds.left != pImpl->m_LastBounds.left || Bounds.top != pImpl->m_LastBounds.top || Bounds.right != pImpl->m_LastBounds.right || Bounds.bottom != pImpl->m_LastBounds.bottom)
	{
		pImpl->m_Controller->put_Bounds(Bounds);
		pImpl->m_LastBounds = Bounds;
	}
	if(pImpl->m_VisibleSet != Visible)
	{
		pImpl->m_Controller->put_IsVisible(Visible ? TRUE : FALSE);
		pImpl->m_VisibleSet = Visible;
	}
}

void CBrowserWindow::UpdateMouse()
{
	m_MouseValid = false;
	if(m_pImpl == nullptr || m_pImpl->m_Parent == nullptr)
		return;
	POINT Point;
	RECT Client;
	if(!GetCursorPos(&Point) || !ScreenToClient(m_pImpl->m_Parent, &Point) || !GetClientRect(m_pImpl->m_Parent, &Client) || Client.right <= 0 || Client.bottom <= 0)
		return;
	const CUIRect *pScreen = Ui()->Screen();
	m_Mouse = vec2((float)Point.x * pScreen->w / (float)Client.right, (float)Point.y * pScreen->h / (float)Client.bottom);
	m_MouseValid = true;
}

void CBrowserWindow::SetInteractive(bool Interactive)
{
	if(m_Interactive == Interactive)
		return;
	m_Interactive = Interactive;

	// The menu and the console already own the mouse mode, don't fight them.
	const bool Managed = GameClient()->m_Menus.IsActive() || GameClient()->m_GameConsole.IsActive();
	if(Interactive)
	{
		if(!Managed)
			Input()->MouseModeAbsolute();
	}
	else
	{
		m_Drag = DRAG_NONE;
		if(!Managed)
			Input()->MouseModeRelative();
		// Give the keyboard back to the game.
		if(m_pImpl != nullptr && m_pImpl->m_Parent != nullptr)
			SetFocus(m_pImpl->m_Parent);
	}
}

void CBrowserWindow::OnShutdown()
{
	if(m_pImpl != nullptr)
	{
		m_pImpl->m_Shutdown = true;
		if(m_pImpl->m_Controller)
			m_pImpl->m_Controller->Close();
		m_pImpl->m_View.Reset();
		m_pImpl->m_Controller.Reset();
		m_pImpl->m_Environment.Reset();
		delete m_pImpl;
		m_pImpl = nullptr;
	}
}

#define BROWSER_VIEW() (m_pImpl != nullptr && m_pImpl->m_Ready && m_pImpl->m_View)

#else // !DDNET_BROWSER_WINDOW_ENABLED

struct CBrowserWindow::SImpl
{
};

void CBrowserWindow::EnsureWebView() {}
void CBrowserWindow::Navigate(const char *) {}
void CBrowserWindow::UpdateWebViewBounds() {}
void CBrowserWindow::UpdateMouse() { m_MouseValid = false; }
void CBrowserWindow::SetInteractive(bool Interactive) { m_Interactive = false; }
void CBrowserWindow::OnShutdown() {}

#define BROWSER_VIEW() (false)

#endif

void CBrowserWindow::OnConsoleInit()
{
	Console()->Register("browser_window", "?r[url]", CFGFLAG_CLIENT, ConBrowserWindow, this, "Open the in-game mini browser window (optionally with an http/https url)");
	Console()->Register("browser_close", "", CFGFLAG_CLIENT, ConBrowserClose, this, "Close the in-game mini browser window");
}

void CBrowserWindow::ConBrowserWindow(IConsole::IResult *pResult, void *pUserData)
{
	CBrowserWindow *pSelf = (CBrowserWindow *)pUserData;
	pSelf->Open(pResult->NumArguments() > 0 ? pResult->GetString(0) : nullptr);
}

void CBrowserWindow::ConBrowserClose(IConsole::IResult *pResult, void *pUserData)
{
	((CBrowserWindow *)pUserData)->Close();
}

void CBrowserWindow::OnReset()
{
	m_Drag = DRAG_NONE;
}

void CBrowserWindow::Open(const char *pUrl)
{
#if defined(DDNET_BROWSER_WINDOW_ENABLED)
	m_Open = true;
	m_Shaded = false;
	EnsureWebView();
	if(pUrl != nullptr && pUrl[0] != '\0')
	{
		if(CBrowserLauncher::IsSafeUrl(pUrl))
		{
			Navigate(pUrl);
			m_NeedsHomeNavigation = false;
		}
		else
		{
			log_error("browser", "refusing to open unsafe url");
		}
	}
	else if(m_NeedsHomeNavigation)
	{
		Navigate(g_Config.m_ClBrowserUrl);
		m_NeedsHomeNavigation = false;
	}
	ClampToScreen();
	SetInteractive(true);
#else
	log_error("browser", "The embedded browser window is only available in Windows builds with WebView2. Use the `firefox` command instead.");
#endif
}

void CBrowserWindow::Close()
{
	if(!m_Open)
		return;
	m_Open = false;
	SetInteractive(false);
#if defined(DDNET_BROWSER_WINDOW_ENABLED)
	// Stop video and sound, the next Open() starts at the home page again.
	if(BROWSER_VIEW())
		m_pImpl->m_View->Navigate(L"about:blank");
	UpdateWebViewBounds();
#endif
	m_NeedsHomeNavigation = true;
}

void CBrowserWindow::ToggleMaximize()
{
	const CUIRect *pScreen = Ui()->Screen();
	if(m_Maximized)
	{
		m_X = m_aRestore[0];
		m_Y = m_aRestore[1];
		m_W = m_aRestore[2];
		m_H = m_aRestore[3];
		m_Maximized = false;
	}
	else
	{
		m_aRestore[0] = m_X;
		m_aRestore[1] = m_Y;
		m_aRestore[2] = m_W;
		m_aRestore[3] = m_H;
		m_X = 30.0f;
		m_Y = 30.0f;
		m_W = pScreen->w - 60.0f;
		m_H = pScreen->h - 60.0f;
		m_Maximized = true;
		m_Shaded = false;
	}
}

void CBrowserWindow::ToggleShade()
{
	m_Shaded = !m_Shaded;
}

void CBrowserWindow::ClampToScreen()
{
	const CUIRect *pScreen = Ui()->Screen();
	m_W = std::clamp(m_W, MIN_W, pScreen->w);
	m_H = std::clamp(m_H, MIN_H, pScreen->h);
	m_X = std::clamp(m_X, 0.0f, pScreen->w - m_W);
	m_Y = std::clamp(m_Y, 0.0f, pScreen->h - (m_Shaded ? TITLE_H : m_H));
}

int CBrowserWindow::HitTest(vec2 Pos, int *pEdges) const
{
	*pEdges = 0;
	const float Height = m_Shaded ? TITLE_H : m_H;
	if(Pos.x < m_X || Pos.x > m_X + m_W || Pos.y < m_Y || Pos.y > m_Y + Height)
		return HIT_NONE;

	const float CenterY = m_Y + TITLE_H * 0.5f;
	for(int i = 0; i < 3; ++i)
	{
		const float CenterX = m_X + 16.0f + 18.0f * i;
		if(length(Pos - vec2(CenterX, CenterY)) <= LIGHT_R + 3.0f)
			return i == 0 ? HIT_CLOSE : (i == 1 ? HIT_MINIMIZE : HIT_MAXIMIZE);
	}

	// Navigation buttons on the right side of the title bar: back, forward, reload, home.
	const int aNavHits[4] = {HIT_BACK, HIT_FORWARD, HIT_RELOAD, HIT_HOME};
	for(int i = 0; i < 4; ++i)
	{
		const float ButtonX = m_X + m_W - 10.0f - 22.0f * (4 - i);
		if(Pos.x >= ButtonX && Pos.x <= ButtonX + 20.0f && Pos.y >= m_Y + 4.0f && Pos.y <= m_Y + TITLE_H - 4.0f)
			return aNavHits[i];
	}

	if(!m_Shaded && !m_Maximized)
	{
		if(Pos.x < m_X + BORDER)
			*pEdges |= EDGE_LEFT;
		if(Pos.x > m_X + m_W - BORDER)
			*pEdges |= EDGE_RIGHT;
		if(Pos.y > m_Y + m_H - BORDER)
			*pEdges |= EDGE_BOTTOM;
		if(Pos.y < m_Y + 3.0f)
			*pEdges |= EDGE_TOP;
		if(*pEdges != 0)
			return HIT_RESIZE;
	}

	if(Pos.y <= m_Y + TITLE_H)
		return HIT_TITLE;
	return HIT_CONTENT;
}

bool CBrowserWindow::OnInput(const IInput::CEvent &Event)
{
	const bool Press = (Event.m_Flags & IInput::FLAG_PRESS) != 0;
	const bool Release = (Event.m_Flags & IInput::FLAG_RELEASE) != 0;

	if(Event.m_Key == KEY_7 && Press && (Event.m_Flags & IInput::FLAG_REPEAT) == 0)
	{
		const bool Ctrl = Input()->KeyIsPressed(KEY_LCTRL) || Input()->KeyIsPressed(KEY_RCTRL);
		const bool Shift = Input()->KeyIsPressed(KEY_LSHIFT) || Input()->KeyIsPressed(KEY_RSHIFT);
		if(Ctrl && Shift && !GameClient()->m_Chat.IsActive() && !GameClient()->m_GameConsole.IsActive())
		{
			// closed -> open and interactive -> back to the game (window stays) -> interactive again
			if(!m_Open)
				Open(nullptr);
			else
				SetInteractive(!m_Interactive);
			return true;
		}
	}

	if(!m_Open)
		return false;

	if(Event.m_Key == KEY_MOUSE_1 || Event.m_Key == KEY_MOUSE_2)
	{
		// Without a free mouse there is nothing to click on.
		const bool MouseFree = m_Interactive || GameClient()->m_Menus.IsActive() || GameClient()->m_GameConsole.IsActive();
		if(!MouseFree)
			return false;

		if(Release)
		{
			if(Event.m_Key == KEY_MOUSE_1)
				m_Drag = DRAG_NONE;
			return m_Interactive;
		}
		if(!Press || Event.m_Key != KEY_MOUSE_1)
			return m_Interactive;

		UpdateMouse();
		int Edges = 0;
		const int Hit = m_MouseValid ? HitTest(m_Mouse, &Edges) : HIT_NONE;
		if(Hit == HIT_NONE)
		{
			// A click anywhere else hands the mouse back to the game.
			if(m_Interactive)
			{
				SetInteractive(false);
				return true;
			}
			return false;
		}

		if(!m_Interactive)
			SetInteractive(true);

		switch(Hit)
		{
		case HIT_CLOSE:
			Close();
			break;
		case HIT_MINIMIZE:
			ToggleShade();
			break;
		case HIT_MAXIMIZE:
			ToggleMaximize();
			break;
		case HIT_BACK:
		case HIT_FORWARD:
		case HIT_RELOAD:
		case HIT_HOME:
#if defined(DDNET_BROWSER_WINDOW_ENABLED)
			if(BROWSER_VIEW())
			{
				if(Hit == HIT_BACK)
					m_pImpl->m_View->GoBack();
				else if(Hit == HIT_FORWARD)
					m_pImpl->m_View->GoForward();
				else if(Hit == HIT_RELOAD)
					m_pImpl->m_View->Reload();
				else
					Navigate(g_Config.m_ClBrowserUrl);
			}
#endif
			break;
		case HIT_TITLE:
			if(m_Maximized)
				break;
			m_Drag = DRAG_MOVE;
			m_DragStartMouse = m_Mouse;
			m_aDragStartRect[0] = m_X;
			m_aDragStartRect[1] = m_Y;
			m_aDragStartRect[2] = m_W;
			m_aDragStartRect[3] = m_H;
			break;
		case HIT_RESIZE:
			m_Drag = DRAG_RESIZE;
			m_ResizeEdges = Edges;
			m_DragStartMouse = m_Mouse;
			m_aDragStartRect[0] = m_X;
			m_aDragStartRect[1] = m_Y;
			m_aDragStartRect[2] = m_W;
			m_aDragStartRect[3] = m_H;
			break;
		default:
			break;
		}
		return true;
	}

	if(m_Interactive && Event.m_Key == KEY_ESCAPE && Press)
	{
		SetInteractive(false);
		return true;
	}

	return false;
}

bool CBrowserWindow::OnCursorMove(float x, float y, IInput::ECursorType CursorType)
{
	// While the mouse belongs to the browser window, it must not aim the tee.
	return m_Open && m_Interactive;
}

void CBrowserWindow::OnRender()
{
	if(!m_Open)
		return;

	Ui()->MapScreen();
	const CUIRect *pScreen = Ui()->Screen();
	UpdateMouse();

#if defined(DDNET_BROWSER_WINDOW_ENABLED)
	EnsureWebView();
	if(m_pImpl != nullptr && m_pImpl->m_aTitle[0] != '\0')
		str_copy(m_aTitle, m_pImpl->m_aTitle);
	if(m_pImpl != nullptr && m_pImpl->m_Failed)
		str_copy(m_aStatus, m_pImpl->m_aError);
	else if(m_pImpl != nullptr && !m_pImpl->m_Ready)
		str_copy(m_aStatus, "Loading browser...");
	else
		m_aStatus[0] = '\0';
#else
	str_copy(m_aStatus, "Embedded browser needs a Windows build with WebView2");
#endif

	// A mouse button released over the web page never reaches the game, so poll as a safety net.
#if defined(CONF_FAMILY_WINDOWS)
	if(m_Drag != DRAG_NONE && (GetKeyState(VK_LBUTTON) & 0x8000) == 0)
		m_Drag = DRAG_NONE;
#endif

	if(m_Drag != DRAG_NONE && m_MouseValid)
	{
		const vec2 Delta = m_MouseValid ? m_Mouse - m_DragStartMouse : vec2(0.0f, 0.0f);
		if(m_Drag == DRAG_MOVE)
		{
			m_X = m_aDragStartRect[0] + Delta.x;
			m_Y = m_aDragStartRect[1] + Delta.y;
		}
		else
		{
			float Left = m_aDragStartRect[0];
			float Top = m_aDragStartRect[1];
			float Right = Left + m_aDragStartRect[2];
			float Bottom = Top + m_aDragStartRect[3];
			if(m_ResizeEdges & EDGE_LEFT)
				Left = (std::min)(Left + Delta.x, Right - MIN_W);
			if(m_ResizeEdges & EDGE_RIGHT)
				Right = (std::max)(Right + Delta.x, Left + MIN_W);
			if(m_ResizeEdges & EDGE_TOP)
				Top = (std::min)(Top + Delta.y, Bottom - MIN_H);
			if(m_ResizeEdges & EDGE_BOTTOM)
				Bottom = (std::max)(Bottom + Delta.y, Top + MIN_H);
			m_X = Left;
			m_Y = Top;
			m_W = Right - Left;
			m_H = Bottom - Top;
		}
	}
	ClampToScreen();

	int Edges = 0;
	m_Hover = (m_Interactive && m_MouseValid) ? HitTest(m_Mouse, &Edges) : HIT_NONE;

	const ColorRGBA Theme = ThemeColor();
	const float Height = m_Shaded ? TITLE_H : m_H;

	Graphics()->BlendNormal();

	// Soft shadow, frame and title bar.
	CUIRect Shadow;
	Shadow.x = m_X - 3.0f;
	Shadow.y = m_Y - 1.0f;
	Shadow.w = m_W + 6.0f;
	Shadow.h = Height + 8.0f;
	Shadow.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.28f), IGraphics::CORNER_ALL, 12.0f);

	CUIRect Frame;
	Frame.x = m_X;
	Frame.y = m_Y;
	Frame.w = m_W;
	Frame.h = Height;
	Frame.Draw(ColorRGBA(0.11f, 0.11f, 0.13f, 0.98f), IGraphics::CORNER_ALL, 9.0f);

	if(m_Interactive)
	{
		CUIRect Accent;
		Accent.x = m_X + 14.0f;
		Accent.y = m_Y + TITLE_H - 1.5f;
		Accent.w = m_W - 28.0f;
		Accent.h = 1.5f;
		Accent.Draw(ColorRGBA(Theme.r, Theme.g, Theme.b, 0.9f), IGraphics::CORNER_ALL, 0.75f);
	}

	if(!m_Shaded)
	{
		// Dark placeholder under the page, visible while it loads.
		CUIRect Content;
		Content.x = m_X + BORDER;
		Content.y = m_Y + TITLE_H;
		Content.w = m_W - 2.0f * BORDER;
		Content.h = m_H - TITLE_H - BORDER;
		Content.Draw(ColorRGBA(0.04f, 0.04f, 0.05f, 1.0f), IGraphics::CORNER_NONE, 0.0f);
		if(m_aStatus[0] != '\0')
		{
			const float TextW = TextRender()->TextWidth(11.0f, m_aStatus, -1, Content.w - 16.0f);
			TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.7f);
			TextRender()->Text(Content.x + (Content.w - TextW) * 0.5f, Content.y + Content.h * 0.5f - 6.0f, 11.0f, m_aStatus, Content.w - 16.0f);
		}
	}

	// Traffic lights.
	const float CenterY = m_Y + TITLE_H * 0.5f;
	const ColorRGBA aLights[3] = {ColorRGBA(1.0f, 0.37f, 0.34f, 1.0f), ColorRGBA(1.0f, 0.74f, 0.18f, 1.0f), ColorRGBA(0.16f, 0.79f, 0.25f, 1.0f)};
	const char *apGlyphs[3] = {"x", "-", "+"};
	const int aLightHits[3] = {HIT_CLOSE, HIT_MINIMIZE, HIT_MAXIMIZE};
	bool AnyLightHot = false;
	for(int i = 0; i < 3; ++i)
		AnyLightHot = AnyLightHot || m_Hover == aLightHits[i];
	Graphics()->TextureClear();
	for(int i = 0; i < 3; ++i)
	{
		Graphics()->QuadsBegin();
		const bool Dim = !m_Interactive && !AnyLightHot;
		Graphics()->SetColor(ColorRGBA(aLights[i].r, aLights[i].g, aLights[i].b, Dim ? 0.55f : 1.0f));
		Graphics()->DrawCircle(m_X + 16.0f + 18.0f * i, CenterY, LIGHT_R, 20);
		Graphics()->QuadsEnd();
	}
	if(AnyLightHot)
	{
		// Like on macOS the symbols only show up while hovering the buttons.
		TextRender()->TextColor(0.1f, 0.05f, 0.05f, 0.85f);
		for(int i = 0; i < 3; ++i)
		{
			const float GlyphW = TextRender()->TextWidth(10.0f, apGlyphs[i], -1, -1.0f);
			TextRender()->Text(m_X + 16.0f + 18.0f * i - GlyphW * 0.5f, CenterY - 6.5f, 10.0f, apGlyphs[i], -1.0f);
		}
	}

	// Navigation buttons.
	const char *apNav[4] = {"<", ">", "R", "H"};
	const int aNavHits[4] = {HIT_BACK, HIT_FORWARD, HIT_RELOAD, HIT_HOME};
	for(int i = 0; i < 4; ++i)
	{
		CUIRect Button;
		Button.x = m_X + m_W - 10.0f - 22.0f * (4 - i);
		Button.y = m_Y + 4.0f;
		Button.w = 20.0f;
		Button.h = TITLE_H - 8.0f;
		Button.Draw(m_Hover == aNavHits[i] ? ColorRGBA(Theme.r, Theme.g, Theme.b, 0.6f) : ColorRGBA(1.0f, 1.0f, 1.0f, 0.08f), IGraphics::CORNER_ALL, 5.0f);
		const float GlyphW = TextRender()->TextWidth(10.0f, apNav[i], -1, -1.0f);
		TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.9f);
		TextRender()->Text(Button.x + (Button.w - GlyphW) * 0.5f, Button.y + (Button.h - 10.0f) * 0.5f - 0.5f, 10.0f, apNav[i], -1.0f);
	}

	// Page title in the middle of the title bar.
	const float TitleLeft = m_X + 70.0f;
	const float TitleRight = m_X + m_W - 10.0f - 22.0f * 4 - 8.0f;
	if(TitleRight > TitleLeft + 20.0f)
	{
		const char *pTitle = m_aTitle[0] != '\0' ? m_aTitle : "Browser";
		const float TitleW = TitleRight - TitleLeft;
		const float TextW = (std::min)(TextRender()->TextWidth(11.0f, pTitle, -1, -1.0f), TitleW);
		TextRender()->TextColor(1.0f, 1.0f, 1.0f, m_Interactive ? 0.9f : 0.55f);
		TextRender()->Text(TitleLeft + (TitleW - TextW) * 0.5f, CenterY - 6.5f, 11.0f, pTitle, TitleW);
	}
	TextRender()->TextColor(1.0f, 1.0f, 1.0f, 1.0f);

	// The game cursor is hidden while the mouse is free, so draw one over the window frame.
	if(m_Interactive && m_MouseValid && (m_Hover != HIT_CONTENT))
	{
		Graphics()->TextureClear();
		Graphics()->QuadsBegin();
		Graphics()->SetColor(1.0f, 1.0f, 1.0f, 0.95f);
		Graphics()->DrawCircle(m_Mouse.x, m_Mouse.y, 4.5f, 16);
		Graphics()->SetColor(Theme.r, Theme.g, Theme.b, 1.0f);
		Graphics()->DrawCircle(m_Mouse.x, m_Mouse.y, 2.2f, 12);
		Graphics()->QuadsEnd();
	}

	UpdateWebViewBounds();
	(void)pScreen;
}
