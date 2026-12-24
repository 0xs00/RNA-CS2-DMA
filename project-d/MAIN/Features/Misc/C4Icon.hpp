#pragma once
#include <d3d11.h>
#include "imgui/imgui.h"

namespace C4Icon
{
    void Init(ID3D11Device* device, ID3D11DeviceContext* ctx);
    void Shutdown();
    ImTextureID Get();
    ImVec2 SizePx();
}
