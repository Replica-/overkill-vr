// Weapon models made in Blender (assets\blender), exported by export_weapons.py to
// weapons\*.owm next to the DLL. Model space: metres, -z forward, y up, origin at the grip.
//
// .owm: "OWM3", u32 vertex count, u32 index count, first index and index count of each part,
// struct Clip, struct Shot, vertices, u32 indices.

#include "weapons.h"
#include "input.h"
#include <d3dcompiler.h>
#include <stdio.h>
#include <string.h>
#include <vector>

static const char *const kWeaponFiles[kModelCount] = {
    "magnum", "gold_magnum", "hand_cannon", "pump_shotgun", "auto_shotgun",
    "machine_pistol", "assault_rifle", "minigun", "crossbow", "glove_left", "glove_right",
    "casings", "flash", "pointer",
};

struct Vertex {
    float pos[3], normal[3];
    BYTE color[4];     // linear-ish base colour, a = occlusion
    BYTE material[4];  // metal, roughness, glow, unused
};

struct Mesh {
    ID3D11Buffer *vb, *ib;
    UINT count;
    UINT part[PART_COUNT][2];  // first index, count
    Clip clip;
    Shot action;
    float rear;                // rear end of the bolt
};

struct Constants {
    float clip[16];   // model to clip, row vectors of a column-vector matrix
    float world[12];  // model to view
    float screen[4];  // fov l, r, u, d
    float shape[4];   // 1 / scale squared; w: nothing is drawn behind this z
    float lamp[4];    // muzzle flash in view space, brightness
    float glow[4];    // brightness, cover
};

static ID3D11Device *g_dev;
static ID3D11DeviceContext *g_ctx;
static UINT g_w, g_h;
static Mesh g_mesh[kModelCount];
static ID3D11VertexShader *g_vs, *g_vsFull;
static ID3D11PixelShader *g_ps, *g_psCopy, *g_psGlow;
static ID3D11InputLayout *g_layout;
static ID3D11Buffer *g_constants;
static ID3D11Texture2D *g_env, *g_color, *g_colorFlat, *g_depth;
static ID3D11ShaderResourceView *g_envView, *g_colorView;
static ID3D11RenderTargetView *g_colorTarget;
static ID3D11DepthStencilView *g_depthView;
static ID3D11BlendState *g_over;
static ID3D11DepthStencilState *g_depthOn, *g_depthOff, *g_depthRead;
static ID3D11RasterizerState *g_raster;
static ID3D11SamplerState *g_sampler;

static const char kShader[] = R"(
cbuffer C : register(b0) { row_major float4x4 toClip; row_major float3x4 world; float4 lens; float4 shape, lamp, glow; };
Texture2D env : register(t0);
SamplerState smp : register(s0);
struct V { float3 p : POSITION; float3 n : NORMAL; float4 c : COLOR0; float4 m : COLOR1; };
struct P { float4 pos : SV_Position; float3 v : V; float3 n : N; float4 c : C; float4 m : M; float z : Z; };

P vs(V i) {
    P o;
    o.pos = mul(toClip, float4(i.p, 1));
    o.v = mul(world, float4(i.p, 1));
    o.n = mul((float3x3)world, i.n * shape.xyz);
    o.z = shape.w - i.p.z;
    o.c = i.c; o.m = i.m;
    return o;
}

float2 uvOf(float3 d) {            // where a view direction falls in the eye image
    float z = max(-d.z, 0.25);
    float2 t = d.xy / z;
    return saturate(float2((t.x - lens.x) / (lens.y - lens.x), (lens.z - t.y) / (lens.z - lens.w)));
}
float3 scene(float3 d, float mip) { float3 c = env.SampleLevel(smp, uvOf(d), mip).rgb; return c * c; }

float4 psGlow(P i) : SV_Target {   // brightest where the surface faces the eye, so it has no outline
    float nv = saturate(dot(normalize(i.n), normalize(-i.v)));
    float a = pow(nv + 1e-4, i.m.y * 8) * glow.x;
    return float4(i.c.rgb * a * i.m.x * lerp(1.4, 1, glow.y), a * glow.y);
}

float4 ps(P i) : SV_Target {
    clip(i.z);
    float3 n = normalize(i.n), v = normalize(-i.v);
    float metal = i.m.x, rough = max(i.m.y, 0.08);
    float3 base = i.c.rgb * i.c.rgb;
    float3 f0 = lerp(0.04.xxx, base, metal);
    float3 room = scene(float3(0, 0, -1), 9) + 0.02;
    float3 light = room * (0.75 + 0.45 * n.y);
    float3 colour = base * (1 - metal) * light;
    float3 key = normalize(float3(0.35, 0.85, 0.4)), keyColour = room * 2.2;
    float nl = saturate(dot(n, key)), nv = saturate(dot(n, v)) + 1e-3;
    float3 h = normalize(key + v);
    float a = rough * rough, a2 = a * a, nh = saturate(dot(n, h));
    float d = a2 / (3.14159 * pow(nh * nh * (a2 - 1) + 1, 2));
    float k = (rough + 1) * (rough + 1) / 8;
    float g = 1 / (4 * (nl * (1 - k) + k) * (nv * (1 - k) + k));
    float3 fh = f0 + (1 - f0) * pow(1 - saturate(dot(h, v)), 5);
    colour += (base * (1 - metal) / 3.14159 + d * g * fh) * nl * keyColour;
    float3 r = reflect(-v, n);
    if (r.z > 0) r.z = -r.z;       // what is behind the player is not in the picture
    float3 fr = f0 + (max(1 - rough, f0) - f0) * pow(1 - nv, 5);
    colour += (scene(r, 3 + rough * 6) + 0.25 * room) * fr;
    float3 toLamp = lamp.xyz - i.v;
    float far2 = dot(toLamp, toLamp) + 0.004;
    float fall = lamp.w * 0.012 / far2;
    float3 ln = toLamp / sqrt(far2);
    colour += float3(1, 0.62, 0.28) * fall * (saturate(dot(n, ln)) * (base + f0) + pow(saturate(dot(n, normalize(ln + v))), 24) * f0 * 2);
    colour = colour * i.c.a;
    return float4(sqrt(saturate(colour)), 1);
}

struct Q { float4 pos : SV_Position; float2 uv : T; };
Q vsFull(uint i : SV_VertexID) {
    Q o; o.uv = float2((i << 1) & 2, i & 2);
    o.pos = float4(o.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return o;
}
float4 psCopy(Q i) : SV_Target { return env.SampleLevel(smp, i.uv, 0); }
)";

static ID3DBlob *Compile(const char *entry, const char *target)
{
    ID3DBlob *code = nullptr, *err = nullptr;
    if (FAILED(D3DCompile(kShader, sizeof kShader - 1, "weapon", nullptr, nullptr, entry, target,
                          D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err)))
        Log("shader %s: %s\n", entry, err ? (char *)err->GetBufferPointer() : "?");
    if (err) err->Release();
    return code;
}

static void Load(int i)
{
    char path[MAX_PATH];
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCSTR)&Load, &self);
    GetModuleFileNameA(self, path, sizeof path);
    char *slash = strrchr(path, '\\');
    snprintf(slash + 1, path + sizeof path - slash - 1, "overkill_vr\\%s.owm", kWeaponFiles[i]);
    FILE *f = fopen(path, "rb");
    if (!f) {
        Log("weapon model missing: %s\n", path);
        return;
    }
    char magic[4];
    UINT n[2];
    if (fread(magic, 4, 1, f) == 1 && !memcmp(magic, "OWM3", 4) && fread(n, 4, 2, f) == 2 && n[0] < 2000000 &&
        n[1] < 6000000 && fread(g_mesh[i].part, sizeof g_mesh[i].part, 1, f) == 1 &&
        fread(&g_mesh[i].clip, sizeof(Clip), 1, f) == 1 && fread(&g_mesh[i].action, sizeof(Shot), 1, f) == 1) {
        std::vector<Vertex> v(n[0]);
        std::vector<UINT> ix(n[1]);
        if (fread(v.data(), sizeof(Vertex), n[0], f) == n[0] && fread(ix.data(), 4, n[1], f) == n[1]) {
            D3D11_BUFFER_DESC d = { (UINT)(n[0] * sizeof(Vertex)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER };
            D3D11_SUBRESOURCE_DATA s = { v.data() };
            g_dev->CreateBuffer(&d, &s, &g_mesh[i].vb);
            d.ByteWidth = n[1] * 4;
            d.BindFlags = D3D11_BIND_INDEX_BUFFER;
            s.pSysMem = ix.data();
            g_dev->CreateBuffer(&d, &s, &g_mesh[i].ib);
            g_mesh[i].count = n[1];
            const UINT *bolt = g_mesh[i].part[PART_BOLT];
            g_mesh[i].rear = -100;
            for (UINT k = 0; k < bolt[1]; k++) g_mesh[i].rear = fmaxf(g_mesh[i].rear, v[ix[bolt[0] + k]].pos[2]);
        }
    }
    fclose(f);
    Log("weapon %s: %u triangles\n", kWeaponFiles[i], g_mesh[i].count / 3);
}

bool WeaponsStart(ID3D11Device *device, ID3D11DeviceContext *context, UINT width, UINT height)
{
    g_dev = device;
    g_ctx = context;
    g_w = width;
    g_h = height;
    ID3DBlob *vs = Compile("vs", "vs_4_0"), *ps = Compile("ps", "ps_4_0"), *vf = Compile("vsFull", "vs_4_0"),
             *pc = Compile("psCopy", "ps_4_0"), *pg = Compile("psGlow", "ps_4_0");
    if (!vs || !ps || !vf || !pc || !pg) return false;
    g_dev->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &g_vs);
    g_dev->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &g_ps);
    g_dev->CreateVertexShader(vf->GetBufferPointer(), vf->GetBufferSize(), nullptr, &g_vsFull);
    g_dev->CreatePixelShader(pc->GetBufferPointer(), pc->GetBufferSize(), nullptr, &g_psCopy);
    g_dev->CreatePixelShader(pg->GetBufferPointer(), pg->GetBufferSize(), nullptr, &g_psGlow);
    const D3D11_INPUT_ELEMENT_DESC layout[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 1, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 28, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };
    g_dev->CreateInputLayout(layout, 4, vs->GetBufferPointer(), vs->GetBufferSize(), &g_layout);
    vs->Release(); ps->Release(); vf->Release(); pc->Release(); pg->Release();

    D3D11_BUFFER_DESC cb = { sizeof(Constants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER };
    g_dev->CreateBuffer(&cb, nullptr, &g_constants);

    D3D11_TEXTURE2D_DESC t = {};
    t.Width = width;
    t.Height = height;
    t.ArraySize = 1;
    t.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    t.SampleDesc.Count = 1;
    t.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    t.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
    HRESULT hr = g_dev->CreateTexture2D(&t, nullptr, &g_env);  // all mip levels
    if (SUCCEEDED(hr)) hr = g_dev->CreateShaderResourceView(g_env, nullptr, &g_envView);
    t.MipLevels = 1;
    t.MiscFlags = 0;
    if (SUCCEEDED(hr)) hr = g_dev->CreateTexture2D(&t, nullptr, &g_colorFlat);
    if (SUCCEEDED(hr)) hr = g_dev->CreateShaderResourceView(g_colorFlat, nullptr, &g_colorView);
    t.SampleDesc.Count = 4;
    t.BindFlags = D3D11_BIND_RENDER_TARGET;
    if (SUCCEEDED(hr)) hr = g_dev->CreateTexture2D(&t, nullptr, &g_color);
    if (SUCCEEDED(hr)) hr = g_dev->CreateRenderTargetView(g_color, nullptr, &g_colorTarget);
    t.Format = DXGI_FORMAT_D32_FLOAT;
    t.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    if (SUCCEEDED(hr)) hr = g_dev->CreateTexture2D(&t, nullptr, &g_depth);
    if (SUCCEEDED(hr)) hr = g_dev->CreateDepthStencilView(g_depth, nullptr, &g_depthView);
    if (FAILED(hr)) {
        Log("weapon targets failed: %08lx\n", hr);
        return false;
    }

    D3D11_BLEND_DESC b = CD3D11_BLEND_DESC(D3D11_DEFAULT);
    b.RenderTarget[0] = { TRUE, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE,
                          D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL };
    g_dev->CreateBlendState(&b, &g_over);
    D3D11_DEPTH_STENCIL_DESC z = CD3D11_DEPTH_STENCIL_DESC(D3D11_DEFAULT);
    z.DepthEnable = FALSE;
    g_dev->CreateDepthStencilState(&z, &g_depthOff);
    z.DepthEnable = TRUE;
    z.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    z.DepthFunc = D3D11_COMPARISON_LESS;
    g_dev->CreateDepthStencilState(&z, &g_depthOn);
    z.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    g_dev->CreateDepthStencilState(&z, &g_depthRead);
    D3D11_RASTERIZER_DESC r = {};
    r.FillMode = D3D11_FILL_SOLID;
    r.CullMode = D3D11_CULL_BACK;
    r.FrontCounterClockwise = TRUE;
    r.DepthClipEnable = TRUE;
    r.MultisampleEnable = TRUE;
    g_dev->CreateRasterizerState(&r, &g_raster);
    D3D11_SAMPLER_DESC sd = {};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    g_dev->CreateSamplerState(&sd, &g_sampler);
    for (int i = 0; i < kModelCount; i++) Load(i);
    return true;
}

const Clip &WeaponClip(int model) { return g_mesh[model].clip; }
const Shot &WeaponAction(int model) { return g_mesh[model].action; }

static bool Glows(const WeaponItem &i) { return i.model == MODEL_FLASH || i.model == MODEL_POINTER; }

static void DrawPart(const WeaponItem &item, const Pose &eye, const Fov &f, const float *lamp);

void WeaponsDraw(ID3D11Texture2D *scene, ID3D11RenderTargetView *target, const Pose &eye, const Fov &f,
                 const WeaponItem *items, int count)
{
    if (count <= 0) return;
    g_ctx->CopySubresourceRegion(g_env, 0, 0, 0, 0, scene, 0, nullptr);
    g_ctx->GenerateMips(g_envView);

    const float clear[4] = {};
    D3D11_VIEWPORT vp = { 0, 0, (float)g_w, (float)g_h, 0, 1 };
    ID3D11ShaderResourceView *none = nullptr;
    g_ctx->ClearRenderTargetView(g_colorTarget, clear);
    g_ctx->ClearDepthStencilView(g_depthView, D3D11_CLEAR_DEPTH, 1, 0);
    g_ctx->OMSetRenderTargets(1, &g_colorTarget, g_depthView);
    g_ctx->OMSetDepthStencilState(g_depthOn, 0);
    g_ctx->OMSetBlendState(nullptr, nullptr, 0xffffffff);
    g_ctx->RSSetState(g_raster);
    g_ctx->RSSetViewports(1, &vp);
    g_ctx->IASetInputLayout(g_layout);
    g_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g_ctx->VSSetShader(g_vs, nullptr, 0);
    g_ctx->VSSetConstantBuffers(0, 1, &g_constants);
    g_ctx->PSSetShader(g_ps, nullptr, 0);
    g_ctx->PSSetConstantBuffers(0, 1, &g_constants);
    g_ctx->PSSetShaderResources(0, 1, &g_envView);
    g_ctx->PSSetSamplers(0, 1, &g_sampler);
    float lamp[4] = {};
    for (int i = 0; i < count; i++)
        if (items[i].light) {
            Vec3 p = Compose(Inverse(eye), Compose(items[i].pose, { { 0, 0, 0, 1 }, { 0, 0, -0.03f } })).p;
            lamp[0] = p.x;
            lamp[1] = p.y;
            lamp[2] = p.z;
            lamp[3] = items[i].fade * items[i].scale.x;
        }
    for (int i = 0; i < count; i++)
        if (!Glows(items[i])) DrawPart(items[i], eye, f, lamp);
    g_ctx->PSSetShader(g_psGlow, nullptr, 0);
    g_ctx->OMSetDepthStencilState(g_depthRead, 0);
    g_ctx->OMSetBlendState(g_over, nullptr, 0xffffffff);
    for (int i = 0; i < count; i++)
        if (Glows(items[i])) DrawPart(items[i], eye, f, lamp);

    // Resolve the antialiased weapon and lay it over the eye image.
    g_ctx->PSSetShaderResources(0, 1, &none);
    g_ctx->OMSetRenderTargets(1, &target, nullptr);
    g_ctx->ResolveSubresource(g_colorFlat, 0, g_color, 0, DXGI_FORMAT_B8G8R8A8_UNORM);
    g_ctx->OMSetDepthStencilState(g_depthOff, 0);
    g_ctx->OMSetBlendState(g_over, nullptr, 0xffffffff);
    g_ctx->RSSetState(nullptr);
    g_ctx->IASetInputLayout(nullptr);
    g_ctx->VSSetShader(g_vsFull, nullptr, 0);
    g_ctx->PSSetShader(g_psCopy, nullptr, 0);
    g_ctx->PSSetShaderResources(0, 1, &g_colorView);
    g_ctx->Draw(3, 0);
    g_ctx->PSSetShaderResources(0, 1, &none);
    ID3D11RenderTargetView *noTarget = nullptr;
    g_ctx->OMSetRenderTargets(1, &noTarget, nullptr);
}

static void DrawPart(const WeaponItem &item, const Pose &eye, const Fov &f, const float *lamp)
{
    const Mesh &mesh = g_mesh[item.model];
    if (!mesh.part[item.part][1]) return;
    Pose m = Compose(Inverse(eye), Compose(item.pose, { { 0, 0, 0, 1 }, { 0, 0, item.back } }));
    const Vec3 s = item.scale;
    Vec3 x = Rotate(m.q, { s.x, 0, 0 }), y = Rotate(m.q, { 0, s.y, 0 }), z = Rotate(m.q, { 0, 0, s.z });
    Constants c = {};
    const float w[12] = { x.x, y.x, z.x, m.p.x, x.y, y.y, z.y, m.p.y, x.z, y.z, z.z, m.p.z };
    memcpy(c.world, w, sizeof w);
    const float zn = 0.02f, zf = 200;
    const float p[16] = { 2 / (f.r - f.l), 0, (f.r + f.l) / (f.r - f.l), 0, 0, 2 / (f.u - f.d),
                          (f.u + f.d) / (f.u - f.d), 0, 0, 0, zf / (zn - zf), zn * zf / (zn - zf), 0, 0, -1, 0 };
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
            c.clip[i * 4 + j] = p[i * 4] * w[j] + p[i * 4 + 1] * w[4 + j] + p[i * 4 + 2] * w[8 + j] +
                                (j == 3 ? p[i * 4 + 3] : 0);
    c.screen[0] = f.l;
    c.screen[1] = f.r;
    c.screen[2] = f.u;
    c.screen[3] = f.d;
    c.shape[0] = 1 / (s.x * s.x);
    c.shape[1] = 1 / (s.y * s.y);
    c.shape[2] = 1 / (s.z * s.z);
    c.shape[3] = item.part == PART_BOLT && item.model < kWeaponCount ? mesh.rear - item.back + 1e-5f : 1000;
    memcpy(c.lamp, lamp, sizeof c.lamp);
    c.glow[0] = item.fade;
    c.glow[1] = item.cover;
    g_ctx->UpdateSubresource(g_constants, 0, nullptr, &c, 0, 0);
    UINT stride = sizeof(Vertex), zero = 0;
    g_ctx->IASetVertexBuffers(0, 1, &mesh.vb, &stride, &zero);
    g_ctx->IASetIndexBuffer(mesh.ib, DXGI_FORMAT_R32_UINT, 0);
    g_ctx->DrawIndexed(mesh.part[item.part][1], mesh.part[item.part][0], 0);
}
