#include "webview_host.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#if defined(_WIN32) && defined(DDNET_HAS_WEBVIEW2)

// The DirectComposition desktop device interfaces need the Windows 10 headers.
#ifdef _WIN32_WINNT
#undef _WIN32_WINNT
#endif
#define _WIN32_WINNT 0x0A00
#ifdef NTDDI_VERSION
#undef NTDDI_VERSION
#endif
#define NTDDI_VERSION 0x0A000000
#ifdef WINVER
#undef WINVER
#endif
#define WINVER 0x0A00

#include <d3d11.h>
#include <dcomp.h>
#include <dxgi.h>
#include <objbase.h>
#include <windows.h>
#include <wrl.h>

#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>

#include <string>

#pragma comment(lib, "dcomp.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

struct CWebViewHost::SImpl
{
	HWND m_Parent = nullptr;
	ComPtr<ICoreWebView2Environment> m_Environment;
	ComPtr<ICoreWebView2Controller> m_Controller;
	ComPtr<ICoreWebView2CompositionController> m_CompController;
	ComPtr<ICoreWebView2> m_View;
	bool m_Creating = false;
	bool m_Ready = false;
	bool m_Failed = false;
	bool m_Shutdown = false;
	bool m_VisibleSet = true;
	std::wstring m_PendingUrl;
	char m_aTitle[128] = "";
	char m_aError[160] = "";
	RECT m_LastBounds = {0, 0, 0, 0};
	int m_Volume = -1;
	int m_VolumeTicks = 0;
	int m_Hotkey = 0;

	// DirectComposition (see-through page)
	bool m_Composition = false;
	ComPtr<ID3D11Device> m_D3D;
	ComPtr<IDCompositionDesktopDevice> m_DComp;
	ComPtr<IDCompositionTarget> m_Target;
	ComPtr<IDCompositionVisual2> m_RootVisual;
	ComPtr<IDCompositionVisual2> m_WebVisual;
	ComPtr<IDCompositionVisual3> m_WebVisual3;
	HCURSOR m_Cursor = nullptr;
	int m_OpacityPercent = 100;
	float m_AppliedOpacity = -1.0f;
	int m_ContentLeft = 0;
	int m_ContentTop = 0;

	// forwarded mouse state
	bool m_Inside = false;
	int m_PrevButtons = 0;
	int m_DownButtons = 0; // buttons whose press was sent to the page
	ULONGLONG m_LastClickTick = 0;
	POINT m_LastClickPoint = {0, 0};

	bool InitComposition();
	void Setup(ICoreWebView2Controller *pController);
	void Fail(const char *pText);
	void CreateWindowedController(ICoreWebView2Environment *pEnvironment);
	void CreateCompositionController(ICoreWebView2Environment3 *pEnvironment);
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

void CWebViewHost::SImpl::Fail(const char *pText)
{
	m_Creating = false;
	m_Failed = true;
	SetText(m_aError, sizeof(m_aError), pText);
}

bool CWebViewHost::SImpl::InitComposition()
{
	if(FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &m_D3D, nullptr, nullptr)))
		return false;
	ComPtr<IDXGIDevice> DxgiDevice;
	if(FAILED(m_D3D.As(&DxgiDevice)))
		return false;
	if(FAILED(DCompositionCreateDevice3(DxgiDevice.Get(), IID_PPV_ARGS(&m_DComp))))
		return false;
	// Topmost: the page is composed above everything the game draws into its window.
	if(FAILED(m_DComp->CreateTargetForHwnd(m_Parent, TRUE, &m_Target)))
		return false;
	if(FAILED(m_DComp->CreateVisual(&m_RootVisual)) || FAILED(m_DComp->CreateVisual(&m_WebVisual)))
		return false;
	if(FAILED(m_WebVisual.As(&m_WebVisual3)))
		return false;
	m_WebVisual3->SetOpacity(0.0f); // invisible until the page is placed
	m_AppliedOpacity = 0.0f;
	if(FAILED(m_RootVisual->AddVisual(m_WebVisual.Get(), TRUE, nullptr)) || FAILED(m_Target->SetRoot(m_RootVisual.Get())))
		return false;
	return SUCCEEDED(m_DComp->Commit());
}

void CWebViewHost::SImpl::Setup(ICoreWebView2Controller *pController)
{
	m_Controller = pController;
	pController->get_CoreWebView2(&m_View);
	if(m_View == nullptr)
	{
		Fail("Browser view is unavailable");
		return;
	}

	ComPtr<ICoreWebView2Settings> Settings;
	if(SUCCEEDED(m_View->get_Settings(&Settings)) && Settings)
	{
		Settings->put_AreDevToolsEnabled(FALSE);
		Settings->put_IsStatusBarEnabled(FALSE);
		Settings->put_IsZoomControlEnabled(TRUE);
	}

	SImpl *pImpl = this;
	EventRegistrationToken Token;
	m_View->add_DocumentTitleChanged(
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
	m_View->add_NewWindowRequested(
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

	m_Creating = false;
	m_Ready = true;
	if(!m_PendingUrl.empty())
	{
		m_View->Navigate(m_PendingUrl.c_str());
		m_PendingUrl.clear();
	}
}

void CWebViewHost::SImpl::CreateWindowedController(ICoreWebView2Environment *pEnvironment)
{
	// Fallback: the page is a child window of the game window (opaque, catches the mouse itself).
	m_Composition = false;
	// Children must not be painted over by the game's own rendering.
	const LONG_PTR Style = GetWindowLongPtrW(m_Parent, GWL_STYLE);
	if((Style & WS_CLIPCHILDREN) == 0)
	{
		SetWindowLongPtrW(m_Parent, GWL_STYLE, Style | WS_CLIPCHILDREN);
		SetWindowPos(m_Parent, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
	}
	SImpl *pImpl = this;
	pEnvironment->CreateCoreWebView2Controller(
		m_Parent,
		Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
			[pImpl](HRESULT ControllerResult, ICoreWebView2Controller *pController) -> HRESULT {
				if(pImpl->m_Shutdown)
					return S_OK;
				if(FAILED(ControllerResult) || pController == nullptr)
				{
					pImpl->Fail("Could not create the browser view");
					return S_OK;
				}
				pImpl->Setup(pController);
				return S_OK;
			})
			.Get());
}

void CWebViewHost::SImpl::CreateCompositionController(ICoreWebView2Environment3 *pEnvironment)
{
	m_Composition = true;
	SImpl *pImpl = this;
	pEnvironment->CreateCoreWebView2CompositionController(
		m_Parent,
		Callback<ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler>(
			[pImpl](HRESULT ControllerResult, ICoreWebView2CompositionController *pCompController) -> HRESULT {
				if(pImpl->m_Shutdown)
					return S_OK;
				ComPtr<ICoreWebView2Controller> Controller;
				if(FAILED(ControllerResult) || pCompController == nullptr || FAILED(pCompController->QueryInterface(IID_PPV_ARGS(&Controller))))
				{
					pImpl->Fail("Could not create the browser view");
					return S_OK;
				}
				pImpl->m_CompController = pCompController;
				pCompController->put_RootVisualTarget(pImpl->m_WebVisual.Get());
				EventRegistrationToken Token;
				pCompController->add_CursorChanged(
					Callback<ICoreWebView2CursorChangedEventHandler>(
						[pImpl](ICoreWebView2CompositionController *pSender, IUnknown *) -> HRESULT {
							pSender->get_Cursor(&pImpl->m_Cursor);
							return S_OK;
						})
						.Get(),
					&Token);
				pCompController->get_Cursor(&pImpl->m_Cursor);
				pImpl->Setup(Controller.Get());
				return S_OK;
			})
			.Get());
}

bool CWebViewHost::Supported()
{
	return true;
}

void CWebViewHost::Ensure(bool AllowComposition)
{
	if(m_pImpl == nullptr)
		m_pImpl = new SImpl();
	SImpl *pImpl = m_pImpl;
	if(pImpl->m_Creating || pImpl->m_Ready || pImpl->m_Failed || pImpl->m_Shutdown)
		return;

	pImpl->m_Parent = FindGameWindow();
	if(pImpl->m_Parent == nullptr)
	{
		pImpl->Fail("Could not find the game window");
		return;
	}

	// Prefer the see-through DirectComposition page; any problem falls back to the plain child window.
	const bool WantComposition = AllowComposition && pImpl->InitComposition();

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
			[pImpl, WantComposition](HRESULT ErrorCode, ICoreWebView2Environment *pEnvironment) -> HRESULT {
				if(pImpl->m_Shutdown)
					return S_OK;
				if(FAILED(ErrorCode) || pEnvironment == nullptr)
				{
					pImpl->Fail("WebView2 runtime not found (install Microsoft Edge WebView2)");
					return S_OK;
				}
				pImpl->m_Environment = pEnvironment;
				ComPtr<ICoreWebView2Environment3> Environment3;
				if(WantComposition && SUCCEEDED(pEnvironment->QueryInterface(IID_PPV_ARGS(&Environment3))))
					pImpl->CreateCompositionController(Environment3.Get());
				else
					pImpl->CreateWindowedController(pEnvironment);
				return S_OK;
			})
			.Get());

	if(FAILED(Result))
		pImpl->Fail("WebView2 runtime not found (install Microsoft Edge WebView2)");
}

bool CWebViewHost::IsReady() const { return m_pImpl != nullptr && m_pImpl->m_Ready && m_pImpl->m_View; }
bool CWebViewHost::HasFailed() const { return m_pImpl != nullptr && m_pImpl->m_Failed; }
bool CWebViewHost::IsComposition() const { return m_pImpl != nullptr && m_pImpl->m_Ready && m_pImpl->m_Composition; }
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

void CWebViewHost::SetOpacity(int Percent)
{
	if(m_pImpl == nullptr)
		return;
	if(Percent < 30)
		Percent = 30;
	if(Percent > 100)
		Percent = 100;
	m_pImpl->m_OpacityPercent = Percent;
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

	const float ScaleX = (float)Client.right / UiW;
	const float ScaleY = (float)Client.bottom / UiH;
	RECT Bounds;
	Bounds.left = (LONG)(X * ScaleX + 0.5f);
	Bounds.top = (LONG)(Y * ScaleY + 0.5f);
	Bounds.right = (LONG)((X + W) * ScaleX + 0.5f);
	Bounds.bottom = (LONG)((Y + H) * ScaleY + 0.5f);

	bool Changed = false;
	if(Bounds.left != pImpl->m_LastBounds.left || Bounds.top != pImpl->m_LastBounds.top || Bounds.right != pImpl->m_LastBounds.right || Bounds.bottom != pImpl->m_LastBounds.bottom)
	{
		if(pImpl->m_Composition)
		{
			// The page itself always starts at (0, 0); the visual carries the position.
			const RECT Local = {0, 0, Bounds.right - Bounds.left, Bounds.bottom - Bounds.top};
			pImpl->m_Controller->put_Bounds(Local);
			pImpl->m_WebVisual3->SetOffsetX((float)Bounds.left);
			pImpl->m_WebVisual3->SetOffsetY((float)Bounds.top);
			pImpl->m_ContentLeft = Bounds.left;
			pImpl->m_ContentTop = Bounds.top;
			Changed = true;
		}
		else
		{
			pImpl->m_Controller->put_Bounds(Bounds);
		}
		pImpl->m_LastBounds = Bounds;
	}
	if(pImpl->m_VisibleSet != Visible)
	{
		pImpl->m_Controller->put_IsVisible(Visible ? TRUE : FALSE);
		pImpl->m_VisibleSet = Visible;
	}
	if(pImpl->m_Composition)
	{
		const float Opacity = Visible ? pImpl->m_OpacityPercent / 100.0f : 0.0f;
		if(Opacity != pImpl->m_AppliedOpacity)
		{
			pImpl->m_WebVisual3->SetOpacity(Opacity);
			pImpl->m_AppliedOpacity = Opacity;
			Changed = true;
		}
		if(Changed)
			pImpl->m_DComp->Commit();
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
	return (MouseButtons() & 1) != 0;
}

int CWebViewHost::MouseButtons() const
{
	// Only count the buttons while the game window is the active one.
	if(!GameForeground())
		return 0;
	int Buttons = 0;
	if(GetAsyncKeyState(VK_LBUTTON) & 0x8000)
		Buttons |= 1;
	if(GetAsyncKeyState(VK_RBUTTON) & 0x8000)
		Buttons |= 2;
	if(GetAsyncKeyState(VK_MBUTTON) & 0x8000)
		Buttons |= 4;
	return Buttons;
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

void CWebViewHost::ForwardMouse(bool InContent, int X, int Y, int Buttons, int Wheel)
{
	SImpl *pImpl = m_pImpl;
	if(pImpl == nullptr || !pImpl->m_Ready || !pImpl->m_Composition || !pImpl->m_CompController)
		return;

	const POINT Point = {X - pImpl->m_ContentLeft, Y - pImpl->m_ContentTop};
	int Keys = 0;
	if(Buttons & 1)
		Keys |= COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_LEFT_BUTTON;
	if(Buttons & 2)
		Keys |= COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_RIGHT_BUTTON;
	if(Buttons & 4)
		Keys |= COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_MIDDLE_BUTTON;
	if(GetAsyncKeyState(VK_SHIFT) & 0x8000)
		Keys |= COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_SHIFT;
	if(GetAsyncKeyState(VK_CONTROL) & 0x8000)
		Keys |= COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_CONTROL;
	auto Send = [&](COREWEBVIEW2_MOUSE_EVENT_KIND Kind, UINT32 Data) {
		pImpl->m_CompController->SendMouseInput(Kind, (COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS)Keys, Data, Point);
	};

	const bool Captured = pImpl->m_DownButtons != 0;
	if(!InContent && !Captured)
	{
		if(pImpl->m_Inside)
		{
			Send(COREWEBVIEW2_MOUSE_EVENT_KIND_LEAVE, 0);
			pImpl->m_Inside = false;
		}
		pImpl->m_PrevButtons = Buttons;
		return;
	}
	pImpl->m_Inside = true;

	struct SButton
	{
		int m_Mask;
		COREWEBVIEW2_MOUSE_EVENT_KIND m_Down, m_Up, m_Double;
	};
	const SButton aButtons[3] = {
		{1, COREWEBVIEW2_MOUSE_EVENT_KIND_LEFT_BUTTON_DOWN, COREWEBVIEW2_MOUSE_EVENT_KIND_LEFT_BUTTON_UP, COREWEBVIEW2_MOUSE_EVENT_KIND_LEFT_BUTTON_DOUBLE_CLICK},
		{2, COREWEBVIEW2_MOUSE_EVENT_KIND_RIGHT_BUTTON_DOWN, COREWEBVIEW2_MOUSE_EVENT_KIND_RIGHT_BUTTON_UP, COREWEBVIEW2_MOUSE_EVENT_KIND_RIGHT_BUTTON_DOUBLE_CLICK},
		{4, COREWEBVIEW2_MOUSE_EVENT_KIND_MIDDLE_BUTTON_DOWN, COREWEBVIEW2_MOUSE_EVENT_KIND_MIDDLE_BUTTON_UP, COREWEBVIEW2_MOUSE_EVENT_KIND_MIDDLE_BUTTON_DOUBLE_CLICK},
	};

	Send(COREWEBVIEW2_MOUSE_EVENT_KIND_MOVE, 0);
	for(const SButton &Button : aButtons)
	{
		const bool Now = (Buttons & Button.m_Mask) != 0;
		const bool Before = (pImpl->m_PrevButtons & Button.m_Mask) != 0;
		if(Now && !Before && InContent)
		{
			const ULONGLONG Tick = GetTickCount64();
			const bool Double = Button.m_Mask == 1 && pImpl->m_LastClickTick != 0 && Tick - pImpl->m_LastClickTick <= GetDoubleClickTime() &&
					    std::abs(Point.x - pImpl->m_LastClickPoint.x) <= 4 && std::abs(Point.y - pImpl->m_LastClickPoint.y) <= 4;
			Send(Double ? Button.m_Double : Button.m_Down, 0);
			pImpl->m_DownButtons |= Button.m_Mask;
			if(Button.m_Mask == 1)
			{
				pImpl->m_LastClickTick = Double ? 0 : Tick;
				pImpl->m_LastClickPoint = Point;
				// Typing goes to the page from now on.
				pImpl->m_Controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
			}
		}
		else if(!Now && Before && (pImpl->m_DownButtons & Button.m_Mask))
		{
			Send(Button.m_Up, 0);
			pImpl->m_DownButtons &= ~Button.m_Mask;
		}
	}
	pImpl->m_PrevButtons = Buttons;

	if(Wheel != 0 && InContent)
		Send(COREWEBVIEW2_MOUSE_EVENT_KIND_WHEEL, (UINT32)(INT32)(Wheel * 120));
}

void CWebViewHost::ResetMouse()
{
	SImpl *pImpl = m_pImpl;
	if(pImpl == nullptr || !pImpl->m_Ready || !pImpl->m_Composition || !pImpl->m_CompController)
		return;
	const POINT Point = {0, 0};
	const COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS NoKeys = COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_NONE;
	if(pImpl->m_DownButtons & 1)
		pImpl->m_CompController->SendMouseInput(COREWEBVIEW2_MOUSE_EVENT_KIND_LEFT_BUTTON_UP, NoKeys, 0, Point);
	if(pImpl->m_DownButtons & 2)
		pImpl->m_CompController->SendMouseInput(COREWEBVIEW2_MOUSE_EVENT_KIND_RIGHT_BUTTON_UP, NoKeys, 0, Point);
	if(pImpl->m_DownButtons & 4)
		pImpl->m_CompController->SendMouseInput(COREWEBVIEW2_MOUSE_EVENT_KIND_MIDDLE_BUTTON_UP, NoKeys, 0, Point);
	if(pImpl->m_Inside)
		pImpl->m_CompController->SendMouseInput(COREWEBVIEW2_MOUSE_EVENT_KIND_LEAVE, NoKeys, 0, Point);
	pImpl->m_DownButtons = 0;
	pImpl->m_PrevButtons = 0;
	pImpl->m_Inside = false;
}

void CWebViewHost::ApplyContentCursor()
{
	if(m_pImpl != nullptr && m_pImpl->m_Composition && m_pImpl->m_Cursor != nullptr)
		SetCursor(m_pImpl->m_Cursor);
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
	m_pImpl->m_CompController.Reset();
	m_pImpl->m_Controller.Reset();
	m_pImpl->m_Environment.Reset();
	m_pImpl->m_WebVisual3.Reset();
	m_pImpl->m_WebVisual.Reset();
	m_pImpl->m_RootVisual.Reset();
	m_pImpl->m_Target.Reset();
	m_pImpl->m_DComp.Reset();
	m_pImpl->m_D3D.Reset();
	delete m_pImpl;
	m_pImpl = nullptr;
}

#else // no WebView2: everything is a no-op

struct CWebViewHost::SImpl
{
};

bool CWebViewHost::Supported() { return false; }
void CWebViewHost::Ensure(bool) {}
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
bool CWebViewHost::IsComposition() const { return false; }
void CWebViewHost::SetOpacity(int) {}
int CWebViewHost::MouseButtons() const { return 0; }
void CWebViewHost::ForwardMouse(bool, int, int, int, int) {}
void CWebViewHost::ResetMouse() {}
void CWebViewHost::ApplyContentCursor() {}
int CWebViewHost::TakeHotkey() { return 0; }
void CWebViewHost::Shutdown() {}

#endif
