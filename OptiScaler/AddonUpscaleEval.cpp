#include "pch.h"

#if defined(OPTISCALER_RESHADE_ADDON)
#include "AddonUpscaleEval.h"
#include "AddonCoreInit.h"
#include "AddonD3D11State.h"
#include "AddonNgxObserver.h"
#include "AddonUpscaler.h"

#include "State.h"
#include "Config.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <d3d11_1.h>
#include <exception>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#include <wrl/client.h>

#include <inputs/NVNGX_DLSS.h>
#include <upscalers/IFeature.h>

// E1.11b. See AddonUpscaleEval.h. All NGX calls here are this module's own NVSDK_NGX_D3D11_* functions (route D5); the observer
// detours the export of _nvngx.dll, so these calls never re-enter the hook.
namespace
{
using Microsoft::WRL::ComPtr;

constexpr uint64_t kSampleFrames[] = { 120, 240, 480, 960, 1920 };
constexpr uint64_t kControlFrame = 360;
constexpr unsigned kControlEvaluates = 16;
constexpr float kControlColor[3] = { 0.5f, 0.25f, 0.75f };
constexpr float kSentinel = -7.0f;
// E1.11c: clear colour of the written check for an 8-bit UNORM output (the FP16 sentinel cannot be stored there).
constexpr float kClearUnorm[4] = { 1.0f, 0.0f, 1.0f, 1.0f };
constexpr unsigned kMaxErrorLines = 8;
constexpr unsigned kFollowSampleAfter = 30; // extra sample this many evaluates after a recreation
constexpr double kEdgeGradient = 0.02;      // mapped luminance step (|dx|+|dy|) that makes an output pixel an edge pixel

// E1.14a (D12): DLSS-RR guides in the application's NGX block, names as in NVIDIA's DLSS-RR helper
// (nvsdk_ngx_helpers_dlssd_d3d.h). Order: diffuse albedo, specular albedo, normals with roughness in w.
constexpr const char* kGuideKeys[3] = { "DLSS.Input.DiffuseAlbedo", "DLSS.Input.SpecularAlbedo", "GBuffer.Normals" };
constexpr const char* kGuideBaseKeys[3] = { "DLSS.Input.DiffuseAlbedo", "DLSS.Input.SpecularAlbedo", "DLSS.Input.Normals" };
constexpr const char* kWorldToViewKey = "WorldToViewMatrix"; // float[16], row major
constexpr const char* kViewToClipKey = "ViewToClipMatrix";

struct Inputs
{
    ID3D11Resource* color = nullptr;
    ID3D11Resource* depth = nullptr;
    ID3D11Resource* motion = nullptr;
    ID3D11Resource* exposure = nullptr;
    ID3D11Resource* guide[3] = {}; // DLSSD only, see kGuideKeys
    unsigned guideBase[3][2] = {};
    void *worldToView = nullptr, *viewToClip = nullptr;
    unsigned renderW = 0, renderH = 0;
    unsigned colorBase[2] = {}, depthBase[2] = {}, motionBase[2] = {};
    float jitterX = 0.f, jitterY = 0.f, mvScaleX = 1.f, mvScaleY = 1.f, preExposure = 1.f, frameTimeMs = 0.f;
    int reset = 0;
};

struct Feature
{
    NVSDK_NGX_Handle* handle = nullptr; // no IFeature* is kept: the core may destroy it (ChangeFeature)
    ComPtr<ID3D11Texture2D> output;
    ComPtr<ID3D11UnorderedAccessView> outputUav;
    unsigned renderW = 0, renderH = 0, outW = 0, outH = 0, format = 0;
    int flags = 0;
    bool forceReset = true;
    Upscaler requested {};
};

struct Outcome
{
    bool success = false;
    const char* reason = "none";
    int result = 0;
    unsigned long long serial = 0;
};

AddonUpscaleEval::LogFn _log = nullptr;
bool _enabled = false;
bool _ngxStarted = false;
bool _createFailed = false;
bool _stopped = false; // set on the first evaluate failure; the feature is released and nothing else runs
ID3D11Device* _device = nullptr; // identity only (not AddRef'd)
// Mark on the device that owns the feature. _device can be ReShade's proxy while events give the native device, so pointers cannot be
// compared; private data is shared by both. The value is the generation, so a mark left on a former owner does not match.
constexpr GUID kOwnerMark = { 0x9b0f6a52, 0x3d1e, 0x4c7a, { 0xa1, 0x5c, 0x27, 0x6e, 0x48, 0xd0, 0x93, 0xb4 } };
uint32_t _ownerGeneration = 0;
NVSDK_NGX_Parameter* _params = nullptr;
Feature _main;
int _createFlags = 0;
const char* _flagsSource = "none";
uint64_t _evaluates = 0, _succeeded = 0, _failures = 0;
unsigned _samples = 0, _controlDone = 0, _featuresCreated = 0, _releases = 0, _errorLines = 0;
unsigned _guidesLogged = 0; // features_created value of the last addon_upscale_dlssd_guides line
const char* _releaseReason = "none";
DWORD _handlesBefore = 0, _handlesAfter = 0;
unsigned _hooks = 0;
unsigned _sinceRecreate = 0;

// E1.11c: context state isolation.
ComPtr<ID3DDeviceContextState> _workState;     // the add-on's own work runs in this private state
ComPtr<ID3DDeviceContextState> _sentinelState; // test mode: stands in for the host while the sentinels are bound
ID3D11Device* _stateDevice = nullptr;          // identity only
AddonD3D11State::Sentinels _sentinels;
bool _sentinelMode = false;
bool _skipRestore = false; // negative control: the work runs directly on the caller's state
int _inject = 0;           // test mode: 1 = fail the evaluate of frame kInjectFrame, 2 = throw inside its isolated section
bool _sentinelLogged = false;
thread_local unsigned _window = 0; // > 0 while the add-on's own context work runs on this thread
uint64_t _windows = 0, _windowBinds = 0;
constexpr uint64_t kInjectFrame = 240;

// backend= of every line comes from the live object, never from the request.
std::string BackendName(IFeature* feature) { return AddonUpscaler::BackendName(feature); }

bool IsRequested(IFeature* feature) { return BackendName(feature) == AddonUpscaler::Request().name; }

const char* MismatchReason(Upscaler requested)
{
    return requested == Upscaler::FSR22 ? "backend_not_fsr22" : "backend_mismatch";
}

void Error(const char* stage, const char* reason, uint64_t frame)
{
    if (_errorLines++ < kMaxErrorLines)
        _log("event=addon_upscale_eval_error stage=%s reason=%s frame=%llu", stage, reason, static_cast<unsigned long long>(frame));
}

DWORD HandleCount()
{
    DWORD count = 0;
    GetProcessHandleCount(GetCurrentProcess(), &count);
    return count;
}

// ---- tolerant readers of the demo's parameter block (read only) ----
ID3D11Resource* GetResource(NVSDK_NGX_Parameter* params, const char* key)
{
    ID3D11Resource* resource = nullptr;
    if (params->Get(key, &resource) == NVSDK_NGX_Result_Success)
        return resource;
    void* pointer = nullptr;
    return params->Get(key, &pointer) == NVSDK_NGX_Result_Success ? static_cast<ID3D11Resource*>(pointer) : nullptr;
}

bool GetUInt(NVSDK_NGX_Parameter* params, const char* key, unsigned& out)
{
    unsigned int u = 0;
    if (params->Get(key, &u) == NVSDK_NGX_Result_Success)
    {
        out = u;
        return true;
    }
    int i = 0;
    if (params->Get(key, &i) == NVSDK_NGX_Result_Success && i >= 0)
    {
        out = static_cast<unsigned>(i);
        return true;
    }
    return false;
}

float GetFloat(NVSDK_NGX_Parameter* params, const char* key, float fallback)
{
    float f = 0.f;
    if (params->Get(key, &f) == NVSDK_NGX_Result_Success)
        return f;
    double d = 0.0;
    return params->Get(key, &d) == NVSDK_NGX_Result_Success ? static_cast<float>(d) : fallback;
}

Inputs ReadInputs(NVSDK_NGX_Parameter* game)
{
    Inputs in;
    in.color = GetResource(game, NVSDK_NGX_Parameter_Color);
    in.depth = GetResource(game, NVSDK_NGX_Parameter_Depth);
    for (size_t i = 0; i < std::size(kGuideKeys); ++i)
    {
        in.guide[i] = GetResource(game, kGuideKeys[i]);
        const std::string base = kGuideBaseKeys[i];
        GetUInt(game, (base + ".Subrect.Base.X").c_str(), in.guideBase[i][0]);
        GetUInt(game, (base + ".Subrect.Base.Y").c_str(), in.guideBase[i][1]);
    }
    game->Get(kWorldToViewKey, &in.worldToView);
    game->Get(kViewToClipKey, &in.viewToClip);
    in.motion = GetResource(game, NVSDK_NGX_Parameter_MotionVectors);
    in.exposure = GetResource(game, NVSDK_NGX_Parameter_ExposureTexture);
    GetUInt(game, NVSDK_NGX_Parameter_DLSS_Render_Subrect_Dimensions_Width, in.renderW);
    GetUInt(game, NVSDK_NGX_Parameter_DLSS_Render_Subrect_Dimensions_Height, in.renderH);
    GetUInt(game, NVSDK_NGX_Parameter_DLSS_Input_Color_Subrect_Base_X, in.colorBase[0]);
    GetUInt(game, NVSDK_NGX_Parameter_DLSS_Input_Color_Subrect_Base_Y, in.colorBase[1]);
    GetUInt(game, NVSDK_NGX_Parameter_DLSS_Input_Depth_Subrect_Base_X, in.depthBase[0]);
    GetUInt(game, NVSDK_NGX_Parameter_DLSS_Input_Depth_Subrect_Base_Y, in.depthBase[1]);
    GetUInt(game, NVSDK_NGX_Parameter_DLSS_Input_MV_SubrectBase_X, in.motionBase[0]);
    GetUInt(game, NVSDK_NGX_Parameter_DLSS_Input_MV_SubrectBase_Y, in.motionBase[1]);
    in.jitterX = GetFloat(game, NVSDK_NGX_Parameter_Jitter_Offset_X, 0.f);
    in.jitterY = GetFloat(game, NVSDK_NGX_Parameter_Jitter_Offset_Y, 0.f);
    // A 0 MV scale / pre-exposure means 1.0 (same rule as the SDK helpers).
    in.mvScaleX = GetFloat(game, NVSDK_NGX_Parameter_MV_Scale_X, 1.f);
    in.mvScaleY = GetFloat(game, NVSDK_NGX_Parameter_MV_Scale_Y, 1.f);
    in.preExposure = GetFloat(game, NVSDK_NGX_Parameter_DLSS_Pre_Exposure, 1.f);
    if (in.mvScaleX == 0.f)
        in.mvScaleX = 1.f;
    if (in.mvScaleY == 0.f)
        in.mvScaleY = 1.f;
    if (in.preExposure == 0.f)
        in.preExposure = 1.f;
    in.frameTimeMs = GetFloat(game, NVSDK_NGX_Parameter_FrameTimeDeltaInMsec, 0.f);
    unsigned reset = 0;
    GetUInt(game, NVSDK_NGX_Parameter_Reset, reset);
    in.reset = reset == 1 ? 1 : 0;
    return in;
}

bool CreateOutput(ID3D11Device* device, unsigned width, unsigned height, DXGI_FORMAT format, Feature& f)
{
    D3D11_TEXTURE2D_DESC desc {};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, &f.output)))
        return false;
    if (FAILED(device->CreateUnorderedAccessView(f.output.Get(), nullptr, &f.outputUav)))
        return false;
    f.format = static_cast<unsigned>(format);
    return true;
}

void ReleaseFeatureObject(Feature& f)
{
    if (f.handle != nullptr)
    {
        const unsigned id = f.handle->Id;
        AddonUpscaler::BridgeWaitIdle();
        NVSDK_NGX_D3D11_ReleaseFeature(f.handle); // sleeps 500 ms in the core
        State::Instance().changeBackend.erase(id);
        State::Instance().newBackend = Upscaler::Reset;
    }
    State::Instance().currentFeature = nullptr;
    f = Feature {};
}

// The core owns the feature object and can replace it, so it is looked up each time and never stored.
IFeature* Resolve(const Feature& f) { return f.handle != nullptr ? NVNGXDx11AddonFeature(f.handle->Id) : nullptr; }

// DLSS render preset hints found in our block after the creation (what was handed to NGX, not what the model reports).
std::string PresetInBlock(Upscaler upscaler)
{
    if (upscaler != Upscaler::DLSS && upscaler != Upscaler::DLSS_on12 && upscaler != Upscaler::DLSSD)
        return "none";
    static const char* const keys[] = { NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_DLAA,
                                        NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_UltraQuality,
                                        NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Quality,
                                        NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Balanced,
                                        NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Performance,
                                        NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_UltraPerformance };
    unsigned first = 0;
    for (size_t i = 0; i < std::size(keys); ++i)
    {
        unsigned value = 0;
        GetUInt(_params, keys[i], value);
        if (i == 0)
            first = value;
        else if (value != first)
            return "mixed";
    }
    if (first == 0)
        return "default";
    return first <= 15 ? std::string(1, static_cast<char>('A' + first - 1)) : std::to_string(first);
}

// One line per creation, only when a backend was requested through the environment (unset: the log is as before E1.14a).
void LogBackend(const Feature& f, const char* failure, uint64_t frame)
{
    if (!AddonUpscaler::Request().fromEnv)
        return;
    IFeature* feature = Resolve(f);
    const feature_version version = feature != nullptr ? feature->Version() : feature_version {};
    const std::string module = feature != nullptr ? AddonUpscaler::BackendModule(feature->GetUpscalerType()) : "none";
    _log("event=addon_upscale_backend frame=%llu requested=%s actual=%s version=%u.%u.%u preset=%s module=%s result=%s",
         static_cast<unsigned long long>(frame), AddonUpscaler::Request().name, BackendName(feature).c_str(), version.major,
         version.minor, version.patch, feature != nullptr ? PresetInBlock(feature->GetUpscalerType()).c_str() : "none", module.c_str(),
         failure == nullptr ? "ok" : failure);
}

// The versions the loaded FFX DLL offers on this device, once per process (ffx_12 only).
void LogFfxVersions()
{
    static bool logged = false;
    const auto& versions = State::Instance().ffxUpscalerVersionsDx12;
    if (logged || AddonUpscaler::Request().upscaler != Upscaler::FFX_on12 || versions.names.empty())
        return;
    logged = true;
    std::string names;
    for (const char* name : versions.names)
    {
        std::string text = name != nullptr ? name : "null";
        std::replace(text.begin(), text.end(), ' ', '_');
        names += (names.empty() ? "" : ",") + text;
    }
    _log("event=addon_upscale_ffx_versions count=%zu names=%s requested_index=%d used_index=%d", versions.names.size(),
         names.c_str(), AddonUpscaler::Request().ffxIndex, Config::Instance()->FfxUpscalerIndex.value_or_default());
}

// Creates one feature of the requested backend + its add-on-owned output. CreateFeature returns Success even when the backend
// failed, so the object is inspected.
const char* CreateFeatureObject(ID3D11DeviceContext* context, ID3D11Device* device, unsigned renderW, unsigned renderH,
                                unsigned outW, unsigned outH, DXGI_FORMAT format, int flags, int quality, Feature& f)
{
    _params->Set(NVSDK_NGX_Parameter_Width, renderW);
    _params->Set(NVSDK_NGX_Parameter_Height, renderH);
    _params->Set(NVSDK_NGX_Parameter_OutWidth, outW);
    _params->Set(NVSDK_NGX_Parameter_OutHeight, outH);
    _params->Set(NVSDK_NGX_Parameter_PerfQualityValue, quality);
    _params->Set(NVSDK_NGX_Parameter_DLSS_Feature_Create_Flags, flags);
    // DLSS-D creation settings (DL unified denoiser, roughness packed in normals.w, hardware depth). Only reached when the
    // application passes its guides (Process checks first): without them the first evaluate crashes inside the driver's snippet.
    if (AddonUpscaler::Request().upscaler == Upscaler::DLSSD)
    {
        _params->Set("DLSS.Denoise.Mode", 1);
        _params->Set("DLSS.Roughness.Mode", 1u);
        _params->Set("DLSS.Use.HW.Depth", 1u);
    }

    State::Instance().currentFeature = nullptr;
    f.requested = AddonUpscaler::Request().upscaler;
    const NVSDK_NGX_Result created = NVSDK_NGX_D3D11_CreateFeature(
        context, f.requested == Upscaler::DLSSD ? NVSDK_NGX_Feature_RayReconstruction : NVSDK_NGX_Feature_SuperSampling, _params,
        &f.handle);
    State::Instance().currentFeature = nullptr;
    if (created != NVSDK_NGX_Result_Success || f.handle == nullptr)
        return "create_feature_failed";
    IFeature* feature = Resolve(f);
    if (feature == nullptr || !feature->IsInited())
        return "feature_not_inited";
    if (!IsRequested(feature))
        return MismatchReason(f.requested);
    // An index past the DLL's list is silently replaced by 0 inside the backend: that is not the version that was asked for.
    const int ffxIndex = AddonUpscaler::Request().ffxIndex;
    if (ffxIndex >= 0 && Config::Instance()->FfxUpscalerIndex.value_or_default() != ffxIndex)
        return "ffx_index_out_of_range";
    if (feature->DisplayWidth() != outW || feature->DisplayHeight() != outH || feature->RenderWidth() != renderW ||
        feature->RenderHeight() != renderH)
        return "size_mismatch";
    f.renderW = renderW;
    f.renderH = renderH;
    f.outW = outW;
    f.outH = outH;
    f.flags = flags;
    return CreateOutput(device, outW, outH, format, f) ? nullptr : "create_output";
}

// One evaluate through the module entry point with our own parameter block. success requires: core ran the backend once for this
// handle and it reported success, feature still registered/inited/FSR 2.2, no backend-change request, frame counter advanced.
// It cannot detect wrong-but-written pixels (covered by the sampled metrics).
Outcome Evaluate(ID3D11DeviceContext* context, Feature& f, const Inputs& in)
{
    Outcome out;
    _params->Set(NVSDK_NGX_Parameter_Color, in.color);
    _params->Set(NVSDK_NGX_Parameter_Depth, in.depth);
    _params->Set(NVSDK_NGX_Parameter_MotionVectors, in.motion);
    _params->Set(NVSDK_NGX_Parameter_Output, static_cast<ID3D11Resource*>(f.output.Get()));
    _params->Set(NVSDK_NGX_Parameter_ExposureTexture, in.exposure);
    _params->Set(NVSDK_NGX_Parameter_DLSS_Render_Subrect_Dimensions_Width, in.renderW);
    _params->Set(NVSDK_NGX_Parameter_DLSS_Render_Subrect_Dimensions_Height, in.renderH);
    _params->Set(NVSDK_NGX_Parameter_DLSS_Input_Color_Subrect_Base_X, in.colorBase[0]);
    _params->Set(NVSDK_NGX_Parameter_DLSS_Input_Color_Subrect_Base_Y, in.colorBase[1]);
    _params->Set(NVSDK_NGX_Parameter_DLSS_Input_Depth_Subrect_Base_X, in.depthBase[0]);
    _params->Set(NVSDK_NGX_Parameter_DLSS_Input_Depth_Subrect_Base_Y, in.depthBase[1]);
    _params->Set(NVSDK_NGX_Parameter_DLSS_Input_MV_SubrectBase_X, in.motionBase[0]);
    _params->Set(NVSDK_NGX_Parameter_DLSS_Input_MV_SubrectBase_Y, in.motionBase[1]);
    _params->Set(NVSDK_NGX_Parameter_DLSS_Output_Subrect_Base_X, 0u);
    _params->Set(NVSDK_NGX_Parameter_DLSS_Output_Subrect_Base_Y, 0u);
    _params->Set(NVSDK_NGX_Parameter_Jitter_Offset_X, in.jitterX);
    _params->Set(NVSDK_NGX_Parameter_Jitter_Offset_Y, in.jitterY);
    _params->Set(NVSDK_NGX_Parameter_MV_Scale_X, in.mvScaleX);
    _params->Set(NVSDK_NGX_Parameter_MV_Scale_Y, in.mvScaleY);
    _params->Set(NVSDK_NGX_Parameter_Reset, f.forceReset ? 1 : in.reset);
    _params->Set(NVSDK_NGX_Parameter_DLSS_Pre_Exposure, in.preExposure);
    _params->Set(NVSDK_NGX_Parameter_FrameTimeDeltaInMsec, in.frameTimeMs); // < 1 ms: the core uses its own clock
    _params->Set(NVSDK_NGX_Parameter_Sharpness, 0.0f);
    if (f.requested == Upscaler::DLSSD)
    {
        for (size_t i = 0; i < std::size(kGuideKeys); ++i)
        {
            const std::string base = kGuideBaseKeys[i];
            _params->Set(kGuideKeys[i], in.guide[i]);
            _params->Set((base + ".Subrect.Base.X").c_str(), in.guideBase[i][0]);
            _params->Set((base + ".Subrect.Base.Y").c_str(), in.guideBase[i][1]);
        }
        _params->Set(kWorldToViewKey, in.worldToView);
        _params->Set(kViewToClipKey, in.viewToClip);
    }

    State& state = State::Instance();
    const unsigned id = f.handle->Id;
    unsigned handleBefore = 0, handleAfter = 0;
    unsigned long long serialBefore = 0;
    NVNGXDx11AddonLastUpscale(&handleBefore, &serialBefore);
    IFeature* before = Resolve(f);
    if (before == nullptr || state.changeBackend[id])
    {
        // Evaluating now would make the core destroy and replace the feature (ChangeFeature).
        out.reason = before == nullptr ? "feature_lost" : "backend_change_requested";
        return out;
    }
    const long framesBefore = before->FrameCount();
    state.currentFeature = nullptr;
    const NVSDK_NGX_Result result = NVSDK_NGX_D3D11_EvaluateFeature(context, f.handle, _params, nullptr);
    const bool upscaled = NVNGXDx11AddonLastUpscale(&handleAfter, &out.serial);
    out.result = static_cast<int>(result);
    f.forceReset = false;
    state.currentFeature = nullptr;
    IFeature* after = state.changeBackend[id] ? nullptr : Resolve(f);

    if (result != NVSDK_NGX_Result_Success)
        out.reason = "evaluate_result";
    else if (out.serial != serialBefore + 1 || handleAfter != id)
        out.reason = "backend_not_run";
    else if (!upscaled)
        out.reason = "backend_failed";
    else if (state.changeBackend[id])
        out.reason = "backend_change_requested";
    else if (after != nullptr && !IsRequested(after))
        out.reason = MismatchReason(f.requested);
    else if (after == nullptr || after != before || !after->IsInited())
        out.reason = "feature_lost";
    else if (after->FrameCount() != framesBefore + 1)
        out.reason = "frame_count";
    else
        out.success = true;
    return out;
}

// ---- readback metrics ----
struct Image
{
    unsigned width = 0, height = 0;
    std::vector<float> rgb; // linear, 3 floats per pixel
};

// R16G16B16A16_FLOAT region -> linear float RGB.
bool ReadImage(ID3D11DeviceContext* context, ID3D11Resource* resource, unsigned offX, unsigned offY, unsigned width,
               unsigned height, Image& image)
{
    ComPtr<ID3D11Texture2D> staging;
    D3D11_TEXTURE2D_DESC desc {};
    D3D11_MAPPED_SUBRESOURCE mapped {};
    const char* stage = "";
    HRESULT hr = S_OK;
    if (!AddonNgxObserver::MapStaging(context, resource, &staging, desc, mapped, stage, hr))
        return false;
    const bool fits = desc.Format == DXGI_FORMAT_R16G16B16A16_FLOAT && width != 0 && height != 0 && offX + width <= desc.Width &&
                      offY + height <= desc.Height;
    if (fits)
    {
        image.width = width;
        image.height = height;
        image.rgb.resize(static_cast<size_t>(width) * height * 3);
        for (unsigned y = 0; y < height; ++y)
        {
            const auto* row = reinterpret_cast<const uint16_t*>(static_cast<const uint8_t*>(mapped.pData) +
                                                                static_cast<size_t>(y + offY) * mapped.RowPitch) +
                              static_cast<size_t>(offX) * 4;
            for (unsigned x = 0; x < width; ++x)
                for (unsigned c = 0; c < 3; ++c)
                    image.rgb[(static_cast<size_t>(y) * width + x) * 3 + c] = AddonNgxObserver::HalfToFloat(row[x * 4 + c]);
        }
    }
    context->Unmap(staging.Get(), 0);
    return fits;
}

// R8G8B8A8_UNORM output, no quality metric: counts the pixels still holding kClearUnorm and the distinct RGB values.
bool CheckWritten(ID3D11DeviceContext* context, ID3D11Resource* resource, unsigned width, unsigned height, uint64_t& cleared,
                  uint64_t& distinct)
{
    ComPtr<ID3D11Texture2D> staging;
    D3D11_TEXTURE2D_DESC desc {};
    D3D11_MAPPED_SUBRESOURCE mapped {};
    const char* stage = "";
    HRESULT hr = S_OK;
    if (!AddonNgxObserver::MapStaging(context, resource, &staging, desc, mapped, stage, hr))
        return false;
    const bool fits = desc.Format == DXGI_FORMAT_R8G8B8A8_UNORM && width != 0 && height != 0 && width <= desc.Width &&
                      height <= desc.Height;
    if (fits)
    {
        std::vector<uint32_t> values;
        values.reserve(static_cast<size_t>(width) * height);
        cleared = 0;
        for (unsigned y = 0; y < height; ++y)
        {
            const auto* row = static_cast<const uint8_t*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch;
            for (unsigned x = 0; x < width; ++x)
            {
                const uint8_t* p = row + static_cast<size_t>(x) * 4;
                if (p[0] == 255 && p[1] == 0 && p[2] == 255)
                    ++cleared;
                values.push_back(p[0] | (p[1] << 8) | (static_cast<uint32_t>(p[2]) << 16));
            }
        }
        std::sort(values.begin(), values.end());
        distinct = static_cast<uint64_t>(std::unique(values.begin(), values.end()) - values.begin());
    }
    context->Unmap(staging.Get(), 0);
    return fits;
}

// Declared mapping of linear HDR values to [0,1] used by every metric: x/(1+x) of max(x,0); non-finite counts as 0.
float Map01(float value)
{
    if (!std::isfinite(value) || value <= 0.f)
        return 0.f;
    return value / (1.f + value);
}

// Bilinear upscale of the render image (half-pixel centres, clamp), in linear space.
Image Bilinear(const Image& source, unsigned width, unsigned height, float shiftX = 0.f, float shiftY = 0.f)
{
    Image out;
    out.width = width;
    out.height = height;
    out.rgb.resize(static_cast<size_t>(width) * height * 3);
    for (unsigned y = 0; y < height; ++y)
    {
        const float sy = (std::max)(0.f, (y + 0.5f) * source.height / height - 0.5f + shiftY);
        const unsigned y0 = (std::min)(static_cast<unsigned>(sy), source.height - 1), y1 = (std::min)(y0 + 1, source.height - 1);
        const float fy = sy - y0;
        for (unsigned x = 0; x < width; ++x)
        {
            const float sx = (std::max)(0.f, (x + 0.5f) * source.width / width - 0.5f + shiftX);
            const unsigned x0 = (std::min)(static_cast<unsigned>(sx), source.width - 1), x1 = (std::min)(x0 + 1, source.width - 1);
            const float fx = sx - x0;
            for (unsigned c = 0; c < 3; ++c)
            {
                const auto at = [&](unsigned px, unsigned py) {
                    return source.rgb[(static_cast<size_t>(py) * source.width + px) * 3 + c];
                };
                out.rgb[(static_cast<size_t>(y) * width + x) * 3 + c] =
                    (at(x0, y0) * (1 - fx) + at(x1, y0) * fx) * (1 - fy) + (at(x0, y1) * (1 - fx) + at(x1, y1) * fx) * fy;
            }
        }
    }
    return out;
}

double MeanAbsDifference(const Image& a, const Image& b)
{
    if (a.rgb.size() != b.rgb.size() || a.rgb.empty())
        return -1.0;
    double sum = 0.0;
    for (size_t i = 0; i < a.rgb.size(); ++i)
        sum += std::fabs(static_cast<double>(Map01(a.rgb[i])) - static_cast<double>(Map01(b.rgb[i])));
    return sum / static_cast<double>(a.rgb.size());
}

// Trivial upscales of the same render image, used as controls: nearest, or bilinear with the sample position shifted by
// (shiftX, shiftY) render pixels. FSR's convention: texel i holds scene position i + 0.5 - jitter, so +jitter compensates.
Image Nearest(const Image& source, unsigned width, unsigned height)
{
    Image out;
    out.width = width;
    out.height = height;
    out.rgb.resize(static_cast<size_t>(width) * height * 3);
    for (unsigned y = 0; y < height; ++y)
    {
        const unsigned sy = (std::min)(static_cast<unsigned>((y + 0.5f) * source.height / height), source.height - 1);
        for (unsigned x = 0; x < width; ++x)
        {
            const unsigned sx = (std::min)(static_cast<unsigned>((x + 0.5f) * source.width / width), source.width - 1);
            std::memcpy(&out.rgb[(static_cast<size_t>(y) * width + x) * 3],
                        &source.rgb[(static_cast<size_t>(sy) * source.width + sx) * 3], 3 * sizeof(float));
        }
    }
    return out;
}

// Pixels of the reference whose mapped-luminance forward gradient exceeds kEdgeGradient.
std::vector<uint8_t> EdgeMask(const Image& reference, size_t& count)
{
    const unsigned w = reference.width, h = reference.height;
    const auto luma = [&](unsigned x, unsigned y) {
        const float* p = &reference.rgb[(static_cast<size_t>(y) * w + x) * 3];
        return (static_cast<double>(Map01(p[0])) + Map01(p[1]) + Map01(p[2])) / 3.0;
    };
    std::vector<uint8_t> mask(static_cast<size_t>(w) * h, 0);
    count = 0;
    for (unsigned y = 0; y + 1 < h; ++y)
        for (unsigned x = 0; x + 1 < w; ++x)
            if (std::fabs(luma(x + 1, y) - luma(x, y)) + std::fabs(luma(x, y + 1) - luma(x, y)) > kEdgeGradient)
            {
                mask[static_cast<size_t>(y) * w + x] = 1;
                ++count;
            }
    return mask;
}

double MaskedMeanAbsDifference(const Image& a, const Image& b, const std::vector<uint8_t>& mask, size_t count)
{
    if (a.rgb.size() != b.rgb.size() || a.rgb.size() != mask.size() * 3 || count == 0)
        return -1.0;
    double sum = 0.0;
    for (size_t i = 0; i < mask.size(); ++i)
        if (mask[i])
            for (unsigned c = 0; c < 3; ++c)
                sum += std::fabs(static_cast<double>(Map01(a.rgb[i * 3 + c])) - static_cast<double>(Map01(b.rgb[i * 3 + c])));
    return sum / (static_cast<double>(count) * 3.0);
}

struct Stats
{
    uint64_t nonfinite = 0, nonblack = 0, sentinel = 0, distinct = 0;
    double mean[3] = {}, stddev[3] = {};
};

// nonblack: pixels with any mapped channel above 1/255. distinct: distinct 8-bit quantised mapped RGB values.
Stats Measure(const Image& image)
{
    Stats s;
    const size_t pixels = image.rgb.size() / 3;
    if (pixels == 0)
        return s;
    std::vector<uint32_t> keys(pixels);
    double sum[3] = {}, squares[3] = {};
    for (size_t i = 0; i < pixels; ++i)
    {
        const float* p = &image.rgb[i * 3];
        uint32_t key = 0;
        bool finite = true, black = true;
        for (unsigned c = 0; c < 3; ++c)
        {
            finite = finite && std::isfinite(p[c]);
            const double v = Map01(p[c]);
            sum[c] += v;
            squares[c] += v * v;
            if (v > 1.0 / 255.0)
                black = false;
            key = (key << 8) | static_cast<uint32_t>(v * 255.0 + 0.5);
        }
        if (!finite)
            ++s.nonfinite;
        if (!black)
            ++s.nonblack;
        if (p[0] == kSentinel && p[1] == kSentinel && p[2] == kSentinel)
            ++s.sentinel;
        keys[i] = key;
    }
    std::sort(keys.begin(), keys.end());
    s.distinct = static_cast<uint64_t>(std::unique(keys.begin(), keys.end()) - keys.begin());
    for (unsigned c = 0; c < 3; ++c)
    {
        s.mean[c] = sum[c] / pixels;
        s.stddev[c] = std::sqrt((std::max)(0.0, squares[c] / pixels - s.mean[c] * s.mean[c]));
    }
    return s;
}

// ---- context state isolation (E1.11c) ----
void DropStateObjects()
{
    _workState.Reset();
    _sentinelState.Reset();
    _sentinels.Release();
    _stateDevice = nullptr;
}

struct WindowMark
{
    WindowMark()
    {
        if (_window++ == 0)
            ++_windows;
    }
    ~WindowMark() { --_window; }
};

bool EnsureStateObjects(ID3D11Device* device)
{
    if (_stateDevice != device)
        DropStateObjects();
    if (!_workState && !AddonD3D11State::CreateContextState(device, &_workState))
        return false;
    if (_sentinelMode && !_sentinelState && !AddonD3D11State::CreateContextState(device, &_sentinelState))
        return false;
    if (_sentinelMode && !_sentinels.Created() && !_sentinels.Create(device))
        return false;
    _stateDevice = device;
    if (_sentinelMode && !_sentinelLogged)
    {
        _sentinelLogged = true;
        std::string list;
        for (const uint64_t resource : _sentinels.Resources())
        {
            char text[24] {};
            std::snprintf(text, sizeof(text), "%s0x%llX", list.empty() ? "" : ",", static_cast<unsigned long long>(resource));
            list += text;
        }
        _log("event=addon_upscale_sentinel counter=%u resources=%s", AddonD3D11State::Sentinels::kCounter, list.c_str());
    }
    return true;
}

// Runs the add-on's own context work isolated from the caller's D3D11 state, also when it throws. With probe, the context is
// fingerprinted around the isolated section (event=addon_upscale_state). In sentinel mode the section under test is entered with
// the add-on's sentinels bound in a stand-in state, and the caller's state is fingerprinted around the whole thing
// (host_changed). Returns false, without running the work, when the isolation cannot be set up.
bool RunIsolated(ID3D11DeviceContext* context, ID3D11Device* device, const char* phase, uint64_t frame, bool probe,
                 const std::function<void()>& work)
{
    WindowMark window;
    ComPtr<ID3D11DeviceContext1> context1;
    if (context == nullptr || device == nullptr || context->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE ||
        FAILED(context->QueryInterface(IID_PPV_ARGS(&context1))) || !EnsureStateObjects(device))
    {
        Error("state", "isolation_unavailable", frame);
        return false;
    }

    const bool sentinels = probe && _sentinelMode;
    AddonD3D11State::Fingerprint host, before, after;
    std::exception_ptr failure;
    unsigned counter = 0;
    if (probe)
        host = AddonD3D11State::Capture(context1.Get());
    {
        std::optional<AddonD3D11State::Scope> outer;
        if (sentinels)
        {
            outer.emplace(context1.Get(), _sentinelState.Get());
            _sentinels.Bind(context1.Get());
        }
        if (probe)
            before = AddonD3D11State::Capture(context1.Get());
        try
        {
            std::optional<AddonD3D11State::Scope> inner;
            if (!_skipRestore)
                inner.emplace(context1.Get(), _workState.Get());
            work();
        }
        catch (...)
        {
            failure = std::current_exception();
        }
        if (probe)
        {
            after = AddonD3D11State::Capture(context1.Get());
            if (sentinels)
                counter = _sentinels.ReadCounter(context1.Get());
        }
    }
    if (probe)
    {
        const std::string hostChanged = AddonD3D11State::Diff(host, AddonD3D11State::Capture(context1.Get()));
        char counterText[16] = "na";
        if (sentinels)
            std::snprintf(counterText, sizeof(counterText), "%u", counter);
        _log("event=addon_upscale_state phase=%s frame=%llu changed=%s bound_before=%s restore=%s sentinel=%u host_changed=%s "
             "uav_counter=%s threw=%u",
             phase, static_cast<unsigned long long>(frame), AddonD3D11State::Diff(before, after).c_str(),
             AddonD3D11State::Bound(before).c_str(), _skipRestore ? "skipped" : "swap", sentinels ? 1u : 0u,
             hostChanged.c_str(), counterText, failure ? 1u : 0u);
    }
    if (failure)
        std::rethrow_exception(failure);
    return true;
}

// ---- lifetime ----
void Release(const char* reason)
{
    if (!_ngxStarted)
    {
        DropStateObjects();
        return;
    }
    const auto start = std::chrono::steady_clock::now();
    const bool held = _main.handle != nullptr;
    const auto work = [&]
    {
        if (held)
            ReleaseFeatureObject(_main);
        if (_params != nullptr)
        {
            NVSDK_NGX_D3D11_DestroyParameters(_params);
            _params = nullptr;
        }
        AddonUpscaler::StopNgxLayer();
    };
    // Isolated while the device is known to be alive. On destroy_device / addon_uninit / device_changed the context state no
    // longer matters (or is not reachable) and the release runs as it is.
    bool isolated = false;
    if (_device != nullptr &&
        (std::strcmp(reason, "destroy_swapchain") == 0 || std::strcmp(reason, "evaluate_failure") == 0 ||
         std::strcmp(reason, "host_ngx_shutdown") == 0 || std::strcmp(reason, "missing_dlssd_inputs") == 0))
    {
        ComPtr<ID3D11DeviceContext> context;
        _device->GetImmediateContext(&context);
        isolated = RunIsolated(context.Get(), _device, "release", _evaluates, true, work);
    }
    if (!isolated)
    {
        WindowMark window;
        work();
    }
    DropStateObjects(); // device children: they would keep the device alive
    _ngxStarted = false;
    _device = nullptr;
    _handlesAfter = HandleCount();
    _hooks = AddonCoreInit::HooksChangedSinceBaseline();
    if (held)
    {
        ++_releases;
        _releaseReason = reason;
    }
    _log("event=addon_upscale_release reason=%s features=%u handles_after=%lu hooks_installed=%u elapsed_ms=%lld", reason,
         held ? 1u : 0u, static_cast<unsigned long>(_handlesAfter), _hooks,
         static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count()));
}

bool EnsureMainFeature(ID3D11DeviceContext* context, ID3D11Device* device, NVSDK_NGX_Parameter* game, const Inputs& in,
                       uint64_t frame)
{
    if (_createFailed)
        return false;
    const auto fail = [&](const char* stage, const char* reason) {
        _createFailed = true;
        Error(stage, reason, frame);
        return false;
    };

    // Output size: the creation keys of the demo's block, else the demo's output texture.
    ID3D11Resource* gameOutput = GetResource(game, NVSDK_NGX_Parameter_Output);
    ComPtr<ID3D11Texture2D> gameTexture;
    D3D11_TEXTURE2D_DESC gameDesc {};
    if (gameOutput == nullptr || FAILED(gameOutput->QueryInterface(IID_PPV_ARGS(&gameTexture))))
        return fail("create", "no_game_output");
    gameTexture->GetDesc(&gameDesc);
    unsigned outW = 0, outH = 0;
    if (!GetUInt(game, NVSDK_NGX_Parameter_OutWidth, outW) || !GetUInt(game, NVSDK_NGX_Parameter_OutHeight, outH))
    {
        outW = gameDesc.Width;
        outH = gameDesc.Height;
    }

    // Create flags: the demo reuses its creation parameter block for evaluate. Without the key nothing is guessed.
    unsigned read = 0;
    if (!GetUInt(game, NVSDK_NGX_Parameter_DLSS_Feature_Create_Flags, read))
        return fail("create", "create_flags_missing");
    int flags = static_cast<int>(read);
    const char* flagsSource = "eval_param_block";
    // Without auto exposure FSR 2.2 needs an exposure texture; without one the core would request a backend change.
    if (!(flags & NVSDK_NGX_DLSS_Feature_Flags_AutoExposure) && in.exposure == nullptr)
    {
        flags |= NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
        flagsSource = "auto_exposure_added";
    }

    if (_main.handle != nullptr && device != _device)
        Release("device_changed");
    bool sameSizesNow = false;
    if (_main.handle != nullptr)
    {
        sameSizesNow = _main.renderW == in.renderW && _main.renderH == in.renderH && _main.outW == outW &&
                       _main.outH == outH && _main.format == static_cast<unsigned>(gameDesc.Format);
        if (sameSizesNow && _main.flags == flags)
            return true;
    }

    // Everything below (NGX init, recreation release, creation) runs isolated from the caller's context state.
    bool created = false;
    const bool isolated = RunIsolated(context, device, "create", frame, true, [&] {
        if (_main.handle != nullptr)
        {
            const bool sameSizes = _main.renderW == in.renderW && _main.renderH == in.renderH && _main.outW == outW &&
                                   _main.outH == outH && _main.format == static_cast<unsigned>(gameDesc.Format);
            _log("event=addon_upscale_eval_recreate frame=%llu reason=%s old_render=%ux%u old_output=%ux%u old_flags=0x%X "
                 "new_render=%ux%u new_output=%ux%u new_flags=0x%X",
                 static_cast<unsigned long long>(frame), sameSizes ? "create_flags" : "size", _main.renderW, _main.renderH,
                 _main.outW, _main.outH, static_cast<unsigned>(_main.flags), in.renderW, in.renderH, outW, outH,
                 static_cast<unsigned>(flags));
            ReleaseFeatureObject(_main);
            ++_releases;
            _releaseReason = "recreate";
            _sinceRecreate = 1;
        }
        _createFlags = flags;
        _flagsSource = flagsSource;

        if (_handlesBefore == 0)
            _handlesBefore = HandleCount();
        if (!_ngxStarted)
        {
            const int init = AddonUpscaler::StartNgxLayer(device, AddonUpscaler::Request());
            if (init != static_cast<int>(NVSDK_NGX_Result_Success))
            {
                fail("init", AddonUpscaler::StartFailure());
                return;
            }
            _ngxStarted = true;
            _device = device;
            ++_ownerGeneration;
            device->SetPrivateData(kOwnerMark, sizeof(_ownerGeneration), &_ownerGeneration);
        }
        if (_params == nullptr &&
            (NVSDK_NGX_D3D11_AllocateParameters(&_params) != NVSDK_NGX_Result_Success || _params == nullptr))
        {
            fail("create", "allocate_parameters");
            return;
        }

        unsigned quality = static_cast<unsigned>(NVSDK_NGX_PerfQuality_Value_Balanced);
        GetUInt(game, NVSDK_NGX_Parameter_PerfQualityValue, quality);

        const char* failure = CreateFeatureObject(context, device, in.renderW, in.renderH, outW, outH, gameDesc.Format, _createFlags,
                                                  static_cast<int>(quality), _main);
        LogBackend(_main, failure, frame);
        LogFfxVersions();
        if (failure != nullptr)
        {
            ReleaseFeatureObject(_main);
            fail("create", failure);
            return;
        }
        ++_featuresCreated;
        IFeature* feature = Resolve(_main);
        _log("event=addon_upscale_eval_create result=ok frame=%llu backend=%s route=ngx_in_process render=%ux%u output=%ux%u format=%u "
             "create_flags=0x%X flags_source=%s hdr=%u depth_inverted=%u auto_exposure=%u low_res_mv=%u jittered_mv=%u "
             "exposure_texture=%u handles_before=%lu",
             static_cast<unsigned long long>(frame), BackendName(feature).c_str(), _main.renderW, _main.renderH, _main.outW,
             _main.outH, _main.format, static_cast<unsigned>(_createFlags), _flagsSource, feature->IsHdr() ? 1u : 0u, feature->DepthInverted() ? 1u : 0u,
             feature->AutoExposure() ? 1u : 0u, feature->LowResMV() ? 1u : 0u, feature->JitteredMV() ? 1u : 0u,
             in.exposure != nullptr ? 1u : 0u, static_cast<unsigned long>(_handlesBefore));
        AddonUpscaler::LogBridgeReady(device, frame);
        created = true;
    });
    return isolated && created;
}

bool UniformTexture(ID3D11Device* device, unsigned width, unsigned height, DXGI_FORMAT format, const void* texel, size_t bytes,
                    ComPtr<ID3D11Texture2D>& texture)
{
    std::vector<uint8_t> data(static_cast<size_t>(width) * height * bytes);
    for (size_t i = 0; i < data.size(); i += bytes)
        std::memcpy(data.data() + i, texel, bytes);
    D3D11_TEXTURE2D_DESC desc {};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA initial {};
    initial.pSysMem = data.data();
    initial.SysMemPitch = static_cast<UINT>(width * bytes);
    return SUCCEEDED(device->CreateTexture2D(&desc, &initial, &texture));
}

uint16_t Half(float value)
{
    // Exact for the few constants used here (0, 0.25, 0.5, 0.75, 1.0).
    if (value == 0.f)
        return 0;
    int exponent = 0;
    const float mantissa = std::frexp(value, &exponent);
    return static_cast<uint16_t>(((exponent + 14) << 10) | static_cast<int>((mantissa * 2.f - 1.f) * 1024.f));
}

// Constant-input control: second feature, uniform colour, constant depth, zero motion vectors, unit exposure.
void RunControl(ID3D11DeviceContext* context, ID3D11Device* device, const Inputs& live, uint64_t frame)
{
    const auto fail = [&](const char* reason) {
        _log("event=addon_upscale_control result=error frame=%llu reason=%s", static_cast<unsigned long long>(frame), reason);
    };
    const uint16_t color[4] = { Half(kControlColor[0]), Half(kControlColor[1]), Half(kControlColor[2]), Half(1.f) };
    const uint16_t motion[2] = { 0, 0 };
    const float depth = 0.5f, exposure = 1.0f;
    ComPtr<ID3D11Texture2D> colorTex, depthTex, motionTex, exposureTex;
    if (!UniformTexture(device, _main.outW, _main.outH, DXGI_FORMAT_R16G16B16A16_FLOAT, color, sizeof(color), colorTex) ||
        !UniformTexture(device, _main.outW, _main.outH, DXGI_FORMAT_R32_FLOAT, &depth, sizeof(depth), depthTex) ||
        !UniformTexture(device, _main.outW, _main.outH, DXGI_FORMAT_R16G16_FLOAT, motion, sizeof(motion), motionTex) ||
        !UniformTexture(device, 1, 1, DXGI_FORMAT_R32_FLOAT, &exposure, sizeof(exposure), exposureTex))
        return fail("create_inputs");

    Feature control;
    const char* failure = CreateFeatureObject(context, device, _main.renderW, _main.renderH, _main.outW, _main.outH,
                                              DXGI_FORMAT_R16G16B16A16_FLOAT, _createFlags, // independent of the demo's format
                                              static_cast<int>(NVSDK_NGX_PerfQuality_Value_Balanced), control);
    LogBackend(control, failure, frame);
    if (failure != nullptr)
    {
        ReleaseFeatureObject(control);
        return fail(failure);
    }
    Inputs in;
    ComPtr<ID3D11Texture2D> guideTex[3];
    if (control.requested == Upscaler::DLSSD)
    {
        // Constant guides to go with the constant colour (test values): grey diffuse, 4 % specular, one normal, roughness 1,
        // with the application's matrices of this frame.
        const uint8_t diffuse[4] = { 128, 128, 128, 255 }, specular[4] = { 10, 10, 10, 255 };
        const int16_t normal[4] = { 0, 0, 32767, 32767 };
        if (!UniformTexture(device, _main.outW, _main.outH, DXGI_FORMAT_R8G8B8A8_UNORM, diffuse, sizeof(diffuse), guideTex[0]) ||
            !UniformTexture(device, _main.outW, _main.outH, DXGI_FORMAT_R8G8B8A8_UNORM, specular, sizeof(specular), guideTex[1]) ||
            !UniformTexture(device, _main.outW, _main.outH, DXGI_FORMAT_R16G16B16A16_SNORM, normal, sizeof(normal), guideTex[2]))
        {
            ReleaseFeatureObject(control);
            return fail("create_inputs");
        }
        for (size_t i = 0; i < std::size(kGuideKeys); ++i)
            in.guide[i] = guideTex[i].Get();
        in.worldToView = live.worldToView;
        in.viewToClip = live.viewToClip;
    }
    in.color = colorTex.Get();
    in.depth = depthTex.Get();
    in.motion = motionTex.Get();
    in.exposure = exposureTex.Get();
    in.renderW = control.renderW;
    in.renderH = control.renderH;
    in.frameTimeMs = 16.6f;
    unsigned succeeded = 0;
    for (unsigned i = 0; i < kControlEvaluates; ++i)
    {
        if (i + 1 == kControlEvaluates)
        {
            const float sentinel[4] = { kSentinel, kSentinel, kSentinel, kSentinel };
            context->ClearUnorderedAccessViewFloat(control.outputUav.Get(), sentinel);
        }
        if (!Evaluate(context, control, in).success)
            break;
        ++succeeded;
    }
    Image output;
    const bool read = ReadImage(context, control.output.Get(), 0, 0, control.outW, control.outH, output);
    const Stats s = Measure(output);
    const unsigned outW = control.outW, outH = control.outH;
    const std::string backend = BackendName(Resolve(control));
    ReleaseFeatureObject(control);
    if (!read)
        return fail("readback");
    _controlDone = 1;
    _log("event=addon_upscale_control result=%s frame=%llu backend=%s evaluates=%u succeeded=%u output=%ux%u "
         "input=%.6f,%.6f,%.6f expected_mean=%.6f,%.6f,%.6f mean=%.6f,%.6f,%.6f stddev=%.6f,%.6f,%.6f nonfinite=%llu "
         "sentinel_pixels=%llu distinct_values=%llu",
         succeeded == kControlEvaluates ? "ok" : "error", static_cast<unsigned long long>(frame), backend.c_str(),
         kControlEvaluates, succeeded, outW,
         outH, kControlColor[0], kControlColor[1], kControlColor[2], Map01(kControlColor[0]), Map01(kControlColor[1]),
         Map01(kControlColor[2]), s.mean[0], s.mean[1], s.mean[2], s.stddev[0], s.stddev[1], s.stddev[2],
         static_cast<unsigned long long>(s.nonfinite), static_cast<unsigned long long>(s.sentinel),
         static_cast<unsigned long long>(s.distinct));
}

void LogSample(ID3D11DeviceContext* context, NVSDK_NGX_Parameter* game, const Inputs& in, const Outcome& outcome, uint64_t frame,
               int originalResult)
{
    ID3D11Resource* gameOutput = GetResource(game, NVSDK_NGX_Parameter_Output);
    const std::string backend = BackendName(Resolve(_main));
    if (_main.format == static_cast<unsigned>(DXGI_FORMAT_R8G8B8A8_UNORM))
    {
        // The quality metrics only support R16G16B16A16_FLOAT: everything else is logged, the quality is declared not measured.
        uint64_t cleared = 0, distinct = 0;
        const bool written = CheckWritten(context, _main.output.Get(), _main.outW, _main.outH, cleared, distinct);
        ++_samples;
        _log("event=addon_upscale result=%s frame=%llu backend=%s feature_success=%u reason=%s output=%ux%u format=%u "
             "render=%ux%u color=0x%llX depth=0x%llX mv=0x%llX exposure=0x%llX original_result=%d jitter=%.6f,%.6f "
             "mv_scale=%.6f,%.6f reset=%d pre_exposure=%.6f frame_time_ms=%.3f quality=not_measured quality_reason=format_%u "
             "cleared_pixels=%llu distinct_values=%llu addon_output=0x%llX game_output=0x%llX",
             outcome.success && written && cleared == 0 ? "ok" : "error", static_cast<unsigned long long>(frame), backend.c_str(),
             outcome.success ? 1u : 0u, written ? outcome.reason : "readback", _main.outW, _main.outH, _main.format, in.renderW,
             in.renderH, static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(in.color)),
             static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(in.depth)),
             static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(in.motion)),
             static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(in.exposure)), originalResult, in.jitterX, in.jitterY,
             in.mvScaleX, in.mvScaleY, in.reset, in.preExposure, in.frameTimeMs, _main.format,
             static_cast<unsigned long long>(cleared), static_cast<unsigned long long>(distinct),
             static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(static_cast<ID3D11Resource*>(_main.output.Get()))),
             static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(gameOutput)));
        return;
    }
    Image output, color, dlss;
    const bool read = ReadImage(context, _main.output.Get(), 0, 0, _main.outW, _main.outH, output) &&
                      ReadImage(context, in.color, in.colorBase[0], in.colorBase[1], in.renderW, in.renderH, color);
    const bool dlssRead = ReadImage(context, gameOutput, 0, 0, _main.outW, _main.outH, dlss);
    Stats s, inputStats;
    double bilinear = -1.0, versusDlss = -1.0;
    if (read)
    {
        s = Measure(output);
        inputStats = Measure(color);
        bilinear = MeanAbsDifference(output, Bilinear(color, _main.outW, _main.outH));
        if (dlssRead)
            versusDlss = MeanAbsDifference(output, dlss);
    }
    const bool ok = outcome.success && read && s.sentinel == 0;
    ++_samples;
    _log("event=addon_upscale result=%s frame=%llu backend=%s feature_success=%u reason=%s output=%ux%u format=%u render=%ux%u "
         "color=0x%llX depth=0x%llX mv=0x%llX exposure=0x%llX original_result=%d jitter=%.6f,%.6f mv_scale=%.6f,%.6f reset=%d "
         "pre_exposure=%.6f frame_time_ms=%.3f bilinear_mad=%.6f dlss_mad=%.6f nonfinite=%llu nonblack=%u nonblack_pixels=%llu "
         "sentinel_pixels=%llu distinct_values=%llu input_stddev=%.6f",
         ok ? "ok" : "error", static_cast<unsigned long long>(frame), backend.c_str(), outcome.success ? 1u : 0u,
         read ? outcome.reason : "readback", _main.outW, _main.outH, _main.format, in.renderW, in.renderH,
         static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(in.color)),
         static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(in.depth)),
         static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(in.motion)),
         static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(in.exposure)), originalResult, in.jitterX, in.jitterY,
         in.mvScaleX, in.mvScaleY, in.reset, in.preExposure, in.frameTimeMs, bilinear, versusDlss,
         static_cast<unsigned long long>(s.nonfinite), s.nonblack != 0 ? 1u : 0u, static_cast<unsigned long long>(s.nonblack),
         static_cast<unsigned long long>(s.sentinel), static_cast<unsigned long long>(s.distinct),
         (inputStats.stddev[0] + inputStats.stddev[1] + inputStats.stddev[2]) / 3.0);

    // Discrimination controls on the same images: each trivial upscale measured like FSR (vs plain bilinear and vs DLSS),
    // over the whole frame and over edge pixels only.
    if (!read || !dlssRead)
        return;
    const Image plain = Bilinear(color, _main.outW, _main.outH);
    const Image jittered = Bilinear(color, _main.outW, _main.outH, in.jitterX, in.jitterY);
    const Image opposite = Bilinear(color, _main.outW, _main.outH, -in.jitterX, -in.jitterY);
    const Image nearest = Nearest(color, _main.outW, _main.outH);
    size_t edges = 0;
    const std::vector<uint8_t> mask = EdgeMask(plain, edges);
    _log("event=addon_upscale_trivial frame=%llu addon_output=0x%llX game_output=0x%llX bilinear_dlss_mad=%.6f "
         "jitter_bilinear_mad=%.6f jitter_dlss_mad=%.6f antijitter_bilinear_mad=%.6f antijitter_dlss_mad=%.6f "
         "nearest_bilinear_mad=%.6f nearest_dlss_mad=%.6f",
         static_cast<unsigned long long>(frame),
         static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(static_cast<ID3D11Resource*>(_main.output.Get()))),
         static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(gameOutput)), MeanAbsDifference(plain, dlss),
         MeanAbsDifference(jittered, plain), MeanAbsDifference(jittered, dlss), MeanAbsDifference(opposite, plain),
         MeanAbsDifference(opposite, dlss), MeanAbsDifference(nearest, plain), MeanAbsDifference(nearest, dlss));
    _log("event=addon_upscale_edge frame=%llu edge_pixels=%llu fsr_dlss_mad=%.6f bilinear_dlss_mad=%.6f jitter_dlss_mad=%.6f "
         "antijitter_dlss_mad=%.6f nearest_dlss_mad=%.6f",
         static_cast<unsigned long long>(frame), static_cast<unsigned long long>(edges),
         MaskedMeanAbsDifference(output, dlss, mask, edges), MaskedMeanAbsDifference(plain, dlss, mask, edges),
         MaskedMeanAbsDifference(jittered, dlss, mask, edges), MaskedMeanAbsDifference(opposite, dlss, mask, edges),
         MaskedMeanAbsDifference(nearest, dlss, mask, edges));
}

// Content of one guide inside the render region: "ok" = readable, not constant and finite.
struct GuideCheck
{
    unsigned width = 0, height = 0, format = 0;
    const char* state = "unreadable";
};

GuideCheck CheckGuide(ID3D11DeviceContext* context, ID3D11Resource* resource, const unsigned (&base)[2], unsigned width,
                      unsigned height)
{
    GuideCheck check;
    ComPtr<ID3D11Texture2D> staging;
    D3D11_TEXTURE2D_DESC desc {};
    D3D11_MAPPED_SUBRESOURCE mapped {};
    const char* stage = "";
    HRESULT hr = S_OK;
    if (!AddonNgxObserver::MapStaging(context, resource, &staging, desc, mapped, stage, hr))
        return check;
    check.width = desc.Width;
    check.height = desc.Height;
    check.format = static_cast<unsigned>(desc.Format);
    size_t bytes = 0;
    bool isFloat = false;
    switch (desc.Format)
    {
    case DXGI_FORMAT_R8G8B8A8_TYPELESS:
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
        bytes = 4;
        break;
    case DXGI_FORMAT_R16G16B16A16_SNORM:
        bytes = 8;
        break;
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
        bytes = 8;
        isFloat = true;
        break;
    default:
        check.state = "unsupported_format";
        break;
    }
    if (bytes != 0 && width != 0 && height != 0 && base[0] + width <= desc.Width && base[1] + height <= desc.Height)
    {
        const uint8_t* first = static_cast<const uint8_t*>(mapped.pData) + static_cast<size_t>(base[1]) * mapped.RowPitch +
                               static_cast<size_t>(base[0]) * bytes;
        bool varies = false, finite = true;
        for (unsigned y = 0; y < height; ++y)
        {
            const uint8_t* row = first + static_cast<size_t>(y) * mapped.RowPitch;
            for (unsigned x = 0; x < width; ++x)
            {
                const uint8_t* texel = row + x * bytes;
                varies = varies || std::memcmp(texel, first, bytes) != 0;
                for (unsigned c = 0; isFloat && c < 4; ++c)
                    finite = finite && std::isfinite(AddonNgxObserver::HalfToFloat(reinterpret_cast<const uint16_t*>(texel)[c]));
            }
        }
        check.state = !finite ? "nonfinite" : varies ? "ok" : "constant";
    }
    context->Unmap(staging.Get(), 0);
    return check;
}

void LogGuides(ID3D11DeviceContext* context, const Inputs& in, uint64_t frame)
{
    GuideCheck check[3];
    for (size_t i = 0; i < 3; ++i)
        check[i] = CheckGuide(context, in.guide[i], in.guideBase[i], in.renderW, in.renderH);
    const auto address = [](const void* p) { return static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(p)); };
    _log("event=addon_upscale_dlssd_guides frame=%llu diffuse=0x%llX diffuse_size=%ux%u diffuse_format=%u diffuse_check=%s "
         "specular=0x%llX specular_size=%ux%u specular_format=%u specular_check=%s normals=0x%llX normals_size=%ux%u "
         "normals_format=%u normals_check=%s roughness=packed matrices=%u",
         static_cast<unsigned long long>(frame), address(in.guide[0]), check[0].width, check[0].height, check[0].format,
         check[0].state, address(in.guide[1]), check[1].width, check[1].height, check[1].format, check[1].state,
         address(in.guide[2]), check[2].width, check[2].height, check[2].format, check[2].state,
         in.worldToView != nullptr && in.viewToClip != nullptr ? 1u : 0u);
}

void Process(ID3D11DeviceContext* context, NVSDK_NGX_Parameter* game, uint64_t frame, int originalResult)
{
    if (_stopped)
        return;
    ++_evaluates;
    ComPtr<ID3D11Device> device;
    context->GetDevice(&device);
    const Inputs in = ReadInputs(game);
    if (in.color == nullptr || in.depth == nullptr || in.motion == nullptr || in.renderW == 0 || in.renderH == 0)
    {
        ++_failures;
        Error("inputs", "missing", frame);
        return;
    }
    // NVIDIA DLSS-RR 310.9.16 on D3D11 crashes the process in the first evaluate (160_E658700.bin+0xc4ff2), also in a minimal
    // official-SDK program without this add-on. Also with the driver override off, 310.9.1 and 310.9.16 (nvngx_dlssd.dll+0xc0ea2).
    // Refused before any NGX call unless forced (to retest newer NVIDIA versions). dlssd_12 (D3D12 bridge) is not affected.
    if (AddonUpscaler::Request().upscaler == Upscaler::DLSSD && !AddonUpscaler::Request().bridge &&
        !AddonUpscaler::Request().dlssdDx11Force)
    {
        ++_failures;
        Error("inputs", "dlssd_dx11_blocked", frame);
        _stopped = true;
        return;
    }
    // DLSSD is never given to NGX without the application's guides: checked every frame, before anything else is called.
    if (AddonUpscaler::Request().upscaler == Upscaler::DLSSD &&
        (in.guide[0] == nullptr || in.guide[1] == nullptr || in.guide[2] == nullptr))
    {
        ++_failures;
        Error("inputs", "missing_dlssd_inputs", frame);
        _stopped = true;
        Release("missing_dlssd_inputs");
        return;
    }
    if (!EnsureMainFeature(context, device.Get(), game, in, frame))
    {
        ++_failures;
        return;
    }

    const bool follow = _sinceRecreate != 0 && ++_sinceRecreate > kFollowSampleAfter + 1;
    if (follow)
        _sinceRecreate = 0;
    const bool sampled =
        follow || std::find(std::begin(kSampleFrames), std::end(kSampleFrames), frame) != std::end(kSampleFrames);
    const int inject = frame == kInjectFrame ? _inject : 0;
    Outcome outcome;
    const bool isolated = RunIsolated(context, device.Get(), "evaluate", frame, sampled, [&] {
        if (sampled)
        {
            const float sentinel[4] = { kSentinel, kSentinel, kSentinel, kSentinel };
            const bool unorm = _main.format == static_cast<unsigned>(DXGI_FORMAT_R8G8B8A8_UNORM);
            context->ClearUnorderedAccessViewFloat(_main.outputUav.Get(), unorm ? kClearUnorm : sentinel); // FSR keeps its own history
        }
        // Before the first evaluate of each creation, so that the guides are on record whatever NGX does with them.
        if (_main.requested == Upscaler::DLSSD && _guidesLogged != _featuresCreated)
        {
            _guidesLogged = _featuresCreated;
            LogGuides(context, in, frame);
        }
        outcome = Evaluate(context, _main, in);
        if (inject == 1)
        {
            outcome.success = false;
            outcome.reason = "injected_failure";
        }
        if (inject == 2)
            throw std::runtime_error("injected");
        if (sampled)
            LogSample(context, game, in, outcome, frame, originalResult);
    });
    if (!isolated)
        outcome.reason = "isolation_unavailable";
    if (outcome.success)
        ++_succeeded;
    else
    {
        ++_failures;
        Error("evaluate", outcome.reason, frame);
    }
    if (!outcome.success)
    {
        _stopped = true;
        Release("evaluate_failure");
        return;
    }
    if (frame == kControlFrame)
        RunIsolated(context, device.Get(), "control", frame, true, [&] { RunControl(context, device.Get(), in, frame); });
}

void OnAfterEvaluate(ID3D11DeviceContext* context, NVSDK_NGX_Parameter* game, uint64_t frame, int originalResult)
{
    if (!_enabled || context == nullptr || game == nullptr)
        return;
    try
    {
        Process(context, game, frame, originalResult);
    }
    catch (...)
    {
        // Never let an add-on failure unwind into the host's evaluate call.
        _enabled = false;
        ++_failures;
        Error("evaluate", "exception", frame);
    }
}
// DLSS / DLSSD live inside the host's NGX: when the host shuts it down (before it destroys its swapchain) our feature has to go
// first. A host that initialises NGX again gets a new feature on its next evaluate.
void OnHostNgxShutdown()
{
    // Called from inside the host's NGX shutdown: no exception may unwind into it.
    try
    {
        if (_ngxStarted)
            Release("host_ngx_shutdown");
    }
    catch (...)
    {
        _enabled = false;
        Error("release", "exception", _evaluates);
    }
}
} // namespace

namespace AddonUpscaleEval
{
bool Initialize(LogFn log)
{
    _log = log;
    _enabled = false;
    wchar_t value[8] {};
    const DWORD size = GetEnvironmentVariableW(L"OPTISCALER_ADDON_UPSCALE_EVAL", value, _countof(value));
    if (size == 0)
        return false;
    const char* missing = nullptr;
    wchar_t create[8] {};
    if (size != 1 || value[0] != L'1')
        missing = "invalid_env";
    else if (!AddonCoreInit::IsActive())
        missing = "core_init_not_active";
    else if (!AddonNgxObserver::IsEnabled())
        missing = "ngx_observer_not_enabled";
    else if (GetEnvironmentVariableW(L"OPTISCALER_ADDON_UPSCALE_CREATE", create, _countof(create)) != 0)
        missing = "create_probe_active";
    else if (AddonUpscaler::Request().error != nullptr)
        missing = AddonUpscaler::Request().error;
    if (missing != nullptr)
    {
        _log("event=addon_upscale_eval_error stage=initialize reason=%s error=prerequisite", missing);
        return false;
    }
    const auto flag = [](const wchar_t* name) {
        wchar_t text[8] {};
        return GetEnvironmentVariableW(name, text, _countof(text)) == 1 && text[0] == L'1';
    };
    _sentinelMode = flag(L"OPTISCALER_ADDON_UPSCALE_STATE_SENTINEL");
    _skipRestore = flag(L"OPTISCALER_ADDON_UPSCALE_STATE_NO_RESTORE");
    wchar_t inject[8] {};
    const DWORD injectSize = GetEnvironmentVariableW(L"OPTISCALER_ADDON_UPSCALE_EVAL_INJECT", inject, _countof(inject));
    _inject = injectSize == 4 && std::wcscmp(inject, L"fail") == 0    ? 1
              : injectSize == 5 && std::wcscmp(inject, L"throw") == 0 ? 2
                                                                      : 0;
    _enabled = true;
    AddonNgxObserver::SetAfterEvaluate(&OnAfterEvaluate);
    AddonUpscaler::SetLog(log);
    if (AddonUpscaler::UsesHostNgx(AddonUpscaler::Request()))
        AddonNgxObserver::SetBeforeHostShutdown(&OnHostNgxShutdown);
    _log("event=addon_upscale_eval_mode mode=enabled env=OPTISCALER_ADDON_UPSCALE_EVAL sample_frames=120,240,480,960,1920 "
         "control_frame=360 output=addon_owned presented=0 state_restore=%s sentinel=%u inject=%s mapping=x_over_1_plus_x",
         _skipRestore ? "skipped" : "swap_context_state", _sentinelMode ? 1u : 0u,
         _inject == 1 ? "fail" : _inject == 2 ? "throw" : "none");
    return true;
}

bool InWindow() { return _window != 0; }

uint64_t CountWindowBind() { return ++_windowBinds; }

// Not gated on _enabled: after the exception path the feature is still alive and must be released with its device.
void OnDeviceGoingAway(const char* reason, void* nativeDevice)
{
    if (_ngxStarted && nativeDevice != nullptr)
    {
        uint32_t mark = 0;
        UINT size = sizeof(mark);
        if (FAILED(static_cast<ID3D11Device*>(nativeDevice)->GetPrivateData(kOwnerMark, &size, &mark)) || size != sizeof(mark) ||
            mark != _ownerGeneration)
            return; // another device
    }
    Release(reason);
}

void Shutdown()
{
    if (!_enabled && _evaluates == 0)
        return;
    AddonNgxObserver::SetAfterEvaluate(nullptr);
    Release("addon_uninit");
    _log("event=addon_upscale_window_summary windows=%llu bind_targets=%llu", static_cast<unsigned long long>(_windows),
         static_cast<unsigned long long>(_windowBinds));
    _log("event=addon_upscale_eval_summary evaluates=%llu succeeded=%llu failures=%llu samples=%u control_done=%u "
         "features_created=%u releases=%u release_reason=%s handles_before=%lu handles_after=%lu hooks_installed=%u",
         static_cast<unsigned long long>(_evaluates), static_cast<unsigned long long>(_succeeded),
         static_cast<unsigned long long>(_failures), _samples, _controlDone, _featuresCreated, _releases, _releaseReason,
         static_cast<unsigned long>(_handlesBefore), static_cast<unsigned long>(_handlesAfter), _hooks);
    _enabled = false;
    _evaluates = 0;
}
} // namespace AddonUpscaleEval
#endif
