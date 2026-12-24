#pragma once
struct ID3D11Device;
struct ID3D11DeviceContext;

namespace Menu
{
	inline constexpr float kWidth = 920.0f;
	inline constexpr float kTallHeight = 810.0f;
	void LoadFonts();
	void Init(ID3D11Device* device, ID3D11DeviceContext* context);
	void Shutdown();
	void Render();
	void ShowSettings();
	void ShowTrajectory();
	bool WantsRemoteKeyboard();
	void OnClosed();
}
