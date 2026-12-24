#include "pch.h"

#if defined(OPTISCALER_RESHADE_ADDON)
#include "AddonDepthOwner.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <d3d11.h>
#include <mutex>
#include <string>
#include <unordered_set>
#include <vector>
#include <wrl/client.h>

// E1.14-prep. See AddonDepthOwner.h for the method and the pass / frame rule.
namespace
{
constexpr uint32_t kTargetPass = 120;     // demo frame of event=gbuffer_identity_row
constexpr uint32_t kGBufferTargets = 4;   // measured: one 4-target bind with depth per frame
constexpr uint32_t kMaxDraws = 4095;      // 3 hex digits; 000 = no owner
constexpr uint32_t kRowChunk = 256;       // pixels per line: 768 chars, below the 1024-byte message buffer of the logger

struct Draw
{
    const char* kind;
    uint32_t count, instances, first, firstInstance;
    int32_t vertexOffset;
};

AddonDepthOwner::LogFn _log = nullptr;
std::atomic<bool> _enabled { false };
std::mutex _lock;

// Bound state of the (single) immediate context, tracked from the events.
uint32_t _targets = 0;
uint64_t _depth = 0;
uint64_t _color = 0; // render target 0
uint32_t _vpX = 0, _vpY = 0, _vpW = 0, _vpH = 0;
std::unordered_set<uint64_t> _clearedDepths;
uint32_t _passes = 0;

bool _capturing = false;
bool _done = false;
uint64_t _captureDepth = 0;
uint32_t _x = 0, _y = 0, _width = 0, _height = 0;
DXGI_FORMAT _format = DXGI_FORMAT_UNKNOWN;
Microsoft::WRL::ComPtr<ID3D11DeviceContext> _context;
Microsoft::WRL::ComPtr<ID3D11Texture2D> _source;
Microsoft::WRL::ComPtr<ID3D11Texture2D> _staging;
Microsoft::WRL::ComPtr<ID3D11Texture2D> _colorSource;
Microsoft::WRL::ComPtr<ID3D11Texture2D> _colorStaging;
std::vector<Draw> _draws;
std::vector<uint64_t> _previous; // render target 0 in the high half, depth in the low half
std::vector<uint16_t> _owner;

void Release()
{
    _capturing = false;
    _staging.Reset();
    _source.Reset();
    _colorStaging.Reset();
    _colorSource.Reset();
    _context.Reset();
}

void Fail(const char* stage, HRESULT hr)
{
    _log("event=addon_depth_owner frame=%u draws=%zu pixels=0 owned=0 no_owner=0 distinct_draws=0 depth_format=%u status=error "
         "stage=%s hr=0x%08lX",
         _passes, _draws.size(), static_cast<unsigned>(_format), stage, hr);
    _done = true;
    Release();
}

// Mapped synchronously after each copy (no ring: the next draw must not start before the read).
bool ReadWords(ID3D11Texture2D* source, ID3D11Texture2D* staging, uint32_t mask, uint32_t shift, std::vector<uint64_t>& words)
{
    _context->CopyResource(staging, source);
    D3D11_MAPPED_SUBRESOURCE mapped {};
    const HRESULT hr = _context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(hr))
    {
        Fail("map", hr);
        return false;
    }
    for (uint32_t y = 0; y < _height; ++y)
    {
        const auto* row = reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(mapped.pData) +
                                                            static_cast<size_t>(y + _y) * mapped.RowPitch) + _x;
        for (uint32_t x = 0; x < _width; ++x)
            words[static_cast<size_t>(y) * _width + x] |= static_cast<uint64_t>(row[x] & mask) << shift;
    }
    _context->Unmap(staging, 0);
    return true;
}

bool ReadTargets(std::vector<uint64_t>& words)
{
    words.assign(static_cast<size_t>(_width) * _height, 0);
    return ReadWords(_source.Get(), _staging.Get(), 0x00FFFFFFu, 0, words) && // D24; stencil ignored
           ReadWords(_colorSource.Get(), _colorStaging.Get(), 0xFFFFFFFFu, 32, words);
}

// Attributes the depth or color changes since the previous read to the last recorded draw.
bool Attribute()
{
    std::vector<uint64_t> current;
    if (!ReadTargets(current))
        return false;
    const auto ordinal = static_cast<uint16_t>(_draws.size());
    for (size_t p = 0; p < current.size(); ++p)
        if (current[p] != _previous[p])
            _owner[p] = ordinal;
    _previous.swap(current);
    return true;
}

bool Begin(reshade::api::command_list* commandList)
{
    auto* context = reinterpret_cast<ID3D11DeviceContext*>(commandList->get_native());
    if (context == nullptr || context->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE)
    {
        Fail("context", E_UNEXPECTED);
        return false;
    }
    _context = context;
    auto* resource = reinterpret_cast<ID3D11Resource*>(_depth);
    HRESULT hr = resource->QueryInterface(IID_PPV_ARGS(&_source));
    if (FAILED(hr))
    {
        Fail("depth_texture", hr);
        return false;
    }
    D3D11_TEXTURE2D_DESC desc {};
    _source->GetDesc(&desc);
    _format = desc.Format;
    if (desc.Format != DXGI_FORMAT_R24G8_TYPELESS && desc.Format != DXGI_FORMAT_D24_UNORM_S8_UINT)
    {
        Fail("depth_format", E_NOTIMPL);
        return false;
    }
    _x = _vpX;
    _y = _vpY;
    _width = _vpW;
    _height = _vpH;
    if (desc.SampleDesc.Count != 1 || desc.ArraySize != 1 || desc.MipLevels != 1 || _width == 0 || _height == 0 ||
        _x + _width > desc.Width || _y + _height > desc.Height)
    {
        Fail("depth_layout", E_INVALIDARG);
        return false;
    }
    auto* color = reinterpret_cast<ID3D11Resource*>(_color);
    hr = color != nullptr ? color->QueryInterface(IID_PPV_ARGS(&_colorSource)) : E_POINTER;
    if (FAILED(hr))
    {
        Fail("color_texture", hr);
        return false;
    }
    D3D11_TEXTURE2D_DESC colorDesc {};
    _colorSource->GetDesc(&colorDesc);
    const bool color32 = colorDesc.Format == DXGI_FORMAT_R8G8B8A8_TYPELESS || colorDesc.Format == DXGI_FORMAT_R8G8B8A8_UNORM ||
                         colorDesc.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    if (!color32 || colorDesc.Width != desc.Width || colorDesc.Height != desc.Height || colorDesc.SampleDesc.Count != 1 ||
        colorDesc.ArraySize != 1 || colorDesc.MipLevels != 1)
    {
        Fail("color_layout", E_NOTIMPL);
        return false;
    }
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    context->GetDevice(&device);
    for (D3D11_TEXTURE2D_DESC* staging : { &desc, &colorDesc })
    {
        staging->Usage = D3D11_USAGE_STAGING;
        staging->BindFlags = 0;
        staging->CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        staging->MiscFlags = 0;
    }
    hr = device->CreateTexture2D(&desc, nullptr, &_staging);
    if (SUCCEEDED(hr))
        hr = device->CreateTexture2D(&colorDesc, nullptr, &_colorStaging);
    if (FAILED(hr))
    {
        Fail("create_staging", hr);
        return false;
    }
    _captureDepth = _depth;
    _capturing = true;
    _draws.clear();
    _owner.assign(static_cast<size_t>(_width) * _height, 0);
    return ReadTargets(_previous); // cleared targets, before draw 1
}

void Finish()
{
    if (!Attribute())
        return;
    std::vector<uint8_t> used(_draws.size() + 1, 0);
    size_t noOwner = 0;
    std::string row;
    for (uint32_t y = 0; y < _height; ++y)
    {
        for (uint32_t x = 0; x < _width; x += kRowChunk)
        {
            const uint32_t end = x + kRowChunk < _width ? x + kRowChunk : _width;
            row.clear();
            for (uint32_t i = x; i < end; ++i)
            {
                const uint16_t owner = _owner[static_cast<size_t>(y) * _width + i];
                if (owner == 0)
                    ++noOwner;
                else
                    used[owner] = 1;
                char text[4] {};
                sprintf_s(text, "%03X", static_cast<unsigned>(owner));
                row.append(text, 3);
            }
            _log("event=addon_depth_owner_row row=%u x=%u width=%u data=%s", y, x, _width, row.c_str());
        }
    }
    for (size_t i = 0; i < _draws.size(); ++i)
    {
        const Draw& d = _draws[i];
        _log("event=addon_depth_owner_draw ordinal=%zu kind=%s first_index=%u vertex_offset=%d index_count=%u first_instance=%u "
             "instances=%u",
             i + 1, d.kind, d.first, d.vertexOffset, d.count, d.firstInstance, d.instances);
    }
    size_t distinct = 0;
    for (const uint8_t flag : used)
        distinct += flag;
    _log("event=addon_depth_owner frame=%u draws=%zu pixels=%zu owned=%zu no_owner=%zu distinct_draws=%zu depth_format=%u "
         "status=ok",
         _passes, _draws.size(), _owner.size(), _owner.size() - noOwner, noOwner, distinct, static_cast<unsigned>(_format));
    _done = true;
    Release();
}

void Record(reshade::api::command_list* commandList, const Draw& draw)
{
    if (!_enabled.load(std::memory_order_relaxed))
        return;
    std::lock_guard<std::mutex> guard(_lock);
    if (_done)
        return;
    if (!_capturing)
    {
        if (_targets != kGBufferTargets || _clearedDepths.erase(_depth) == 0 || ++_passes != kTargetPass || !Begin(commandList))
            return;
    }
    else if (!Attribute())
        return;
    if (_draws.size() >= kMaxDraws)
    {
        Fail("too_many_draws", E_OUTOFMEMORY);
        return;
    }
    _draws.push_back(draw);
}
} // namespace

namespace AddonDepthOwner
{
bool Initialize(LogFn log)
{
    _log = log;
    wchar_t value[8] {};
    const DWORD size = GetEnvironmentVariableW(L"OPTISCALER_ADDON_DEPTH_OWNER", value, _countof(value));
    const bool enabled = size == 1 && value[0] == L'1' && log != nullptr;
    _enabled.store(enabled, std::memory_order_relaxed);
    if (enabled)
    {
        std::lock_guard<std::mutex> guard(_lock);
        _targets = 0;
        _depth = 0;
        _color = 0;
        _clearedDepths.clear();
        _passes = 0;
        _done = false;
        Release();
        _log("event=addon_depth_owner_mode mode=declared_test target_pass=%u rule=gbuffer_4_targets_after_depth_clear "
             "method=copy_map_after_each_draw env=OPTISCALER_ADDON_DEPTH_OWNER",
             kTargetPass);
    }
    return enabled;
}

void OnBindTargets(reshade::api::command_list* commandList, uint32_t count, const reshade::api::resource_view* rtvs,
                   reshade::api::resource_view dsv)
{
    if (!_enabled.load(std::memory_order_relaxed))
        return;
    uint32_t targets = 0;
    for (uint32_t i = 0; rtvs != nullptr && i < count; ++i)
        if (rtvs[i].handle != 0)
            ++targets;
    const uint64_t depth = dsv.handle != 0 ? commandList->get_device()->get_resource_from_view(dsv).handle : 0;
    const uint64_t color =
        targets != 0 && rtvs[0].handle != 0 ? commandList->get_device()->get_resource_from_view(rtvs[0]).handle : 0;
    std::lock_guard<std::mutex> guard(_lock);
    _targets = targets;
    _depth = depth;
    _color = color;
    if (_capturing && (targets != kGBufferTargets || depth != _captureDepth))
        Finish();
}

void OnBindViewports(reshade::api::command_list*, uint32_t first, uint32_t count, const reshade::api::viewport* viewports)
{
    if (!_enabled.load(std::memory_order_relaxed) || first != 0 || count == 0 || viewports == nullptr)
        return;
    std::lock_guard<std::mutex> guard(_lock);
    _vpX = static_cast<uint32_t>(viewports[0].x);
    _vpY = static_cast<uint32_t>(viewports[0].y);
    _vpW = static_cast<uint32_t>(viewports[0].width);
    _vpH = static_cast<uint32_t>(viewports[0].height);
}

bool OnClearDepthStencil(reshade::api::command_list* commandList, reshade::api::resource_view dsv, const float* depth,
                         const uint8_t*, uint32_t, const reshade::api::rect*)
{
    if (!_enabled.load(std::memory_order_relaxed) || depth == nullptr || dsv.handle == 0)
        return false;
    const uint64_t resource = commandList->get_device()->get_resource_from_view(dsv).handle;
    std::lock_guard<std::mutex> guard(_lock);
    _clearedDepths.insert(resource);
    return false;
}

bool OnDraw(reshade::api::command_list* commandList, uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex,
            uint32_t firstInstance)
{
    Record(commandList, { "draw", vertexCount, instanceCount, firstVertex, firstInstance, 0 });
    return false;
}

bool OnDrawIndexed(reshade::api::command_list* commandList, uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex,
                   int32_t vertexOffset, uint32_t firstInstance)
{
    Record(commandList, { "indexed", indexCount, instanceCount, firstIndex, firstInstance, vertexOffset });
    return false;
}

bool OnDrawIndirect(reshade::api::command_list* commandList, reshade::api::indirect_command type, reshade::api::resource,
                    uint64_t, uint32_t drawCount, uint32_t)
{
    if (type == reshade::api::indirect_command::draw || type == reshade::api::indirect_command::draw_indexed)
        Record(commandList, { "indirect", 0, drawCount, 0, 0, 0 });
    return false;
}

void OnPresent(reshade::api::command_queue*, reshade::api::swapchain*, const reshade::api::rect*, const reshade::api::rect*,
               uint32_t, const reshade::api::rect*)
{
    if (!_enabled.load(std::memory_order_relaxed))
        return;
    std::lock_guard<std::mutex> guard(_lock);
    if (_capturing)
        Finish();
}

void AbandonAtExit()
{
    (void) _context.Detach();
    (void) _source.Detach();
    (void) _staging.Detach();
    (void) _colorSource.Detach();
    (void) _colorStaging.Detach();
}

void Shutdown()
{
    if (!_enabled.load(std::memory_order_relaxed))
        return;
    std::lock_guard<std::mutex> guard(_lock);
    _log("event=addon_depth_owner_summary gbuffer_passes=%u captured=%u", _passes, _done ? 1u : 0u);
    Release();
    _enabled.store(false, std::memory_order_relaxed);
}
} // namespace AddonDepthOwner
#endif
