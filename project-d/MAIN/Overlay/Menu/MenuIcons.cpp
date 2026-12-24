#include <Pch.hpp>
#include "MenuIcons.hpp"
#include <LegitWeapons.hpp>
#include "nanosvg/nanosvg.h"
#include "nanosvg/nanosvgrast.h"

namespace {
    struct Texture { ID3D11ShaderResourceView* view = nullptr; float ratio = 1.f; };
    Texture icons[3];
    Texture weapons[LegitWeapons::kCount];

    struct ExtraIcon { int def; const char* key; };
    constexpr ExtraIcon kEspExtra[] = {
        { 31, "taser" }, { 41, "knifegg" }, { 42, "knife" }, { 59, "knife_t" }, { 43, "flashbang" }, { 44, "hegrenade" },
        { 45, "smokegrenade" }, { 46, "molotov" }, { 47, "decoy" }, { 48, "incgrenade" }, { 49, "c4" }, { 50, "healthshot" },
        { 57, "healthshot" }, { 500, "bayonet" }, { 503, "knife_css" }, { 505, "knife_flip" }, { 506, "knife_gut" },
        { 507, "knife_karambit" }, { 508, "knife_m9_bayonet" }, { 509, "knife_tactical" }, { 512, "knife_falchion" },
        { 514, "knife_survival_bowie" }, { 515, "knife_butterfly" }, { 516, "knife_push" }, { 517, "knife_cord" },
        { 518, "knife_canis" }, { 519, "knife_ursus" }, { 520, "knife_gypsy_jackknife" }, { 521, "knife_outdoor" },
        { 522, "knife_stiletto" }, { 523, "knife_widowmaker" }, { 525, "knife_skeleton" }, { 526, "knife_kukri" },
    };
    constexpr int kEspExtraCount = static_cast<int>(sizeof(kEspExtra) / sizeof(kEspExtra[0]));
    constexpr int kEspExtraResourceBase = 350;
    Texture extra[kEspExtraCount];

    const Texture* ByDef(int def)
    {
        if (const int i = LegitWeapons::IndexOf(def); i >= 0) return &weapons[i];
        for (int i = 0; i < kEspExtraCount; ++i)
            if (kEspExtra[i].def == def) return &extra[i];
        return nullptr;
    }
    bool Load(ID3D11Device* device, int resource, Texture& icon, float maxSide = 64.f)
    {
        const HMODULE module = GetModuleHandleW(nullptr);
        const HRSRC info = FindResourceW(module, MAKEINTRESOURCEW(resource), RT_RCDATA);
        if (!info) return false;
        const HGLOBAL handle = LoadResource(module, info);
        const char* bytes = handle ? static_cast<const char*>(LockResource(handle)) : nullptr;
        const DWORD length = SizeofResource(module, info);
        if (!bytes || !length) return false;
        std::string source(bytes, length);
        NSVGimage* image = nsvgParse(source.data(), "px", 96.f);
        if (!image || image->width <= 0 || image->height <= 0 || !image->shapes) {
            if (image) nsvgDelete(image);
            return false;
        }
        const float scale = maxSide / std::max(image->width, image->height);
        const int width = std::max(1, static_cast<int>(std::ceil(image->width * scale)));
        const int height = std::max(1, static_cast<int>(std::ceil(image->height * scale)));
        icon.ratio = image->width / image->height;
        NSVGrasterizer* raster = nsvgCreateRasterizer();
        if (!raster) { nsvgDelete(image); return false; }
        std::vector<uint8_t> pixels(static_cast<size_t>(width) * height * 4, 0);
        nsvgRasterize(raster, image, 0, 0, scale, pixels.data(), width, height, width * 4);
        nsvgDeleteRasterizer(raster); nsvgDelete(image);
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = width; desc.Height = height; desc.MipLevels = desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_IMMUTABLE; desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA data{pixels.data(), static_cast<UINT>(width * 4), 0};
        ID3D11Texture2D* texture = nullptr;
        if (FAILED(device->CreateTexture2D(&desc, &data, &texture))) return false;
        const HRESULT result = device->CreateShaderResourceView(texture, nullptr, &icon.view);
        texture->Release();
        return SUCCEEDED(result);
    }
}
bool MenuIcons::Init(ID3D11Device* device)
{
    Shutdown();
    if (!device) return false;
    for (int i = 0; i < 3; ++i)
        if (!Load(device, 301 + i, icons[i])) LOG_WARN("Menu icon resource {} failed to load", 301 + i);
    for (int i = 0; i < LegitWeapons::kCount; ++i)
        if (!Load(device, LegitWeapons::kIconResourceBase + i, weapons[i], 160.f))
            LOG_WARN("Weapon icon {} failed to load", LegitWeapons::kList[i].key);
    for (int i = 0; i < kEspExtraCount; ++i)
        if (!Load(device, kEspExtraResourceBase + i, extra[i], 160.f))
            LOG_WARN("ESP icon {} failed to load", kEspExtra[i].key);
    return Ready();
}
void MenuIcons::Shutdown()
{
    for (auto& icon : icons) { if (icon.view) icon.view->Release(); icon = {}; }
    for (auto& icon : weapons) { if (icon.view) icon.view->Release(); icon = {}; }
    for (auto& icon : extra) { if (icon.view) icon.view->Release(); icon = {}; }
}
bool MenuIcons::Ready() { return icons[0].view && icons[1].view && icons[2].view; }
void MenuIcons::Draw(ImDrawList* list, Icon type, ImVec2 center, float height, ImU32 tint)
{
    const auto& icon = icons[static_cast<int>(type)];
    if (!icon.view) { list->AddCircle(center, height * .35f, tint, 16, 1.5f); return; }
    const float halfWidth = height * icon.ratio * .5f, halfHeight = height * .5f;
    list->AddImage(reinterpret_cast<ImTextureID>(icon.view),
        ImVec2(center.x - halfWidth, center.y - halfHeight),
        ImVec2(center.x + halfWidth, center.y + halfHeight), ImVec2(0, 0), ImVec2(1, 1), tint);
}
float MenuIcons::WeaponWidth(int index, float height)
{
    if (index < 0 || index >= LegitWeapons::kCount || !weapons[index].view) return height;
    return height * weapons[index].ratio;
}
void MenuIcons::DrawWeapon(ImDrawList* list, int index, ImVec2 center, float height, ImU32 tint)
{
    if (index < 0 || index >= LegitWeapons::kCount) return;
    const auto& icon = weapons[index];
    if (!icon.view) { list->AddCircle(center, height * .35f, tint, 16, 1.5f); return; }
    const float halfWidth = height * icon.ratio * .5f, halfHeight = height * .5f;
    list->AddImage(reinterpret_cast<ImTextureID>(icon.view),
        ImVec2(center.x - halfWidth, center.y - halfHeight),
        ImVec2(center.x + halfWidth, center.y + halfHeight), ImVec2(0, 0), ImVec2(1, 1), tint);
}
float MenuIcons::WeaponWidthByDef(int def, float height)
{
    const auto* icon = ByDef(def);
    return icon && icon->view ? height * icon->ratio : 0.f;
}
bool MenuIcons::DrawWeaponByDef(ImDrawList* list, int def, ImVec2 topLeft, float height, ImU32 tint)
{
    const auto* icon = ByDef(def);
    if (!icon || !icon->view) return false;
    list->AddImage(reinterpret_cast<ImTextureID>(icon->view), topLeft,
        ImVec2(topLeft.x + height * icon->ratio, topLeft.y + height), ImVec2(0, 0), ImVec2(1, 1), tint);
    return true;
}
