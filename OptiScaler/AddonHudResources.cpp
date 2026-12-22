#include "pch.h"

#if defined(OPTISCALER_RESHADE_ADDON)
#include "AddonHudResources.h"

#include <atomic>
#include <cstring>
#include <d3d11.h>
#include <mutex>
#include <unordered_set>
#include <vector>
#include <wrl/client.h>

// E1.9. See AddonHudResources.h for the hand-off contract (GUID, payload, sampled frames, declared test mode).
namespace
{
// Identical to kHudTagGuid in the demo (TD_Hud.cpp): {6F0D4C1A-7B2E-4A53-9C8D-1E5F2A3B4C6D}.
const GUID kHudTagGuid = { 0x6F0D4C1A, 0x7B2E, 0x4A53, { 0x9C, 0x8D, 0x1E, 0x5F, 0x2A, 0x3B, 0x4C, 0x6D } };
constexpr uint32_t kHudRoleHudless = 1, kHudRoleMask = 2;

struct HudTagPayload
{
    uint32_t version;
    uint32_t role;
};

AddonHudResources::LogFn _log = nullptr;
std::atomic<bool> _enabled { false };
std::mutex _lock;
std::unordered_set<uint64_t> _textures; // live D3D11 2D textures seen through init_resource
std::atomic<uint64_t> _samples { 0 };
std::atomic<uint64_t> _okSamples { 0 };
std::atomic<uint64_t> _missingSamples { 0 };
std::atomic<uint64_t> _errorSamples { 0 };
std::atomic<uint64_t> _lastSampledFrame { 120 }; // 300 only with OPTISCALER_ADDON_HUD_EXTRA_FRAMES=1

// Reads the tag of one tracked texture. Own function with no C++ objects so __try is allowed (a stale pointer must not crash the host).
bool ReadTag(uint64_t handle, uint32_t& role)
{
    role = 0;
    auto* resource = reinterpret_cast<ID3D11Resource*>(handle);
    __try
    {
        HudTagPayload payload {};
        UINT size = sizeof(payload);
        if (resource->GetPrivateData(kHudTagGuid, &size, &payload) == S_OK && size == sizeof(payload) && payload.version == 1)
        {
            role = payload.role;
            return true;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    return false;
}

// Channel-order family of an 8-bit 4-channel format: 1 = RGBA, 2 = BGRA, 0 = anything else. The swap chain buffer is R8G8B8A8_UNORM while
// the demo's copy of it is R8G8B8A8_UNORM_SRGB: same bytes, different view format, so the comparison needs the same family, not the same enum.
int Family8888(DXGI_FORMAT format)
{
    switch (format)
    {
    case DXGI_FORMAT_R8G8B8A8_TYPELESS:
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
        return 1;
    case DXGI_FORMAT_B8G8R8A8_TYPELESS:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
        return 2;
    default:
        return 0;
    }
}

bool Is8888(DXGI_FORMAT format)
{
    switch (format)
    {
    case DXGI_FORMAT_R8G8B8A8_TYPELESS:
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
    case DXGI_FORMAT_B8G8R8A8_TYPELESS:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
        return true;
    default:
        return false;
    }
}

// Whole-texture staging copy to tightly packed bytes. On failure `stage` names the step.
bool ReadTexture(ID3D11DeviceContext* context, ID3D11Resource* resource, std::vector<uint8_t>& pixels, D3D11_TEXTURE2D_DESC& desc,
                 const char*& stage)
{
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    if (resource == nullptr || FAILED(resource->QueryInterface(IID_PPV_ARGS(&texture))))
    {
        stage = "query_texture";
        return false;
    }
    texture->GetDesc(&desc);
    if (!Is8888(desc.Format) || desc.SampleDesc.Count != 1 || desc.ArraySize != 1 || desc.MipLevels != 1)
    {
        stage = "unsupported_desc";
        return false;
    }
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    context->GetDevice(&device);
    D3D11_TEXTURE2D_DESC stagingDesc = desc;
    stagingDesc.Usage = D3D11_USAGE_STAGING;
    stagingDesc.BindFlags = 0;
    stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    stagingDesc.MiscFlags = 0;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> staging;
    if (FAILED(device->CreateTexture2D(&stagingDesc, nullptr, &staging)))
    {
        stage = "create_staging";
        return false;
    }
    context->CopyResource(staging.Get(), texture.Get());
    D3D11_MAPPED_SUBRESOURCE mapped {};
    if (FAILED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)))
    {
        stage = "map";
        return false;
    }
    pixels.resize(static_cast<size_t>(desc.Width) * desc.Height * 4);
    for (unsigned y = 0; y < desc.Height; ++y)
        memcpy(pixels.data() + static_cast<size_t>(y) * desc.Width * 4, static_cast<const uint8_t*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch,
               static_cast<size_t>(desc.Width) * 4);
    context->Unmap(staging.Get(), 0);
    return true;
}

bool DiffersRgb(const uint8_t* a, const uint8_t* b)
{
    return a[0] != b[0] || a[1] != b[1] || a[2] != b[2];
}

bool IsSampledFrame(uint64_t frame)
{
    // Same frames as the demo's event=hud_resources (TD_Hud.cpp: every 30th frame from 30 to 120, or to 300 with the opt-in).
    return frame >= 30 && frame <= _lastSampledFrame.load(std::memory_order_relaxed) && frame % 30 == 0;
}
} // namespace

namespace AddonHudResources
{
bool Initialize(LogFn log)
{
    _log = log;
    _samples.store(0, std::memory_order_relaxed);
    _okSamples.store(0, std::memory_order_relaxed);
    _missingSamples.store(0, std::memory_order_relaxed);
    _errorSamples.store(0, std::memory_order_relaxed);
    wchar_t value[8] {};
    const DWORD size = GetEnvironmentVariableW(L"OPTISCALER_ADDON_HUD_OBSERVE", value, _countof(value));
    const bool enabled = size == 1 && value[0] == L'1';
    _enabled.store(enabled, std::memory_order_relaxed);
    wchar_t extra[8] {};
    const bool extraFrames = GetEnvironmentVariableW(L"OPTISCALER_ADDON_HUD_EXTRA_FRAMES", extra, _countof(extra)) == 1 && extra[0] == L'1';
    _lastSampledFrame.store(extraFrames ? 300 : 120, std::memory_order_relaxed);
    if (enabled && _log != nullptr)
        _log("event=addon_hud_observe mode=enabled env=OPTISCALER_ADDON_HUD_OBSERVE tag_guid=6F0D4C1A-7B2E-4A53-9C8D-1E5F2A3B4C6D "
             "readback=declared_test rule=%s method=staging_copy_map_read context=immediate state_changes=none",
             extraFrames ? "every_30_from_30_to_300" : "frames_30_60_90_120");
    return enabled;
}

void OnInitResource(uint64_t handle)
{
    if (!_enabled.load(std::memory_order_relaxed))
        return;
    std::lock_guard<std::mutex> guard(_lock);
    _textures.insert(handle);
}

void OnDestroyResource(uint64_t handle)
{
    if (!_enabled.load(std::memory_order_relaxed))
        return;
    std::lock_guard<std::mutex> guard(_lock);
    _textures.erase(handle);
}

void OnPresent(uint64_t nativeContext, uint64_t nativeBackBuffer, uint64_t presentCounter)
{
    if (!_enabled.load(std::memory_order_relaxed) || _log == nullptr || !IsSampledFrame(presentCounter))
        return;
    _samples.fetch_add(1, std::memory_order_relaxed);

    uint64_t hudless = 0, mask = 0;
    // E1.11c (E1.9 limit 8): a reference to every tagged texture is taken under the lock and held until the reads are done, so
    // another thread dropping its last reference cannot free the texture while it is read. Declared outside the lock scope: the
    // releases at the end of the function can re-enter OnDestroyResource.
    std::vector<Microsoft::WRL::ComPtr<ID3D11Resource>> held;
    {
        std::lock_guard<std::mutex> guard(_lock);
        for (const uint64_t handle : _textures)
        {
            uint32_t role = 0;
            if (!ReadTag(handle, role))
                continue;
            if (role == kHudRoleHudless || role == kHudRoleMask)
                held.emplace_back(reinterpret_cast<ID3D11Resource*>(handle));
            if (role == kHudRoleHudless)
                hudless = handle;
            else if (role == kHudRoleMask)
                mask = handle;
        }
    }
    const bool found = hudless != 0 && mask != 0;
    _log("event=addon_hud_resources frame=%llu hudless=0x%llX mask=0x%llX status=%s", static_cast<unsigned long long>(presentCounter),
         static_cast<unsigned long long>(hudless), static_cast<unsigned long long>(mask), found ? "ok" : "missing");
    if (!found)
    {
        _missingSamples.fetch_add(1, std::memory_order_relaxed);
        return;
    }

    // Same definition as the demo (TD_Hud.cpp verify_diagnostic_hud): mask 0 = outside, >= 250 opaque, 120..136 translucent, anything
    // else invalid; a HUD pixel counts as changed when its RGB differs from the HUD-less copy. The final image is the back buffer of
    // this present (the demo reads the same back buffer right after drawing the HUD; ImGui is drawn later and can only change more).
    auto* context = reinterpret_cast<ID3D11DeviceContext*>(nativeContext);
    std::vector<uint8_t> finalPixels, hudlessPixels, maskPixels;
    D3D11_TEXTURE2D_DESC finalDesc {}, hudlessDesc {}, maskDesc {};
    const char* stage = "";
    const bool read = context != nullptr && context->GetType() == D3D11_DEVICE_CONTEXT_IMMEDIATE &&
                      ReadTexture(context, reinterpret_cast<ID3D11Resource*>(nativeBackBuffer), finalPixels, finalDesc, stage) &&
                      ReadTexture(context, reinterpret_cast<ID3D11Resource*>(hudless), hudlessPixels, hudlessDesc, stage) &&
                      ReadTexture(context, reinterpret_cast<ID3D11Resource*>(mask), maskPixels, maskDesc, stage);
    if (!read || finalDesc.Width != hudlessDesc.Width || finalDesc.Height != hudlessDesc.Height || finalDesc.Width != maskDesc.Width ||
        finalDesc.Height != maskDesc.Height || Family8888(finalDesc.Format) != Family8888(hudlessDesc.Format) ||
        (maskDesc.Format != DXGI_FORMAT_R8G8B8A8_UNORM && maskDesc.Format != DXGI_FORMAT_R8G8B8A8_TYPELESS))
    {
        _errorSamples.fetch_add(1, std::memory_order_relaxed);
        _log("event=addon_hud_check frame=%llu stage=%s final=%ux%u/%u hudless=%ux%u/%u mask=%ux%u/%u status=error",
             static_cast<unsigned long long>(presentCounter), read ? "desc_mismatch" : stage, finalDesc.Width, finalDesc.Height,
             static_cast<unsigned>(finalDesc.Format), hudlessDesc.Width, hudlessDesc.Height, static_cast<unsigned>(hudlessDesc.Format), maskDesc.Width,
             maskDesc.Height, static_cast<unsigned>(maskDesc.Format));
        return;
    }
    uint64_t opaquePixels = 0, translucentPixels = 0, changedInHud = 0, maskInvalid = 0;
    for (size_t i = 0; i < finalPixels.size(); i += 4)
    {
        const uint8_t m = maskPixels[i];
        if (m == 0)
            continue;
        if (m >= 250)
            ++opaquePixels;
        else if (m >= 120 && m <= 136)
            ++translucentPixels;
        else
        {
            ++maskInvalid;
            continue;
        }
        if (DiffersRgb(&finalPixels[i], &hudlessPixels[i]))
            ++changedInHud;
    }
    const uint64_t hudPixels = opaquePixels + translucentPixels;
    _okSamples.fetch_add(1, std::memory_order_relaxed);
    _log("event=addon_hud_check frame=%llu size=%ux%u hud_pixels=%llu opaque_pixels=%llu translucent_pixels=%llu mask_invalid=%llu "
         "changed_in_hud=%llu changed_pct=%.4f status=ok",
         static_cast<unsigned long long>(presentCounter), finalDesc.Width, finalDesc.Height, static_cast<unsigned long long>(hudPixels),
         static_cast<unsigned long long>(opaquePixels), static_cast<unsigned long long>(translucentPixels), static_cast<unsigned long long>(maskInvalid),
         static_cast<unsigned long long>(changedInHud), hudPixels ? 100.0 * static_cast<double>(changedInHud) / static_cast<double>(hudPixels) : 0.0);
}

void Shutdown()
{
    if (!_enabled.load(std::memory_order_relaxed))
        return;
    if (_log != nullptr)
        _log("event=addon_hud_observe_summary samples=%llu ok=%llu missing=%llu errors=%llu",
             static_cast<unsigned long long>(_samples.load(std::memory_order_relaxed)),
             static_cast<unsigned long long>(_okSamples.load(std::memory_order_relaxed)),
             static_cast<unsigned long long>(_missingSamples.load(std::memory_order_relaxed)),
             static_cast<unsigned long long>(_errorSamples.load(std::memory_order_relaxed)));
    _enabled.store(false, std::memory_order_relaxed);
    std::lock_guard<std::mutex> guard(_lock);
    _textures.clear();
}
} // namespace AddonHudResources
#endif
