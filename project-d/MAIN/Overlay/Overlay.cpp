#include <Pch.hpp>
#include <SDK.hpp>

#include "Overlay.hpp"
#include "../../Resources/AppIcon.h"
#include "Menu/Menu.hpp"
#include "WindowMode.hpp"
#include "OverlayInput.hpp"
#include "OverlayCursor.hpp"
#include "RemoteKeyboard.hpp"

namespace
{
	bool g_modeApplied = false;
	bool g_appliedOpaque = false;
	bool g_appliedMenu = false;
}

ID3D11Device* Overlay::device = nullptr;

ID3D11DeviceContext* Overlay::device_context = nullptr;

IDXGISwapChain* Overlay::swap_chain = nullptr;

ID3D11RenderTargetView* Overlay::render_targetview = nullptr;

HWND Overlay::overlay = nullptr;
WNDCLASSEX Overlay::wc = { };

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

LRESULT CALLBACK window_procedure(HWND window, UINT msg, WPARAM wParam, LPARAM lParam)
{
	if (msg == WM_KILLFOCUS || msg == WM_CANCELMODE ||
		(msg == WM_ACTIVATE && LOWORD(wParam) == WA_INACTIVE))
	{
		OverlayCursor::Restore();
		Overlay::CloseMenu();
	}
	if (msg == WM_SIZE && wParam == SIZE_MINIMIZED) OverlayCursor::Restore();
	if (msg == WM_SETCURSOR && LOWORD(lParam) == HTCLIENT &&
		OverlayCursor::Update(window, config.Visuals.AutoHideCursor,
			Overlay::shouldRenderMenu, Overlay::HasOpaqueBackground()))
		return TRUE;
	const bool interactive = Overlay::shouldRenderMenu && GetForegroundWindow() == window;
	if (msg == WM_MOUSEACTIVATE && !Overlay::shouldRenderMenu)
		return MA_NOACTIVATE;
	if (OverlayInput::Handle(window, msg, wParam, lParam, interactive))
		return true;

	switch (msg)
	{
	case WM_SYSCOMMAND:
		if ((wParam & 0xfff0) == SC_KEYMENU)
			return 0;
		break;

	case WM_DESTROY:
		OverlayCursor::Reset();
		Overlay::shouldRun = false;
		PostQuitMessage(0);
		return 0;

	case WM_CLOSE:
		Overlay::CloseMenu();
		Overlay::shouldRun = false;
		return 0;
	}

	return DefWindowProc(window, msg, wParam, lParam);
}

bool Overlay::CreateDevice()
{
	DXGI_SWAP_CHAIN_DESC sd;
	ZeroMemory(&sd, sizeof(sd));

	sd.BufferCount = 2;

	sd.BufferDesc.Width = 0;
	sd.BufferDesc.Height = 0;

	sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;

	sd.BufferDesc.RefreshRate.Numerator = 60;
	sd.BufferDesc.RefreshRate.Denominator = 1;

	sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;

	sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;

	sd.OutputWindow = overlay;

	sd.SampleDesc.Count = 1;
	sd.SampleDesc.Quality = 0;

	sd.Windowed = TRUE;
	sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

	D3D_FEATURE_LEVEL featureLevel;
	const D3D_FEATURE_LEVEL featureLevelArray[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0, };

	HRESULT result = D3D11CreateDeviceAndSwapChain(
		nullptr,
		D3D_DRIVER_TYPE_HARDWARE,
		nullptr,
		0U,
		featureLevelArray,
		2,
		D3D11_SDK_VERSION,
		&sd,
		&swap_chain,
		&device,
		&featureLevel,
		&device_context);

	if (result == DXGI_ERROR_UNSUPPORTED) {
		result = D3D11CreateDeviceAndSwapChain(
			nullptr,
			D3D_DRIVER_TYPE_WARP,
			nullptr,
			0U,
			featureLevelArray,
			2, D3D11_SDK_VERSION,
			&sd,
			&swap_chain,
			&device,
			&featureLevel,
			&device_context);

		LOG_ERROR("Created with D3D_DRIVER_TYPE_WARP");
	}

	if (result != S_OK) {
		LOG_ERROR("Device not supported");
		return false;
	}

	ID3D11Texture2D* back_buffer{ nullptr };
	swap_chain->GetBuffer(0U, IID_PPV_ARGS(&back_buffer));

	if (back_buffer)
	{
		device->CreateRenderTargetView(back_buffer, nullptr, &render_targetview);
		back_buffer->Release();
		return true;
	}

	LOG_ERROR("Failed to create device");
	return false;
}

void Overlay::DestroyDevice()
{
	if (device)
	{
		device->Release();
		device_context->Release();
		swap_chain->Release();
		render_targetview->Release();
	}
	else
		LOG_ERROR("Device not found when exiting");
}

bool Overlay::CreateOverlay()
{
	wc.cbSize = sizeof(wc);
	wc.style = CS_CLASSDC;
	wc.lpfnWndProc = window_procedure;
	wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
	wc.hInstance = GetModuleHandleA(0);
	wc.lpszClassName = L"RNAOverlay";
	wc.hIcon = LoadIconW(wc.hInstance, MAKEINTRESOURCEW(IDI_APP_ICON));
	wc.hIconSm = static_cast<HICON>(LoadImageW(wc.hInstance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
		GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));

	RegisterClassEx(&wc);

	overlay = CreateWindowEx(
		WindowMode::ExtendedStyle(HasOpaqueBackground(), shouldRenderMenu),
		wc.lpszClassName,
		L"RNA",
		WS_POPUP,
		0,
		0,
		GetSystemMetrics(SM_CXSCREEN),
		GetSystemMetrics(SM_CYSCREEN),
		NULL,
		NULL,
		wc.hInstance,
		NULL
	);

	if (overlay == NULL)
	{
		LOG_ERROR("Failed to create overlay");
		return false;
	}

	g_modeApplied = false;
	SyncWindowMode();

	ShowWindow(overlay, SW_SHOWNOACTIVATE);
	UpdateWindow(overlay);

	return true;
}

void Overlay::DestroyOverlay()
{
	OverlayCursor::Reset();
	DestroyWindow(overlay);
	UnregisterClass(wc.lpszClassName, wc.hInstance);
}

bool Overlay::CreateImGui()
{
	ImGui::CreateContext();
	ImGui::StyleColorsDark();
	Menu::LoadFonts();

	if (!ImGui_ImplWin32_Init(overlay)) {
		LOG_ERROR("Failed ImGui_ImplWin32_Init");
		return false;
	}

	if (!ImGui_ImplDX11_Init(device, device_context)) {
		LOG_ERROR("Failed ImGui_ImplDX11_Init");
		return false;
	}

	Menu::Init(device, device_context);

	return true;
}

void Overlay::DestroyImGui()
{
	Menu::Shutdown();
	ImGui_ImplDX11_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();
}

void Overlay::SetForeground(HWND window)
{
	if (!IsWindowInForeground(window))
		BringToForeground(window);
}

bool Overlay::HasOpaqueBackground()
{
	return WindowMode::OpaqueBackground(config.Fuser.Enabled, config.Visuals.Background);
}

void Overlay::CloseMenu()
{
	shouldRenderMenu = false;
	if (ImGui::GetCurrentContext())
		Menu::OnClosed();
	OverlayInput::Cancel(overlay);
}

void Overlay::SyncWindowMode()
{
	const bool opaque = HasOpaqueBackground();
	Globals::FuserMode = config.Fuser.Enabled;
	if (g_modeApplied && g_appliedOpaque == opaque && g_appliedMenu == shouldRenderMenu)
		return;
	OverlayInput::Cancel(overlay);
	if (ImGui::GetCurrentContext())
		Menu::OnClosed();
	if (!WindowMode::Apply(overlay, opaque, shouldRenderMenu))
	{
		LOG_ERROR("Failed to apply overlay window mode (error {})", GetLastError());
		return;
	}
	g_appliedOpaque = opaque;
	g_appliedMenu = shouldRenderMenu;
	g_modeApplied = true;
}

bool Overlay::StartRender()
{
	MSG msg;
	while (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE))
	{
		if (msg.message == WM_QUIT)
			shouldRun = false;
		TranslateMessage(&msg);
		DispatchMessage(&msg);
	}

	if (!shouldRun)
		return false;
	if (shouldRenderMenu && GetForegroundWindow() != overlay)
		CloseMenu();

	if (Input::Pressed(VK_INSERT))
	{
		if (shouldRenderMenu)
			CloseMenu();
		else
			shouldRenderMenu = true;

		SyncWindowMode();
		if (shouldRenderMenu)
			SetForegroundWindow(overlay);
	}
	SyncWindowMode();
	OverlayInput::Configure(shouldRenderMenu && GetForegroundWindow() == overlay);
	const bool desktopShortcut = Input::Down(VK_LWIN) || Input::Down(VK_RWIN) ||
		(Input::Down(VK_MENU) && Input::Down(VK_TAB));
	OverlayCursor::Update(overlay, config.Visuals.AutoHideCursor,
		shouldRenderMenu, HasOpaqueBackground(), desktopShortcut);
	ImGui_ImplDX11_NewFrame();
	ImGui_ImplWin32_NewFrame();
	RemoteKeyboard::Update(ProcInfo::MainKeyboard && shouldRenderMenu &&
		GetForegroundWindow() == overlay && Menu::WantsRemoteKeyboard(),
		[](int vk) { return Input::RemoteDown(vk); });
	ImGui::NewFrame();
	return true;
}

void Overlay::EndRender()
{
	ImGui::Render();

	float color[4];
	if (HasOpaqueBackground())
	{
		color[0] = 0; color[1] = 0; color[2] = 0; color[3] = 1;
	}
	else
	{
		color[0] = 0; color[1] = 0; color[2] = 0; color[3] = 0;
	}

	device_context->OMSetRenderTargets(1, &render_targetview, nullptr);
	device_context->ClearRenderTargetView(render_targetview, color);

	ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

	swap_chain->Present(config.Visuals.VSync ? 1U : 0U, 0U);
}

bool Overlay::Create()
{
	shouldRun = true;
	shouldRenderMenu = false;

	if (!CreateOverlay())
		return false;

	if (!CreateDevice())
		return false;

	if (!CreateImGui())
		return false;

	return true;
}

void Overlay::Destroy()
{
	CloseMenu();
	DestroyImGui();
	DestroyDevice();
	DestroyOverlay();
}

void Overlay::RenderMenu()
{
	Menu::Render();
}
