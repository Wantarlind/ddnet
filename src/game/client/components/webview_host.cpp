#include "webview_host.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#if defined(_WIN32) && defined(DDNET_HAS_WEBVIEW2)

#include <objbase.h>
#include <windows.h>
#include <wrl.h>

#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>

#include <string>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

struct CWebViewHost::SImpl
{
	HWND m_Parent = nullptr;
	ComPtr<ICoreWebView2Environment> m_Environment;
	ComPtr<ICoreWebView2Controller> m_Controller;
	ComPtr<ICoreWebView2> m_View;
	bool m_Creating = false;
	bool m_Ready = false;
	bool m_Failed = false;
	bool m_Shutdown = false;
	int m_Volume = -1;
	int m_VolumeTicks = 0;
	int m_Hotkey = 0;
	bool m_VisibleSet = true;
	std::wstring m_PendingUrl;
	char m_aTitle[128] = "";
	char m_aError[160] = "";
	RECT m_LastBounds = {0, 0, 0, 0};
};

namespace
{
void SetText(char *pBuffer, size_t Size, const char *pText)
{
	std::snprintf(pBuffer, Size, "%s", pText);
}

std::wstring Widen(const char *pText)
{
	const int Length = MultiByteToWideChar(CP_UTF8, 0, pText, -1, nullptr, 0);
	if(Length <= 1)
		return std::wstring();
	std::wstring Result(Length, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, pText, -1, &Result[0], Length);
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

bool CWebViewHost::Supported()
{
	return true;
}

void CWebViewHost::Ensure()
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
		SetText(pImpl->m_aError, sizeof(pImpl->m_aError), "Could not find the game window");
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

	// The game window is a GL/Vulkan window, which makes Chromium's occlusion tracking think the page is
	// hidden every second or so and pause the video. Turn that tracking (and background throttling) off.
	auto Options = Microsoft::WRL::Make<CoreWebView2EnvironmentOptions>();
	Options->put_AdditionalBrowserArguments(L"--disable-features=CalculateNativeWinOcclusion --disable-backgrounding-occluded-windows --disable-renderer-backgrounding --autoplay-policy=no-user-gesture-required");

	pImpl->m_Creating = true;
	const HRESULT Result = CreateCoreWebView2EnvironmentWithOptions(
		nullptr, UserDataFolder.empty() ? nullptr : UserDataFolder.c_str(), Options.Get(),
		Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
			[pImpl](HRESULT ErrorCode, ICoreWebView2Environment *pEnvironment) -> HRESULT {
				if(pImpl->m_Shutdown)
					return S_OK;
				if(FAILED(ErrorCode) || pEnvironment == nullptr)
				{
					pImpl->m_Creating = false;
					pImpl->m_Failed = true;
					SetText(pImpl->m_aError, sizeof(pImpl->m_aError), "WebView2 runtime not found (install Microsoft Edge WebView2)");
					return S_OK;
				}
				pImpl->m_Environment = pEnvironment;
				pEnvironment->CreateCoreWebView2Controller(
					pImpl->m_Parent,
					Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
						[pImpl](HRESULT ControllerResult, ICoreWebView2Controller *pController) -> HRESULT {
							pImpl->m_Creating = false;
							if(pImpl->m_Shutdown)
								return S_OK;
							if(FAILED(ControllerResult) || pController == nullptr)
							{
								pImpl->m_Failed = true;
								SetText(pImpl->m_aError, sizeof(pImpl->m_aError), "Could not create the browser view");
								return S_OK;
							}
							pImpl->m_Controller = pController;
							pController->get_CoreWebView2(&pImpl->m_View);
							if(pImpl->m_View == nullptr)
							{
								pImpl->m_Failed = true;
								SetText(pImpl->m_aError, sizeof(pImpl->m_aError), "Browser view is unavailable");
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
							// Ctrl+Shift+6/7 must also work while the page has the keyboard focus.
							pController->add_AcceleratorKeyPressed(
								Callback<ICoreWebView2AcceleratorKeyPressedEventHandler>(
									[pImpl](ICoreWebView2Controller *, ICoreWebView2AcceleratorKeyPressedEventArgs *pArgs) -> HRESULT {
										COREWEBVIEW2_KEY_EVENT_KIND Kind;
										UINT VirtualKey = 0;
										pArgs->get_KeyEventKind(&Kind);
										pArgs->get_VirtualKey(&VirtualKey);
										const bool Down = Kind == COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN || Kind == COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN;
										if(Down && (VirtualKey == '6' || VirtualKey == '7') && (GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
										{
											pImpl->m_Hotkey = (int)VirtualKey;
											pArgs->put_Handled(TRUE);
										}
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
		SetText(pImpl->m_aError, sizeof(pImpl->m_aError), "WebView2 runtime not found (install Microsoft Edge WebView2)");
	}
}

bool CWebViewHost::IsReady() const { return m_pImpl != nullptr && m_pImpl->m_Ready && m_pImpl->m_View; }
bool CWebViewHost::HasFailed() const { return m_pImpl != nullptr && m_pImpl->m_Failed; }
const char *CWebViewHost::Error() const { return m_pImpl != nullptr ? m_pImpl->m_aError : ""; }
const char *CWebViewHost::Title() const { return m_pImpl != nullptr ? m_pImpl->m_aTitle : ""; }

void CWebViewHost::Navigate(const char *pUtf8Url)
{
	if(m_pImpl == nullptr || pUtf8Url == nullptr)
		return;
	const std::wstring Url = Widen(pUtf8Url);
	if(IsReady())
		m_pImpl->m_View->Navigate(Url.c_str());
	else
		m_pImpl->m_PendingUrl = Url;
}

void CWebViewHost::GoBack()
{
	if(IsReady())
		m_pImpl->m_View->GoBack();
}

void CWebViewHost::GoForward()
{
	if(IsReady())
		m_pImpl->m_View->GoForward();
}

void CWebViewHost::Reload()
{
	if(IsReady())
		m_pImpl->m_View->Reload();
}

void CWebViewHost::Update(float X, float Y, float W, float H, float UiW, float UiH, bool Visible)
{
	SImpl *pImpl = m_pImpl;
	if(pImpl == nullptr || !pImpl->m_Ready || !pImpl->m_Controller || pImpl->m_Parent == nullptr)
		return;

	RECT Client;
	GetClientRect(pImpl->m_Parent, &Client);
	if(Client.right <= 0 || Client.bottom <= 0 || UiW <= 0.0f || UiH <= 0.0f)
		return;

	RECT Bounds;
	const float ScaleX = (float)Client.right / UiW;
	const float ScaleY = (float)Client.bottom / UiH;
	Bounds.left = (LONG)(X * ScaleX + 0.5f);
	Bounds.top = (LONG)(Y * ScaleY + 0.5f);
	Bounds.right = (LONG)((X + W) * ScaleX + 0.5f);
	Bounds.bottom = (LONG)((Y + H) * ScaleY + 0.5f);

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

bool CWebViewHost::CursorUi(float UiW, float UiH, float *pX, float *pY) const
{
	if(m_pImpl == nullptr || m_pImpl->m_Parent == nullptr)
		return false;
	POINT Point;
	RECT Client;
	if(!GetCursorPos(&Point) || !ScreenToClient(m_pImpl->m_Parent, &Point) || !GetClientRect(m_pImpl->m_Parent, &Client) || Client.right <= 0 || Client.bottom <= 0)
		return false;
	*pX = (float)Point.x * UiW / (float)Client.right;
	*pY = (float)Point.y * UiH / (float)Client.bottom;
	return true;
}

bool CWebViewHost::LeftButtonDown() const
{
	// Only count the button while the game window is the active one.
	DWORD ProcessId = 0;
	GetWindowThreadProcessId(GetForegroundWindow(), &ProcessId);
	if(ProcessId != GetCurrentProcessId())
		return false;
	return (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
}

void CWebViewHost::FocusGame()
{
	if(m_pImpl != nullptr && m_pImpl->m_Parent != nullptr)
		SetFocus(m_pImpl->m_Parent);
}

bool CWebViewHost::CursorPx(int *pX, int *pY) const
{
	if(m_pImpl == nullptr || m_pImpl->m_Parent == nullptr)
		return false;
	POINT Point;
	if(!GetCursorPos(&Point) || !ScreenToClient(m_pImpl->m_Parent, &Point))
		return false;
	*pX = Point.x;
	*pY = Point.y;
	return true;
}

void CWebViewHost::WarpCursorPx(int X, int Y)
{
	if(m_pImpl == nullptr || m_pImpl->m_Parent == nullptr)
		return;
	POINT Point = {X, Y};
	if(ClientToScreen(m_pImpl->m_Parent, &Point))
		SetCursorPos(Point.x, Point.y);
}

bool CWebViewHost::ClientSize(int *pW, int *pH) const
{
	RECT Client;
	if(m_pImpl == nullptr || m_pImpl->m_Parent == nullptr || !GetClientRect(m_pImpl->m_Parent, &Client) || Client.right <= 0 || Client.bottom <= 0)
		return false;
	*pW = Client.right;
	*pH = Client.bottom;
	return true;
}

bool CWebViewHost::GameForeground() const
{
	DWORD ProcessId = 0;
	GetWindowThreadProcessId(GetForegroundWindow(), &ProcessId);
	return ProcessId == GetCurrentProcessId();
}

void CWebViewHost::SetVolume(int Percent)
{
	SImpl *pImpl = m_pImpl;
	if(pImpl == nullptr || !pImpl->m_Ready || !pImpl->m_View)
		return;
	if(Percent < 0)
		Percent = 0;
	if(Percent > 100)
		Percent = 100;
	const bool Refresh = ++pImpl->m_VolumeTicks >= 90;
	if(Percent == pImpl->m_Volume && !Refresh)
		return;
	pImpl->m_Volume = Percent;
	pImpl->m_VolumeTicks = 0;
	const std::wstring Script = L"(function(p){document.querySelectorAll('video,audio').forEach(function(e){try{e.volume=p/100;}catch(x){}});})(" + std::to_wstring(Percent) + L")";
	pImpl->m_View->ExecuteScript(Script.c_str(), nullptr);
}

int CWebViewHost::TakeHotkey()
{
	if(m_pImpl == nullptr)
		return 0;
	const int Hotkey = m_pImpl->m_Hotkey;
	m_pImpl->m_Hotkey = 0;
	return Hotkey;
}

void CWebViewHost::Shutdown()
{
	if(m_pImpl == nullptr)
		return;
	m_pImpl->m_Shutdown = true;
	if(m_pImpl->m_Controller)
		m_pImpl->m_Controller->Close();
	m_pImpl->m_View.Reset();
	m_pImpl->m_Controller.Reset();
	m_pImpl->m_Environment.Reset();
	delete m_pImpl;
	m_pImpl = nullptr;
}

#else // no WebView2: everything is a no-op

struct CWebViewHost::SImpl
{
};

bool CWebViewHost::Supported() { return false; }
void CWebViewHost::Ensure() {}
bool CWebViewHost::IsReady() const { return false; }
bool CWebViewHost::HasFailed() const { return true; }
const char *CWebViewHost::Error() const { return "Embedded browser needs a Windows build with WebView2"; }
const char *CWebViewHost::Title() const { return ""; }
void CWebViewHost::Navigate(const char *) {}
void CWebViewHost::GoBack() {}
void CWebViewHost::GoForward() {}
void CWebViewHost::Reload() {}
void CWebViewHost::Update(float, float, float, float, float, float, bool) {}
bool CWebViewHost::CursorUi(float, float, float *, float *) const { return false; }
bool CWebViewHost::LeftButtonDown() const { return false; }
void CWebViewHost::FocusGame() {}
bool CWebViewHost::CursorPx(int *, int *) const { return false; }
void CWebViewHost::WarpCursorPx(int, int) {}
bool CWebViewHost::ClientSize(int *, int *) const { return false; }
bool CWebViewHost::GameForeground() const { return false; }
void CWebViewHost::SetVolume(int) {}
int CWebViewHost::TakeHotkey() { return 0; }
void CWebViewHost::Shutdown() {}

#endif
