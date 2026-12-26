#pragma once

// E1.14f: an nvngx_dlssg replacement under the add-on's Streamline, without any process-wide hook. Only used when a replacement
// is selected (OPTISCALER_ADDON_FG=dlssg+...); otherwise nothing here runs.
// The import table of Streamline's sl.common answers LoadLibrary* for _nvngx.dll / nvngx.dll with this module, and the import
// tables of sl.common and sl.dlss_g answer GetModuleHandle for nvngx_dlssg.dll with it. Streamline then resolves this module's
// NVSDK_NGX_D3D12_* exports; calls made by those two modules come here (inputs\NVNGX_DLSS_Dx12.cpp): frame generation goes to
// the selected provider, everything else unchanged to the real NGX core.
#if defined(OPTISCALER_RESHADE_ADDON)

#include <NVNGX_Parameter.h>
#include <d3d12.h>

namespace AddonNgxRedirect
{
using LogFn = void (*)(const char* format, ...);

// Before the add-on loads Streamline. A Streamline already loaded is the program's own: it is never patched and false is returned.
bool Select(LogFn log);
bool IsSelected();

// Around slInit: Streamline maps the plugins it uses inside that call (NVIDIA's OTA copies) and its NGX library loads and
// keeps the core there. The loader's DLL notification, registered only meanwhile, patches each of the two modules as it is
// mapped. It observes loads, it hooks nothing.
struct LoadWatch
{
    LoadWatch();
    ~LoadWatch();
    LoadWatch(const LoadWatch&) = delete;
    LoadWatch& operator=(const LoadWatch&) = delete;
};

// After slInit, before slSetD3DDevice: keeps the modules and patches what the watch missed. False when sl.common could not
// be redirected.
bool Install();
// Puts the import entries back. The list of redirected modules stays: they keep the function pointers they resolved.
void Restore();
void LogSummary();
// Evaluate calls the provider got so far, and the highest DLSSG.MultiFrameIndex since the previous line.
void LogCount();

// True for a call made by a redirected module.
bool IsRedirected(void* returnAddress);

// Who calls Init / Shutdown: this module or anyone without a selected replacement (Own, the proxy logic), a redirected module,
// or another module while a replacement is selected (Foreign: the real core only, the provider is Streamline's).
enum class Caller
{
    Own,
    Streamline,
    Foreign
};
Caller Route(void* returnAddress);

// Why the replacement cannot be said to generate (nullptr: it can): asked once the generator's swapchain exists.
const char* Unverified();
// "provider_init" or "provider_create" once one of them failed, else nullptr.
const char* Failure();
// The program's NGX shutdown takes D3D12 down under Streamline: the provider is shut down while its device is alive, and
// started again once the core is. Both do nothing when there is nothing to do.
bool StopProvider(ID3D12Device* device, ID3D12CommandQueue* queue);
void StartProvider(ID3D12Device* device, const wchar_t* dataPath, const NVSDK_NGX_FeatureCommonInfo* info);

NVSDK_NGX_Result D3D12_Init(unsigned long long appId, const wchar_t* dataPath, ID3D12Device* device,
                            const NVSDK_NGX_FeatureCommonInfo* info, NVSDK_NGX_Version version,
                            bool forProvider);
NVSDK_NGX_Result D3D12_Init_Ext(unsigned long long appId, const wchar_t* dataPath, ID3D12Device* device,
                                NVSDK_NGX_Version version, const NVSDK_NGX_FeatureCommonInfo* info, bool forProvider);
NVSDK_NGX_Result D3D12_Init_ProjectID(const char* projectId, NVSDK_NGX_EngineType engine, const char* engineVersion,
                                      const wchar_t* dataPath, ID3D12Device* device, NVSDK_NGX_Version version,
                                      const NVSDK_NGX_FeatureCommonInfo* info, bool forProvider);
NVSDK_NGX_Result D3D12_Shutdown(bool forProvider);
NVSDK_NGX_Result D3D12_Shutdown1(ID3D12Device* device, bool forProvider);
NVSDK_NGX_Result D3D12_GetParameters(NVSDK_NGX_Parameter** out);
NVSDK_NGX_Result D3D12_GetCapabilityParameters(NVSDK_NGX_Parameter** out);
NVSDK_NGX_Result D3D12_AllocateParameters(NVSDK_NGX_Parameter** out);
NVSDK_NGX_Result D3D12_PopulateParameters_Impl(NVSDK_NGX_Parameter* parameters);
NVSDK_NGX_Result D3D12_DestroyParameters(NVSDK_NGX_Parameter* parameters);
NVSDK_NGX_Result D3D12_GetScratchBufferSize(NVSDK_NGX_Feature feature, const NVSDK_NGX_Parameter* parameters, size_t* size);
NVSDK_NGX_Result D3D12_CreateFeature(ID3D12GraphicsCommandList* list, NVSDK_NGX_Feature feature,
                                     NVSDK_NGX_Parameter* parameters, NVSDK_NGX_Handle** handle);
NVSDK_NGX_Result D3D12_ReleaseFeature(NVSDK_NGX_Handle* handle);
NVSDK_NGX_Result D3D12_GetFeatureRequirements(IDXGIAdapter* adapter, const NVSDK_NGX_FeatureDiscoveryInfo* discovery,
                                              NVSDK_NGX_FeatureRequirement* supported);
NVSDK_NGX_Result D3D12_EvaluateFeature(ID3D12GraphicsCommandList* list, const NVSDK_NGX_Handle* handle,
                                       NVSDK_NGX_Parameter* parameters, PFN_NVSDK_NGX_ProgressCallback callback);
NVSDK_NGX_Result UpdateFeature(const NVSDK_NGX_Application_Identifier* application, NVSDK_NGX_Feature feature);
} // namespace AddonNgxRedirect
#endif
