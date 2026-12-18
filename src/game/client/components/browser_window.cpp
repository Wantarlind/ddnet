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
#include <cstdlib>

namespace
{
constexpr float BORDER = 8.0f;
constexpr float TITLE_H = 28.0f;
constexpr float MIN_W = 260.0f;
constexpr float MIN_H = 150.0f;
constexpr float LIGHT_R = 6.0f;

ColorRGBA ThemeColor()
{
	return color_cast<ColorRGBA>(ColorHSLA(g_Config.m_UiColor, true));
}
} // namespace

void CBrowserWindow::Navigate(const char *pUrl)
{
	if(CBrowserLauncher::IsSafeUrl(pUrl))
		m_WebView.Navigate(pUrl);
}

void CBrowserWindow::UpdateMouse()
{
	const CUIRect *pScreen = Ui()->Screen();
	m_MouseValid = m_WebView.CursorUi(pScreen->w, pScreen->h, &m_Mouse.x, &m_Mouse.y);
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
		m_WebView.FocusGame();
		RestoreCursor();
	}
}

void CBrowserWindow::OnShutdown()
{
	m_WebView.Shutdown();
}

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
	if(!CWebViewHost::Supported())
	{
		log_error("browser", "The embedded browser window is only available in Windows builds with WebView2. Use the `firefox` command instead.");
		return;
	}
	m_Open = true;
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
	SetInteractive(true);
}

void CBrowserWindow::Close()
{
	if(!m_Open)
		return;
	m_Open = false;
	SetInteractive(false);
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
		if(Pos.y < m_Y + 4.0f)
			*pEdges |= EDGE_TOP;
		if(*pEdges != 0)
			return HIT_RESIZE;
	}

	if(Pos.y <= m_Y + TITLE_H)
		return HIT_TITLE;
	return HIT_CONTENT;
}

void CBrowserWindow::HandlePress()
{
	UpdateMouse();
	int Edges = 0;
	const int Hit = m_MouseValid ? HitTest(m_Mouse, &Edges) : HIT_NONE;
	if(Hit == HIT_NONE)
	{
		// A click anywhere else hands the mouse back to the game.
		if(m_Interactive)
			SetInteractive(false);
		return;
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
		m_WebView.GoBack();
		break;
	case HIT_FORWARD:
		m_WebView.GoForward();
		break;
	case HIT_RELOAD:
		m_WebView.Reload();
		break;
	case HIT_HOME:
		Navigate(g_Config.m_ClBrowserUrl);
		break;
	case HIT_TITLE:
	case HIT_RESIZE:
		if(Hit == HIT_TITLE && m_Maximized)
			break;
		m_Drag = Hit == HIT_TITLE ? DRAG_MOVE : DRAG_RESIZE;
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
}

namespace
{
SDL_Cursor *g_apCursors[SDL_NUM_SYSTEM_CURSORS] = {};

void UseSystemCursor(SDL_SystemCursor Id)
{
	if(g_apCursors[Id] == nullptr)
		g_apCursors[Id] = SDL_CreateSystemCursor(Id);
	if(g_apCursors[Id] != nullptr)
		SDL_SetCursor(g_apCursors[Id]);
}
} // namespace

void CBrowserWindow::ApplyCursor(int Hit, int Edges)
{
	if(!m_Interactive)
		return;
	SDL_ShowCursor(SDL_ENABLE);
	if(Hit == HIT_CONTENT)
		return; // the web page picks its own cursor (hand over links, text beam, ...)

	if(m_Drag == DRAG_MOVE)
	{
		UseSystemCursor(SDL_SYSTEM_CURSOR_SIZEALL);
		return;
	}
	if(m_Drag == DRAG_RESIZE)
		Edges = m_ResizeEdges;

	const bool Horizontal = (Edges & (EDGE_LEFT | EDGE_RIGHT)) != 0;
	const bool Vertical = (Edges & (EDGE_TOP | EDGE_BOTTOM)) != 0;
	if(Hit == HIT_RESIZE || m_Drag == DRAG_RESIZE)
	{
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

void CBrowserWindow::RestoreCursor()
{
	SDL_SetCursor(SDL_GetDefaultCursor());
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

	// Clicks are acted on in OnRender (polled from the OS), here they are only swallowed so the game
	// does not shoot or hook while the mouse belongs to the browser window.
	if(Event.m_Key == KEY_MOUSE_1 || Event.m_Key == KEY_MOUSE_2)
	{
		const bool MouseFree = m_Interactive || GameClient()->m_Menus.IsActive() || GameClient()->m_GameConsole.IsActive();
		if(!MouseFree)
			return false;
		if(m_Interactive)
			return true;
		UpdateMouse();
		int Edges = 0;
		return m_MouseValid && HitTest(m_Mouse, &Edges) != HIT_NONE;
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
	UpdateMouse();

	m_WebView.Ensure();
	if(m_WebView.Title()[0] != '\0')
		str_copy(m_aTitle, m_WebView.Title());
	if(m_WebView.HasFailed())
		str_copy(m_aStatus, m_WebView.Error());
	else if(!m_WebView.IsReady())
		str_copy(m_aStatus, "Loading browser...");
	else
		m_aStatus[0] = '\0';

	// The left button is polled from the OS: presses over the window frame are handled here, and a
	// release over the web page (which never reaches the game) still ends a drag.
	const bool ButtonDown = m_WebView.LeftButtonDown();
	const bool Pressed = ButtonDown && !m_WasButtonDown;
	m_WasButtonDown = ButtonDown;
	if(!ButtonDown)
		m_Drag = DRAG_NONE;
	const bool MouseFree = m_Interactive || GameClient()->m_Menus.IsActive() || GameClient()->m_GameConsole.IsActive();
	if(Pressed && MouseFree && m_MouseValid)
		HandlePress();
	if(!m_Open)
		return;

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
	if(m_Interactive && m_MouseValid)
		ApplyCursor(m_Hover, Edges);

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

	UpdateWebViewBounds();
}

void CBrowserWindow::UpdateWebViewBounds()
{
	const CUIRect *pScreen = Ui()->Screen();
	m_WebView.Update(m_X + BORDER, m_Y + TITLE_H, m_W - 2.0f * BORDER, m_H - TITLE_H - BORDER, pScreen->w, pScreen->h, m_Open && !m_Shaded);
}
