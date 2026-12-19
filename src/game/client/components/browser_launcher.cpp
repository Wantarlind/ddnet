#include "browser_launcher.h"

#include <base/log.h>
#include <base/os.h>
#include <base/process.h>
#include <base/str.h>
#include <base/time.h>

#include <engine/client/keyboard.h>
#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <game/client/gameclient.h>
#include <game/client/ui.h>

#include <algorithm>
#include <cmath>

namespace
{
constexpr float PANEL_W = 380.0f;
constexpr float PANEL_H = 354.0f;

const char *LinkUrl(int Action)
{
	switch(Action)
	{
	case CBrowserLauncher::ACTION_LINK_GOOGLE:
		return "https://www.google.com";
	case CBrowserLauncher::ACTION_LINK_YOUTUBE:
		return "https://www.youtube.com";
	case CBrowserLauncher::ACTION_LINK_GITHUB:
		return "https://github.com";
	case CBrowserLauncher::ACTION_LINK_DDNET:
		return "https://ddnet.org";
	default:
		return nullptr;
	}
}

ColorRGBA ThemeColor()
{
	return color_cast<ColorRGBA>(ColorHSLA(g_Config.m_UiColor, true));
}
} // namespace

bool CBrowserLauncher::IsSafeUrl(const char *pUrl)
{
	if(pUrl == nullptr)
		return false;
	if(!str_startswith(pUrl, "https://") && !str_startswith(pUrl, "http://"))
		return false;
	const int Length = str_length(pUrl);
	if(Length < 10 || Length > 250)
		return false;
	for(int i = 0; i < Length; ++i)
	{
		const unsigned char c = (unsigned char)pUrl[i];
		if(c <= 0x20 || c == 0x7f || c == '"' || c == '\'' || c == '`' || c == '\\')
			return false;
	}
	return true;
}

void CBrowserLauncher::OnConsoleInit()
{
	Console()->Register("firefox", "?r[url]", CFGFLAG_CLIENT, ConFirefox, this, "Open Firefox (optionally with an http/https url, default is cl_launcher_url)");
	Console()->Register("toggle_launcher", "", CFGFLAG_CLIENT, ConToggleLauncher, this, "Show or hide the in-game quick launcher panel");
}

void CBrowserLauncher::ConFirefox(IConsole::IResult *pResult, void *pUserData)
{
	CBrowserLauncher *pSelf = (CBrowserLauncher *)pUserData;
	const char *pUrl = pResult->NumArguments() > 0 ? pResult->GetString(0) : g_Config.m_ClLauncherUrl;
	if(!pSelf->LaunchFirefox(pUrl, false))
		pSelf->OpenDefaultBrowser(pUrl);
}

void CBrowserLauncher::ConToggleLauncher(IConsole::IResult *pResult, void *pUserData)
{
	CBrowserLauncher *pSelf = (CBrowserLauncher *)pUserData;
	pSelf->m_Active = !pSelf->m_Active;
	if(pSelf->m_Active)
	{
		const CUIRect *pScreen = pSelf->Ui()->Screen();
		pSelf->m_Mouse = vec2(pScreen->w * 0.5f, pScreen->h * 0.5f);
	}
}

void CBrowserLauncher::OnReset()
{
	m_Hover = ACTION_NONE;
}

void CBrowserLauncher::OnRelease()
{
	m_Hover = ACTION_NONE;
}

void CBrowserLauncher::SetStatus(const char *pText)
{
	str_copy(m_aStatus, pText);
	m_StatusTime = time_get();
}

bool CBrowserLauncher::LaunchFirefox(const char *pUrl, bool Private)
{
	if(!IsSafeUrl(pUrl))
	{
		SetStatus("Link rejected: only http:// and https:// links are allowed");
		log_error("launcher", "refusing to open unsafe url");
		return false;
	}

#if defined(CONF_FAMILY_WINDOWS)
	// ShellExecute resolves firefox.exe through the "App Paths" registry entry of the Firefox installer.
	const char *pExecutable = "firefox.exe";
#else
	const char *pExecutable = "firefox";
#endif
	const char *apArguments[2];
	size_t NumArguments = 0;
	apArguments[NumArguments++] = Private ? "-private-window" : "-new-tab";
	apArguments[NumArguments++] = pUrl;

	const PROCESS Process = process_execute(pExecutable, EShellExecuteWindowState::FOREGROUND, apArguments, NumArguments);
	if(Process == INVALID_PROCESS)
	{
		SetStatus("Firefox was not found, opening the default browser instead");
		log_warn("launcher", "could not start firefox");
		return false;
	}

	SetStatus(Private ? "Firefox (private window) started" : "Firefox started");
	return true;
}

void CBrowserLauncher::OpenDefaultBrowser(const char *pUrl)
{
	if(!IsSafeUrl(pUrl))
		return;
	if(os_open_link(pUrl))
	{
		SetStatus("Opened in the default browser");
	}
	else
	{
		SetStatus("Could not open any browser");
		log_error("launcher", "could not open the default browser");
	}
}

void CBrowserLauncher::RunAction(int Action)
{
	switch(Action)
	{
	case ACTION_FIREFOX:
		if(!LaunchFirefox(g_Config.m_ClLauncherUrl, false))
			OpenDefaultBrowser(g_Config.m_ClLauncherUrl);
		break;
	case ACTION_FIREFOX_PRIVATE:
		if(!LaunchFirefox(g_Config.m_ClLauncherUrl, true))
			OpenDefaultBrowser(g_Config.m_ClLauncherUrl);
		break;
	case ACTION_DEFAULT_BROWSER:
		OpenDefaultBrowser(g_Config.m_ClLauncherUrl);
		break;
	case ACTION_MINI_BROWSER:
		m_Active = false;
		GameClient()->m_BrowserWindow.Open(nullptr);
		break;
	case ACTION_LINK_GOOGLE:
	case ACTION_LINK_YOUTUBE:
	case ACTION_LINK_GITHUB:
	case ACTION_LINK_DDNET:
		if(!LaunchFirefox(LinkUrl(Action), false))
			OpenDefaultBrowser(LinkUrl(Action));
		break;
	case ACTION_TOGGLE_VIGNETTE:
		g_Config.m_ClVfxVignette ^= 1;
		break;
	case ACTION_TOGGLE_SPEEDLINES:
		g_Config.m_ClVfxSpeedLines ^= 1;
		break;
	case ACTION_TOGGLE_MOTES:
		g_Config.m_ClVfxMotes ^= 1;
		break;
	case ACTION_CLOSE:
		m_Active = false;
		break;
	default:
		break;
	}
}

void CBrowserLauncher::LayoutButtons(std::vector<SButton> &vButtons) const
{
	const CUIRect *pScreen = Ui()->Screen();
	const float PanelX = (pScreen->w - PANEL_W) * 0.5f;
	const float PanelY = (pScreen->h - PANEL_H) * 0.5f;
	const float InnerX = PanelX + 20.0f;
	const float InnerW = PANEL_W - 40.0f;

	vButtons.clear();
	vButtons.push_back({PanelX + PANEL_W - 30.0f, PanelY + 8.0f, 22.0f, 22.0f, ACTION_CLOSE, "x"});

	vButtons.push_back({InnerX, PanelY + 48.0f, InnerW, 30.0f, ACTION_FIREFOX, "Open Firefox"});
	vButtons.push_back({InnerX, PanelY + 84.0f, InnerW, 30.0f, ACTION_FIREFOX_PRIVATE, "Firefox - private window"});
	vButtons.push_back({InnerX, PanelY + 120.0f, InnerW, 30.0f, ACTION_DEFAULT_BROWSER, "Default browser"});
	vButtons.push_back({InnerX, PanelY + 156.0f, InnerW, 30.0f, ACTION_MINI_BROWSER, "Mini browser window (in game)"});

	const float QuickW = (InnerW - 3.0f * 6.0f) / 4.0f;
	const int aQuick[4] = {ACTION_LINK_GOOGLE, ACTION_LINK_YOUTUBE, ACTION_LINK_GITHUB, ACTION_LINK_DDNET};
	const char *apQuick[4] = {"Google", "YouTube", "GitHub", "DDNet"};
	for(int i = 0; i < 4; ++i)
		vButtons.push_back({InnerX + i * (QuickW + 6.0f), PanelY + 212.0f, QuickW, 26.0f, aQuick[i], apQuick[i]});

	const float ToggleW = (InnerW - 2.0f * 6.0f) / 3.0f;
	const int aToggle[3] = {ACTION_TOGGLE_VIGNETTE, ACTION_TOGGLE_SPEEDLINES, ACTION_TOGGLE_MOTES};
	for(int i = 0; i < 3; ++i)
		vButtons.push_back({InnerX + i * (ToggleW + 6.0f), PanelY + 266.0f, ToggleW, 26.0f, aToggle[i], nullptr});
}

int CBrowserLauncher::HitTest(const std::vector<SButton> &vButtons) const
{
	for(const SButton &Button : vButtons)
	{
		if(m_Mouse.x >= Button.m_X && m_Mouse.x <= Button.m_X + Button.m_W && m_Mouse.y >= Button.m_Y && m_Mouse.y <= Button.m_Y + Button.m_H)
			return Button.m_Action;
	}
	return ACTION_NONE;
}

bool CBrowserLauncher::OnInput(const IInput::CEvent &Event)
{
	const bool Press = (Event.m_Flags & IInput::FLAG_PRESS) != 0;
	const bool Release = (Event.m_Flags & IInput::FLAG_RELEASE) != 0;

	if(Event.m_Key == KEY_8 && Press && (Event.m_Flags & IInput::FLAG_REPEAT) == 0)
	{
		const bool Ctrl = Input()->KeyIsPressed(KEY_LCTRL) || Input()->KeyIsPressed(KEY_RCTRL);
		const bool Shift = Input()->KeyIsPressed(KEY_LSHIFT) || Input()->KeyIsPressed(KEY_RSHIFT);
		if(Ctrl && Shift && !GameClient()->m_Chat.IsActive() && !GameClient()->m_GameConsole.IsActive())
		{
			m_Active = !m_Active;
			if(m_Active)
			{
				const CUIRect *pScreen = Ui()->Screen();
				m_Mouse = vec2(pScreen->w * 0.5f, pScreen->h * 0.5f);
			}
			return true;
		}
	}

	if(!m_Active)
		return false;

	if(Event.m_Key == KEY_ESCAPE && Press)
	{
		m_Active = false;
		return true;
	}

	// Only the mouse buttons are captured, so movement keys keep working while the panel is open.
	if(Event.m_Key == KEY_MOUSE_1 || Event.m_Key == KEY_MOUSE_2)
	{
		if(Event.m_Key == KEY_MOUSE_1 && Press)
		{
			std::vector<SButton> vButtons;
			LayoutButtons(vButtons);
			const int Action = HitTest(vButtons);
			if(Action != ACTION_NONE)
				RunAction(Action);
		}
		return Press || Release;
	}

	return false;
}

bool CBrowserLauncher::OnCursorMove(float x, float y, IInput::ECursorType CursorType)
{
	if(!m_Active)
		return false;

	Ui()->ConvertMouseMove(&x, &y, CursorType);
	const CUIRect *pScreen = Ui()->Screen();
	m_Mouse.x = std::clamp(m_Mouse.x + x, 0.0f, pScreen->w);
	m_Mouse.y = std::clamp(m_Mouse.y + y, 0.0f, pScreen->h);
	return true;
}

void CBrowserLauncher::OnRender()
{
	if(!m_Active)
		return;

	Ui()->MapScreen();
	const CUIRect *pScreen = Ui()->Screen();
	const float PanelX = (pScreen->w - PANEL_W) * 0.5f;
	const float PanelY = (pScreen->h - PANEL_H) * 0.5f;
	const ColorRGBA Theme = ThemeColor();

	std::vector<SButton> vButtons;
	LayoutButtons(vButtons);
	m_Hover = HitTest(vButtons);

	// Dim the game behind the panel.
	CUIRect Full;
	Full.x = 0.0f;
	Full.y = 0.0f;
	Full.w = pScreen->w;
	Full.h = pScreen->h;
	Graphics()->BlendNormal();
	Full.Draw(ColorRGBA(0.0f, 0.0f, 0.03f, 0.55f), IGraphics::CORNER_NONE, 0.0f);

	// Panel with a glowing theme-colored border.
	CUIRect Panel;
	Panel.x = PanelX;
	Panel.y = PanelY;
	Panel.w = PANEL_W;
	Panel.h = PANEL_H;
	CUIRect Border = Panel;
	Border.x -= 2.0f;
	Border.y -= 2.0f;
	Border.w += 4.0f;
	Border.h += 4.0f;
	Border.Draw(ColorRGBA(Theme.r, Theme.g, Theme.b, 0.85f), IGraphics::CORNER_ALL, 12.0f);
	Panel.Draw(ColorRGBA(0.035f, 0.045f, 0.09f, 0.97f), IGraphics::CORNER_ALL, 10.0f);

	TextRender()->TextColor(1.0f, 1.0f, 1.0f, 1.0f);
	TextRender()->Text(PanelX + 20.0f, PanelY + 14.0f, 18.0f, "Quick Launcher", -1.0f);
	TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.55f);
	TextRender()->Text(PanelX + 20.0f, PanelY + 196.0f, 10.0f, "Quick links (opened in Firefox)", -1.0f);
	TextRender()->Text(PanelX + 20.0f, PanelY + 250.0f, 10.0f, "Visual effects", -1.0f);

	for(const SButton &Button : vButtons)
	{
		char aLabel[64];
		bool On = false;
		bool Toggle = true;
		switch(Button.m_Action)
		{
		case ACTION_TOGGLE_VIGNETTE:
			On = g_Config.m_ClVfxVignette != 0;
			str_format(aLabel, sizeof(aLabel), "Glow %s", On ? "on" : "off");
			break;
		case ACTION_TOGGLE_SPEEDLINES:
			On = g_Config.m_ClVfxSpeedLines != 0;
			str_format(aLabel, sizeof(aLabel), "Speed %s", On ? "on" : "off");
			break;
		case ACTION_TOGGLE_MOTES:
			On = g_Config.m_ClVfxMotes != 0;
			str_format(aLabel, sizeof(aLabel), "Motes %s", On ? "on" : "off");
			break;
		default:
			Toggle = false;
			str_copy(aLabel, Button.m_pLabel);
			break;
		}

		const bool Hot = Button.m_Action == m_Hover;
		ColorRGBA Fill(1.0f, 1.0f, 1.0f, 0.09f);
		if(Toggle && On)
			Fill = ColorRGBA(Theme.r, Theme.g, Theme.b, 0.40f);
		if(Hot)
			Fill = ColorRGBA(Theme.r, Theme.g, Theme.b, Toggle && On ? 0.70f : 0.55f);

		CUIRect Rect;
		Rect.x = Button.m_X;
		Rect.y = Button.m_Y;
		Rect.w = Button.m_W;
		Rect.h = Button.m_H;
		Rect.Draw(Fill, IGraphics::CORNER_ALL, 6.0f);

		const float FontSize = Button.m_H >= 30.0f ? 14.0f : 11.0f;
		const float TextW = TextRender()->TextWidth(FontSize, aLabel, -1, -1.0f);
		TextRender()->TextColor(1.0f, 1.0f, 1.0f, 1.0f);
		TextRender()->Text(Button.m_X + (Button.m_W - TextW) * 0.5f, Button.m_Y + (Button.m_H - FontSize) * 0.5f - 1.0f, FontSize, aLabel, -1.0f);
	}

	// Status line: fades out a few seconds after the last action.
	const float StatusAge = (float)(time_get() - m_StatusTime) / (float)time_freq();
	if(m_aStatus[0] != '\0' && StatusAge < 5.0f)
	{
		const float Alpha = StatusAge < 3.5f ? 1.0f : (5.0f - StatusAge) / 1.5f;
		TextRender()->TextColor(Theme.r * 0.5f + 0.5f, Theme.g * 0.5f + 0.5f, Theme.b * 0.5f + 0.5f, Alpha);
		TextRender()->Text(PanelX + 20.0f, PanelY + 308.0f, 11.0f, m_aStatus, PANEL_W - 40.0f);
	}
	TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.45f);
	TextRender()->Text(PanelX + 20.0f, PanelY + 332.0f, 9.0f, "Ctrl+Shift+8 / Esc closes  |  Ctrl+Shift+7 mini browser", PANEL_W - 40.0f);
	TextRender()->TextColor(1.0f, 1.0f, 1.0f, 1.0f);

	// Own cursor, since the game cursor is not drawn while a component captures the mouse.
	Graphics()->TextureClear();
	Graphics()->QuadsBegin();
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 0.95f);
	Graphics()->DrawCircle(m_Mouse.x, m_Mouse.y, 5.0f, 16);
	Graphics()->SetColor(Theme.r, Theme.g, Theme.b, 1.0f);
	Graphics()->DrawCircle(m_Mouse.x, m_Mouse.y, 2.6f, 12);
	Graphics()->QuadsEnd();
}
