#pragma once
#include <d3d11.h>
#include "imgui/imgui.h"

namespace MenuIcons
{
    enum class Icon { Globe, Grenade, Toolbox };
    bool Init(ID3D11Device* device);
    void Shutdown();
    bool Ready();
    void Draw(ImDrawList* list, Icon icon, ImVec2 center, float height, ImU32 tint);
    float WeaponWidth(int index, float height);
    void DrawWeapon(ImDrawList* list, int index, ImVec2 center, float height, ImU32 tint);
    float WeaponWidthByDef(int def, float height);
    bool DrawWeaponByDef(ImDrawList* list, int def, ImVec2 topLeft, float height, ImU32 tint);
}
