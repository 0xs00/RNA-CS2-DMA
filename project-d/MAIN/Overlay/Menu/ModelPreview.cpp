#include <Pch.hpp>
#include "ModelPreview.hpp"

namespace Resource
{
    inline bool FindRcData(uint16_t id, const unsigned char*& outData, size_t& outSize)
    {
        HMODULE module = GetModuleHandleA(nullptr);
        HRSRC res = FindResourceA(module, MAKEINTRESOURCEA(id), MAKEINTRESOURCEA(10));
        if (!res)
            return false;
        HGLOBAL handle = LoadResource(module, res);
        if (!handle)
            return false;
        outData = static_cast<const unsigned char*>(LockResource(handle));
        outSize = SizeofResource(module, res);
        return outData && outSize;
    }
}

namespace Utils
{
    inline bool WorldToScreen(const ModelPreview::Vec& world, ModelPreview::Vec& screen, const float* matrix, float width, float height)
    {
        const float w = matrix[12] * world.x + matrix[13] * world.y + matrix[14] * world.z + matrix[15];
        if (w < 0.01f)
            return false;
        const float inv = 1.f / w;
        const float x = (matrix[0] * world.x + matrix[1] * world.y + matrix[2] * world.z + matrix[3]) * inv;
        const float y = (matrix[4] * world.x + matrix[5] * world.y + matrix[6] * world.z + matrix[7]) * inv;
        screen.x = (width * 0.5f) * (1.f + x);
        screen.y = (height * 0.5f) * (1.f - y);
        screen.z = 0.f;
        return true;
    }
}

using ModelPreview::Vec;

#include <wincodec.h>
#include <d3dcompiler.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "windowscodecs.lib")

namespace
{
    constexpr float kFovY = 24.0f;
    constexpr float kDistance = 232.0f;
    constexpr float kTargetZ = 41.0f;
    constexpr float kNearZ = 8.0f;
    constexpr float kFarZ = 2000.0f;
    constexpr float kDegToRad = 3.14159265f / 180.0f;
    constexpr int kMaxBones = 128;
    constexpr int kMaxPalette = 128;
    constexpr UINT kVertexStride = 32;
    constexpr UINT kTextureSlots = 3;
    constexpr uint16_t kModelResourceId = 101;
    constexpr uint16_t kModelResourceIdT = 102;

    constexpr float kRimColor[4] = { 0.27f, 0.24f, 0.92f, 1.0f };

    const char* const kShaderSource = R"(
cbuffer Scene : register(b0)
{
    row_major float4x4 view_proj;
    float4 eye;
    float4 cam_right;
    float4 cam_up;
    float4 cam_forward;
    float4 base_color;
    float4 flags;       // x albedo, y normal map, z occlusion/roughness/metallic
    float4 rim_color;
};
// Skinning transforms of the current animation frame (bind pose -> posed), see SampleClip().
cbuffer Skin : register(b1)
{
    row_major float3x4 bones[128];
};
Texture2D albedo_tex : register(t0);
Texture2D normal_tex : register(t1);
Texture2D orm_tex : register(t2);
SamplerState smp : register(s0);

struct VSIn
{
    float3 pos : POSITION; float4 nrm : NORMAL; float4 tan : TANGENT; float2 uv : TEXCOORD0;
    uint4 joints : BLENDINDICES; float4 weights : BLENDWEIGHT;
};
struct PSIn { float4 pos : SV_Position; float3 world : TEXCOORD0; float3 nrm : TEXCOORD1; float4 tan : TEXCOORD2; float2 uv : TEXCOORD3; };

PSIn vs_main(VSIn i)
{
    float3x4 skin = bones[i.joints.x] * i.weights.x + bones[i.joints.y] * i.weights.y +
                    bones[i.joints.z] * i.weights.z + bones[i.joints.w] * i.weights.w;
    float3 p = mul(skin, float4(i.pos, 1.0));
    PSIn o;
    o.pos = mul(view_proj, float4(p, 1.0));
    o.world = p;
    o.nrm = mul((float3x3)skin, i.nrm.xyz);
    o.tan = float4(mul((float3x3)skin, i.tan.xyz), i.tan.w);
    o.uv = i.uv;
    return o;
}

float3 tonemap(float3 x)
{
    return saturate((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14));
}

float4 ps_main(PSIn i, bool front : SV_IsFrontFace) : SV_Target
{
    float3 n = normalize(front ? i.nrm : -i.nrm);
    float3 t = normalize(i.tan.xyz - n * dot(n, i.tan.xyz));
    float3 b = cross(n, t) * (i.tan.w < 0.0 ? -1.0 : 1.0);
    if (flags.y > 0.5)
    {
        float3 tn = normal_tex.Sample(smp, i.uv).xyz * 2.0 - 1.0;
        n = normalize(t * tn.x + b * tn.y + n * max(tn.z, 0.05));
    }
    float3 albedo = base_color.rgb;
    if (flags.x > 0.5)
        albedo *= albedo_tex.Sample(smp, i.uv).rgb;
    float3 orm = flags.z > 0.5 ? orm_tex.Sample(smp, i.uv).rgb : float3(1.0, 0.6, 0.0);
    float ao = lerp(1.0, orm.r, 0.85);
    float rough = clamp(orm.g, 0.15, 1.0);
    float metal = orm.b;

    // Lights follow the camera so every angle of the turntable reads the same.
    float3 v = normalize(eye.xyz - i.world);
    float3 key = normalize(cam_right.xyz * 0.55 + cam_up.xyz * 0.7 - cam_forward.xyz * 0.6);
    float3 fill = normalize(-cam_right.xyz * 0.8 + cam_up.xyz * 0.2 - cam_forward.xyz * 0.45);
    float3 back = normalize(cam_forward.xyz * 0.8 + cam_up.xyz * 0.45 - cam_right.xyz * 0.2);

    float3 diffuse = albedo * (1.0 - metal);
    float3 f0 = lerp(float3(0.04, 0.04, 0.04), albedo, metal);
    float r2 = rough * rough;
    float shininess = clamp(2.0 / (r2 * r2) - 2.0, 2.0, 256.0);

    float hemi = n.z * 0.5 + 0.5;
    float3 color = diffuse * lerp(float3(0.07, 0.07, 0.09), float3(0.28, 0.29, 0.34), hemi) * ao;

    float nk = saturate(dot(n, key));
    float spec = pow(saturate(dot(n, normalize(key + v))), shininess) * (shininess + 8.0) / 25.0;
    color += (diffuse + f0 * spec) * nk * float3(1.0, 0.96, 0.9) * 2.3 * lerp(1.0, ao, 0.5);
    color += diffuse * saturate(dot(n, fill)) * float3(0.45, 0.5, 0.65) * 0.65 * ao;

    float rim = pow(1.0 - saturate(dot(n, v)), 3.0);
    color += rim_color.rgb * rim * saturate(dot(n, back) + 0.35) * 1.3;

    return float4(tonemap(color), 1.0);
}

struct ShadowOut { float4 pos : SV_Position; float2 q : TEXCOORD0; };

ShadowOut shadow_vs(uint id : SV_VertexID)
{
    float2 q = float2((id & 1) ? 1.0 : -1.0, (id & 2) ? 1.0 : -1.0);
    ShadowOut o;
    o.pos = mul(view_proj, float4(q.x * 26.0, q.y * 26.0, 0.0, 1.0));
    o.q = q;
    return o;
}

float4 shadow_ps(ShadowOut i) : SV_Target
{
    float a = saturate(1.0 - length(i.q));
    return float4(0.0, 0.0, 0.0, a * a * 0.6);
}
)";

    struct Submesh
    {
        UINT start = 0;
        UINT count = 0;
        int textures[kTextureSlots] = { -1, -1, -1 };
        float color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    };

    struct SceneConstants
    {
        float view_proj[16];
        float eye[4];
        float right[4];
        float up[4];
        float forward[4];
        float base_color[4];
        float flags[4];
        float rim[4];
    };
    static_assert(sizeof(SceneConstants) % 16 == 0, "constant buffer size");

    struct SkinConstants
    {
        float bones[kMaxPalette][12];
    };

    #pragma pack(push, 1)
    struct ClipKey
    {
        int16_t rotation[4];
        float translation[3];
    };
    #pragma pack(pop)
    static_assert(sizeof(ClipKey) == 20, "CHM2 key layout");

    struct JointPoint
    {
        int slot = -1;
        Vec bind;
    };

    struct StateBackup
    {
        UINT scissor_count = 0;
        UINT viewport_count = 0;
        D3D11_RECT scissors[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE] = {};
        D3D11_VIEWPORT viewports[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE] = {};
        ID3D11RasterizerState* raster = nullptr;
        ID3D11BlendState* blend = nullptr;
        FLOAT blend_factor[4] = {};
        UINT sample_mask = 0;
        ID3D11DepthStencilState* depth = nullptr;
        UINT stencil_ref = 0;
        ID3D11RenderTargetView* rtvs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
        ID3D11DepthStencilView* dsv = nullptr;
        ID3D11ShaderResourceView* ps_srvs[kTextureSlots] = {};
        ID3D11SamplerState* ps_sampler = nullptr;
        ID3D11Buffer* vs_cb[2] = {};
        ID3D11Buffer* ps_cb = nullptr;
        ID3D11PixelShader* ps = nullptr;
        ID3D11VertexShader* vs = nullptr;
        ID3D11GeometryShader* gs = nullptr;
        ID3D11HullShader* hs = nullptr;
        ID3D11DomainShader* ds = nullptr;
        UINT ps_instance_count = 0;
        UINT vs_instance_count = 0;
        UINT gs_instance_count = 0;
        ID3D11ClassInstance* ps_instances[256] = {};
        ID3D11ClassInstance* vs_instances[256] = {};
        ID3D11ClassInstance* gs_instances[256] = {};
        D3D11_PRIMITIVE_TOPOLOGY topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
        ID3D11Buffer* ib = nullptr;
        DXGI_FORMAT ib_format = DXGI_FORMAT_UNKNOWN;
        UINT ib_offset = 0;
        ID3D11Buffer* vb = nullptr;
        UINT vb_stride = 0;
        UINT vb_offset = 0;
        ID3D11InputLayout* layout = nullptr;
    };

    ID3D11Device* g_device = nullptr;
    ID3D11DeviceContext* g_context = nullptr;
    bool g_ready = false;
    std::string g_error = "not initialized";

    struct Model
    {
        bool loaded = false;
        ID3D11Buffer* vertex_buffer = nullptr;
        ID3D11Buffer* index_buffer = nullptr;
        std::vector<ID3D11ShaderResourceView*> textures;
        std::vector<Submesh> submeshes;
        JointPoint joints[kMaxBones];
        const ClipKey* clip = nullptr;
        uint32_t palette_size = 0;
        uint32_t frame_count = 0;
        float clip_fps = 30.0f;
    };
    Model g_models[2];
    int g_active = 0;
    Model& M() { return g_models[g_active]; }
    ID3D11Buffer* g_constants = nullptr;
    ID3D11Buffer* g_skin_constants = nullptr;
    ID3D11InputLayout* g_layout = nullptr;
    ID3D11VertexShader* g_vs = nullptr;
    ID3D11PixelShader* g_ps = nullptr;
    ID3D11VertexShader* g_shadow_vs = nullptr;
    ID3D11PixelShader* g_shadow_ps = nullptr;
    ID3D11SamplerState* g_sampler = nullptr;
    ID3D11RasterizerState* g_raster = nullptr;
    ID3D11DepthStencilState* g_depth_on = nullptr;
    ID3D11DepthStencilState* g_depth_off = nullptr;
    ID3D11BlendState* g_blend_alpha = nullptr;
    ID3D11BlendState* g_blend_premultiplied = nullptr;
    ID3D11PixelShader* g_silhouette_ps = nullptr;

    constexpr const char* kSilhouetteSource = R"(
struct PS_INPUT { float4 pos : SV_POSITION; float4 col : COLOR0; float2 uv : TEXCOORD0; };
sampler sampler0;
Texture2D texture0;
float4 main(PS_INPUT input) : SV_Target
{
    float a = texture0.Sample(sampler0, input.uv).a * input.col.a;
    return float4(input.col.rgb * a, a);
}
)";

    void CreateSilhouetteShader()
    {
        ID3DBlob* code = nullptr;
        ID3DBlob* errors = nullptr;
        if (SUCCEEDED(D3DCompile(kSilhouetteSource, std::strlen(kSilhouetteSource), "Silhouette", nullptr, nullptr, "main", "ps_4_0",
                                 D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors)))
            g_device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &g_silhouette_ps);
        if (code) code->Release();
        if (errors) errors->Release();
    }

    SkinConstants g_skin = {};

    UINT g_target_w = 0;
    UINT g_target_h = 0;
    UINT g_samples = 1;
    ID3D11Texture2D* g_color = nullptr;
    ID3D11RenderTargetView* g_color_rtv = nullptr;
    ID3D11Texture2D* g_depth = nullptr;
    ID3D11DepthStencilView* g_dsv = nullptr;
    ID3D11Texture2D* g_resolved = nullptr;
    ID3D11ShaderResourceView* g_resolved_srv = nullptr;

    float g_view_proj[16] = {};
    Vec g_eye;
    Vec g_right;
    Vec g_up;
    Vec g_forward;
    ImVec2 g_viewport(0.0f, 0.0f);

    template <class T>
    void SafeRelease(T*& p)
    {
        if (p)
        {
            p->Release();
            p = nullptr;
        }
    }

    float Dot(const Vec& a, const Vec& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    Vec Cross(const Vec& a, const Vec& b) { return Vec(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
    Vec Normalize(const Vec& v)
    {
        const float len = v.Length();
        return len > 1e-6f ? v * (1.0f / len) : v;
    }

    class Reader
    {
    public:
        Reader(const unsigned char* data, size_t size) : data_(data), size_(size) {}

        template <class T>
        bool Read(T& out)
        {
            if (pos_ + sizeof(T) > size_)
                return false;
            std::memcpy(&out, data_ + pos_, sizeof(T));
            pos_ += sizeof(T);
            return true;
        }

        const unsigned char* Take(size_t bytes)
        {
            if (pos_ + bytes > size_)
                return nullptr;
            const unsigned char* p = data_ + pos_;
            pos_ += bytes;
            return p;
        }

        void Align4() { pos_ = (pos_ + 3) & ~static_cast<size_t>(3); }

    private:
        const unsigned char* data_;
        size_t size_;
        size_t pos_ = 0;
    };

    bool Decode(IWICImagingFactory* factory, const unsigned char* data, UINT size, std::vector<unsigned char>& pixels, UINT& width, UINT& height)
    {
        IWICStream* stream = nullptr;
        IWICBitmapDecoder* decoder = nullptr;
        IWICBitmapFrameDecode* frame = nullptr;
        IWICFormatConverter* converter = nullptr;
        HRESULT hr = factory->CreateStream(&stream);
        if (SUCCEEDED(hr)) hr = stream->InitializeFromMemory(const_cast<BYTE*>(data), size);
        if (SUCCEEDED(hr)) hr = factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnLoad, &decoder);
        if (SUCCEEDED(hr)) hr = decoder->GetFrame(0, &frame);
        if (SUCCEEDED(hr)) hr = factory->CreateFormatConverter(&converter);
        if (SUCCEEDED(hr)) hr = converter->Initialize(frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom);
        if (SUCCEEDED(hr)) hr = converter->GetSize(&width, &height);
        if (SUCCEEDED(hr))
        {
            pixels.resize(static_cast<size_t>(width) * height * 4);
            hr = converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(pixels.size()), pixels.data());
        }
        SafeRelease(converter);
        SafeRelease(frame);
        SafeRelease(decoder);
        SafeRelease(stream);
        return SUCCEEDED(hr) && width > 0 && height > 0;
    }

    float SrgbToLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
    float LinearToSrgb(float c) { return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f; }

    ID3D11ShaderResourceView* CreateTexture(std::vector<unsigned char> top, UINT width, UINT height, bool srgb)
    {
        static float to_linear[256];
        static bool lut_ready = false;
        if (!lut_ready)
        {
            for (int i = 0; i < 256; ++i)
                to_linear[i] = SrgbToLinear(i / 255.0f);
            lut_ready = true;
        }

        std::vector<std::vector<unsigned char>> levels;
        std::vector<UINT> widths;
        levels.push_back(std::move(top));
        widths.push_back(width);
        UINT w = width;
        UINT h = height;
        while (w > 1 || h > 1)
        {
            const UINT nw = std::max(1u, w / 2);
            const UINT nh = std::max(1u, h / 2);
            const std::vector<unsigned char>& src = levels.back();
            std::vector<unsigned char> dst(static_cast<size_t>(nw) * nh * 4);
            for (UINT y = 0; y < nh; ++y)
            {
                const UINT y0 = std::min(y * 2, h - 1);
                const UINT y1 = std::min(y * 2 + 1, h - 1);
                for (UINT x = 0; x < nw; ++x)
                {
                    const UINT x0 = std::min(x * 2, w - 1);
                    const UINT x1 = std::min(x * 2 + 1, w - 1);
                    const unsigned char* p[4] = { &src[(y0 * w + x0) * 4], &src[(y0 * w + x1) * 4], &src[(y1 * w + x0) * 4], &src[(y1 * w + x1) * 4] };
                    unsigned char* out = &dst[(static_cast<size_t>(y) * nw + x) * 4];
                    for (int c = 0; c < 4; ++c)
                    {
                        if (srgb && c < 3)
                        {
                            const float lin = (to_linear[p[0][c]] + to_linear[p[1][c]] + to_linear[p[2][c]] + to_linear[p[3][c]]) * 0.25f;
                            out[c] = static_cast<unsigned char>(std::clamp(LinearToSrgb(lin), 0.0f, 1.0f) * 255.0f + 0.5f);
                        }
                        else
                        {
                            out[c] = static_cast<unsigned char>((p[0][c] + p[1][c] + p[2][c] + p[3][c] + 2) / 4);
                        }
                    }
                }
            }
            levels.push_back(std::move(dst));
            widths.push_back(nw);
            w = nw;
            h = nh;
        }

        std::vector<D3D11_SUBRESOURCE_DATA> init(levels.size());
        for (size_t i = 0; i < levels.size(); ++i)
        {
            init[i].pSysMem = levels[i].data();
            init[i].SysMemPitch = widths[i] * 4;
        }

        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = static_cast<UINT>(levels.size());
        desc.ArraySize = 1;
        desc.Format = srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        ID3D11Texture2D* texture = nullptr;
        ID3D11ShaderResourceView* srv = nullptr;
        if (SUCCEEDED(g_device->CreateTexture2D(&desc, init.data(), &texture)))
            g_device->CreateShaderResourceView(texture, nullptr, &srv);
        SafeRelease(texture);
        return srv;
    }

    ID3DBlob* Compile(const char* entry, const char* target)
    {
        ID3DBlob* code = nullptr;
        ID3DBlob* errors = nullptr;
        const HRESULT hr = D3DCompile(kShaderSource, std::strlen(kShaderSource), "ModelPreview", nullptr, nullptr, entry, target,
                                      D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
        if (FAILED(hr))
        {
            g_error = std::string("shader ") + entry + ": " + (errors ? static_cast<const char*>(errors->GetBufferPointer()) : "compile failed");
            SafeRelease(code);
        }
        SafeRelease(errors);
        return code;
    }

    bool CreatePipeline()
    {
        ID3DBlob* vs = Compile("vs_main", "vs_4_0");
        ID3DBlob* ps = Compile("ps_main", "ps_4_0");
        ID3DBlob* shadow_vs = Compile("shadow_vs", "vs_4_0");
        ID3DBlob* shadow_ps = Compile("shadow_ps", "ps_4_0");
        bool ok = vs && ps && shadow_vs && shadow_ps;
        if (ok)
        {
            const D3D11_INPUT_ELEMENT_DESC layout[] = {
                { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
                { "NORMAL", 0, DXGI_FORMAT_R8G8B8A8_SNORM, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
                { "TANGENT", 0, DXGI_FORMAT_R8G8B8A8_SNORM, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0 },
                { "TEXCOORD", 0, DXGI_FORMAT_R16G16_FLOAT, 0, 20, D3D11_INPUT_PER_VERTEX_DATA, 0 },
                { "BLENDINDICES", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
                { "BLENDWEIGHT", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 28, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            };
            ok = SUCCEEDED(g_device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &g_vs)) &&
                 SUCCEEDED(g_device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &g_ps)) &&
                 SUCCEEDED(g_device->CreateVertexShader(shadow_vs->GetBufferPointer(), shadow_vs->GetBufferSize(), nullptr, &g_shadow_vs)) &&
                 SUCCEEDED(g_device->CreatePixelShader(shadow_ps->GetBufferPointer(), shadow_ps->GetBufferSize(), nullptr, &g_shadow_ps)) &&
                 SUCCEEDED(g_device->CreateInputLayout(layout, static_cast<UINT>(std::size(layout)), vs->GetBufferPointer(), vs->GetBufferSize(), &g_layout));
            if (!ok)
                g_error = "shader objects";
        }
        SafeRelease(vs);
        SafeRelease(ps);
        SafeRelease(shadow_vs);
        SafeRelease(shadow_ps);
        if (!ok)
            return false;

        D3D11_BUFFER_DESC cb{};
        cb.ByteWidth = sizeof(SceneConstants);
        cb.Usage = D3D11_USAGE_DYNAMIC;
        cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        cb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        D3D11_BUFFER_DESC skin_cb = cb;
        skin_cb.ByteWidth = sizeof(SkinConstants);

        D3D11_SAMPLER_DESC sampler{};
        sampler.Filter = D3D11_FILTER_ANISOTROPIC;
        sampler.MaxAnisotropy = 8;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
        sampler.MaxLOD = D3D11_FLOAT32_MAX;

        D3D11_RASTERIZER_DESC raster{};
        raster.FillMode = D3D11_FILL_SOLID;
        raster.CullMode = D3D11_CULL_NONE;
        raster.FrontCounterClockwise = TRUE;
        raster.DepthClipEnable = TRUE;
        raster.MultisampleEnable = TRUE;

        D3D11_DEPTH_STENCIL_DESC depth_on{};
        depth_on.DepthEnable = TRUE;
        depth_on.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        depth_on.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
        D3D11_DEPTH_STENCIL_DESC depth_off{};
        depth_off.DepthEnable = FALSE;
        depth_off.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        depth_off.DepthFunc = D3D11_COMPARISON_ALWAYS;

        D3D11_BLEND_DESC alpha{};
        alpha.RenderTarget[0].BlendEnable = TRUE;
        alpha.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
        alpha.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        alpha.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        alpha.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        alpha.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        alpha.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        alpha.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        D3D11_BLEND_DESC premultiplied = alpha;
        premultiplied.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;

        if (FAILED(g_device->CreateBuffer(&cb, nullptr, &g_constants)) ||
            FAILED(g_device->CreateBuffer(&skin_cb, nullptr, &g_skin_constants)) ||
            FAILED(g_device->CreateSamplerState(&sampler, &g_sampler)) ||
            FAILED(g_device->CreateRasterizerState(&raster, &g_raster)) ||
            FAILED(g_device->CreateDepthStencilState(&depth_on, &g_depth_on)) ||
            FAILED(g_device->CreateDepthStencilState(&depth_off, &g_depth_off)) ||
            FAILED(g_device->CreateBlendState(&alpha, &g_blend_alpha)) ||
            FAILED(g_device->CreateBlendState(&premultiplied, &g_blend_premultiplied)))
        {
            g_error = "pipeline states";
            return false;
        }
        return true;
    }

    void KeyToRotation(const ClipKey& k, float q[4])
    {
        for (int i = 0; i < 4; ++i)
            q[i] = k.rotation[i] / 32767.0f;
    }

    void WriteMatrix(float* m, const float q[4], const float t[3])
    {
        const float len = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
        const float s = len > 1e-6f ? 1.0f / len : 0.0f;
        const float x = q[0] * s, y = q[1] * s, z = q[2] * s, w = q[3] * s;
        const float rows[12] = {
            1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), t[0],
            2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), t[1],
            2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y), t[2],
        };
        std::memcpy(m, rows, sizeof(rows));
    }

    void SampleClip(float seconds)
    {
        if (!M().clip || M().frame_count == 0)
            return;
        const float position = std::fmod(std::max(seconds, 0.0f) * M().clip_fps, static_cast<float>(M().frame_count));
        const uint32_t f0 = std::min(static_cast<uint32_t>(position), M().frame_count - 1);
        const uint32_t f1 = (f0 + 1) % M().frame_count;
        const float blend = position - static_cast<float>(f0);
        const ClipKey* a = M().clip + static_cast<size_t>(f0) * M().palette_size;
        const ClipKey* b = M().clip + static_cast<size_t>(f1) * M().palette_size;
        for (uint32_t j = 0; j < M().palette_size; ++j)
        {
            float qa[4], qb[4], q[4], t[3];
            KeyToRotation(a[j], qa);
            KeyToRotation(b[j], qb);
            const float sign = (qa[0] * qb[0] + qa[1] * qb[1] + qa[2] * qb[2] + qa[3] * qb[3]) < 0.0f ? -1.0f : 1.0f;
            for (int i = 0; i < 4; ++i)
                q[i] = qa[i] + (qb[i] * sign - qa[i]) * blend;
            for (int i = 0; i < 3; ++i)
                t[i] = a[j].translation[i] + (b[j].translation[i] - a[j].translation[i]) * blend;
            WriteMatrix(g_skin.bones[j], q, t);
        }
    }

    bool LoadModel(uint16_t resource_id)
    {
        const unsigned char* blob = nullptr;
        size_t blob_size = 0;
        if (!Resource::FindRcData(resource_id, blob, blob_size))
        {
            g_error = "model resource";
            return false;
        }
        Reader r(blob, blob_size);
        char magic[4] = {};
        uint32_t vertex_count = 0, index_count = 0, submesh_count = 0, texture_count = 0, joint_count = 0;
        float bounds[6] = {};
        if (!r.Read(magic) || std::memcmp(magic, "CHM2", 4) != 0 || !r.Read(vertex_count) || !r.Read(index_count) ||
            !r.Read(submesh_count) || !r.Read(texture_count) || !r.Read(joint_count) || !r.Read(M().palette_size) ||
            !r.Read(M().frame_count) || !r.Read(M().clip_fps) || !r.Read(bounds) || M().palette_size > kMaxPalette)
        {
            g_error = "model header";
            return false;
        }

        for (uint32_t i = 0; i < submesh_count; ++i)
        {
            Submesh m;
            uint32_t flags = 0;
            int32_t textures[kTextureSlots] = {};
            if (!r.Read(m.start) || !r.Read(m.count) || !r.Read(textures) || !r.Read(m.color) || !r.Read(flags))
            {
                g_error = "model submeshes";
                return false;
            }
            for (UINT t = 0; t < kTextureSlots; ++t)
                m.textures[t] = textures[t];
            M().submeshes.push_back(m);
        }

        for (uint32_t i = 0; i < joint_count; ++i)
        {
            int32_t id = 0;
            int32_t slot = 0;
            float pos[3] = {};
            if (!r.Read(id) || !r.Read(slot) || !r.Read(pos))
            {
                g_error = "model joints";
                return false;
            }
            if (id >= 0 && id < kMaxBones && slot >= 0 && slot < static_cast<int32_t>(M().palette_size))
                M().joints[id] = { slot, Vec(pos[0], pos[1], pos[2]) };
        }

        M().clip = reinterpret_cast<const ClipKey*>(r.Take(static_cast<size_t>(M().frame_count) * M().palette_size * sizeof(ClipKey)));
        const unsigned char* vertices = r.Take(static_cast<size_t>(vertex_count) * kVertexStride);
        const unsigned char* indices = r.Take(static_cast<size_t>(index_count) * sizeof(uint16_t));
        r.Align4();
        if (!M().clip || !vertices || !indices)
        {
            g_error = "model geometry";
            return false;
        }
        SampleClip(0.0f);

        D3D11_BUFFER_DESC desc{};
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.ByteWidth = vertex_count * kVertexStride;
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA init{ vertices, 0, 0 };
        if (FAILED(g_device->CreateBuffer(&desc, &init, &M().vertex_buffer)))
        {
            g_error = "vertex buffer";
            return false;
        }
        desc.ByteWidth = index_count * static_cast<UINT>(sizeof(uint16_t));
        desc.BindFlags = D3D11_BIND_INDEX_BUFFER;
        init.pSysMem = indices;
        if (FAILED(g_device->CreateBuffer(&desc, &init, &M().index_buffer)))
        {
            g_error = "index buffer";
            return false;
        }

        const HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        IWICImagingFactory* factory = nullptr;
        CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
        for (uint32_t i = 0; i < texture_count; ++i)
        {
            uint32_t flags = 0;
            uint32_t size = 0;
            const unsigned char* data = (r.Read(flags) && r.Read(size)) ? r.Take(size) : nullptr;
            r.Align4();
            std::vector<unsigned char> pixels;
            UINT w = 0;
            UINT h = 0;
            ID3D11ShaderResourceView* srv = nullptr;
            if (data && factory && Decode(factory, data, size, pixels, w, h))
                srv = CreateTexture(std::move(pixels), w, h, (flags & 1u) != 0);
            M().textures.push_back(srv);
        }
        SafeRelease(factory);
        if (SUCCEEDED(co))
            CoUninitialize();
        M().loaded = true;
        return true;
    }

    void ReleaseTarget()
    {
        SafeRelease(g_resolved_srv);
        SafeRelease(g_resolved);
        SafeRelease(g_dsv);
        SafeRelease(g_depth);
        SafeRelease(g_color_rtv);
        SafeRelease(g_color);
        g_target_w = g_target_h = 0;
    }

    bool EnsureTarget(UINT width, UINT height)
    {
        if (g_resolved_srv && g_target_w == width && g_target_h == height)
            return true;
        ReleaseTarget();

        UINT quality = 0;
        g_samples = 4;
        if (FAILED(g_device->CheckMultisampleQualityLevels(DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, g_samples, &quality)) || quality == 0 ||
            FAILED(g_device->CheckMultisampleQualityLevels(DXGI_FORMAT_D32_FLOAT, g_samples, &quality)) || quality == 0)
            g_samples = 1;

        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        desc.SampleDesc.Count = g_samples;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET;
        bool ok = SUCCEEDED(g_device->CreateTexture2D(&desc, nullptr, &g_color)) &&
                  SUCCEEDED(g_device->CreateRenderTargetView(g_color, nullptr, &g_color_rtv));

        desc.Format = DXGI_FORMAT_D32_FLOAT;
        desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        ok = ok && SUCCEEDED(g_device->CreateTexture2D(&desc, nullptr, &g_depth)) &&
             SUCCEEDED(g_device->CreateDepthStencilView(g_depth, nullptr, &g_dsv));

        desc.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS;
        desc.SampleDesc.Count = 1;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
        srv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        srv.Texture2D.MipLevels = 1;
        ok = ok && SUCCEEDED(g_device->CreateTexture2D(&desc, nullptr, &g_resolved)) &&
             SUCCEEDED(g_device->CreateShaderResourceView(g_resolved, &srv, &g_resolved_srv));

        if (!ok)
        {
            ReleaseTarget();
            return false;
        }
        g_target_w = width;
        g_target_h = height;
        return true;
    }

    void BackupState(StateBackup& s)
    {
        ID3D11DeviceContext* c = g_context;
        s.scissor_count = s.viewport_count = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
        c->RSGetScissorRects(&s.scissor_count, s.scissors);
        c->RSGetViewports(&s.viewport_count, s.viewports);
        c->RSGetState(&s.raster);
        c->OMGetBlendState(&s.blend, s.blend_factor, &s.sample_mask);
        c->OMGetDepthStencilState(&s.depth, &s.stencil_ref);
        c->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, s.rtvs, &s.dsv);
        c->PSGetShaderResources(0, kTextureSlots, s.ps_srvs);
        c->PSGetSamplers(0, 1, &s.ps_sampler);
        c->VSGetConstantBuffers(0, 2, s.vs_cb);
        c->PSGetConstantBuffers(0, 1, &s.ps_cb);
        s.ps_instance_count = s.vs_instance_count = s.gs_instance_count = 256;
        c->PSGetShader(&s.ps, s.ps_instances, &s.ps_instance_count);
        c->VSGetShader(&s.vs, s.vs_instances, &s.vs_instance_count);
        c->GSGetShader(&s.gs, s.gs_instances, &s.gs_instance_count);
        c->HSGetShader(&s.hs, nullptr, nullptr);
        c->DSGetShader(&s.ds, nullptr, nullptr);
        c->IAGetPrimitiveTopology(&s.topology);
        c->IAGetIndexBuffer(&s.ib, &s.ib_format, &s.ib_offset);
        c->IAGetVertexBuffers(0, 1, &s.vb, &s.vb_stride, &s.vb_offset);
        c->IAGetInputLayout(&s.layout);
    }

    void RestoreState(StateBackup& s)
    {
        ID3D11DeviceContext* c = g_context;
        c->RSSetScissorRects(s.scissor_count, s.scissors);
        c->RSSetViewports(s.viewport_count, s.viewports);
        c->RSSetState(s.raster);
        c->OMSetBlendState(s.blend, s.blend_factor, s.sample_mask);
        c->OMSetDepthStencilState(s.depth, s.stencil_ref);
        c->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, s.rtvs, s.dsv);
        c->PSSetShaderResources(0, kTextureSlots, s.ps_srvs);
        c->PSSetSamplers(0, 1, &s.ps_sampler);
        c->VSSetConstantBuffers(0, 2, s.vs_cb);
        c->PSSetConstantBuffers(0, 1, &s.ps_cb);
        c->PSSetShader(s.ps, s.ps_instances, s.ps_instance_count);
        c->VSSetShader(s.vs, s.vs_instances, s.vs_instance_count);
        c->GSSetShader(s.gs, s.gs_instances, s.gs_instance_count);
        c->HSSetShader(s.hs, nullptr, 0);
        c->DSSetShader(s.ds, nullptr, 0);
        c->IASetPrimitiveTopology(s.topology);
        c->IASetIndexBuffer(s.ib, s.ib_format, s.ib_offset);
        c->IASetVertexBuffers(0, 1, &s.vb, &s.vb_stride, &s.vb_offset);
        c->IASetInputLayout(s.layout);

        SafeRelease(s.raster);
        SafeRelease(s.blend);
        SafeRelease(s.depth);
        for (auto*& rtv : s.rtvs) SafeRelease(rtv);
        SafeRelease(s.dsv);
        for (auto*& srv : s.ps_srvs) SafeRelease(srv);
        SafeRelease(s.ps_sampler);
        for (auto*& cb : s.vs_cb) SafeRelease(cb);
        SafeRelease(s.ps_cb);
        SafeRelease(s.ps);
        SafeRelease(s.vs);
        SafeRelease(s.gs);
        SafeRelease(s.hs);
        SafeRelease(s.ds);
        for (UINT i = 0; i < s.ps_instance_count; ++i) SafeRelease(s.ps_instances[i]);
        for (UINT i = 0; i < s.vs_instance_count; ++i) SafeRelease(s.vs_instances[i]);
        for (UINT i = 0; i < s.gs_instance_count; ++i) SafeRelease(s.gs_instances[i]);
        SafeRelease(s.ib);
        SafeRelease(s.vb);
        SafeRelease(s.layout);
    }

    void UploadSkin()
    {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(g_context->Map(g_skin_constants, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
            return;
        std::memcpy(mapped.pData, &g_skin, sizeof(g_skin));
        g_context->Unmap(g_skin_constants, 0);
    }

    void UploadConstants(const Submesh* mesh)
    {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(g_context->Map(g_constants, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
            return;
        SceneConstants* c = static_cast<SceneConstants*>(mapped.pData);
        std::memcpy(c->view_proj, g_view_proj, sizeof(g_view_proj));
        const Vec* axes[4] = { &g_eye, &g_right, &g_up, &g_forward };
        float* dst[4] = { c->eye, c->right, c->up, c->forward };
        for (int i = 0; i < 4; ++i)
        {
            dst[i][0] = axes[i]->x;
            dst[i][1] = axes[i]->y;
            dst[i][2] = axes[i]->z;
            dst[i][3] = 0.0f;
        }
        for (int i = 0; i < 4; ++i)
        {
            c->base_color[i] = mesh ? mesh->color[i] : 1.0f;
            c->rim[i] = kRimColor[i];
            c->flags[i] = 0.0f;
        }
        if (mesh)
            for (UINT t = 0; t < kTextureSlots; ++t)
                c->flags[t] = (mesh->textures[t] >= 0 && mesh->textures[t] < static_cast<int>(M().textures.size()) && M().textures[mesh->textures[t]]) ? 1.0f : 0.0f;
        g_context->Unmap(g_constants, 0);
    }
}

namespace
{
    void ReleaseModel(Model& m)
    {
        for (auto*& texture : m.textures)
            SafeRelease(texture);
        SafeRelease(m.vertex_buffer);
        SafeRelease(m.index_buffer);
        m = Model();
    }
}

bool ModelPreview::Init(ID3D11Device* device, ID3D11DeviceContext* context)
{
    Shutdown();
    g_device = device;
    g_context = context;
    g_error.clear();
    if (!g_device || !g_context)
    {
        g_error = "no device";
        return false;
    }
    g_active = kModelCT;
    if (!LoadModel(kModelResourceId) || !CreatePipeline())
    {
        const std::string error = g_error;
        Shutdown();
        g_error = error;
        return false;
    }
    g_active = kModelT;
    if (!LoadModel(kModelResourceIdT))
        ReleaseModel(g_models[kModelT]);
    g_active = kModelCT;
    g_error.clear();
    CreateSilhouetteShader();
    g_ready = true;
    return true;
}

void ModelPreview::SetModel(int which)
{
    if (which >= 0 && which < 2 && g_models[which].loaded)
        g_active = which;
}

void ModelPreview::Shutdown()
{
    g_ready = false;
    ReleaseTarget();
    for (Model& m : g_models)
        ReleaseModel(m);
    g_active = kModelCT;
    SafeRelease(g_constants);
    SafeRelease(g_skin_constants);
    SafeRelease(g_layout);
    SafeRelease(g_vs);
    SafeRelease(g_ps);
    SafeRelease(g_shadow_vs);
    SafeRelease(g_shadow_ps);
    SafeRelease(g_sampler);
    SafeRelease(g_raster);
    SafeRelease(g_depth_on);
    SafeRelease(g_depth_off);
    SafeRelease(g_blend_alpha);
    SafeRelease(g_blend_premultiplied);
    SafeRelease(g_silhouette_ps);
    g_device = nullptr;
    g_context = nullptr;
    g_error = "not initialized";
}

const char* ModelPreview::Error()
{
    return g_ready ? nullptr : g_error.c_str();
}

void ModelPreview::SetCamera(float yaw, float pitch, const ImVec2& viewport_size)
{
    g_viewport = ImVec2(std::floor(viewport_size.x), std::floor(viewport_size.y));
    const float cy = std::cos(yaw * kDegToRad);
    const float sy = std::sin(yaw * kDegToRad);
    const float cp = std::cos(pitch * kDegToRad);
    const float sp = std::sin(pitch * kDegToRad);
    const Vec target(0.0f, 0.0f, kTargetZ);
    g_eye = Vec(target.x + cp * cy * kDistance, target.y + cp * sy * kDistance, target.z + sp * kDistance);
    g_forward = Normalize(target - g_eye);
    g_right = Normalize(Cross(g_forward, Vec(0.0f, 0.0f, 1.0f)));
    g_up = Cross(g_right, g_forward);

    const float aspect = g_viewport.y > 0.0f ? g_viewport.x / g_viewport.y : 1.0f;
    const float ys = 1.0f / std::tan(kFovY * kDegToRad * 0.5f);
    const float xs = ys / aspect;
    const float q = kFarZ / (kFarZ - kNearZ);
    const Vec& r = g_right;
    const Vec& u = g_up;
    const Vec& f = g_forward;
    const float m[16] = {
        xs * r.x, xs * r.y, xs * r.z, -xs * Dot(r, g_eye),
        ys * u.x, ys * u.y, ys * u.z, -ys * Dot(u, g_eye),
        q * f.x, q * f.y, q * f.z, -q * Dot(f, g_eye) - q * kNearZ,
        f.x, f.y, f.z, -Dot(f, g_eye),
    };
    std::memcpy(g_view_proj, m, sizeof(m));
}

ImTextureID ModelPreview::Render()
{
    if (!g_ready || g_viewport.x < 4.0f || g_viewport.y < 4.0f)
        return ImTextureID_Invalid;
    if (!EnsureTarget(static_cast<UINT>(g_viewport.x), static_cast<UINT>(g_viewport.y)))
        return ImTextureID_Invalid;

    static StateBackup state;
    BackupState(state);
    ID3D11DeviceContext* c = g_context;

    const float clear[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    c->OMSetRenderTargets(1, &g_color_rtv, g_dsv);
    c->ClearRenderTargetView(g_color_rtv, clear);
    c->ClearDepthStencilView(g_dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);
    D3D11_VIEWPORT viewport{ 0.0f, 0.0f, g_viewport.x, g_viewport.y, 0.0f, 1.0f };
    c->RSSetViewports(1, &viewport);
    c->RSSetState(g_raster);
    c->GSSetShader(nullptr, nullptr, 0);
    c->HSSetShader(nullptr, nullptr, 0);
    c->DSSetShader(nullptr, nullptr, 0);
    UploadSkin();
    ID3D11Buffer* vs_buffers[2] = { g_constants, g_skin_constants };
    c->VSSetConstantBuffers(0, 2, vs_buffers);
    c->PSSetConstantBuffers(0, 1, &g_constants);
    c->PSSetSamplers(0, 1, &g_sampler);

    UploadConstants(nullptr);
    c->IASetInputLayout(nullptr);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    c->VSSetShader(g_shadow_vs, nullptr, 0);
    c->PSSetShader(g_shadow_ps, nullptr, 0);
    c->OMSetBlendState(g_blend_alpha, nullptr, 0xFFFFFFFF);
    c->OMSetDepthStencilState(g_depth_off, 0);
    c->Draw(4, 0);

    const UINT stride = kVertexStride;
    const UINT offset = 0;
    c->IASetInputLayout(g_layout);
    c->IASetVertexBuffers(0, 1, &M().vertex_buffer, &stride, &offset);
    c->IASetIndexBuffer(M().index_buffer, DXGI_FORMAT_R16_UINT, 0);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->VSSetShader(g_vs, nullptr, 0);
    c->PSSetShader(g_ps, nullptr, 0);
    c->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
    c->OMSetDepthStencilState(g_depth_on, 0);
    for (const Submesh& mesh : M().submeshes)
    {
        UploadConstants(&mesh);
        ID3D11ShaderResourceView* views[kTextureSlots] = {};
        for (UINT t = 0; t < kTextureSlots; ++t)
            if (mesh.textures[t] >= 0 && mesh.textures[t] < static_cast<int>(M().textures.size()))
                views[t] = M().textures[mesh.textures[t]];
        c->PSSetShaderResources(0, kTextureSlots, views);
        c->DrawIndexed(mesh.count, mesh.start, 0);
    }

    ID3D11ShaderResourceView* no_views[kTextureSlots] = {};
    c->PSSetShaderResources(0, kTextureSlots, no_views);
    if (g_samples > 1)
        c->ResolveSubresource(g_resolved, 0, g_color, 0, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB);
    else
        c->CopyResource(g_resolved, g_color);

    RestoreState(state);
    return (ImTextureID)(intptr_t)g_resolved_srv;
}

bool ModelPreview::Project(const Vec& world, const ImVec2& origin, ImVec2& out)
{
    Vec screen;
    if (!Utils::WorldToScreen(world, screen, g_view_proj, g_viewport.x, g_viewport.y))
        return false;
    out = ImVec2(origin.x + screen.x, origin.y + screen.y);
    return true;
}

Vec ModelPreview::Bone(int id)
{
    if (id < 0 || id >= kMaxBones || M().joints[id].slot < 0)
        return Vec();
    const float* m = g_skin.bones[M().joints[id].slot];
    const Vec& p = M().joints[id].bind;
    return Vec(m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3],
                  m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7],
                  m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11]);
}

void ModelPreview::SetIdle(float time, float strength)
{
    SampleClip(strength > 0.0f ? time : 0.0f);
}

void ModelPreview::PremultipliedBlend(const ImDrawList*, const ImDrawCmd*)
{
    if (g_context && g_blend_premultiplied)
        g_context->OMSetBlendState(g_blend_premultiplied, nullptr, 0xFFFFFFFF);
}

bool ModelPreview::HasSilhouette()
{
    return g_ready && g_silhouette_ps;
}

void ModelPreview::SilhouetteBlend(const ImDrawList*, const ImDrawCmd*)
{
    if (!g_context || !g_blend_premultiplied || !g_silhouette_ps)
        return;
    g_context->OMSetBlendState(g_blend_premultiplied, nullptr, 0xFFFFFFFF);
    g_context->PSSetShader(g_silhouette_ps, nullptr, 0);
}
