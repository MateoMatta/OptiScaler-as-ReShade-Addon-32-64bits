#include <pch.h>

#include "DLSSDFeature_Dx11On12.h"
#include <upscalers/dlssd/DLSSDFeature_Dx12.h>
#include <Config.h>

namespace
{
// Names as in NVIDIA's DLSS-RR helpers (nvsdk_ngx_helpers_dlssd_d3d.h).
constexpr const char* kGuideNames[] = { "DLSS.Input.DiffuseAlbedo", "DLSS.Input.SpecularAlbedo", "GBuffer.Normals" };
} // namespace

DLSSDFeatureDx11On12::DLSSDFeatureDx11On12(unsigned int InHandleId, NVSDK_NGX_Parameter* InParameters)
    : IFeature_Dx11wDx12(InHandleId, InParameters), IFeature_Dx11(InHandleId, InParameters),
      IFeature(InHandleId, InParameters)
{
    dx12Feature = std::make_unique<DLSSDFeatureDx12>(InHandleId, InParameters);
}

DLSSDFeatureDx11On12::~DLSSDFeatureDx11On12()
{
    if (State::Instance().isShuttingDown)
        return;

    for (auto& guide : _guides)
        Dx11WithDx12::ReleaseSharedResource(&guide);
}

bool DLSSDFeatureDx11On12::PrepareExtraInputs(const NVSDK_NGX_Parameter* InParameters)
{
    ID3D12Device* device = Dx11WithDx12::GetD3D12Device();
    const UINT64 frame = Dx11WithDx12::NextUpscalerFrameId();

    // Nothing from an earlier frame may survive a failure below: RestoreExtraInputs writes back whatever _sources holds.
    for (auto& source : _sources)
        source = nullptr;

    for (int i = 0; i < kGuides; ++i)
    {
#if defined(OPTISCALER_RESHADE_ADDON)
        if (i == 1 && TestFailPrepare) // declared test mode of the add-on
        {
            TestFailPrepare = false;
            return false;
        }
#endif
        if (InParameters->Get(kGuideNames[i], &_sources[i]) != NVSDK_NGX_Result_Success)
            InParameters->Get(kGuideNames[i], (void**) &_sources[i]);

        if (_sources[i] == nullptr ||
            !Dx11WithDx12::PrepareTextureFrom11To12(kGuideNames[i], device, _sources[i], &_guides[i], true, false,
                                                    Config::Instance()->DontUseNTShared.value_or_default(), frame))
        {
            LOG_ERROR("Can't share the DLSS-RR guide {}", kGuideNames[i]);
            return false;
        }
    }

    return true;
}

void DLSSDFeatureDx11On12::SetExtraInputs(NVSDK_NGX_Parameter* InParameters)
{
    for (int i = 0; i < kGuides; ++i)
        InParameters->Set(kGuideNames[i], (void*) _guides[i].Dx12Resource);
}

void DLSSDFeatureDx11On12::RestoreExtraInputs(NVSDK_NGX_Parameter* InParameters)
{
    for (int i = 0; i < kGuides; ++i)
    {
        if (_sources[i] != nullptr)
            InParameters->Set(kGuideNames[i], _sources[i]);
        _sources[i] = nullptr; // also restored on frames that fail before PrepareExtraInputs
    }
}
