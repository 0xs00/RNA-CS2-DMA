#pragma once
#include <d3d11.h>

#include "imgui/imgui_internal.h"
#include "imgui/imgui_impl_dx11.h"
#include "imgui/imgui_impl_win32.h"

#include "Render/Renderer.hpp"

class Overlay {
public:
	Renderer render;

	static bool CreateDevice();
	static void DestroyDevice();

	static bool CreateOverlay();
	static void DestroyOverlay();

	static bool CreateImGui();
	static void DestroyImGui();

	static bool StartRender();
	static void EndRender();

	static void RenderMenu();

	static bool Create();
	static void Destroy();

	static HWND overlay;
	static WNDCLASSEX wc;

	static bool IsWindowInForeground(HWND window) { return GetForegroundWindow() == window; }
	static bool BringToForeground(HWND window) { return SetForegroundWindow(window); }

	static void SetForeground(HWND window);

	static void SyncWindowMode();
	static void CloseMenu();
	static bool HasOpaqueBackground();

	static ImDrawList* GetBackgroundDrawList() { return ImGui::GetBackgroundDrawList(); }

	static ID3D11Device* device;
	static ID3D11DeviceContext* device_context;
	static IDXGISwapChain* swap_chain;
	static ID3D11RenderTargetView* render_targetview;

	inline static bool shouldRenderMenu;

	inline static bool shouldRun;
};

inline Overlay overlay;
