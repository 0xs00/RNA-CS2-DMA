#include <Pch.hpp>
#include "C4Icon.hpp"

#define NANOSVG_IMPLEMENTATION
#define NANOSVGRAST_IMPLEMENTATION
#include "nanosvg/nanosvg.h"
#include "nanosvg/nanosvgrast.h"

#include "weapon_icons/C4IconSvg.h"

namespace
{
    constexpr int kTargetPx = 32;

    ID3D11Device*             g_device = nullptr;
    ID3D11DeviceContext*      g_ctx = nullptr;
    ID3D11ShaderResourceView* g_srv = nullptr;
    int                       g_w = 0;
    int                       g_h = 0;

    ID3D11ShaderResourceView* CreateSRV(int w, int h, const uint8_t* rgba)
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = w; desc.Height = h;
        desc.MipLevels = 1; desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA init{};
        init.pSysMem = rgba;
        init.SysMemPitch = w * 4;
        ID3D11Texture2D* tex = nullptr;
        if (FAILED(g_device->CreateTexture2D(&desc, &init, &tex)) || !tex)
            return nullptr;
        D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
        srvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        srvDesc.Texture2D.MipLevels = 1;
        ID3D11ShaderResourceView* srv = nullptr;
        g_device->CreateShaderResourceView(tex, &srvDesc, &srv);
        tex->Release();
        return srv;
    }
}

void C4Icon::Init(ID3D11Device* device, ID3D11DeviceContext* ctx)
{
    g_device = device;
    g_ctx = ctx;
    if (!g_device)
        return;

    std::string buffer(reinterpret_cast<const char*>(C4IconSvg::kC4Svg), sizeof(C4IconSvg::kC4Svg));
    NSVGimage* image = nsvgParse(buffer.data(), "px", 96.0f);
    if (!image || image->width <= 0.0f || image->height <= 0.0f)
    {
        if (image) nsvgDelete(image);
        LOG_WARN("C4Icon: failed to parse svg");
        return;
    }
    const float scale = static_cast<float>(kTargetPx) / image->height;
    const int outW = std::max(4, static_cast<int>(image->width * scale + 0.5f));
    const int outH = kTargetPx;
    NSVGrasterizer* rast = nsvgCreateRasterizer();
    if (!rast)
    {
        nsvgDelete(image);
        LOG_WARN("C4Icon: failed to create rasterizer");
        return;
    }
    std::vector<uint8_t> rgba(static_cast<size_t>(outW) * outH * 4, 0);
    nsvgRasterize(rast, image, 0.0f, 0.0f, scale, rgba.data(), outW, outH, outW * 4);
    nsvgDeleteRasterizer(rast);
    nsvgDelete(image);

    g_srv = CreateSRV(outW, outH, rgba.data());
    if (!g_srv)
    {
        LOG_WARN("C4Icon: failed to create texture");
        return;
    }
    g_w = outW; g_h = outH;
    LOG_INFO("C4Icon: rasterized {}x{}", g_w, g_h);
}

void C4Icon::Shutdown()
{
    if (g_srv) { g_srv->Release(); g_srv = nullptr; }
    g_w = g_h = 0;
    g_device = nullptr; g_ctx = nullptr;
}

ImTextureID C4Icon::Get()
{
    return g_srv ? reinterpret_cast<ImTextureID>(g_srv) : ImTextureID_Invalid;
}

ImVec2 C4Icon::SizePx()
{
    return ImVec2(static_cast<float>(g_w), static_cast<float>(g_h));
}
