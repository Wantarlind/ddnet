#include "browser_window.h"

#include <base/log.h>
#include <base/str.h>
#include <base/time.h>

#include <engine/client/keyboard.h>
#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <SDL.h>

#include <game/client/gameclient.h>
#include <game/client/ui.h>

#include "browser_launcher.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr float BORDER = 8.0f; // frame around the page, also the grab zone for resizing
constexpr float OUTER_GRAB = 7.0f; // resizing also works this far outside of the window
constexpr float CORNER_GRAB = 20.0f;
constexpr float TITLE_H = 28.0f;
constexpr float MIN_W = 350.0f;
constexpr float MIN_H = 160.0f;
constexpr float LIGHT_R = 6.0f;
constexpr float SLIDER_W = 44.0f;

ColorRGBA ThemeColor()
{
	return color_cast<ColorRGBA>(ColorHSLA(g_Config.m_UiColor, true));
}

SDL_Cursor *g_apCursors[SDL_NUM_SYSTEM_CURSORS] = {};

void UseSystemCursor(SDL_SystemCursor Id)
{
	if(g_apCursors[Id] == nullptr)
		g_apCursors[Id] = SDL_CreateSystemCursor(Id);
	if(g_apCursors[Id] != nullptr)
		SDL_SetCursor(g_apCursors[Id]);
}
} // namespace

void CBrowserWindow::OnConsoleInit()
{
	Console()->Register("browser_window", "?r[url]", CFGFLAG_CLIENT, ConBrowserWindow, this, "Open the in-game mini browser window (optionally with an http/https url)");
	Console()->Register("browser_close", "", CFGFLAG_CLIENT, ConBrowserClose, this, "Close the in-game mini browser window");
}

void CBrowserWindow::ConBrowserWindow(IConsole::IResult *pResult, void *pUserData)
{
	((CBrowserWindow *)pUserData)->Open(pResult->NumArguments() > 0 ? pResult->GetString(0) : nullptr);
}

void CBrowserWindow::ConBrowserClose(IConsole::IResult *pResult, void *pUserData)
{
	((CBrowserWindow *)pUserData)->Close();
}

void CBrowserWindow::OnReset()
{
	m_Drag = DRAG_NONE;
}

void CBrowserWindow::OnShutdown()
{
	m_WebView.Shutdown();
}

bool CBrowserWindow::ManagedElsewhere() const
{
	// The menu and the console own the mouse mode while they are open.
	return GameClient()->m_Menus.IsActive() || GameClient()->m_GameConsole.IsActive();
}

void CBrowserWindow::Navigate(const char *pUrl)
{
	if(CBrowserLauncher::IsSafeUrl(pUrl))
		m_WebView.Navigate(pUrl);
}

void CBrowserWindow::UpdateMouse()
{
	const CUIRect *pScreen = Ui()->Screen();
	int X = 0, Y = 0, Width = 0, Height = 0;
	m_MouseValid = m_WebView.CursorPx(&X, &Y) && m_WebView.ClientSize(&Width, &Height);
	if(m_MouseValid)
	{
		m_MousePx = ivec2(X, Y);
		m_Mouse = vec2((float)X * pScreen->w / (float)Width, (float)Y * pScreen->h / (float)Height);
	}
}

void CBrowserWindow::UpdateWebViewBounds()
{
	const CUIRect *pScreen = Ui()->Screen();
	m_WebView.Update(m_X + BORDER, m_Y + TITLE_H, m_W - 2.0f * BORDER, m_H - TITLE_H - BORDER, pScreen->w, pScreen->h, m_Open && !m_Hidden && !m_Shaded && !GameClient()->m_Menus.IsActive());
}

void CBrowserWindow::SetCursorMode(bool CursorMode)
{
	if(m_CursorMode == CursorMode)
		return;
	m_CursorMode = CursorMode;
	m_Drag = DRAG_NONE;
	const bool Managed = ManagedElsewhere();
	if(CursorMode)
	{
		if(!Managed)
			Input()->MouseModeAbsolute();
		// The cursor appears in the middle of the window.
		const CUIRect *pScreen = Ui()->Screen();
		int ClientW = 0, ClientH = 0;
		if(m_WebView.ClientSize(&ClientW, &ClientH))
		{
			const float Height = m_Shaded ? TITLE_H : m_H;
			m_WebView.WarpCursorPx((int)((m_X + m_W * 0.5f) * ClientW / pScreen->w), (int)((m_Y + Height * 0.5f) * ClientH / pScreen->h));
		}
		m_WasButtonDown = m_WebView.LeftButtonDown();
	}
	else
	{
		m_WebView.ResetMouse();
		m_WheelNotches = 0;
		if(!Managed)
			Input()->MouseModeRelative();
		SDL_ShowCursor(SDL_ENABLE);
		SDL_SetCursor(SDL_GetDefaultCursor());
		// Give the keyboard back to the game.
		m_WebView.FocusGame();
	}
}

void CBrowserWindow::SetHidden(bool Hidden)
{
	if(m_Hidden == Hidden)
		return;
	m_Hidden = Hidden;
	if(Hidden)
		SetCursorMode(false);
	UpdateWebViewBounds();
}

void CBrowserWindow::HandleHotkey(int Key)
{
	if(Key == KEY_7 || Key == '7')
	{
		// closed -> open with the cursor; otherwise switch between the game's and the normal cursor
		if(!m_Open)
			Open(nullptr);
		else if(m_Hidden)
		{
			SetHidden(false);
			SetCursorMode(true);
		}
		else
			SetCursorMode(!m_CursorMode);
	}
	else if(m_Open)
	{
		SetHidden(!m_Hidden);
	}
}

void CBrowserWindow::Open(const char *pUrl)
{
	if(!CWebViewHost::Supported())
	{
		log_error("browser", "The embedded browser window is only available in Windows builds with WebView2. Use the `firefox` command instead.");
		return;
	}
	m_Open = true;
	m_Hidden = false;
	m_Shaded = false;
	// The click that opened the window (e.g. in the launcher panel) must not count as a click inside it.
	m_WasButtonDown = m_WebView.LeftButtonDown();
	m_WebView.Ensure();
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
	UpdateWebViewBounds();
	SetCursorMode(true);
}

void CBrowserWindow::Close()
{
	if(!m_Open)
		return;
	SetCursorMode(false);
	m_Open = false;
	// Stop video and sound, the next Open() starts at the home page again.
	m_WebView.Navigate("about:blank");
	UpdateWebViewBounds();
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

void CBrowserWindow::GetVolumeSlider(float *pX, float *pW) const
{
	*pW = SLIDER_W;
	*pX = m_X + m_W - 98.0f - 10.0f - SLIDER_W;
}

void CBrowserWindow::GetOpacitySlider(float *pX, float *pW) const
{
	float VolumeX, VolumeW;
	GetVolumeSlider(&VolumeX, &VolumeW);
	*pW = SLIDER_W;
	*pX = VolumeX - 34.0f - SLIDER_W;
}

void CBrowserWindow::SetOpacityFromMouse()
{
	float SliderX, SliderW;
	GetOpacitySlider(&SliderX, &SliderW);
	const float Fraction = std::clamp((m_Mouse.x - SliderX) / SliderW, 0.0f, 1.0f);
	g_Config.m_ClBrowserOpacity = 30 + (int)std::lround(Fraction * 70.0f);
}

int CBrowserWindow::HitTest(vec2 Pos, int *pEdges) const
{
	*pEdges = 0;
	const float Height = m_Shaded ? TITLE_H : m_H;
	const float Grab = (m_Shaded || m_Maximized) ? 0.0f : OUTER_GRAB;
	if(Pos.x < m_X - Grab || Pos.x > m_X + m_W + Grab || Pos.y < m_Y - Grab || Pos.y > m_Y + Height + Grab)
		return HIT_NONE;

	const float CenterY = m_Y + TITLE_H * 0.5f;
	const bool Inside = Pos.x >= m_X && Pos.x <= m_X + m_W && Pos.y >= m_Y && Pos.y <= m_Y + Height;
	if(Inside)
	{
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

		float SliderX, SliderW;
		GetVolumeSlider(&SliderX, &SliderW);
		if(Pos.x >= SliderX - 4.0f && Pos.x <= SliderX + SliderW + 4.0f && Pos.y >= m_Y + 4.0f && Pos.y <= m_Y + TITLE_H - 4.0f)
			return HIT_VOLUME;
		if(m_WebView.IsComposition())
		{
			GetOpacitySlider(&SliderX, &SliderW);
			if(Pos.x >= SliderX - 4.0f && Pos.x <= SliderX + SliderW + 4.0f && Pos.y >= m_Y + 4.0f && Pos.y <= m_Y + TITLE_H - 4.0f)
				return HIT_OPACITY;
		}
	}

	if(!m_Shaded && !m_Maximized)
	{
		const bool Left = Pos.x < m_X + BORDER;
		const bool Right = Pos.x > m_X + m_W - BORDER;
		const bool Top = Pos.y < m_Y + 5.0f;
		const bool Bottom = Pos.y > m_Y + m_H - BORDER;
		// Corners are easy to grab: a generous square around each of them.
		const bool NearLeft = Pos.x < m_X + CORNER_GRAB;
		const bool NearRight = Pos.x > m_X + m_W - CORNER_GRAB;
		const bool NearTop = Pos.y < m_Y + CORNER_GRAB * 0.6f;
		const bool NearBottom = Pos.y > m_Y + m_H - CORNER_GRAB;

		if(Left || Right || Top || Bottom)
		{
			if(Left || (NearLeft && (Top || Bottom)))
				*pEdges |= EDGE_LEFT;
			if(Right || (NearRight && (Top || Bottom)))
				*pEdges |= EDGE_RIGHT;
			if(Top || (NearTop && (Left || Right)))
				*pEdges |= EDGE_TOP;
			if(Bottom || (NearBottom && (Left || Right)))
				*pEdges |= EDGE_BOTTOM;
			return HIT_RESIZE;
		}
	}

	if(!Inside)
		return HIT_NONE;
	if(Pos.y <= m_Y + TITLE_H)
		return HIT_TITLE;
	return HIT_CONTENT;
}

void CBrowserWindow::SetVolumeFromMouse()
{
	float SliderX, SliderW;
	GetVolumeSlider(&SliderX, &SliderW);
	const float Fraction = std::clamp((m_Mouse.x - SliderX) / SliderW, 0.0f, 1.0f);
	g_Config.m_ClBrowserVolume = (int)std::lround(Fraction * 100.0f);
}

void CBrowserWindow::HandlePress()
{
	int Edges = 0;
	const int Hit = HitTest(m_Mouse, &Edges);
	if(Hit == HIT_NONE)
	{
		// A click in the game: back to aiming (this click is swallowed).
		SetCursorMode(false);
		return;
	}

	switch(Hit)
	{
	case HIT_CLOSE:
		Close();
		return;
	case HIT_MINIMIZE:
		ToggleShade();
		return;
	case HIT_MAXIMIZE:
		ToggleMaximize();
		return;
	case HIT_BACK:
		m_WebView.GoBack();
		return;
	case HIT_FORWARD:
		m_WebView.GoForward();
		return;
	case HIT_RELOAD:
		m_WebView.Reload();
		return;
	case HIT_HOME:
		Navigate(g_Config.m_ClBrowserUrl);
		return;
	case HIT_VOLUME:
		m_Drag = DRAG_VOLUME;
		SetVolumeFromMouse();
		return;
	case HIT_OPACITY:
		m_Drag = DRAG_OPACITY;
		SetOpacityFromMouse();
		return;
	case HIT_TITLE:
	case HIT_RESIZE:
		if(Hit == HIT_TITLE && m_Maximized)
			return;
		m_Drag = Hit == HIT_TITLE ? DRAG_MOVE : DRAG_RESIZE;
		m_ResizeEdges = Edges;
		m_DragStartMouse = m_Mouse;
		m_aDragStartRect[0] = m_X;
		m_aDragStartRect[1] = m_Y;
		m_aDragStartRect[2] = m_W;
		m_aDragStartRect[3] = m_H;
		return;
	default:
		return;
	}
}

void CBrowserWindow::ApplyCursor(int Hit, int Edges)
{
	if(m_Drag == DRAG_MOVE)
	{
		UseSystemCursor(SDL_SYSTEM_CURSOR_SIZEALL);
		return;
	}
	if(m_Drag == DRAG_RESIZE)
		Edges = m_ResizeEdges;
	if(Hit == HIT_CONTENT && m_Drag == DRAG_NONE)
	{
		m_WebView.ApplyContentCursor();
		return;
	} // the web page picks its own cursor (hand over links, text beam, ...)

	if(Hit == HIT_RESIZE || m_Drag == DRAG_RESIZE)
	{
		const bool Horizontal = (Edges & (EDGE_LEFT | EDGE_RIGHT)) != 0;
		const bool Vertical = (Edges & (EDGE_TOP | EDGE_BOTTOM)) != 0;
		if(Horizontal && Vertical)
		{
			const bool Diagonal = ((Edges & EDGE_LEFT) && (Edges & EDGE_TOP)) || ((Edges & EDGE_RIGHT) && (Edges & EDGE_BOTTOM));
			UseSystemCursor(Diagonal ? SDL_SYSTEM_CURSOR_SIZENWSE : SDL_SYSTEM_CURSOR_SIZENESW);
		}
		else
			UseSystemCursor(Horizontal ? SDL_SYSTEM_CURSOR_SIZEWE : SDL_SYSTEM_CURSOR_SIZENS);
		return;
	}
	if(Hit == HIT_NONE || Hit == HIT_TITLE)
		UseSystemCursor(SDL_SYSTEM_CURSOR_ARROW);
	else
		UseSystemCursor(SDL_SYSTEM_CURSOR_HAND);
}

bool CBrowserWindow::OnInput(const IInput::CEvent &Event)
{
	const bool Press = (Event.m_Flags & IInput::FLAG_PRESS) != 0;

	if((Event.m_Key == KEY_7 || Event.m_Key == KEY_6) && Press && (Event.m_Flags & IInput::FLAG_REPEAT) == 0)
	{
		const bool Ctrl = Input()->KeyIsPressed(KEY_LCTRL) || Input()->KeyIsPressed(KEY_RCTRL);
		const bool Shift = Input()->KeyIsPressed(KEY_LSHIFT) || Input()->KeyIsPressed(KEY_RSHIFT);
		if(Ctrl && Shift && !GameClient()->m_Chat.IsActive() && !GameClient()->m_GameConsole.IsActive())
		{
			HandleHotkey(Event.m_Key == KEY_7 ? '7' : '6');
			return true;
		}
	}

	if(!m_Open || m_Hidden || !m_CursorMode)
		return false;

	// Clicks on the window are acted on in OnRender (polled from the OS); here they are only
	// swallowed so the game does not shoot or hook while the normal cursor is active.
	if(Event.m_Key == KEY_MOUSE_1 || Event.m_Key == KEY_MOUSE_2)
		return true;

	// The wheel scrolls the page while the cursor is over it (instead of zooming the game).
	if(m_WebView.IsComposition() && m_Hover == HIT_CONTENT && Press && (Event.m_Key == KEY_MOUSE_WHEEL_UP || Event.m_Key == KEY_MOUSE_WHEEL_DOWN))
	{
		m_WheelNotches += Event.m_Key == KEY_MOUSE_WHEEL_UP ? 1 : -1;
		return true;
	}

	if(Event.m_Key == KEY_ESCAPE && Press)
	{
		SetCursorMode(false);
		return true;
	}
	return false;
}

void CBrowserWindow::OnRender()
{
	// Hotkeys pressed while the page had the keyboard focus.
	if(const int Hotkey = m_WebView.TakeHotkey())
		HandleHotkey(Hotkey);

	if(!m_Open || m_Hidden)
		return;

	// The game menu owns the mouse and the screen: the window waits until it is closed.
	if(GameClient()->m_Menus.IsActive())
	{
		m_CursorMode = false;
		m_Drag = DRAG_NONE;
		UpdateWebViewBounds();
		return;
	}

	Ui()->MapScreen();
	UpdateMouse();

	m_WebView.Ensure(g_Config.m_ClBrowserComposition != 0);
	if(m_WebView.Title()[0] != '\0')
		str_copy(m_aTitle, m_WebView.Title());
	if(m_WebView.HasFailed())
		str_copy(m_aStatus, m_WebView.Error());
	else if(!m_WebView.IsReady())
		str_copy(m_aStatus, "Loading browser...");
	else
		m_aStatus[0] = '\0';

	const bool Foreground = m_WebView.GameForeground();
	const bool Managed = ManagedElsewhere();
	const bool LauncherActive = GameClient()->m_BrowserLauncher.IsActive();

	// The left button is polled from the OS: presses over the window frame are handled here, and a
	// release over the web page (which never reaches the game) still ends a drag.
	const bool ButtonDown = m_WebView.LeftButtonDown();
	const bool Pressed = ButtonDown && !m_WasButtonDown;
	m_WasButtonDown = ButtonDown;
	if(!ButtonDown)
		m_Drag = DRAG_NONE;
	// The launcher panel (Ctrl+Shift+8) needs the captured mouse for itself.
	if(LauncherActive && m_CursorMode)
		SetCursorMode(false);
	if(Pressed && m_CursorMode && m_MouseValid && Foreground)
		HandlePress();
	if(!m_Open)
		return;

	if(m_Drag != DRAG_NONE && m_MouseValid)
	{
		const vec2 Delta = m_Mouse - m_DragStartMouse;
		if(m_Drag == DRAG_MOVE)
		{
			m_X = m_aDragStartRect[0] + Delta.x;
			m_Y = m_aDragStartRect[1] + Delta.y;
		}
		else if(m_Drag == DRAG_VOLUME)
		{
			SetVolumeFromMouse();
		}
		else if(m_Drag == DRAG_OPACITY)
		{
			SetOpacityFromMouse();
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
	m_Hover = (m_CursorMode && m_MouseValid && Foreground) ? HitTest(m_Mouse, &Edges) : HIT_NONE;

	if(m_CursorMode && Foreground && !Managed)
	{
		// Normal cursor: free mouse, the tee keeps its current aim.
		Input()->MouseModeAbsolute();
		SDL_ShowCursor(SDL_ENABLE);
		ApplyCursor(m_Hover, Edges);
	}

	m_WebView.SetVolume(g_Config.m_ClBrowserVolume);
	m_WebView.SetOpacity(g_Config.m_ClBrowserOpacity);

	// See-through mode: the page does not get the mouse by itself, the game forwards it.
	if(m_WebView.IsComposition())
	{
		int PxX = 0, PxY = 0;
		const bool InContent = m_CursorMode && Foreground && m_MouseValid && m_Drag == DRAG_NONE && m_Hover == HIT_CONTENT && m_WebView.CursorPx(&PxX, &PxY);
		m_WebView.CursorPx(&PxX, &PxY);
		m_WebView.ForwardMouse(InContent, PxX, PxY, m_CursorMode && Foreground ? m_WebView.MouseButtons() : 0, m_WheelNotches);
		m_WheelNotches = 0;
	}

	// Frame drawing.
	const float Chrome = 1.0f;
	const ColorRGBA Theme = ThemeColor();
	const float Height = m_Shaded ? TITLE_H : m_H;

	Graphics()->BlendNormal();

	const bool See = m_WebView.IsComposition() && m_WebView.IsReady() && !m_Shaded;
	const float Alpha = See ? std::clamp(g_Config.m_ClBrowserOpacity / 100.0f, 0.35f, 1.0f) : 1.0f;

	if(!See)
	{
		// Soft shadow, frame and title bar.
		CUIRect Shadow;
		Shadow.x = m_X - 3.0f;
		Shadow.y = m_Y - 1.0f;
		Shadow.w = m_W + 6.0f;
		Shadow.h = Height + 8.0f;
		Shadow.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.28f * Chrome), IGraphics::CORNER_ALL, 12.0f);

		CUIRect Frame;
		Frame.x = m_X;
		Frame.y = m_Y;
		Frame.w = m_W;
		Frame.h = Height;
		Frame.Draw(ColorRGBA(0.11f, 0.11f, 0.13f, 0.98f * Chrome), IGraphics::CORNER_ALL, 9.0f);
	}
	else
	{
		// The page is see-through: only the border pieces are drawn, the middle stays empty.
		const ColorRGBA FrameColor(0.11f, 0.11f, 0.13f, 0.98f * Alpha);
		CUIRect Piece;
		Piece.x = m_X;
		Piece.y = m_Y;
		Piece.w = m_W;
		Piece.h = TITLE_H;
		Piece.Draw(FrameColor, IGraphics::CORNER_T, 9.0f);
		Piece.y = m_Y + TITLE_H;
		Piece.w = BORDER;
		Piece.h = m_H - TITLE_H - BORDER;
		Piece.Draw(FrameColor, IGraphics::CORNER_NONE, 0.0f);
		Piece.x = m_X + m_W - BORDER;
		Piece.Draw(FrameColor, IGraphics::CORNER_NONE, 0.0f);
		Piece.x = m_X;
		Piece.y = m_Y + m_H - BORDER;
		Piece.w = m_W;
		Piece.h = BORDER;
		Piece.Draw(FrameColor, IGraphics::CORNER_B, 9.0f);
	}

	if(m_CursorMode)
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
		if(!See)
			Content.Draw(ColorRGBA(0.04f, 0.04f, 0.05f, 1.0f), IGraphics::CORNER_NONE, 0.0f);
		if(m_aStatus[0] != '\0')
		{
			const float TextW = TextRender()->TextWidth(11.0f, m_aStatus, -1, Content.w - 16.0f);
			TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.7f);
			TextRender()->Text(Content.x + (Content.w - TextW) * 0.5f, Content.y + Content.h * 0.5f - 6.0f, 11.0f, m_aStatus, Content.w - 16.0f);
		}

		// Resize grip in the bottom right corner, and a highlight of the edge that is about to be dragged.
		const float GripX = m_X + m_W - 4.0f;
		const float GripY = m_Y + m_H - 4.0f;
		for(int i = 0; i < 3; ++i)
		{
			CUIRect Dot;
			Dot.w = 2.0f;
			Dot.h = 2.0f;
			Dot.x = GripX - 3.0f * (i + 1) + 1.0f;
			Dot.y = GripY - 1.0f;
			Dot.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, 0.45f), IGraphics::CORNER_ALL, 1.0f);
			Dot.x = GripX - 1.0f;
			Dot.y = GripY - 3.0f * (i + 1) + 1.0f;
			Dot.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, 0.45f), IGraphics::CORNER_ALL, 1.0f);
		}
		const int ActiveEdges = m_Drag == DRAG_RESIZE ? m_ResizeEdges : (m_Hover == HIT_RESIZE ? Edges : 0);
		if(ActiveEdges != 0)
		{
			const ColorRGBA EdgeColor(Theme.r, Theme.g, Theme.b, 0.85f);
			CUIRect Line;
			if(ActiveEdges & EDGE_LEFT)
			{
				Line.x = m_X;
				Line.y = m_Y + 6.0f;
				Line.w = 2.5f;
				Line.h = m_H - 12.0f;
				Line.Draw(EdgeColor, IGraphics::CORNER_ALL, 1.2f);
			}
			if(ActiveEdges & EDGE_RIGHT)
			{
				Line.x = m_X + m_W - 2.5f;
				Line.y = m_Y + 6.0f;
				Line.w = 2.5f;
				Line.h = m_H - 12.0f;
				Line.Draw(EdgeColor, IGraphics::CORNER_ALL, 1.2f);
			}
			if(ActiveEdges & EDGE_TOP)
			{
				Line.x = m_X + 6.0f;
				Line.y = m_Y;
				Line.w = m_W - 12.0f;
				Line.h = 2.5f;
				Line.Draw(EdgeColor, IGraphics::CORNER_ALL, 1.2f);
			}
			if(ActiveEdges & EDGE_BOTTOM)
			{
				Line.x = m_X + 6.0f;
				Line.y = m_Y + m_H - 2.5f;
				Line.w = m_W - 12.0f;
				Line.h = 2.5f;
				Line.Draw(EdgeColor, IGraphics::CORNER_ALL, 1.2f);
			}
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
		const bool Dim = !m_CursorMode && !AnyLightHot;
		Graphics()->SetColor(ColorRGBA(aLights[i].r, aLights[i].g, aLights[i].b, (Dim ? 0.55f : 1.0f) * Chrome));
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

	// Volume slider: drag the knob, left is silent, right is full volume.
	float SliderX, SliderW;
	GetVolumeSlider(&SliderX, &SliderW);
	const float Fraction = std::clamp(g_Config.m_ClBrowserVolume / 100.0f, 0.0f, 1.0f);
	CUIRect Track;
	Track.x = SliderX;
	Track.y = CenterY - 1.5f;
	Track.w = SliderW;
	Track.h = 3.0f;
	Track.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, 0.18f), IGraphics::CORNER_ALL, 1.5f);
	Track.w = SliderW * Fraction;
	Track.Draw(ColorRGBA(Theme.r, Theme.g, Theme.b, 0.9f), IGraphics::CORNER_ALL, 1.5f);
	Graphics()->TextureClear();
	Graphics()->QuadsBegin();
	Graphics()->SetColor(ColorRGBA(1.0f, 1.0f, 1.0f, (m_Hover == HIT_VOLUME || m_Drag == DRAG_VOLUME) ? 1.0f : 0.8f));
	Graphics()->DrawCircle(SliderX + SliderW * Fraction, CenterY, 4.5f, 14);
	Graphics()->QuadsEnd();

	TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.55f);
	TextRender()->Text(SliderX - 20.0f, CenterY - 4.5f, 8.0f, "vol", -1.0f);

	if(m_WebView.IsComposition())
	{
		// Opacity slider: the page itself (video included) becomes see-through to the left.
		GetOpacitySlider(&SliderX, &SliderW);
		const float OpacityFraction = std::clamp((g_Config.m_ClBrowserOpacity - 30) / 70.0f, 0.0f, 1.0f);
		Track.x = SliderX;
		Track.w = SliderW;
		Track.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, 0.18f), IGraphics::CORNER_ALL, 1.5f);
		Track.w = SliderW * OpacityFraction;
		Track.Draw(ColorRGBA(Theme.r, Theme.g, Theme.b, 0.9f), IGraphics::CORNER_ALL, 1.5f);
		Graphics()->TextureClear();
		Graphics()->QuadsBegin();
		Graphics()->SetColor(ColorRGBA(1.0f, 1.0f, 1.0f, (m_Hover == HIT_OPACITY || m_Drag == DRAG_OPACITY) ? 1.0f : 0.8f));
		Graphics()->DrawCircle(SliderX + SliderW * OpacityFraction, CenterY, 4.5f, 14);
		Graphics()->QuadsEnd();
		TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.55f);
		TextRender()->Text(SliderX - 20.0f, CenterY - 4.5f, 8.0f, "opa", -1.0f);
	}

	// Page title in the middle of the title bar.
	const float TitleLeft = m_X + 70.0f;
	const float TitleRight = (m_WebView.IsComposition() ? SliderX : SliderX) - 26.0f;
	if(TitleRight > TitleLeft + 20.0f)
	{
		const char *pTitle = m_aTitle[0] != '\0' ? m_aTitle : "Browser";
		const float TitleW = TitleRight - TitleLeft;
		const float TextW = (std::min)(TextRender()->TextWidth(11.0f, pTitle, -1, -1.0f), TitleW);
		TextRender()->TextColor(1.0f, 1.0f, 1.0f, m_CursorMode ? 0.9f : 0.6f);
		TextRender()->Text(TitleLeft + (TitleW - TextW) * 0.5f, CenterY - 6.5f, 11.0f, pTitle, TitleW);
	}
	TextRender()->TextColor(1.0f, 1.0f, 1.0f, 1.0f);

	UpdateWebViewBounds();
}
