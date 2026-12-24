#pragma once
#include <upscalers/IFeature_Dx11wDx12.h>

// E1.14b: DLSS Ray Reconstruction for a D3D11 application through the D3D11 -> D3D12 bridge. OptiScaler has a DX12 DLSS-RR
// feature but no Dx11wDx12 class for it. The application's three guides (diffuse albedo, specular albedo, normals with
// roughness in w) are D3D11 textures, so they are shared like the other inputs; the matrices are CPU pointers and pass as they
// are. Used only when the ReShade add-on asks for it (Selected); the proxy frontend never sets it.
class DLSSDFeatureDx11On12 : public IFeature_Dx11wDx12
{
  public:
    inline static bool Selected = false;
#if defined(OPTISCALER_RESHADE_ADDON)
    inline static bool TestFailPrepare = false; // add-on test mode: the next PrepareExtraInputs fails at its second guide
#endif

    // Same type as the native feature; IsWithDx12() tells the two apart.
    Upscaler GetUpscalerType() const final { return Upscaler::DLSSD; }

    DLSSDFeatureDx11On12(unsigned int InHandleId, NVSDK_NGX_Parameter* InParameters);
    ~DLSSDFeatureDx11On12();

  protected:
    bool PrepareExtraInputs(const NVSDK_NGX_Parameter* InParameters) final;
    void SetExtraInputs(NVSDK_NGX_Parameter* InParameters) final;
    void RestoreExtraInputs(NVSDK_NGX_Parameter* InParameters) final;

  private:
    static constexpr int kGuides = 3;
    Dx11WithDx12::D3D11_TEXTURE2D_RESOURCE_C _guides[kGuides] = {};
    ID3D11Resource* _sources[kGuides] = {};
};
