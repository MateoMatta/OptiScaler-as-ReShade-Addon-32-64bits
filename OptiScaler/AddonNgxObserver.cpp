#include "pch.h"

#if defined(OPTISCALER_RESHADE_ADDON)
#include "AddonNgxObserver.h"
#include "AddonUpscaleEval.h"
#include "AddonModuleWatch.h"
#include "AddonUpscaler.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <d3d11.h>
#include <limits>
#include <map>
#include <mutex>
#include <vector>
#include <wrl/client.h>
#include <detours/detours.h>

// E1.8a. Hook point (verified, see STAGE1_RESOURCE_MAP): the demo links the NGX static loader (nvsdk_ngx_d.lib), which resolves
// NVSDK_NGX_D3D11_EvaluateFeature by name in the driver module _nvngx.dll (nvngx.dll as fallback) with GetProcAddress. The hook
// patches that exported entry (Detours inline hook), so it sees every call whether the caller cached the pointer or not.
// The four resources are read from the NVSDK_NGX_Parameter block with the keys the SDK helper stores (Color, Output, Depth,
// MotionVectors). Behavior is unchanged: the original is always called with the original arguments.
//
// E1.8b. Parameter VALUES are read with a tolerant reader: every key is tried independently through the Get() overloads the
// NVSDK_NGX_Parameter interface offers (uint -> int -> unsigned long long for integers, float -> double for floats); a missing
// key is logged by name in the companion event addon_ngx_params (never a crash; a fault while reading a foreign parameter block
// is also reported as missing). The tolerant-reader idea (try each Get() overload and report what is missing) is borrowed from
// GITC-Uplift (MIT, Copyright (c) 2026 Hussain Abdullah); the code here is original.
//
// E1.8b declared test-mode readback (opt-in, second env var OPTISCALER_ADDON_NGX_READBACK=1, requires the observer): on the
// frames 1..5 and every 120th evaluate the add-on copies the depth and motion-vector textures to its own staging textures on
// the immediate context the hook receives (CopyResource + Map READ + Unmap). It binds nothing and changes no pipeline state;
// it only adds a GPU sync point on those sampled frames. It is a measurement mode, not a production path.
namespace AddonNgxObserver
{
float HalfToFloat(uint16_t value)
{
    const unsigned sign = value >> 15;
    const unsigned exponent = (value >> 10) & 31;
    const unsigned fraction = value & 1023;
    float result;
    if (exponent == 31)
        result = fraction ? std::numeric_limits<float>::quiet_NaN() : std::numeric_limits<float>::infinity();
    else if (exponent == 0)
        result = std::ldexp(static_cast<float>(fraction), -24);
    else
        result = std::ldexp(static_cast<float>(1024 + fraction), static_cast<int>(exponent) - 25);
    return sign ? -result : result;
}

// Staging copy of a whole 2D texture, mapped for read. On success the caller owns staging/mapped (Unmap + release).
bool MapStaging(ID3D11DeviceContext* context, ID3D11Resource* resource, ID3D11Texture2D** staging,
                D3D11_TEXTURE2D_DESC& desc, D3D11_MAPPED_SUBRESOURCE& mapped, const char*& stage, HRESULT& hr)
{
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    hr = resource ? resource->QueryInterface(IID_PPV_ARGS(&texture)) : E_POINTER;
    if (FAILED(hr) || context == nullptr || context->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE)
    {
        stage = "resource_or_context";
        return false;
    }
    texture->GetDesc(&desc);
    if (desc.SampleDesc.Count != 1 || desc.ArraySize != 1 || desc.MipLevels != 1)
    {
        stage = "unsupported_desc";
        hr = 0;
        return false;
    }
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    context->GetDevice(&device);
    D3D11_TEXTURE2D_DESC stagingDesc = desc;
    stagingDesc.Usage = D3D11_USAGE_STAGING;
    stagingDesc.BindFlags = 0;
    stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    stagingDesc.MiscFlags = 0;
    hr = device->CreateTexture2D(&stagingDesc, nullptr, staging);
    if (FAILED(hr))
    {
        stage = "create_staging";
        return false;
    }
    context->CopyResource(*staging, texture.Get());
    hr = context->Map(*staging, 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(hr))
    {
        stage = "map";
        return false;
    }
    return true;
}
} // namespace AddonNgxObserver

namespace
{
using AddonNgxObserver::HalfToFloat;
using AddonNgxObserver::MapStaging;
using EvaluateFn = NVSDK_NGX_Result(NVSDK_CONV*)(ID3D11DeviceContext*, const NVSDK_NGX_Handle*, NVSDK_NGX_Parameter*,
                                                  PFN_NVSDK_NGX_ProgressCallback);

AddonNgxObserver::LogFn _log = nullptr;
const std::atomic<uint64_t>* _presents = nullptr;
std::atomic<bool> _enabled { false };
std::atomic<bool> _readback { false };
std::atomic<bool> _readbackAnnounced { false };
std::atomic<bool> _installed { false };
std::atomic<bool> _installFailed { false };
std::atomic<uint64_t> _evalCount { 0 };
std::atomic<uint64_t> _missingCount { 0 };
std::atomic<uint64_t> _paramsPartial { 0 };
std::atomic<uint64_t> _readbackFrames { 0 };
EvaluateFn _original = nullptr;
std::atomic<AddonNgxObserver::AfterEvaluateFn> _afterEvaluate { nullptr };
std::atomic<AddonNgxObserver::BeforeHostShutdownFn> _beforeShutdown { nullptr };
std::atomic<AddonNgxObserver::ReleasedFn> _released { nullptr };
std::atomic<bool> _quiet { false };
std::atomic<AddonNgxObserver::ModuleReloadedFn> _moduleReloaded { nullptr };
std::mutex _creationMutex;
std::map<const NVSDK_NGX_Handle*, AddonNgxObserver::Creation> _creations;
std::mutex _installMutex; // TryInstall is also reached from resource creation, on any thread
using CreateFn = NVSDK_NGX_Result(NVSDK_CONV*)(ID3D11DeviceContext*, NVSDK_NGX_Feature, NVSDK_NGX_Parameter*, NVSDK_NGX_Handle**);
using ReleaseFn = NVSDK_NGX_Result(NVSDK_CONV*)(NVSDK_NGX_Handle*);
CreateFn _originalCreate = nullptr;
ReleaseFn _originalRelease = nullptr;
using ShutdownFn = NVSDK_NGX_Result(NVSDK_CONV*)();
using Shutdown1Fn = NVSDK_NGX_Result(NVSDK_CONV*)(ID3D11Device*);
ShutdownFn _originalShutdown = nullptr;
Shutdown1Fn _originalShutdown1 = nullptr;

void NotifyHostShutdown()
{
    if (const auto callback = _beforeShutdown.load(std::memory_order_relaxed))
        callback();
}

NVSDK_NGX_Result NVSDK_CONV hk_Shutdown()
{
    NotifyHostShutdown();
    return _originalShutdown();
}

NVSDK_NGX_Result NVSDK_CONV hk_Shutdown1(ID3D11Device* device)
{
    NotifyHostShutdown();
    return _originalShutdown1(device);
}

// Reads one resource pointer; the ID3D11Resource* overload first, then the void* overload (same order as the demo reader).
// Own function with no C++ objects so __try is allowed. A fault while reading a foreign parameter block is reported as missing.
bool ReadResource(NVSDK_NGX_Parameter* params, const char* key, uint64_t& out)
{
    out = 0;
    if (params == nullptr)
        return false;
    __try
    {
        ID3D11Resource* resource = nullptr;
        if (params->Get(key, &resource) == NVSDK_NGX_Result_Success)
        {
            out = reinterpret_cast<uint64_t>(resource);
            return true;
        }
        void* pointer = nullptr;
        if (params->Get(key, &pointer) == NVSDK_NGX_Result_Success)
        {
            out = reinterpret_cast<uint64_t>(pointer);
            return true;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    return false;
}

// Tolerant scalar reader. isFloat: float -> double overloads; otherwise uint -> int -> unsigned long long. Returns false when the
// key is not found through any overload (or the read faults); out is then 0.
bool ReadScalar(NVSDK_NGX_Parameter* params, const char* key, bool isFloat, double& out)
{
    out = 0.0;
    if (params == nullptr)
        return false;
    __try
    {
        if (isFloat)
        {
            float f = 0.f;
            if (params->Get(key, &f) == NVSDK_NGX_Result_Success)
            {
                out = f;
                return true;
            }
            double d = 0.0;
            if (params->Get(key, &d) == NVSDK_NGX_Result_Success)
            {
                out = d;
                return true;
            }
        }
        else
        {
            unsigned int u = 0;
            if (params->Get(key, &u) == NVSDK_NGX_Result_Success)
            {
                out = u;
                return true;
            }
            int i = 0;
            if (params->Get(key, &i) == NVSDK_NGX_Result_Success)
            {
                out = i;
                return true;
            }
            unsigned long long ull = 0;
            if (params->Get(key, &ull) == NVSDK_NGX_Result_Success)
            {
                out = static_cast<double>(ull);
                return true;
            }
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    return false;
}

// Texture size/format of a resource pointer taken from the parameter block. No C++ objects (QueryInterface/Release are raw).
bool DescribeTexture(ID3D11Resource* resource, unsigned& width, unsigned& height, unsigned& format)
{
    width = height = format = 0;
    if (resource == nullptr)
        return false;
    __try
    {
        ID3D11Texture2D* texture = nullptr;
        if (SUCCEEDED(resource->QueryInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&texture))) && texture != nullptr)
        {
            D3D11_TEXTURE2D_DESC desc {};
            texture->GetDesc(&desc);
            texture->Release();
            width = desc.Width;
            height = desc.Height;
            format = static_cast<unsigned>(desc.Format);
            return true;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    return false;
}

NVSDK_NGX_Result NVSDK_CONV hk_Create(ID3D11DeviceContext* context, NVSDK_NGX_Feature feature, NVSDK_NGX_Parameter* params,
                                      NVSDK_NGX_Handle** handle)
{
    // The add-on's own feature goes through the same export: it is not the application's.
    if (AddonUpscaleEval::InWindow())
        return _originalCreate(context, feature, params, handle);
    AddonNgxObserver::Creation creation;
    creation.feature = static_cast<int>(feature);
    double value = 0.0;
    const auto read = [&](const char* key, unsigned& out) {
        if (ReadScalar(params, key, false, value) && value >= 0)
            out = static_cast<unsigned>(value);
    };
    read(NVSDK_NGX_Parameter_Width, creation.width);
    read(NVSDK_NGX_Parameter_Height, creation.height);
    read(NVSDK_NGX_Parameter_OutWidth, creation.outWidth);
    read(NVSDK_NGX_Parameter_OutHeight, creation.outHeight);
    if (ReadScalar(params, NVSDK_NGX_Parameter_PerfQualityValue, false, value))
        creation.quality = static_cast<int>(value);
    if (ReadScalar(params, NVSDK_NGX_Parameter_DLSS_Feature_Create_Flags, false, value))
    {
        creation.flags = static_cast<int>(value);
        creation.hasFlags = true;
    }
    const NVSDK_NGX_Result result = _originalCreate(context, feature, params, handle);
    if (result == NVSDK_NGX_Result_Success && handle != nullptr && *handle != nullptr)
    {
        creation.id = (*handle)->Id;
        {
            std::lock_guard lock(_creationMutex);
            _creations[*handle] = creation;
        }
        if (_log != nullptr)
            _log("event=addon_ngx_create handle_id=%u feature=%d render=%ux%u output=%ux%u quality=%d has_flags=%u flags=0x%X",
                 creation.id, creation.feature, creation.width, creation.height, creation.outWidth, creation.outHeight,
                 creation.quality, creation.hasFlags ? 1u : 0u, static_cast<unsigned>(creation.flags));
    }
    return result;
}

NVSDK_NGX_Result NVSDK_CONV hk_Release(NVSDK_NGX_Handle* handle)
{
    if (AddonUpscaleEval::InWindow())
        return _originalRelease(handle);
    const unsigned id = handle != nullptr ? handle->Id : 0;
    const NVSDK_NGX_Result result = _originalRelease(handle);
    bool known = false;
    {
        std::lock_guard lock(_creationMutex);
        known = _creations.erase(handle) != 0;
    }
    if (_log != nullptr)
        _log("event=addon_ngx_release handle_id=%u known=%u", id, known ? 1u : 0u);
    if (const auto released = _released.load(std::memory_order_relaxed))
        released(handle);
    return result;
}

enum ParamIndex
{
    P_RenderW, P_RenderH, P_JitterX, P_JitterY, P_MvScaleX, P_MvScaleY, P_Reset, P_PreExposure, P_ExposureScale,
    P_ColorBaseX, P_ColorBaseY, P_DepthBaseX, P_DepthBaseY, P_MvBaseX, P_MvBaseY, P_OutputBaseX, P_OutputBaseY,
    P_Count
};

struct ParamSpec
{
    const char* name;
    const char* key;
    bool isFloat;
    bool core; // a missing core key makes the companion event status=partial
};

const ParamSpec kParams[P_Count] = {
    { "render_width", NVSDK_NGX_Parameter_DLSS_Render_Subrect_Dimensions_Width, false, true },
    { "render_height", NVSDK_NGX_Parameter_DLSS_Render_Subrect_Dimensions_Height, false, true },
    { "jitter_x", NVSDK_NGX_Parameter_Jitter_Offset_X, true, true },
    { "jitter_y", NVSDK_NGX_Parameter_Jitter_Offset_Y, true, true },
    { "mv_scale_x", NVSDK_NGX_Parameter_MV_Scale_X, true, true },
    { "mv_scale_y", NVSDK_NGX_Parameter_MV_Scale_Y, true, true },
    { "reset", NVSDK_NGX_Parameter_Reset, false, true },
    { "pre_exposure", NVSDK_NGX_Parameter_DLSS_Pre_Exposure, true, false },
    { "exposure_scale", NVSDK_NGX_Parameter_DLSS_Exposure_Scale, true, false },
    { "color_base_x", NVSDK_NGX_Parameter_DLSS_Input_Color_Subrect_Base_X, false, false },
    { "color_base_y", NVSDK_NGX_Parameter_DLSS_Input_Color_Subrect_Base_Y, false, false },
    { "depth_base_x", NVSDK_NGX_Parameter_DLSS_Input_Depth_Subrect_Base_X, false, false },
    { "depth_base_y", NVSDK_NGX_Parameter_DLSS_Input_Depth_Subrect_Base_Y, false, false },
    { "mv_base_x", NVSDK_NGX_Parameter_DLSS_Input_MV_SubrectBase_X, false, false },
    { "mv_base_y", NVSDK_NGX_Parameter_DLSS_Input_MV_SubrectBase_Y, false, false },
    { "output_base_x", NVSDK_NGX_Parameter_DLSS_Output_Subrect_Base_X, false, false },
    { "output_base_y", NVSDK_NGX_Parameter_DLSS_Output_Subrect_Base_Y, false, false },
};

struct ParamValues
{
    double value[P_Count] {};
    bool found[P_Count] {};
};

// Prints a pair of integer values, or na,na when either is missing (keeps the field a fixed shape for the V3 parser).
void FormatUIntPair(char* buffer, size_t size, const ParamValues& v, ParamIndex a, ParamIndex b)
{
    if (v.found[a] && v.found[b])
        sprintf_s(buffer, size, "%u,%u", static_cast<unsigned>(v.value[a]), static_cast<unsigned>(v.value[b]));
    else
        sprintf_s(buffer, size, "na,na");
}

void FormatFloatPair(char* buffer, size_t size, const ParamValues& v, ParamIndex a, ParamIndex b)
{
    if (v.found[a] && v.found[b])
        sprintf_s(buffer, size, "%.6f,%.6f", static_cast<float>(v.value[a]), static_cast<float>(v.value[b]));
    else
        sprintf_s(buffer, size, "na,na");
}

bool ShouldSampleReadback(uint64_t ordinal)
{
    return ordinal <= 5 || ordinal % 120 == 0;
}

bool RegionFits(unsigned textureW, unsigned textureH, unsigned offX, unsigned offY, unsigned w, unsigned h)
{
    return w != 0 && h != 0 && offX <= textureW && w <= textureW - offX && offY <= textureH && h <= textureH - offY;
}

// Same statistics and field order as the demo's event=mv_sanity (TemporalDiagnostics.cpp log_mv_sanity_impl); the classifier is
// the same rule: non-finite raw vector -> nonfinite; otherwise scaled by the DLSS MV scale and out of range above 2x render size.
void LogMvSanity(uint64_t frame, ID3D11DeviceContext* context, ID3D11Resource* motion, unsigned width, unsigned height, unsigned offX, unsigned offY,
                 float scaleX, float scaleY)
{
    const auto fail = [&](const char* stage, unsigned format, unsigned hr) {
        _log("event=addon_mv_sanity frame=%llu render=%ux%u offset=%u,%u format=%u stage=%s hr=0x%08X status=error",
             static_cast<unsigned long long>(frame), width, height, offX, offY, format, stage, hr);
    };
    Microsoft::WRL::ComPtr<ID3D11Texture2D> staging;
    D3D11_TEXTURE2D_DESC desc {};
    D3D11_MAPPED_SUBRESOURCE mapped {};
    const char* stage = "";
    HRESULT hr = S_OK;
    if (!MapStaging(context, motion, &staging, desc, mapped, stage, hr))
    {
        fail(stage, static_cast<unsigned>(desc.Format), static_cast<unsigned>(hr));
        return;
    }
    if (desc.Format != DXGI_FORMAT_R16G16_FLOAT || !RegionFits(desc.Width, desc.Height, offX, offY, width, height))
    {
        context->Unmap(staging.Get(), 0);
        fail("unsupported_desc", static_cast<unsigned>(desc.Format), 0);
        return;
    }
    uint64_t pixels = 0, nonfinite = 0, outOfRange = 0;
    float maxAbs = 0.f;
    const float limitX = 2.f * static_cast<float>(width), limitY = 2.f * static_cast<float>(height);
    for (unsigned y = 0; y < height; ++y)
    {
        const auto* row = static_cast<const uint8_t*>(mapped.pData) + static_cast<size_t>(y + offY) * mapped.RowPitch + offX * 4;
        for (unsigned x = 0; x < width; ++x)
        {
            uint32_t bits;
            memcpy(&bits, row + x * 4, sizeof(bits));
            const float vx = HalfToFloat(static_cast<uint16_t>(bits));
            const float vy = HalfToFloat(static_cast<uint16_t>(bits >> 16));
            ++pixels;
            if (!std::isfinite(vx) || !std::isfinite(vy))
            {
                ++nonfinite;
                continue;
            }
            const float sx = vx * scaleX, sy = vy * scaleY;
            const float magnitude = (std::max)(std::abs(sx), std::abs(sy));
            if (!std::isfinite(magnitude))
            {
                ++outOfRange;
                continue;
            }
            maxAbs = (std::max)(maxAbs, magnitude);
            if (std::abs(sx) > limitX || std::abs(sy) > limitY)
                ++outOfRange;
        }
    }
    context->Unmap(staging.Get(), 0);
    _log("event=addon_mv_sanity frame=%llu render=%ux%u offset=%u,%u format=%u pixels=%llu scale=%.6f,%.6f nonfinite=%llu out_of_range=%llu "
         "max_abs=%.6f limit=%.1f,%.1f status=%s",
         static_cast<unsigned long long>(frame), width, height, offX, offY, static_cast<unsigned>(desc.Format), static_cast<unsigned long long>(pixels), scaleX, scaleY,
         static_cast<unsigned long long>(nonfinite), static_cast<unsigned long long>(outOfRange), maxAbs, limitX, limitY,
         nonfinite == 0 && outOfRange == 0 ? "pass" : "error");
}

// Depth statistics over the render region. The demo prints no depth statistics (only resource_contract size/format), so there is
// no demo line to equal; the V3 checks the format/size against the demo's resource_contract role=depth plus self-consistency.
// Normalized depth: 24-bit unorm / 32-bit float / 16-bit unorm; out_of_range counts values outside [0,1] (reversed-Z is in [0,1]).
void LogDepthSanity(uint64_t frame, ID3D11DeviceContext* context, ID3D11Resource* depth, unsigned width, unsigned height, unsigned offX, unsigned offY)
{
    const auto fail = [&](const char* stage, unsigned format, unsigned hr) {
        _log("event=addon_depth_sanity frame=%llu render=%ux%u offset=%u,%u format=%u stage=%s hr=0x%08X status=error",
             static_cast<unsigned long long>(frame), width, height, offX, offY, format, stage, hr);
    };
    Microsoft::WRL::ComPtr<ID3D11Texture2D> staging;
    D3D11_TEXTURE2D_DESC desc {};
    D3D11_MAPPED_SUBRESOURCE mapped {};
    const char* stage = "";
    HRESULT hr = S_OK;
    if (!MapStaging(context, depth, &staging, desc, mapped, stage, hr))
    {
        fail(stage, static_cast<unsigned>(desc.Format), static_cast<unsigned>(hr));
        return;
    }
    enum class Kind { None, Unorm24, Float32, Float32X8, Unorm16 };
    Kind kind = Kind::None;
    unsigned texelBytes = 4;
    switch (desc.Format)
    {
    case DXGI_FORMAT_R24G8_TYPELESS:
    case DXGI_FORMAT_D24_UNORM_S8_UINT:
    case DXGI_FORMAT_R24_UNORM_X8_TYPELESS:
        kind = Kind::Unorm24;
        break;
    case DXGI_FORMAT_R32_TYPELESS:
    case DXGI_FORMAT_D32_FLOAT:
    case DXGI_FORMAT_R32_FLOAT:
        kind = Kind::Float32;
        break;
    case DXGI_FORMAT_R32G8X24_TYPELESS:
    case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:
        kind = Kind::Float32X8;
        texelBytes = 8;
        break;
    case DXGI_FORMAT_R16_TYPELESS:
    case DXGI_FORMAT_D16_UNORM:
    case DXGI_FORMAT_R16_UNORM:
        kind = Kind::Unorm16;
        texelBytes = 2;
        break;
    default:
        break;
    }
    if (kind == Kind::None || !RegionFits(desc.Width, desc.Height, offX, offY, width, height))
    {
        context->Unmap(staging.Get(), 0);
        fail("unsupported_desc", static_cast<unsigned>(desc.Format), 0);
        return;
    }
    uint64_t pixels = 0, nonfinite = 0, outOfRange = 0;
    float minimum = (std::numeric_limits<float>::max)(), maximum = -(std::numeric_limits<float>::max)();
    double sum = 0.0;
    for (unsigned y = 0; y < height; ++y)
    {
        const auto* row = static_cast<const uint8_t*>(mapped.pData) + static_cast<size_t>(y + offY) * mapped.RowPitch +
                          static_cast<size_t>(offX) * texelBytes;
        for (unsigned x = 0; x < width; ++x)
        {
            float value = 0.f;
            if (kind == Kind::Unorm24)
            {
                uint32_t bits;
                memcpy(&bits, row + static_cast<size_t>(x) * 4, sizeof(bits));
                value = static_cast<float>(bits & 0xFFFFFFu) / 16777215.f;
            }
            else if (kind == Kind::Unorm16)
            {
                uint16_t bits;
                memcpy(&bits, row + static_cast<size_t>(x) * 2, sizeof(bits));
                value = static_cast<float>(bits) / 65535.f;
            }
            else
                memcpy(&value, row + static_cast<size_t>(x) * texelBytes, sizeof(value));
            ++pixels;
            if (!std::isfinite(value))
            {
                ++nonfinite;
                continue;
            }
            if (value < 0.f || value > 1.f)
                ++outOfRange;
            minimum = (std::min)(minimum, value);
            maximum = (std::max)(maximum, value);
            sum += value;
        }
    }
    context->Unmap(staging.Get(), 0);
    const uint64_t finite = pixels - nonfinite;
    if (finite == 0)
    {
        minimum = 0.f;
        maximum = 0.f;
    }
    _log("event=addon_depth_sanity frame=%llu render=%ux%u offset=%u,%u format=%u pixels=%llu nonfinite=%llu out_of_range=%llu min=%.6f "
         "max=%.6f mean=%.6f limit=0.0,1.0 status=%s",
         static_cast<unsigned long long>(frame), width, height, offX, offY, static_cast<unsigned>(desc.Format), static_cast<unsigned long long>(pixels),
         static_cast<unsigned long long>(nonfinite), static_cast<unsigned long long>(outOfRange), minimum, maximum,
         finite ? sum / static_cast<double>(finite) : 0.0, nonfinite == 0 && outOfRange == 0 && finite != 0 ? "pass" : "error");
}

NVSDK_NGX_Result NVSDK_CONV hk_Evaluate(ID3D11DeviceContext* context, const NVSDK_NGX_Handle* handle,
                                        NVSDK_NGX_Parameter* params, PFN_NVSDK_NGX_ProgressCallback callback)
{
    // E1.14a: the add-on's own DLSS evaluate goes through the same detoured export: it is not the application's.
    if (AddonUpscaleEval::InWindow())
        return _original(context, handle, params, callback);
    uint64_t observedFrame = 0;
    if (_enabled.load(std::memory_order_relaxed) && _quiet.load(std::memory_order_relaxed))
        observedFrame = _evalCount.fetch_add(1, std::memory_order_relaxed) + 1;
    else if (_enabled.load(std::memory_order_relaxed) && _log != nullptr)
    {
        uint64_t color = 0, output = 0, depth = 0, motion = 0;
        const bool ok = ReadResource(params, NVSDK_NGX_Parameter_Color, color) &
                        ReadResource(params, NVSDK_NGX_Parameter_Output, output) &
                        ReadResource(params, NVSDK_NGX_Parameter_Depth, depth) &
                        ReadResource(params, NVSDK_NGX_Parameter_MotionVectors, motion);
        const uint64_t sequence = _evalCount.fetch_add(1, std::memory_order_relaxed) + 1;
        observedFrame = sequence;
        if (!ok)
            _missingCount.fetch_add(1, std::memory_order_relaxed);
        _log("event=addon_ngx_evaluate frame=%llu present=%llu color=0x%llX output=0x%llX depth=0x%llX mv=0x%llX status=%s",
             static_cast<unsigned long long>(sequence),
             static_cast<unsigned long long>(_presents ? _presents->load(std::memory_order_relaxed) : 0),
             static_cast<unsigned long long>(color), static_cast<unsigned long long>(output),
             static_cast<unsigned long long>(depth), static_cast<unsigned long long>(motion),
             ok ? "ok" : "missing");

        // E1.8b: parameter values + resource descriptions (same frame ordinal as the addon_ngx_evaluate line above).
        ParamValues values;
        char missing[256] = {};
        bool corePresent = true;
        for (int i = 0; i < P_Count; ++i)
        {
            values.found[i] = ReadScalar(params, kParams[i].key, kParams[i].isFloat, values.value[i]);
            if (!values.found[i])
            {
                if (kParams[i].core)
                    corePresent = false;
                if (missing[0] != '\0')
                    strcat_s(missing, ",");
                strcat_s(missing, kParams[i].name);
            }
        }
        unsigned dims[4][3] = {};
        const uint64_t resources[4] = { color, output, depth, motion };
        for (int i = 0; i < 4; ++i)
            DescribeTexture(reinterpret_cast<ID3D11Resource*>(resources[i]), dims[i][0], dims[i][1], dims[i][2]);
        char renderText[32], jitter[48], mvScale[48], colorBase[32], depthBase[32], mvBase[32], outputBase[32];
        FormatUIntPair(renderText, sizeof(renderText), values, P_RenderW, P_RenderH);
        for (char* c = renderText; *c; ++c)
            if (*c == ',')
                *c = 'x';
        FormatFloatPair(jitter, sizeof(jitter), values, P_JitterX, P_JitterY);
        FormatFloatPair(mvScale, sizeof(mvScale), values, P_MvScaleX, P_MvScaleY);
        FormatUIntPair(colorBase, sizeof(colorBase), values, P_ColorBaseX, P_ColorBaseY);
        FormatUIntPair(depthBase, sizeof(depthBase), values, P_DepthBaseX, P_DepthBaseY);
        FormatUIntPair(mvBase, sizeof(mvBase), values, P_MvBaseX, P_MvBaseY);
        FormatUIntPair(outputBase, sizeof(outputBase), values, P_OutputBaseX, P_OutputBaseY);
        if (!corePresent)
            _paramsPartial.fetch_add(1, std::memory_order_relaxed);
        _log("event=addon_ngx_params frame=%llu render=%s color_base=%s depth_base=%s mv_base=%s output_base=%s jitter=%s mv_scale=%s "
             "reset=%d pre_exposure=%.6f exposure_scale=%.6f color_size=%ux%u color_format=%u output_size=%ux%u output_format=%u "
             "depth_size=%ux%u depth_format=%u mv_size=%ux%u mv_format=%u missing=%s status=%s",
             static_cast<unsigned long long>(sequence), renderText, colorBase, depthBase, mvBase, outputBase, jitter, mvScale,
             values.found[P_Reset] ? static_cast<int>(values.value[P_Reset]) : -1,
             static_cast<float>(values.value[P_PreExposure]), static_cast<float>(values.value[P_ExposureScale]), dims[0][0], dims[0][1],
             dims[0][2], dims[1][0], dims[1][1], dims[1][2], dims[2][0], dims[2][1], dims[2][2], dims[3][0], dims[3][1], dims[3][2],
             missing[0] ? missing : "none", corePresent ? "ok" : "partial");

        // E1.8b declared test-mode readback of depth and motion vectors (sampled frames only, opt-in).
        if (_readback.load(std::memory_order_relaxed) && ShouldSampleReadback(sequence))
        {
            if (!_readbackAnnounced.exchange(true, std::memory_order_relaxed))
                _log("event=addon_readback_mode mode=declared_test rule=frames_1_to_5_and_every_120 method=staging_copy_map_read "
                     "context=immediate state_changes=none env=OPTISCALER_ADDON_NGX_READBACK");
            _readbackFrames.fetch_add(1, std::memory_order_relaxed);
            const unsigned renderW = values.found[P_RenderW] ? static_cast<unsigned>(values.value[P_RenderW]) : 0;
            const unsigned renderH = values.found[P_RenderH] ? static_cast<unsigned>(values.value[P_RenderH]) : 0;
            const auto base = [&](ParamIndex i) { return values.found[i] ? static_cast<unsigned>(values.value[i]) : 0u; };
            // A 0 MV scale is treated as 1.0, as the NGX helpers do (seen in nvsdk_ngx_helpers_vk.h; the D3D11 helper header is not in this repo).
            float scaleX = values.found[P_MvScaleX] ? static_cast<float>(values.value[P_MvScaleX]) : 1.f;
            float scaleY = values.found[P_MvScaleY] ? static_cast<float>(values.value[P_MvScaleY]) : 1.f;
            if (scaleX == 0.f)
                scaleX = 1.f;
            if (scaleY == 0.f)
                scaleY = 1.f;
            LogMvSanity(sequence, context, reinterpret_cast<ID3D11Resource*>(motion), renderW, renderH, base(P_MvBaseX), base(P_MvBaseY), scaleX,
                        scaleY);
            LogDepthSanity(sequence, context, reinterpret_cast<ID3D11Resource*>(depth), renderW, renderH, base(P_DepthBaseX), base(P_DepthBaseY));
        }
    }
    const NVSDK_NGX_Result originalResult = _original(context, handle, params, callback);
    // E1.11b: the consumer runs after the demo's own evaluate; the arguments and the result of the original are untouched.
    if (observedFrame != 0)
        if (const auto after = _afterEvaluate.load(std::memory_order_relaxed))
            after(context, handle, params, observedFrame, static_cast<int>(originalResult));
    return originalResult;
}
} // namespace

namespace
{
HMODULE _hookedModule = nullptr; // the module that carries the detours, and the name it was found by
const wchar_t* _hookedName = nullptr;
unsigned long _hookedUnloads = 0; // AddonModuleWatch::Unloads() at installation

// True when the hooked module is no longer the one that was hooked: its detours are gone with it.
bool HookedModuleGone()
{
    if (_hookedModule == nullptr)
        return false;
    if (_wcsicmp(_hookedName, L"_nvngx.dll") == 0 && AddonModuleWatch::Unloads() != _hookedUnloads)
        return true;
    return GetModuleHandleW(_hookedName) != _hookedModule;
}
} // namespace

namespace AddonNgxObserver
{
bool Initialize(LogFn log, const std::atomic<uint64_t>* presentCounter)
{
    _log = log;
    _presents = presentCounter;
    _evalCount.store(0, std::memory_order_relaxed);
    _missingCount.store(0, std::memory_order_relaxed);
    _paramsPartial.store(0, std::memory_order_relaxed);
    _readbackFrames.store(0, std::memory_order_relaxed);
    _readbackAnnounced.store(false, std::memory_order_relaxed);
    _installFailed.store(false, std::memory_order_relaxed);
    wchar_t value[8] {};
    const DWORD size = GetEnvironmentVariableW(L"OPTISCALER_ADDON_NGX_OBSERVE", value, _countof(value));
    const bool enabled = size == 1 && value[0] == L'1';
    _enabled.store(enabled, std::memory_order_relaxed);
    wchar_t readbackValue[8] {};
    const DWORD readbackSize = GetEnvironmentVariableW(L"OPTISCALER_ADDON_NGX_READBACK", readbackValue, _countof(readbackValue));
    const bool readback = enabled && readbackSize == 1 && readbackValue[0] == L'1';
    _readback.store(readback, std::memory_order_relaxed);
    if (enabled && _log != nullptr)
        _log("event=addon_ngx_observe mode=enabled env=OPTISCALER_ADDON_NGX_OBSERVE");
    if (readback && _log != nullptr)
        _log("event=addon_ngx_readback mode=enabled env=OPTISCALER_ADDON_NGX_READBACK");
    return enabled;
}

bool IsEnabled() { return _enabled.load(std::memory_order_relaxed); }

void SetAfterEvaluate(AfterEvaluateFn callback) { _afterEvaluate.store(callback, std::memory_order_relaxed); }

void SetBeforeHostShutdown(BeforeHostShutdownFn callback) { _beforeShutdown.store(callback, std::memory_order_relaxed); }

void TrackFeatures(ReleasedFn released) { _released.store(released, std::memory_order_relaxed); }

bool FindCreation(const NVSDK_NGX_Handle* handle, Creation& creation)
{
    std::lock_guard lock(_creationMutex);
    const auto it = _creations.find(handle);
    if (it == _creations.end() || handle == nullptr || it->second.id != handle->Id)
        return false;
    creation = it->second;
    return true;
}

void SetQuiet() { _quiet.store(true, std::memory_order_relaxed); }

void SetModuleReloaded(ModuleReloadedFn callback) { _moduleReloaded.store(callback, std::memory_order_relaxed); }

uint64_t EvaluateCount() { return _evalCount.load(std::memory_order_relaxed); }

void EnableForUser()
{
    if (_enabled.load(std::memory_order_relaxed))
        return;
    SetQuiet();
    _enabled.store(true, std::memory_order_relaxed);
    if (_log != nullptr)
        _log("event=addon_ngx_observe mode=enabled env=settings");
}

void TryInstall()
{
    if (!_enabled.load(std::memory_order_relaxed) || _installFailed.load(std::memory_order_relaxed))
        return;
    std::unique_lock installing(_installMutex, std::try_to_lock);
    if (!installing.owns_lock())
        return;
    if (_installed.load(std::memory_order_relaxed))
    {
        // Test mode, once, after 300 evaluates: the hooks are taken off the still loaded module for real and the module is
        // then treated as gone (the path after an unload of the host's NGX).
        static bool faked = false;
        bool fakeGone = false;
        if (!faked && AddonUpscaler::TestInject("module_reloaded") && _evalCount.load(std::memory_order_relaxed) >= 300)
        {
            faked = fakeGone = true;
            DetourTransactionBegin();
            DetourUpdateThread(GetCurrentThread());
            DetourDetach(&reinterpret_cast<PVOID&>(_original), reinterpret_cast<PVOID>(hk_Evaluate));
            if (_originalShutdown != nullptr)
                DetourDetach(&reinterpret_cast<PVOID&>(_originalShutdown), reinterpret_cast<PVOID>(hk_Shutdown));
            if (_originalShutdown1 != nullptr)
                DetourDetach(&reinterpret_cast<PVOID&>(_originalShutdown1), reinterpret_cast<PVOID>(hk_Shutdown1));
            if (_originalCreate != nullptr)
                DetourDetach(&reinterpret_cast<PVOID&>(_originalCreate), reinterpret_cast<PVOID>(hk_Create));
            if (_originalRelease != nullptr)
                DetourDetach(&reinterpret_cast<PVOID&>(_originalRelease), reinterpret_cast<PVOID>(hk_Release));
            DetourTransactionCommit();
        }
        // E1.14b: a host that unloads and reloads its NGX takes the detours with it. Say so once and stop: nothing is detached
        // from code that is gone and no stale pointer is used again.
        if (fakeGone || HookedModuleGone())
        {
            // Hooked again on the next callback unless the add-on was calling into the module; the old trampolines are
            // forgotten, never detached.
            const bool adopted = AddonUpscaler::NoteHostNgxReloaded();
            _installed.store(false, std::memory_order_relaxed);
            _installFailed.store(adopted, std::memory_order_relaxed);
            _originalShutdown = nullptr;
            _originalShutdown1 = nullptr;
            _originalCreate = nullptr;
            _originalRelease = nullptr;
            {
                std::lock_guard lock(_creationMutex);
                _creations.clear();
            }
            if (_log != nullptr)
                _log("event=addon_ngx_hook error=module_reloaded module=%ls reinstall=%u", _hookedName, adopted ? 0u : 1u);
            if (const auto reloaded = _moduleReloaded.load(std::memory_order_relaxed))
                reloaded(adopted);
        }
        return;
    }

    static const wchar_t* const modules[] = { L"_nvngx.dll", L"nvngx.dll" };
    HMODULE module = nullptr;
    const wchar_t* moduleName = nullptr;
    for (const wchar_t* name : modules)
    {
        module = GetModuleHandleW(name);
        if (module != nullptr)
        {
            moduleName = name;
            break;
        }
    }
    if (module == nullptr)
        return; // NGX not initialized yet: try again on the next callback

    auto* target = reinterpret_cast<EvaluateFn>(GetProcAddress(module, "NVSDK_NGX_D3D11_EvaluateFeature"));
    if (target == nullptr)
    {
        _installFailed.store(true, std::memory_order_relaxed);
        if (_log != nullptr)
            _log("event=addon_ngx_hook error=symbol_not_found module=%ls symbol=NVSDK_NGX_D3D11_EvaluateFeature", moduleName);
        return;
    }

    _original = target;
    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());
    DetourAttach(&reinterpret_cast<PVOID&>(_original), reinterpret_cast<PVOID>(hk_Evaluate));
    const LONG result = DetourTransactionCommit();
    if (result != NO_ERROR)
    {
        _installFailed.store(true, std::memory_order_relaxed);
        if (_log != nullptr)
            _log("event=addon_ngx_hook error=detour_failed module=%ls detour_result=%ld", moduleName, static_cast<long>(result));
        return;
    }
    _installed.store(true, std::memory_order_relaxed);
    _hookedModule = module;
    _hookedName = moduleName;
    AddonModuleWatch::Start();
    _hookedUnloads = AddonModuleWatch::Unloads();
    if (_log != nullptr)
        _log("event=addon_ngx_hook status=installed module=%ls symbol=NVSDK_NGX_D3D11_EvaluateFeature target=0x%llX present=%llu",
             moduleName, static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(target)),
             static_cast<unsigned long long>(_presents ? _presents->load(std::memory_order_relaxed) : 0));

    if (_released.load(std::memory_order_relaxed) != nullptr)
    {
        _originalCreate = reinterpret_cast<CreateFn>(GetProcAddress(module, "NVSDK_NGX_D3D11_CreateFeature"));
        _originalRelease = reinterpret_cast<ReleaseFn>(GetProcAddress(module, "NVSDK_NGX_D3D11_ReleaseFeature"));
        DetourTransactionBegin();
        DetourUpdateThread(GetCurrentThread());
        if (_originalCreate != nullptr)
            DetourAttach(&reinterpret_cast<PVOID&>(_originalCreate), reinterpret_cast<PVOID>(hk_Create));
        if (_originalRelease != nullptr)
            DetourAttach(&reinterpret_cast<PVOID&>(_originalRelease), reinterpret_cast<PVOID>(hk_Release));
        const LONG trackResult = DetourTransactionCommit();
        if (trackResult != NO_ERROR)
        {
            _originalCreate = nullptr;
            _originalRelease = nullptr;
        }
        if (_log != nullptr)
            _log("event=addon_ngx_feature_hook status=%s module=%ls create=%u release=%u detour_result=%ld",
                 trackResult == NO_ERROR && _originalCreate && _originalRelease ? "installed" : "error", moduleName,
                 _originalCreate != nullptr ? 1u : 0u, _originalRelease != nullptr ? 1u : 0u, static_cast<long>(trackResult));
    }

    if (_beforeShutdown.load(std::memory_order_relaxed) == nullptr)
        return;
    _originalShutdown = reinterpret_cast<ShutdownFn>(GetProcAddress(module, "NVSDK_NGX_D3D11_Shutdown"));
    _originalShutdown1 = reinterpret_cast<Shutdown1Fn>(GetProcAddress(module, "NVSDK_NGX_D3D11_Shutdown1"));
    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());
    if (_originalShutdown != nullptr)
        DetourAttach(&reinterpret_cast<PVOID&>(_originalShutdown), reinterpret_cast<PVOID>(hk_Shutdown));
    if (_originalShutdown1 != nullptr)
        DetourAttach(&reinterpret_cast<PVOID&>(_originalShutdown1), reinterpret_cast<PVOID>(hk_Shutdown1));
    const LONG shutdownResult = DetourTransactionCommit();
    if (shutdownResult != NO_ERROR)
    {
        _originalShutdown = nullptr;
        _originalShutdown1 = nullptr;
    }
    if (_log != nullptr)
        _log("event=addon_ngx_shutdown_hook status=%s module=%ls shutdown=%u shutdown1=%u detour_result=%ld",
             shutdownResult == NO_ERROR && (_originalShutdown || _originalShutdown1) ? "installed" : "error", moduleName,
             _originalShutdown != nullptr ? 1u : 0u, _originalShutdown1 != nullptr ? 1u : 0u, static_cast<long>(shutdownResult));
}

void Shutdown()
{
    if (!_enabled.load(std::memory_order_relaxed))
        return;
    _afterEvaluate.store(nullptr, std::memory_order_relaxed);
    _released.store(nullptr, std::memory_order_relaxed);
    const bool wasInstalled = _installed.load(std::memory_order_relaxed);
    if (wasInstalled && HookedModuleGone())
    {
        // Detaching would write into unmapped or foreign code.
        AddonUpscaler::NoteHostNgxReloaded();
        _installed.store(false, std::memory_order_relaxed);
        if (_log != nullptr)
            _log("event=addon_ngx_hook error=module_reloaded module=%ls", _hookedName);
    }
    else if (wasInstalled)
    {
        DetourTransactionBegin();
        DetourUpdateThread(GetCurrentThread());
        DetourDetach(&reinterpret_cast<PVOID&>(_original), reinterpret_cast<PVOID>(hk_Evaluate));
        if (_originalShutdown != nullptr)
            DetourDetach(&reinterpret_cast<PVOID&>(_originalShutdown), reinterpret_cast<PVOID>(hk_Shutdown));
        if (_originalShutdown1 != nullptr)
            DetourDetach(&reinterpret_cast<PVOID&>(_originalShutdown1), reinterpret_cast<PVOID>(hk_Shutdown1));
        if (_originalCreate != nullptr)
            DetourDetach(&reinterpret_cast<PVOID&>(_originalCreate), reinterpret_cast<PVOID>(hk_Create));
        if (_originalRelease != nullptr)
            DetourDetach(&reinterpret_cast<PVOID&>(_originalRelease), reinterpret_cast<PVOID>(hk_Release));
        _beforeShutdown.store(nullptr, std::memory_order_relaxed);
        const LONG result = DetourTransactionCommit();
        if (result == NO_ERROR)
            _installed.store(false, std::memory_order_relaxed);
        else if (_log != nullptr)
            _log("event=addon_ngx_hook error=detach_failed detour_result=%ld", static_cast<long>(result));
    }
    if (_log != nullptr)
        _log("event=addon_ngx_observe_summary evaluates=%llu missing=%llu hook_installed=%u",
             static_cast<unsigned long long>(_evalCount.load(std::memory_order_relaxed)),
             static_cast<unsigned long long>(_missingCount.load(std::memory_order_relaxed)),
             wasInstalled ? 1u : 0u);
    if (_readback.load(std::memory_order_relaxed) && _log != nullptr)
        _log("event=addon_ngx_readback_summary sampled_frames=%llu params_partial=%llu",
             static_cast<unsigned long long>(_readbackFrames.load(std::memory_order_relaxed)),
             static_cast<unsigned long long>(_paramsPartial.load(std::memory_order_relaxed)));
    _enabled.store(false, std::memory_order_relaxed);
}
} // namespace AddonNgxObserver
#endif
