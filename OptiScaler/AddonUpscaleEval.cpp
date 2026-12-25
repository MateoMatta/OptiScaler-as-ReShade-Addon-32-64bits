#include "pch.h"

#if defined(OPTISCALER_RESHADE_ADDON)
#include "AddonUpscaleEval.h"
#include "AddonCoreInit.h"
#include "AddonD3D11State.h"
#include "AddonFrameGen.h"
#include "AddonNgxObserver.h"
#include "AddonSettings.h"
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
#include <mutex>
#include <optional>
#include <map>
#include <mutex>
#include <set>
#include <tuple>
#include <vector>
#include <stdexcept>
#include <string>
#include <vector>
#include <wrl/client.h>

#include <inputs/NVNGX_DLSS.h>
#include <upscalers/IFeature.h>
#include <upscalers/dlssd/DLSSDFeature_Dx11On12.h>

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
    float exposureScale = 1.f;
    int reset = 0;
};

struct Feature
{
    NVSDK_NGX_Handle* handle = nullptr; // no IFeature* is kept: the core may destroy it (ChangeFeature)
    ComPtr<ID3D11Texture2D> output;
    ComPtr<ID3D11UnorderedAccessView> outputUav;
    unsigned renderW = 0, renderH = 0, outW = 0, outH = 0, format = 0;
    int flags = 0;
    unsigned quality = 0;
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

// E1.14e1
using AddonSettings::Mode;
std::atomic<Mode> _mode { Mode::Observe };
bool _modeExplicit = false; // a mode was set: the visible lines are logged
bool _userMode = false;     // started from the settings: no test instrumentation (samples, control, state probes)
const NVSDK_NGX_Handle* _primary = nullptr; // the application's feature the add-on follows
unsigned long long _primaryArea = 0;
std::set<std::pair<const NVSDK_NGX_Handle*, std::string>> _reported; // one line per application feature and reason
uint64_t _copies = 0;
std::string _copyState = "none";
std::mutex _statusMutex;
AddonUpscaleEval::Status _status;
bool _ngxStarted = false;
// Creations that failed (size, output size, format, flags): each combination is tried once per followed feature.
// Each is tried again after kRetryEvaluates, kMaxAttempts times in all.
struct FailedCreation
{
    unsigned attempts = 0;
    uint64_t evaluate = 0;
};
std::map<std::tuple<unsigned, unsigned, unsigned, unsigned, unsigned, int>, FailedCreation> _failedCreations;
constexpr uint64_t kRetryEvaluates = 600;
constexpr unsigned kMaxAttempts = 3;
// Recreation sizing for the followed feature: the render size only grows and an added AutoExposure stays while the
// application's output size, format and quality are the same.
const NVSDK_NGX_Handle* _sizedFor = nullptr;
unsigned _seenW = 0, _seenH = 0, _seenOutW = 0, _seenOutH = 0, _seenFormat = 0, _seenQuality = 0;
bool _keepAutoExposure = false;
uint64_t _createdAt = 0;                  // evaluate ordinal of the last creation
constexpr uint64_t kRecreateDistance = 120; // for a render size or flags change; output, format and quality are prompt
bool _waitingRecreate = false;
// A stop after a failure is lifted when the device, the swapchain or the application's NGX goes away (not a permanent one).
bool _stoppedPermanent = false;
unsigned _revivals = 0;
constexpr unsigned kMaxRevivals = 3;
// Process, Release and the device events: the application may call NGX from several threads.
std::recursive_mutex _stateMutex;
DWORD _renderThread = 0;
std::mutex _releaseMutex; // the application may release a feature from any thread
std::vector<const NVSDK_NGX_Handle*> _releasedQueue; // nullptr = all of them
uint64_t _primarySeen = 0; // evaluate on which the followed feature was last evaluated
constexpr uint64_t kTakeoverEvaluates = 8;
// The application stops evaluating its followed feature while a menu or the inventory is open: normal, logged as information.
constexpr ULONGLONG kPauseMs = 500;
constexpr unsigned kPausePresents = 30;
std::atomic<ULONGLONG> _lastFollowedTick { 0 }; // 0 = nothing is followed: no pause to detect
std::atomic<unsigned> _presentsSinceFollowed { 0 };
std::atomic<bool> _paused { false };
bool _stopped = false; // set on the first evaluate failure; the feature is released and nothing else runs
ID3D11Device* _device = nullptr; // identity only (not AddRef'd)
// Mark on the device that owns the feature. _device can be ReShade's proxy while events give the native device, so pointers cannot be
// compared; private data is shared by both. The value is the generation, so a mark left on a former owner does not match.
constexpr GUID kOwnerMark = { 0x9b0f6a52, 0x3d1e, 0x4c7a, { 0xa1, 0x5c, 0x27, 0x6e, 0x48, 0xd0, 0x93, 0xb4 } };
uint32_t _ownerGeneration = 0;
NVSDK_NGX_Parameter* _params = nullptr;
Feature _main;
const NVSDK_NGX_Handle* _mainFor = nullptr; // the application's feature _main was created for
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

void NoteError(const char* reason)
{
    std::lock_guard lock(_statusMutex);
    _status.lastError = reason;
}

// Nothing is followed any more (feature released, NGX shut down, mode off, add-on stopped): that is not a pause. Any thread.
void StopPauseWatch()
{
    _lastFollowedTick = 0;
    _presentsSinceFollowed = 0;
    if (_paused.exchange(false))
        _log("event=addon_upscale_pause level=INFO state=ended");
}

void Error(const char* stage, const char* reason, uint64_t frame)
{
    NoteError(reason);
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
    in.exposureScale = GetFloat(game, NVSDK_NGX_Parameter_DLSS_Exposure_Scale, 1.f);
    if (in.exposureScale <= 0.f)
        in.exposureScale = 1.f;
    unsigned reset = 0;
    GetUInt(game, NVSDK_NGX_Parameter_Reset, reset);
    in.reset = reset == 1 ? 1 : 0;
    return in;
}

// The typed format of the same family (copies between a typeless texture and these are allowed).
DXGI_FORMAT TypedFormat(DXGI_FORMAT format)
{
    switch (format)
    {
    case DXGI_FORMAT_R32G32B32A32_TYPELESS:
        return DXGI_FORMAT_R32G32B32A32_FLOAT;
    case DXGI_FORMAT_R16G16B16A16_TYPELESS:
        return DXGI_FORMAT_R16G16B16A16_FLOAT;
    case DXGI_FORMAT_R10G10B10A2_TYPELESS:
        return DXGI_FORMAT_R10G10B10A2_UNORM;
    case DXGI_FORMAT_R8G8B8A8_TYPELESS:
        return DXGI_FORMAT_R8G8B8A8_UNORM;
    case DXGI_FORMAT_B8G8R8A8_TYPELESS:
        return DXGI_FORMAT_B8G8R8A8_UNORM;
    default:
        return format;
    }
}

unsigned BytesPerPixel(DXGI_FORMAT format)
{
    switch (TypedFormat(format))
    {
    case DXGI_FORMAT_R32G32B32A32_FLOAT:
        return 16;
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
    case DXGI_FORMAT_R16G16B16A16_UNORM:
        return 8;
    case DXGI_FORMAT_R11G11B10_FLOAT:
    case DXGI_FORMAT_R10G10B10A2_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
        return 4;
    default:
        return 0;
    }
}

// FNV-1a 64 over the raw texels of a region (the demo computes the same over its DLSS output). 0 = could not be read.
uint64_t HashRegion(ID3D11DeviceContext* context, ID3D11Resource* resource, unsigned x, unsigned y, unsigned width,
                    unsigned height)
{
    ComPtr<ID3D11Texture2D> staging;
    D3D11_TEXTURE2D_DESC desc {};
    D3D11_MAPPED_SUBRESOURCE mapped {};
    const char* stage = "";
    HRESULT hr = S_OK;
    if (resource == nullptr || !AddonNgxObserver::MapStaging(context, resource, &staging, desc, mapped, stage, hr))
        return 0;
    uint64_t hash = 0;
    const unsigned bytes = BytesPerPixel(desc.Format);
    if (bytes != 0 && x + width <= desc.Width && y + height <= desc.Height)
    {
        hash = 1469598103934665603ull;
        for (unsigned row = 0; row < height; ++row)
        {
            const uint8_t* data = static_cast<const uint8_t*>(mapped.pData) +
                                  static_cast<size_t>(y + row) * mapped.RowPitch + static_cast<size_t>(x) * bytes;
            for (size_t i = 0; i < static_cast<size_t>(width) * bytes; ++i)
                hash = (hash ^ data[i]) * 1099511628211ull;
        }
    }
    context->Unmap(staging.Get(), 0);
    return hash;
}

bool CreateOutput(ID3D11Device* device, unsigned width, unsigned height, DXGI_FORMAT format, Feature& f)
{
    D3D11_TEXTURE2D_DESC desc {};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    format = TypedFormat(format); // a typeless application output cannot back a default view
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
    const AddonUpscaler::HostNgxScope ngxScope; // switches NGX off first when the host's module is gone
    if (f.handle != nullptr)
    {
        const unsigned id = f.handle->Id;
        // E1.14b2: the application can shut NGX down on another thread while its render thread presents.
        const AddonFrameGen::FeatureWriteScope noPresent;
        // GPU not idle: the feature and everything it owns stays alive (leaked on purpose).
        if (AddonUpscaler::BridgeWaitIdle())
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
    // force_reset is a declared test mode: the add-on's image then differs from the application's even for the same model.
    _params->Set(NVSDK_NGX_Parameter_Reset, f.forceReset || AddonUpscaler::TestInject("force_reset") ? 1 : in.reset);
    _params->Set(NVSDK_NGX_Parameter_DLSS_Pre_Exposure, in.preExposure);
    _params->Set(NVSDK_NGX_Parameter_DLSS_Exposure_Scale, in.exposureScale); // XeSS reads it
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
    // E1.14b2: frame generation reads the feature of the game image at present time (and takes none for "upscaling
    // paused"). Release() clears the pointer before the feature goes away.
    if (AddonFrameGen::IsRequested() && &f == &_main && result == NVSDK_NGX_Result_Success)
    {
        state.currentFeature = after;
        AddonFrameGen::OnEvaluated();
    }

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
    StopPauseWatch();
    if (_stopped && !_stoppedPermanent && _revivals < kMaxRevivals &&
        (std::strcmp(reason, "destroy_device") == 0 || std::strcmp(reason, "destroy_swapchain") == 0 ||
         std::strcmp(reason, "host_ngx_shutdown") == 0) &&
        !AddonUpscaler::BridgeDead() && !AddonUpscaler::NgxStale())
    {
        _stopped = false;
        ++_revivals;
        _failedCreations.clear();
        _log("event=addon_upscale_revive reason=%s count=%u", reason, _revivals);
    }
    _sizedFor = nullptr;
    _waitingRecreate = false;
    if (!_ngxStarted)
    {
        DropStateObjects();
        return;
    }
    _log("event=addon_upscale_release_begin reason=%s", reason);
    const auto start = std::chrono::steady_clock::now();
    const bool held = _main.handle != nullptr;
    _primary = nullptr;
    _primaryArea = 0;
    _reported.clear();
    _failedCreations.clear();
    {
        std::lock_guard lock(_releaseMutex);
        _releasedQueue.clear();
    }
    {
        // Nothing runs from here on until a feature is created again; last_error stays.
        std::lock_guard lock(_statusMutex);
        _status.actual = "none";
        _status.version.clear();
        _status.module.clear();
    }
    const auto work = [&]
    {
        if (held)
            ReleaseFeatureObject(_main);
        const AddonUpscaler::HostNgxScope ngxScope;
        if (_params != nullptr)
        {
            if (ngxScope.Usable())
                NVSDK_NGX_D3D11_DestroyParameters(_params);
            _params = nullptr; // a stale block may belong to the unloaded module: forgotten, never touched
        }
        AddonUpscaler::StopNgxLayer();
    };
    // Isolated while the device is known to be alive. On destroy_device / addon_uninit / device_changed the context state no
    // longer matters (or is not reachable) and the release runs as it is.
    bool isolated = false;
    // Off the render thread (an application shutting NGX down from another one) the immediate context is not swapped under
    // its feet: the release runs as it is.
    if (_device != nullptr && GetCurrentThreadId() == _renderThread &&
        (std::strcmp(reason, "destroy_swapchain") == 0 || std::strcmp(reason, "evaluate_failure") == 0 ||
         std::strcmp(reason, "bridge_abandoned") == 0 ||
         std::strcmp(reason, "host_ngx_shutdown") == 0 || std::strcmp(reason, "missing_dlssd_inputs") == 0))
    {
        ComPtr<ID3D11DeviceContext> context;
        _device->GetImmediateContext(&context);
        isolated = RunIsolated(context.Get(), _device, "release", _evaluates, !_userMode, work);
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

// Once per application feature and reason: these conditions repeat every frame. normal = the application's own doing, not an error.
void Report(const NVSDK_NGX_Handle* handle, const char* reason, uint64_t frame, bool normal = false)
{
    if (_reported.emplace(handle, reason).second)
    {
        _log("event=addon_upscale_host_feature handle_id=%u level=%s action=original_image reason=%s frame=%llu",
             handle != nullptr ? handle->Id : 0u, normal ? "INFO" : "WARN", reason, static_cast<unsigned long long>(frame));
        if (!normal)
            NoteError(reason);
    }
}

// D3: copies the add-on's output into the application's DLSS output. nullptr = copied, else why the image was left alone.
const char* CopyToHost(ID3D11DeviceContext* context, NVSDK_NGX_Parameter* game, const Feature& f)
{
    ID3D11Resource* resource = GetResource(game, NVSDK_NGX_Parameter_Output);
    ComPtr<ID3D11Texture2D> output;
    if (resource == nullptr || FAILED(resource->QueryInterface(IID_PPV_ARGS(&output))))
        return "no_host_output";
    D3D11_TEXTURE2D_DESC desc {};
    output->GetDesc(&desc);
    if (AddonUpscaler::TestInject("size_mismatch"))
        return "size_mismatch";
    if (desc.SampleDesc.Count != 1 || static_cast<unsigned>(TypedFormat(desc.Format)) != f.format ||
        AddonUpscaler::TestInject("format_mismatch"))
        return "format_mismatch";
    unsigned x = 0, y = 0;
    GetUInt(game, NVSDK_NGX_Parameter_DLSS_Output_Subrect_Base_X, x);
    GetUInt(game, NVSDK_NGX_Parameter_DLSS_Output_Subrect_Base_Y, y);
    if (x + f.outW > desc.Width || y + f.outH > desc.Height)
        return "size_mismatch";
    const D3D11_BOX box { 0, 0, 0, f.outW, f.outH, 1 };
    context->CopySubresourceRegion(output.Get(), 0, x, y, 0, f.output.Get(), 0, &box);
    return nullptr;
}

// The size the application gets from its DLSS feature. The creation comes first: a query of the optimal settings on the same block
// leaves the RENDER size in OutWidth / OutHeight. Without a known creation the block, else the whole texture.
void OutputSize(NVSDK_NGX_Parameter* game, const AddonNgxObserver::Creation* made, const D3D11_TEXTURE2D_DESC& desc,
                unsigned& width, unsigned& height)
{
    if (made != nullptr && made->outWidth != 0 && made->outHeight != 0)
    {
        width = made->outWidth;
        height = made->outHeight;
    }
    else if (!GetUInt(game, NVSDK_NGX_Parameter_OutWidth, width) || !GetUInt(game, NVSDK_NGX_Parameter_OutHeight, height))
    {
        width = desc.Width;
        height = desc.Height;
    }
}

bool EnsureMainFeature(ID3D11DeviceContext* context, ID3D11Device* device, const NVSDK_NGX_Handle* host,
                       NVSDK_NGX_Parameter* game, const Inputs& in, uint64_t frame)
{
    AddonNgxObserver::Creation made;
    // Test mode: as if the feature had been created before the hooks were installed.
    const bool known = !AddonUpscaler::TestInject("no_creation") && AddonNgxObserver::FindCreation(host, made);
    std::tuple<unsigned, unsigned, unsigned, unsigned, unsigned, int> attempt {}; // all zero: no usable output
    const auto fail = [&](const char* stage, const char* reason) {
        FailedCreation& failed = _failedCreations[attempt];
        if (failed.attempts >= kMaxAttempts || (failed.attempts != 0 && _evaluates - failed.evaluate < kRetryEvaluates))
            return false;
        ++failed.attempts;
        failed.evaluate = _evaluates;
        Error(stage, reason, frame);
        return false;
    };
    _waitingRecreate = false;

    ID3D11Resource* gameOutput = GetResource(game, NVSDK_NGX_Parameter_Output);
    ComPtr<ID3D11Texture2D> gameTexture;
    D3D11_TEXTURE2D_DESC gameDesc {};
    if (gameOutput == nullptr || FAILED(gameOutput->QueryInterface(IID_PPV_ARGS(&gameTexture))))
        return fail("create", "no_game_output");
    gameTexture->GetDesc(&gameDesc);
    const DXGI_FORMAT format = TypedFormat(gameDesc.Format);
    unsigned outW = 0, outH = 0;
    OutputSize(game, known ? &made : nullptr, gameDesc, outW, outH);
    // Without a creation size, a block whose Width / Height exceed OutWidth / OutHeight holds the answer of such a query, whatever
    // mode it asked for: a query sets Width to the display size and OutWidth to the render size, a creation never does.
    // Nothing is guessed: the image stays the original.
    unsigned blockW = 0, blockH = 0;
    GetUInt(game, NVSDK_NGX_Parameter_Width, blockW);
    GetUInt(game, NVSDK_NGX_Parameter_Height, blockH);
    if (!(known && made.outWidth != 0 && made.outHeight != 0) && (blockW > outW || blockH > outH))
    {
        Report(host, "output_size_unknown", frame);
        return false;
    }
    // The application's creation size covers a render size that changes from frame to frame (dynamic resolution).
    const bool madeCovers = known && made.width >= in.renderW && made.height >= in.renderH;
    unsigned quality = static_cast<unsigned>(NVSDK_NGX_PerfQuality_Value_Balanced);
    if (known && made.quality >= 0) // the same query also leaves its quality mode in the block
        quality = static_cast<unsigned>(made.quality);
    else
        GetUInt(game, NVSDK_NGX_Parameter_PerfQualityValue, quality);
    if (_sizedFor != host || _seenOutW != outW || _seenOutH != outH || _seenFormat != static_cast<unsigned>(format) ||
        _seenQuality != quality)
    {
        _sizedFor = host;
        _seenOutW = outW;
        _seenOutH = outH;
        _seenFormat = static_cast<unsigned>(format);
        _seenQuality = quality;
        _seenW = _seenH = 0;
        _keepAutoExposure = false;
    }
    // Without a covering creation size (hooks installed late, or a render size above it) the largest size seen is used,
    // bounded by the output, so that a changing render size does not recreate the feature on every change.
    if (!madeCovers)
    {
        _seenW = std::max(_seenW, std::min(in.renderW, outW));
        _seenH = std::max(_seenH, std::min(in.renderH, outH));
    }
    const unsigned renderW = madeCovers ? std::max(made.width, _seenW) : std::max(_seenW, in.renderW);
    const unsigned renderH = madeCovers ? std::max(made.height, _seenH) : std::max(_seenH, in.renderH);

    // Create flags (D4): the evaluate block when the key is there (the demo reuses its creation block), else what the
    // application passed to CreateFeature for this handle. Otherwise nothing is guessed: the image stays the original.
    unsigned read = 0;
    int flags = 0;
    const char* flagsSource = "eval_param_block";
    if (GetUInt(game, NVSDK_NGX_Parameter_DLSS_Feature_Create_Flags, read))
        flags = static_cast<int>(read);
    else if (known && made.hasFlags)
    {
        flags = made.flags;
        flagsSource = "host_create";
    }
    else
    {
        Report(host, "create_flags_missing", frame);
        return false;
    }
    // A failed creation is not repeated until the application's size, format or flags change. The creation size stands for the
    // render size: the latter may change every frame.
    attempt = { known ? made.width : 0u, known ? made.height : 0u, outW, outH, static_cast<unsigned>(format), flags };
    if (const auto failed = _failedCreations.find(attempt);
        failed != _failedCreations.end() &&
        (failed->second.attempts >= kMaxAttempts || _evaluates - failed->second.evaluate < kRetryEvaluates))
        return false;
    // Without auto exposure FSR 2.2 needs an exposure texture; without one the core would request a backend change.
    if (!(flags & NVSDK_NGX_DLSS_Feature_Flags_AutoExposure) && (in.exposure == nullptr || _keepAutoExposure))
    {
        _keepAutoExposure = true;
        flags |= NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
        flagsSource = "auto_exposure_added";
    }

    if (_main.handle != nullptr && device != _device)
        Release("device_changed");
    bool sameSizesNow = false;
    if (_main.handle != nullptr)
    {
        const bool sameOutput = _main.outW == outW && _main.outH == outH && _main.format == static_cast<unsigned>(format) &&
                                _main.quality == quality;
        sameSizesNow = sameOutput && _main.renderW == renderW && _main.renderH == renderH;
        if (sameSizesNow && _main.flags == flags)
            return true;
        // A new followed feature or another output is prompt; anything else waits, and the application's image stays.
        if (sameOutput && _mainFor == host && _evaluates - _createdAt < kRecreateDistance)
        {
            _waitingRecreate = true;
            return false;
        }
    }

    // Everything below (NGX init, recreation release, creation) runs isolated from the caller's context state.
    bool created = false;
    const bool isolated = RunIsolated(context, device, "create", frame, !_userMode, [&] {
        if (_main.handle != nullptr)
        {
            const bool sameSizes = sameSizesNow;
            _log("event=addon_upscale_eval_recreate frame=%llu reason=%s old_render=%ux%u old_output=%ux%u old_flags=0x%X "
                 "new_render=%ux%u new_output=%ux%u new_flags=0x%X",
                 static_cast<unsigned long long>(frame), sameSizes ? "create_flags" : "size", _main.renderW, _main.renderH,
                 _main.outW, _main.outH, static_cast<unsigned>(_main.flags), renderW, renderH, outW, outH,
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


        static bool failedOnce = false; // test mode: the first creation of the run fails
        const char* failure = !failedOnce && AddonUpscaler::TestInject("create_fail_once")
                                  ? "injected"
                                  : nullptr;
        failedOnce = true;
        if (failure == nullptr)
            failure = CreateFeatureObject(context, device, renderW, renderH, outW, outH, format, _createFlags,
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
        _main.quality = quality;
        _mainFor = host;
        _createdAt = _evaluates;
        IFeature* feature = Resolve(_main);
        {
            const feature_version version = feature->Version();
            std::lock_guard lock(_statusMutex);
            _status.actual = BackendName(feature);
            _status.module = AddonUpscaler::BackendModule(feature->GetUpscalerType());
            _status.version = std::to_string(version.major) + "." + std::to_string(version.minor) + "." +
                              std::to_string(version.patch);
            _status.outW = _main.outW;
            _status.outH = _main.outH;
            _status.lastError = "none";
        }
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

std::string LastError()
{
    std::lock_guard lock(_statusMutex);
    return _status.lastError;
}

// The followed feature was evaluated. After a pause the history is old: it starts again.
void NoteFollowed()
{
    const ULONGLONG now = GetTickCount64();
    const ULONGLONG last = _lastFollowedTick.exchange(now);
    _presentsSinceFollowed = 0;
    if (_paused.exchange(false))
    {
        _main.forceReset = true;
        _log("event=addon_upscale_pause level=INFO state=resumed idle_ms=%llu last_error=%s", last != 0 ? now - last : 0ull,
             LastError().c_str());
    }
}

// Which of the application's features the add-on follows: the largest super resolution (or ray reconstruction) one. Others
// keep the application's image.
bool SelectHostFeature(const NVSDK_NGX_Handle* host, NVSDK_NGX_Parameter* game, uint64_t frame)
{
    AddonNgxObserver::Creation made;
    const bool known = AddonNgxObserver::FindCreation(host, made);
    if (known && made.feature != static_cast<int>(NVSDK_NGX_Feature_SuperSampling) &&
        made.feature != static_cast<int>(NVSDK_NGX_Feature_RayReconstruction))
    {
        Report(host, "not_super_resolution", frame);
        return false;
    }
    unsigned long long area = known ? static_cast<unsigned long long>(made.outWidth) * made.outHeight : 0;
    if (area == 0)
    {
        ComPtr<ID3D11Texture2D> output;
        ID3D11Resource* resource = GetResource(game, NVSDK_NGX_Parameter_Output);
        if (resource != nullptr && SUCCEEDED(resource->QueryInterface(IID_PPV_ARGS(&output))))
        {
            D3D11_TEXTURE2D_DESC desc {};
            output->GetDesc(&desc);
            area = static_cast<unsigned long long>(desc.Width) * desc.Height;
        }
    }
    // Another feature of the same or a smaller size is followed only once the current one has stopped being evaluated, so two
    // features that alternate do not take the add-on back and forth.
    if (_primary != nullptr && host != _primary && area <= _primaryArea && frame - _primarySeen <= kTakeoverEvaluates)
    {
        Report(host, "secondary_host_feature", frame, true);
        return false;
    }
    if (host != _primary)
    {
        if (_primary != nullptr && area <= _primaryArea)
            _log("event=addon_upscale_host_takeover handle_id=%u level=INFO previous_idle=%llu last_error=%s frame=%llu",
                 host != nullptr ? host->Id : 0u, static_cast<unsigned long long>(frame - _primarySeen), LastError().c_str(),
                 static_cast<unsigned long long>(frame));
        _primary = host;
        _failedCreations.clear();
        _main.forceReset = true;
    }
    _primaryArea = area;
    _primarySeen = frame;
    NoteFollowed();
    return true;
}

// The application released one of its features (on any thread): applied on the next evaluate.
void OnHostReleased(const NVSDK_NGX_Handle* handle)
{
    StopPauseWatch(); // a feature still in use starts it again on its next evaluate
    std::lock_guard lock(_releaseMutex);
    _releasedQueue.push_back(handle);
}

void ApplyHostReleases()
{
    std::vector<const NVSDK_NGX_Handle*> released;
    {
        std::lock_guard lock(_releaseMutex);
        released.swap(_releasedQueue);
    }
    for (const NVSDK_NGX_Handle* handle : released)
    {
        if (handle == nullptr || handle == _primary)
        {
            _primary = nullptr;
            _primaryArea = 0;
            _main.forceReset = true;
        }
        for (auto it = _reported.begin(); it != _reported.end();)
            it = handle == nullptr || it->first == handle ? _reported.erase(it) : std::next(it);
    }
}

// The application's NGX module was unloaded and hooked again, or (adopted) is gone for good.
void OnHostNgxReloaded(bool adopted)
{
    OnHostReleased(nullptr);
    std::lock_guard lock(_statusMutex);
    _status.lastError = "host_ngx_reloaded";
    if (adopted)
    {
        _status.actual = "none";
        _status.version.clear();
        _status.module.clear();
    }
}

bool IsSampleFrame(uint64_t frame)
{
    return std::find(std::begin(kSampleFrames), std::end(kSampleFrames), frame) != std::end(kSampleFrames);
}

// Test evidence only (environment driven runs): a sampled frame on which the add-on does nothing still says what the
// application's DLSS output holds, and what the status reports.
void LogIdle(ID3D11DeviceContext* context, const NVSDK_NGX_Handle* host, NVSDK_NGX_Parameter* game, uint64_t frame,
             const char* reason)
{
    if (!_modeExplicit || (_userMode && !AddonUpscaler::TestInject("hashes")) || !IsSampleFrame(frame))
        return;
    ID3D11Resource* output = GetResource(game, NVSDK_NGX_Parameter_Output);
    ComPtr<ID3D11Texture2D> texture;
    D3D11_TEXTURE2D_DESC desc {};
    if (output != nullptr && SUCCEEDED(output->QueryInterface(IID_PPV_ARGS(&texture))))
        texture->GetDesc(&desc);
    unsigned x = 0, y = 0, width = 0, height = 0;
    GetUInt(game, NVSDK_NGX_Parameter_DLSS_Output_Subrect_Base_X, x);
    GetUInt(game, NVSDK_NGX_Parameter_DLSS_Output_Subrect_Base_Y, y);
    AddonNgxObserver::Creation made;
    OutputSize(game, AddonNgxObserver::FindCreation(host, made) ? &made : nullptr, desc, width, height);
    const uint64_t hash = HashRegion(context, output, x, y, width, height);
    std::lock_guard lock(_statusMutex);
    _log("event=addon_upscale_idle frame=%llu reason=%s host=%016llX actual=%s last_error=%s",
         static_cast<unsigned long long>(frame), reason, static_cast<unsigned long long>(hash), _status.actual.c_str(),
         _status.lastError.c_str());
}

void Process(ID3D11DeviceContext* context, const NVSDK_NGX_Handle* host, NVSDK_NGX_Parameter* game, uint64_t frame,
             int originalResult)
{
    _renderThread = GetCurrentThreadId();
    ApplyHostReleases();
    // The bridge may be abandoned while a feature is released: nothing of it is used after that.
    if (!_stopped && AddonUpscaler::Request().bridge && AddonUpscaler::BridgeDead())
    {
        _stopped = true;
        NoteError("bridge_abandoned");
        Release("bridge_abandoned");
    }
    // Test mode: the live switch of the panel at fixed evaluates, off -> visible -> off.
    if (AddonUpscaler::TestInject("mode_cycle") && (frame == 200 || frame == 600))
        AddonUpscaleEval::SetMode(frame == 200 ? Mode::Visible : Mode::Off);
    if (_stopped)
    {
        StopPauseWatch();
        LogIdle(context, host, game, frame, "stopped");
        return;
    }
    const Mode mode = _mode.load();
    if (mode == Mode::Off)
    {
        _main.forceReset = true; // no history while off
        StopPauseWatch();
        LogIdle(context, host, game, frame, "off");
        return;
    }
    if (!SelectHostFeature(host, game, frame))
        return;
    ++_evaluates;
    ComPtr<ID3D11Device> device;
    context->GetDevice(&device);
    Inputs in = ReadInputs(game);
    // Without render subrect dimensions DLSS uses the creation size.
    AddonNgxObserver::Creation made;
    if ((in.renderW == 0 || in.renderH == 0) && AddonNgxObserver::FindCreation(host, made))
    {
        in.renderW = made.width;
        in.renderH = made.height;
    }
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
        _stopped = _stoppedPermanent = true;
        return;
    }
    // DLSSD is never given to NGX without the application's guides: checked every frame, before anything else is called.
    if (AddonUpscaler::Request().upscaler == Upscaler::DLSSD &&
        (in.guide[0] == nullptr || in.guide[1] == nullptr || in.guide[2] == nullptr))
    {
        ++_failures;
        Error("inputs", "missing_dlssd_inputs", frame);
        _stopped = _stoppedPermanent = true;
        Release("missing_dlssd_inputs");
        return;
    }
    if (!EnsureMainFeature(context, device.Get(), host, game, in, frame))
    {
        if (!_waitingRecreate)
        {
            ++_failures;
            return;
        }
        // The application's image is left alone until the recreation is allowed.
        if (_modeExplicit && _copyState != "recreate_wait")
        {
            _copyState = "recreate_wait";
            _log("event=addon_upscale_visible_state frame=%llu mode=%s copied=0 reason=recreate_wait",
                 static_cast<unsigned long long>(frame), AddonSettings::ModeName(mode));
        }
        _main.forceReset = true;
        LogIdle(context, host, game, frame, "recreate_wait");
        return;
    }

    const bool follow = _sinceRecreate != 0 && ++_sinceRecreate > kFollowSampleAfter + 1;
    if (follow)
        _sinceRecreate = 0;
    const bool sampleFrame =
        follow || std::find(std::begin(kSampleFrames), std::end(kSampleFrames), frame) != std::end(kSampleFrames);
    const bool sampled = sampleFrame && !_userMode;
    // Hashes of the two images on sampled frames (test evidence; in user mode only when asked for).
    const bool hashes = sampleFrame && _modeExplicit && (!_userMode || AddonUpscaler::TestInject("hashes"));
    const int inject = frame == kInjectFrame ? _inject : 0;
    Outcome outcome;
    const char* copyReason = "mode_observe";
    bool copied = false;
    const bool isolated = RunIsolated(context, device.Get(), "evaluate", frame, sampled, [&] {
        ID3D11Resource* hostOutput = GetResource(game, NVSDK_NGX_Parameter_Output);
        unsigned hostX = 0, hostY = 0;
        GetUInt(game, NVSDK_NGX_Parameter_DLSS_Output_Subrect_Base_X, hostX);
        GetUInt(game, NVSDK_NGX_Parameter_DLSS_Output_Subrect_Base_Y, hostY);
        const uint64_t hostBefore = hashes ? HashRegion(context, hostOutput, hostX, hostY, _main.outW, _main.outH) : 0;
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
        // Test mode: the guide preparation of dlssd_12 fails on this frame, with a normals texture the earlier frames never had.
        // The parameter block must still hold this frame's pointer afterwards, not one restored from the previous frame.
        Inputs used = in;
        ComPtr<ID3D11Texture2D> probeNormals;
        const bool failPrepare = frame == kInjectFrame && _main.requested == Upscaler::DLSSD &&
                                 AddonUpscaler::TestInject("rr_prepare") && used.guide[2] != nullptr;
        if (failPrepare)
        {
            ComPtr<ID3D11Texture2D> normals;
            D3D11_TEXTURE2D_DESC desc {};
            if (SUCCEEDED(used.guide[2]->QueryInterface(IID_PPV_ARGS(&normals))))
            {
                normals->GetDesc(&desc);
                if (SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &probeNormals)))
                {
                    used.guide[2] = probeNormals.Get();
                    DLSSDFeatureDx11On12::TestFailPrepare = true;
                }
            }
        }
        // Test modes: a long evaluate (another thread gets time to interfere) and a failed one, both on evaluate 200.
        const bool slow = frame == 200 && AddonUpscaler::TestInject("slow_process");
        if (slow)
        {
            _log("event=addon_upscale_test_slow phase=begin frame=%llu", static_cast<unsigned long long>(frame));
            Sleep(200);
        }
        outcome = Evaluate(context, _main, used);
        if (slow)
            _log("event=addon_upscale_test_slow phase=end frame=%llu", static_cast<unsigned long long>(frame));
        if (frame == 200 && AddonUpscaler::TestInject("fail_at_200"))
        {
            outcome.success = false;
            outcome.reason = "injected_failure";
        }
        if (probeNormals)
            _log("event=addon_upscale_rr_check frame=%llu guide_block=%s prepare_failed=%u",
                 static_cast<unsigned long long>(frame),
                 GetResource(_params, kGuideKeys[2]) == used.guide[2] ? "current" : "stale",
                 DLSSDFeatureDx11On12::TestFailPrepare ? 0u : 1u);
        if (inject == 1)
        {
            outcome.success = false;
            outcome.reason = "injected_failure";
        }
        if (inject == 2)
            throw std::runtime_error("injected");
        if (sampled)
            LogSample(context, game, in, outcome, frame, originalResult); // before the copy: the application's image
        if (mode == Mode::Visible)
        {
            // D3: only a successful evaluate of both reaches the screen.
            if (!outcome.success)
                copyReason = outcome.reason;
            else if (originalResult != static_cast<int>(NVSDK_NGX_Result_Success) || AddonUpscaler::TestInject("host_failed"))
                copyReason = "host_evaluate_failed";
            else if (AddonUpscaler::TestInject("no_copy"))
                copyReason = "injected_no_copy";
            else
            {
                const char* refused = CopyToHost(context, game, _main);
                copied = refused == nullptr;
                copyReason = copied ? "none" : refused;
            }
        }
        const std::string state = copied ? "none" : copyReason;
        const bool changed = _modeExplicit && state != _copyState;
        _copyState = state;
        if (hashes)
        {
            float scale = 0.f;
            _params->Get(NVSDK_NGX_Parameter_DLSS_Exposure_Scale, &scale);
            _log("event=addon_upscale_exposure frame=%llu game=%.6f forwarded=%.6f", static_cast<unsigned long long>(frame),
                 GetFloat(game, NVSDK_NGX_Parameter_DLSS_Exposure_Scale, 1.f), scale);
            _log("event=addon_upscale_visible frame=%llu mode=%s copied=%u reason=%s output=%ux%u host_before=%016llX "
                 "addon=%016llX host_after=%016llX",
                 static_cast<unsigned long long>(frame), AddonSettings::ModeName(mode), copied ? 1u : 0u, copyReason,
                 _main.outW, _main.outH, static_cast<unsigned long long>(hostBefore),
                 static_cast<unsigned long long>(HashRegion(context, _main.output.Get(), 0, 0, _main.outW, _main.outH)),
                 static_cast<unsigned long long>(HashRegion(context, hostOutput, hostX, hostY, _main.outW, _main.outH)));
        }
        else if (changed)
            _log("event=addon_upscale_visible_state frame=%llu mode=%s copied=%u reason=%s",
                 static_cast<unsigned long long>(frame), AddonSettings::ModeName(mode), copied ? 1u : 0u, copyReason);
        if (mode == Mode::Visible && !copied)
            NoteError(copyReason);
    });
    if (!isolated)
        outcome.reason = "isolation_unavailable";
    if (copied)
        ++_copies;
    {
        std::lock_guard lock(_statusMutex);
        _status.evaluates = _evaluates;
        _status.succeeded = _succeeded + (outcome.success ? 1 : 0);
        _status.failures = _failures + (outcome.success ? 0 : 1);
        _status.copies = _copies;
        _status.renderW = in.renderW;
        _status.renderH = in.renderH;
    }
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
    if (frame == kControlFrame && !_userMode)
        RunIsolated(context, device.Get(), "control", frame, true, [&] { RunControl(context, device.Get(), in, frame); });
}

void OnAfterEvaluate(ID3D11DeviceContext* context, const NVSDK_NGX_Handle* host, NVSDK_NGX_Parameter* game, uint64_t frame,
                     int originalResult)
{
    if (!_enabled || context == nullptr || game == nullptr)
        return;
    std::lock_guard state(_stateMutex);
    // The add-on works on the immediate context only: nothing changes for an evaluate recorded on a deferred one.
    if (context->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE)
    {
        Report(host, "deferred_context", frame);
        return;
    }
    try
    {
        Process(context, host, game, frame, originalResult);
    }
    catch (...)
    {
        // Never let an add-on failure unwind into the host's evaluate call.
        _enabled = false;
        ++_failures;
        StopPauseWatch();
        Error("evaluate", "exception", frame);
        std::lock_guard lock(_statusMutex);
        _status.actual = "none";
        _status.version.clear();
        _status.module.clear();
    }
}
// DLSS / DLSSD live inside the host's NGX: when the host shuts it down (before it destroys its swapchain) our feature has to go
// first. A host that initialises NGX again gets a new feature on its next evaluate.
void OnHostNgxShutdown()
{
    // Called from inside the host's NGX shutdown: no exception may unwind into it.
    try
    {
        AddonFrameGen::OnHostNgxShutdown();
        std::lock_guard state(_stateMutex);
        StopPauseWatch();
        if (_ngxStarted || _stopped)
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
    // E1.14e1: without the harness variables a mode of observe or visible starts the chain.
    const Mode start = AddonSettings::StartMode();
    _userMode = size == 0 && !AddonSettings::HarnessVariablesSet() && (start == Mode::Observe || start == Mode::Visible);
    if (size == 0 && !_userMode)
        return false;
    const char* missing = nullptr;
    wchar_t create[8] {};
    if (!_userMode && (size != 1 || value[0] != L'1'))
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
    _modeExplicit = start != Mode::Unset;
    _mode.store(_modeExplicit ? start : Mode::Observe);
    {
        std::lock_guard lock(_statusMutex);
        _status.active = true;
    }
    AddonNgxObserver::TrackFeatures(&OnHostReleased);
    AddonNgxObserver::SetModuleReloaded(&OnHostNgxReloaded);
    AddonNgxObserver::SetAfterEvaluate(&OnAfterEvaluate);
    AddonUpscaler::SetLog(log);
    if (AddonUpscaler::UsesHostNgx(AddonUpscaler::Request()) || AddonFrameGen::IsRequested())
        AddonNgxObserver::SetBeforeHostShutdown(&OnHostNgxShutdown);
    if (!_userMode)
        _log("event=addon_upscale_eval_mode mode=enabled env=OPTISCALER_ADDON_UPSCALE_EVAL sample_frames=120,240,480,960,1920 "
             "control_frame=360 output=addon_owned presented=0 state_restore=%s sentinel=%u inject=%s mapping=x_over_1_plus_x",
             _skipRestore ? "skipped" : "swap_context_state", _sentinelMode ? 1u : 0u,
             _inject == 1 ? "fail" : _inject == 2 ? "throw" : "none");
    if (_modeExplicit)
        _log("event=addon_upscale_output mode=%s source=%s backend=%s", AddonSettings::ModeName(start),
             AddonSettings::ModeFromEnvironment() ? "environment" : "config", AddonUpscaler::Request().name);
    return true;
}

bool IsEnabled() { return _enabled; }

Status GetStatus()
{
    std::lock_guard lock(_statusMutex);
    Status copy = _status;
    copy.mode = _mode.load();
    copy.paused = _paused.load();
    copy.following = _lastFollowedTick.load() != 0;
    return copy;
}

bool RunWithMenuFeature(void (*draw)(void*), void* argument)
{
    std::lock_guard lock(_stateMutex);
    State& state = State::Instance();
    struct Restore
    {
        State& state;
        IFeature* feature = state.currentFeature;
        API api = state.api;
        API swapchainApi = state.swapchainApi;
        ~Restore()
        {
            state.currentFeature = feature;
            state.api = api;
            state.swapchainApi = swapchainApi;
        }
    } restore { state };
    state.currentFeature = _enabled ? Resolve(_main) : nullptr;
    state.api = DX11;
    state.swapchainApi = DX11;
    // Declared test mode: a rebuild request that was already there before the menu drew must survive it.
    static const bool priorRequest = AddonUpscaler::TestInject("menu_prior_request");
    if (priorRequest)
        state.changeBackend[0x7fff0001] = true;
    // Only what the menu asks for is withdrawn: a request of the core or of the evaluation that was there stays.
    const auto newBackend = state.newBackend;
    std::map<unsigned int, bool> requested;
    for (const auto& [id, changed] : state.changeBackend)
        requested[id] = changed;
    bool asked = false;
    const auto withdraw = [&]
    {
        asked = asked || state.newBackend != newBackend;
        state.newBackend = newBackend;
        for (auto& [id, changed] : state.changeBackend)
        {
            const auto before = requested.find(id);
            const bool was = before != requested.end() && before->second;
            asked = asked || (changed && !was);
            changed = was;
        }
    };
    try
    {
        draw(argument);
    }
    catch (...)
    {
        withdraw();
        throw;
    }
    withdraw();
    if (priorRequest)
    {
        static bool logged = false;
        if (!logged)
        {
            logged = true;
            if (_log != nullptr)
                _log("event=addon_menu state=prior_request kept=%u", state.changeBackend[0x7fff0001] ? 1u : 0u);
        }
        state.changeBackend.erase(0x7fff0001);
    }
    return asked;
}

void OnPresent()
{
    const ULONGLONG last = _lastFollowedTick.load();
    if (!_enabled || last == 0 || _paused.load() || _mode.load() == Mode::Off)
        return;
    const unsigned presents = ++_presentsSinceFollowed;
    const ULONGLONG now = GetTickCount64(); // an evaluate on another thread may have moved the mark past it
    if (presents < kPausePresents || now < last || now - last < kPauseMs || _paused.exchange(true))
        return;
    _log("event=addon_upscale_pause level=INFO state=paused idle_ms=%llu presents=%u", now - last, presents);
}

void SetMode(AddonSettings::Mode mode)
{
    if (!_enabled || mode == Mode::Unset || mode == _mode.load())
        return;
    _modeExplicit = true;
    _mode.store(mode);
    if (mode == Mode::Off)
        StopPauseWatch();
    _log("event=addon_upscale_output mode=%s source=panel backend=%s", AddonSettings::ModeName(mode),
         AddonUpscaler::Request().name);
}

bool InWindow() { return _window != 0; }

uint64_t CountWindowBind() { return ++_windowBinds; }

// Not gated on _enabled: after the exception path the feature is still alive and must be released with its device.
void OnDeviceGoingAway(const char* reason, void* nativeDevice)
{
    std::lock_guard state(_stateMutex);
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

void AbandonAtExit()
{
    (void) _main.output.Detach();
    (void) _main.outputUav.Detach();
    (void) _workState.Detach();
    (void) _sentinelState.Detach();
}

void Shutdown()
{
    if (!_enabled && _evaluates == 0)
        return;
    AddonNgxObserver::SetAfterEvaluate(nullptr);
    std::lock_guard state(_stateMutex);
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
