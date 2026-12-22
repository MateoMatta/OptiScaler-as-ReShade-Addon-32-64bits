#include "pch.h"

#if defined(OPTISCALER_RESHADE_ADDON)
#include "AddonD3D11State.h"

#include <climits>
#include <cstring>
#include <d3dcompiler.h>

// E1.11c. See AddonD3D11State.h.
namespace
{
using Microsoft::WRL::ComPtr;

template <class T> void Append(std::vector<uint64_t>& out, T** objects, UINT count)
{
    for (UINT i = 0; i < count; ++i)
    {
        out.push_back(reinterpret_cast<uintptr_t>(objects[i]));
        if (objects[i] != nullptr)
        {
            objects[i]->Release();
            objects[i] = nullptr;
        }
    }
}

uint64_t Bits(float value)
{
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

// The six programmable stages share the getter shapes.
#define ADDON_STAGE(S, P, ShaderType)                                                                                            \
    {                                                                                                                            \
        ShaderType* shader = nullptr;                                                                                            \
        ID3D11ClassInstance* classes[D3D11_SHADER_MAX_INTERFACES] = {};                                                          \
        UINT classCount = D3D11_SHADER_MAX_INTERFACES;                                                                           \
        context->S##GetShader(&shader, classes, &classCount);                                                                    \
        std::vector<uint64_t> values;                                                                                            \
        Append(values, &shader, 1);                                                                                              \
        add(P, std::move(values));                                                                                               \
        values = {};                                                                                                             \
        Append(values, classes, classCount);                                                                                     \
        add(P "_class", std::move(values));                                                                                      \
        ID3D11ShaderResourceView* srvs[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT] = {};                                       \
        context->S##GetShaderResources(0, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, srvs);                                   \
        values = {};                                                                                                             \
        Append(values, srvs, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT);                                                      \
        add(P "_srv", std::move(values));                                                                                        \
        ID3D11SamplerState* samplers[D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT] = {};                                                \
        context->S##GetSamplers(0, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT, samplers);                                             \
        values = {};                                                                                                             \
        Append(values, samplers, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT);                                                         \
        add(P "_sampler", std::move(values));                                                                                    \
        ID3D11Buffer* buffers[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] = {};                                           \
        UINT first[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] = {};                                                      \
        UINT num[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT] = {};                                                        \
        context->S##GetConstantBuffers1(0, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT, buffers, first, num);              \
        std::vector<uint64_t> range;                                                                                             \
        for (UINT i = 0; i < D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT; ++i)                                             \
        {                                                                                                                        \
            /* the range of an empty slot is not meaningful */                                                                   \
            range.push_back(buffers[i] != nullptr ? first[i] : 0);                                                               \
            range.push_back(buffers[i] != nullptr ? num[i] : 0);                                                                 \
        }                                                                                                                        \
        values = {};                                                                                                             \
        Append(values, buffers, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT);                                              \
        add(P "_cb", std::move(values));                                                                                         \
        add(P "_cb_range", std::move(range));                                                                                    \
    }

UINT UavSlots(ID3D11DeviceContext1* context)
{
    ComPtr<ID3D11Device> device;
    context->GetDevice(&device);
    return device->GetFeatureLevel() >= D3D_FEATURE_LEVEL_11_1 ? D3D11_1_UAV_SLOT_COUNT : D3D11_PS_CS_UAV_REGISTER_COUNT;
}

bool Compile(const char* source, const char* entry, const char* target, ComPtr<ID3DBlob>& code)
{
    ComPtr<ID3DBlob> errors;
    return SUCCEEDED(D3DCompile(source, std::strlen(source), nullptr, nullptr, nullptr, entry, target, 0, 0, &code, &errors));
}
} // namespace

namespace AddonD3D11State
{
Fingerprint Capture(ID3D11DeviceContext1* context)
{
    Fingerprint out;
    const auto add = [&](const char* name, std::vector<uint64_t> values) { out.push_back({ name, std::move(values) }); };
    std::vector<uint64_t> values;

    // IA
    ID3D11InputLayout* layout = nullptr;
    context->IAGetInputLayout(&layout);
    Append(values, &layout, 1);
    add("ia_layout", std::move(values));
    ID3D11Buffer* vertex[D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT] = {};
    UINT strides[D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT] = {}, offsets[D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT] = {};
    context->IAGetVertexBuffers(0, D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT, vertex, strides, offsets);
    values = {};
    for (UINT i = 0; i < D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT; ++i)
    {
        values.push_back(vertex[i] != nullptr ? strides[i] : 0);
        values.push_back(vertex[i] != nullptr ? offsets[i] : 0);
    }
    Append(values, vertex, D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT);
    add("ia_vb", std::move(values));
    ID3D11Buffer* index = nullptr;
    DXGI_FORMAT indexFormat = DXGI_FORMAT_UNKNOWN;
    UINT indexOffset = 0;
    context->IAGetIndexBuffer(&index, &indexFormat, &indexOffset);
    values = {};
    if (index != nullptr)
        values = { static_cast<uint64_t>(indexFormat), indexOffset };
    Append(values, &index, 1);
    add("ia_ib", std::move(values));
    D3D11_PRIMITIVE_TOPOLOGY topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    context->IAGetPrimitiveTopology(&topology);
    add("ia_topology", { static_cast<uint64_t>(topology) });

    ADDON_STAGE(VS, "vs", ID3D11VertexShader)
    ADDON_STAGE(HS, "hs", ID3D11HullShader)
    ADDON_STAGE(DS, "ds", ID3D11DomainShader)
    ADDON_STAGE(GS, "gs", ID3D11GeometryShader)
    ADDON_STAGE(PS, "ps", ID3D11PixelShader)
    ADDON_STAGE(CS, "cs", ID3D11ComputeShader)

    const UINT uavSlots = UavSlots(context);
    ID3D11UnorderedAccessView* uavs[D3D11_1_UAV_SLOT_COUNT] = {};
    context->CSGetUnorderedAccessViews(0, uavSlots, uavs);
    values = {};
    Append(values, uavs, uavSlots);
    add("cs_uav", std::move(values));

    // SO (the API does not report the offsets)
    ID3D11Buffer* streamOut[D3D11_SO_BUFFER_SLOT_COUNT] = {};
    context->SOGetTargets(D3D11_SO_BUFFER_SLOT_COUNT, streamOut);
    values = {};
    Append(values, streamOut, D3D11_SO_BUFFER_SLOT_COUNT);
    add("so_target", std::move(values));

    // RS
    ID3D11RasterizerState* raster = nullptr;
    context->RSGetState(&raster);
    values = {};
    Append(values, &raster, 1);
    add("rs_state", std::move(values));
    D3D11_VIEWPORT viewports[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE] = {};
    UINT count = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    context->RSGetViewports(&count, viewports);
    values = {};
    for (UINT i = 0; i < count; ++i)
        for (const float v : { viewports[i].TopLeftX, viewports[i].TopLeftY, viewports[i].Width, viewports[i].Height,
                               viewports[i].MinDepth, viewports[i].MaxDepth })
            values.push_back(Bits(v));
    add("viewport", std::move(values));
    D3D11_RECT rects[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE] = {};
    count = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    context->RSGetScissorRects(&count, rects);
    values = {};
    for (UINT i = 0; i < count; ++i)
        for (const LONG v : { rects[i].left, rects[i].top, rects[i].right, rects[i].bottom })
            values.push_back(static_cast<uint64_t>(v));
    add("scissor", std::move(values));

    // OM
    ID3D11RenderTargetView* rtvs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
    ID3D11DepthStencilView* dsv = nullptr;
    context->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtvs, &dsv);
    values = {};
    Append(values, rtvs, D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT);
    add("om_rtv", std::move(values));
    values = {};
    Append(values, &dsv, 1);
    add("om_dsv", std::move(values));
    ID3D11UnorderedAccessView* omUavs[D3D11_1_UAV_SLOT_COUNT] = {};
    context->OMGetRenderTargetsAndUnorderedAccessViews(0, nullptr, nullptr, 0, uavSlots, omUavs);
    values = {};
    Append(values, omUavs, uavSlots);
    add("om_uav", std::move(values));
    ID3D11BlendState* blend = nullptr;
    FLOAT factor[4] = {};
    UINT mask = 0;
    context->OMGetBlendState(&blend, factor, &mask);
    values = { Bits(factor[0]), Bits(factor[1]), Bits(factor[2]), Bits(factor[3]), mask };
    Append(values, &blend, 1);
    add("blend", std::move(values));
    ID3D11DepthStencilState* depthState = nullptr;
    UINT stencil = 0;
    context->OMGetDepthStencilState(&depthState, &stencil);
    values = { stencil };
    Append(values, &depthState, 1);
    add("depth_state", std::move(values));

    ID3D11Predicate* predicate = nullptr;
    BOOL predicateValue = FALSE;
    context->GetPredication(&predicate, &predicateValue);
    values = {};
    if (predicate != nullptr)
        values = { static_cast<uint64_t>(predicateValue) };
    Append(values, &predicate, 1);
    add("predication", std::move(values));
    return out;
}

std::string Diff(const Fingerprint& before, const Fingerprint& after)
{
    std::string changed;
    for (size_t i = 0; i < before.size() || i < after.size(); ++i)
        if (i >= before.size() || i >= after.size() || before[i].values != after[i].values)
        {
            if (!changed.empty())
                changed += ',';
            changed += i < before.size() ? before[i].name : after[i].name;
        }
    return changed.empty() ? "none" : changed;
}

std::string Bound(const Fingerprint& state)
{
    std::string bound;
    for (const Group& group : state)
        for (const uint64_t value : group.values)
            if (value != 0)
            {
                if (!bound.empty())
                    bound += ',';
                bound += group.name;
                break;
            }
    return bound.empty() ? "none" : bound;
}

bool CreateContextState(ID3D11Device* device, ID3DDeviceContextState** state)
{
    ComPtr<ID3D11Device1> device1;
    if (device == nullptr || state == nullptr || FAILED(device->QueryInterface(IID_PPV_ARGS(&device1))))
        return false;
    const D3D_FEATURE_LEVEL level = device->GetFeatureLevel();
    const UINT flags = (device->GetCreationFlags() & D3D11_CREATE_DEVICE_SINGLETHREADED) != 0
                           ? D3D11_1_CREATE_DEVICE_CONTEXT_STATE_SINGLETHREADED
                           : 0;
    D3D_FEATURE_LEVEL chosen {};
    return SUCCEEDED(device1->CreateDeviceContextState(flags, &level, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device1), &chosen,
                                                       state)) &&
           *state != nullptr;
}

Scope::Scope(ID3D11DeviceContext1* context, ID3DDeviceContextState* state) : _context(context)
{
    _context->SwapDeviceContextState(state, &_previous);
}

Scope::~Scope()
{
    _context->ClearState(); // the private state object must not keep host resources alive
    _context->SwapDeviceContextState(_previous.Get(), nullptr);
}

bool Sentinels::Create(ID3D11Device* device)
{
    Release();
    static const char* const source =
        "cbuffer C : register(b0) { float4 k; };"
        "float4 vs_main(float3 p : POSITION) : SV_Position { return float4(p, 1) + k; }"
        "float4 ps_main() : SV_Target { return k; }"
        "RWStructuredBuffer<uint> u : register(u0);"
        "[numthreads(1,1,1)] void cs_main() { u[0] = 1; }";
    ComPtr<ID3DBlob> vs, ps, cs;
    if (!Compile(source, "vs_main", "vs_5_0", vs) || !Compile(source, "ps_main", "ps_5_0", ps) ||
        !Compile(source, "cs_main", "cs_5_0", cs))
        return false;
    bool ok = SUCCEEDED(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &_vs)) &&
              SUCCEEDED(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &_ps)) &&
              SUCCEEDED(device->CreateComputeShader(cs->GetBufferPointer(), cs->GetBufferSize(), nullptr, &_cs));
    const D3D11_INPUT_ELEMENT_DESC element { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 3, 0,
                                             D3D11_INPUT_PER_VERTEX_DATA, 0 };
    ok = ok && SUCCEEDED(device->CreateInputLayout(&element, 1, vs->GetBufferPointer(), vs->GetBufferSize(), &_layout));

    const auto buffer = [&](UINT size, UINT bind, UINT misc, UINT stride, D3D11_USAGE usage, UINT cpu, ComPtr<ID3D11Buffer>& out)
    {
        D3D11_BUFFER_DESC desc {};
        desc.ByteWidth = size;
        desc.Usage = usage;
        desc.BindFlags = bind;
        desc.CPUAccessFlags = cpu;
        desc.MiscFlags = misc;
        desc.StructureByteStride = stride;
        return SUCCEEDED(device->CreateBuffer(&desc, nullptr, &out));
    };
    ok = ok && buffer(256, D3D11_BIND_VERTEX_BUFFER, 0, 0, D3D11_USAGE_DEFAULT, 0, _vertex) &&
         buffer(64, D3D11_BIND_INDEX_BUFFER, 0, 0, D3D11_USAGE_DEFAULT, 0, _index) &&
         buffer(1024, D3D11_BIND_CONSTANT_BUFFER, 0, 0, D3D11_USAGE_DEFAULT, 0, _constants) &&
         buffer(256, D3D11_BIND_STREAM_OUTPUT, 0, 0, D3D11_USAGE_DEFAULT, 0, _streamOut) &&
         buffer(16, 0, 0, 0, D3D11_USAGE_STAGING, D3D11_CPU_ACCESS_READ, _counterStaging);
    for (unsigned i = 0; ok && i < 4; ++i)
    {
        ok = buffer(64, D3D11_BIND_UNORDERED_ACCESS, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, 4, D3D11_USAGE_DEFAULT, 0,
                    _uavBuffer[i]);
        D3D11_UNORDERED_ACCESS_VIEW_DESC view {};
        view.Format = DXGI_FORMAT_UNKNOWN;
        view.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
        view.Buffer.NumElements = 16;
        view.Buffer.Flags = i == 0 ? D3D11_BUFFER_UAV_FLAG_COUNTER : 0;
        ok = ok && SUCCEEDED(device->CreateUnorderedAccessView(_uavBuffer[i].Get(), &view, &_uav[i]));
    }

    D3D11_TEXTURE2D_DESC texture {};
    texture.Width = 4;
    texture.Height = 4;
    texture.MipLevels = 1;
    texture.ArraySize = 1;
    texture.SampleDesc.Count = 1;
    texture.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    texture.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    ok = ok && SUCCEEDED(device->CreateTexture2D(&texture, nullptr, &_srvTexture)) &&
         SUCCEEDED(device->CreateShaderResourceView(_srvTexture.Get(), nullptr, &_srv));
    texture.BindFlags = D3D11_BIND_RENDER_TARGET;
    ok = ok && SUCCEEDED(device->CreateTexture2D(&texture, nullptr, &_rtTexture)) &&
         SUCCEEDED(device->CreateRenderTargetView(_rtTexture.Get(), nullptr, &_rtv));
    texture.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    texture.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    ok = ok && SUCCEEDED(device->CreateTexture2D(&texture, nullptr, &_depthTexture)) &&
         SUCCEEDED(device->CreateDepthStencilView(_depthTexture.Get(), nullptr, &_dsv));

    D3D11_SAMPLER_DESC sampler {};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_MIRROR;
    sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampler.MaxLOD = 3.0f;
    D3D11_RASTERIZER_DESC raster {};
    raster.FillMode = D3D11_FILL_WIREFRAME;
    raster.CullMode = D3D11_CULL_FRONT;
    raster.ScissorEnable = TRUE;
    D3D11_BLEND_DESC blend {};
    blend.RenderTarget[0].BlendEnable = TRUE;
    blend.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    blend.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blend.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blend.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
    blend.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    D3D11_DEPTH_STENCIL_DESC depth {};
    depth.DepthEnable = TRUE;
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    depth.DepthFunc = D3D11_COMPARISON_GREATER;
    D3D11_QUERY_DESC query { D3D11_QUERY_OCCLUSION_PREDICATE, 0 };
    ok = ok && SUCCEEDED(device->CreateSamplerState(&sampler, &_sampler)) &&
         SUCCEEDED(device->CreateRasterizerState(&raster, &_raster)) && SUCCEEDED(device->CreateBlendState(&blend, &_blend)) &&
         SUCCEEDED(device->CreateDepthStencilState(&depth, &_depthState)) &&
         SUCCEEDED(device->CreatePredicate(&query, &_predicate));
    if (!ok)
    {
        Release();
        return false;
    }
    _created = true;
    return true;
}

void Sentinels::Release() { *this = Sentinels {}; }

void Sentinels::Bind(ID3D11DeviceContext1* context)
{
    // IA
    context->IASetInputLayout(_layout.Get());
    const UINT stride = 16, offset = 32;
    context->IASetVertexBuffers(3, 1, _vertex.GetAddressOf(), &stride, &offset);
    context->IASetIndexBuffer(_index.Get(), DXGI_FORMAT_R16_UINT, 4);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);

    // shaders (no HS / DS / GS object: only their resource slots are filled)
    context->VSSetShader(_vs.Get(), nullptr, 0);
    context->PSSetShader(_ps.Get(), nullptr, 0);
    context->CSSetShader(_cs.Get(), nullptr, 0);

    const UINT first = 16, num = 16; // constant buffer range with an offset
    ID3D11Buffer* const* constants = _constants.GetAddressOf();
    ID3D11ShaderResourceView* const* srv = _srv.GetAddressOf();
    ID3D11SamplerState* const* sampler = _sampler.GetAddressOf();
#define ADDON_BIND_STAGE(S)                                                                                                      \
    context->S##SetConstantBuffers1(2, 1, constants, &first, &num);                                                              \
    context->S##SetShaderResources(5, 1, srv);                                                                                   \
    context->S##SetSamplers(4, 1, sampler);
    ADDON_BIND_STAGE(VS)
    ADDON_BIND_STAGE(HS)
    ADDON_BIND_STAGE(DS)
    ADDON_BIND_STAGE(GS)
    ADDON_BIND_STAGE(PS)
    ADDON_BIND_STAGE(CS)
#undef ADDON_BIND_STAGE
    context->CSSetConstantBuffers1(0, 1, constants, &first, &num);
    context->CSSetShaderResources(0, 1, srv);
    context->CSSetShaderResources(127, 1, srv);
    context->CSSetSamplers(0, 1, sampler);
    context->CSSetSamplers(15, 1, sampler);
    const UINT counter = kCounter, keep = static_cast<UINT>(-1);
    context->CSSetUnorderedAccessViews(0, 1, _uav[0].GetAddressOf(), &counter);
    context->CSSetUnorderedAccessViews(5, 1, _uav[1].GetAddressOf(), &keep);

    // SO
    const UINT soOffset = 0;
    ID3D11Buffer* streamOut[2] = { nullptr, _streamOut.Get() };
    const UINT soOffsets[2] = { soOffset, soOffset };
    context->SOSetTargets(2, streamOut, soOffsets);

    // RS
    context->RSSetState(_raster.Get());
    const D3D11_VIEWPORT viewports[2] = { { 1.f, 2.f, 3.f, 4.f, 0.25f, 0.75f }, { 5.f, 6.f, 7.f, 8.f, 0.f, 1.f } };
    context->RSSetViewports(2, viewports);
    const D3D11_RECT rects[2] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
    context->RSSetScissorRects(2, rects);

    // OM: one RTV + DSV, UAVs in the slots after it
    ID3D11UnorderedAccessView* uavs[3] = { _uav[2].Get(), nullptr, _uav[3].Get() };
    context->OMSetRenderTargetsAndUnorderedAccessViews(1, _rtv.GetAddressOf(), _dsv.Get(), 1, 3, uavs, nullptr);
    const FLOAT factor[4] = { 0.1f, 0.2f, 0.3f, 0.4f };
    context->OMSetBlendState(_blend.Get(), factor, 0x0F0F0F0F);
    context->OMSetDepthStencilState(_depthState.Get(), 5);

    // Predication: an issued query with no draws is FALSE; predicate value TRUE therefore skips nothing.
    context->Begin(_predicate.Get());
    context->End(_predicate.Get());
    context->SetPredication(_predicate.Get(), TRUE);
}

unsigned Sentinels::ReadCounter(ID3D11DeviceContext1* context)
{
    context->CopyStructureCount(_counterStaging.Get(), 0, _uav[0].Get());
    D3D11_MAPPED_SUBRESOURCE mapped {};
    if (FAILED(context->Map(_counterStaging.Get(), 0, D3D11_MAP_READ, 0, &mapped)))
        return UINT_MAX;
    const unsigned value = *static_cast<const unsigned*>(mapped.pData);
    context->Unmap(_counterStaging.Get(), 0);
    return value;
}

std::vector<uint64_t> Sentinels::Resources() const
{
    std::vector<uint64_t> out;
    out.push_back(reinterpret_cast<uintptr_t>(static_cast<ID3D11Resource*>(_rtTexture.Get())));
    out.push_back(reinterpret_cast<uintptr_t>(static_cast<ID3D11Resource*>(_depthTexture.Get())));
    for (const auto& uavBuffer : _uavBuffer)
        out.push_back(reinterpret_cast<uintptr_t>(static_cast<ID3D11Resource*>(uavBuffer.Get())));
    return out;
}
} // namespace AddonD3D11State
#endif
