#pragma once

// E1.11c: D3D11 context state isolation for the add-on's own work (add-on frontend only).
//
// Isolation (not a hand-written save/restore): Scope swaps an add-on-owned ID3DDeviceContextState into the context with
// ID3D11DeviceContext1::SwapDeviceContextState and swaps the host's state object back on destruction. The host's state is never
// read or rebound slot by slot, so what the Get* API cannot report (stream-output offsets, hidden bindings) survives too.
// ReShade 6.8's D3D11 proxy forwards CreateDeviceContextState / SwapDeviceContextState unchanged and emits no add-on event for
// them; ClearState (used before swapping back, so the private state object keeps no reference to host resources) does emit bind
// events, which the all-target-bindings probe counts inside the add-on window.
//
// Capture is the independent check: a fingerprint of everything the Get* API reports. Sentinels is the declared test mode that
// binds add-on-owned objects on state the core disturbs, so that a missing restore can be seen.
#if defined(OPTISCALER_RESHADE_ADDON)
#include <cstdint>
#include <d3d11_1.h>
#include <string>
#include <vector>
#include <wrl/client.h>

namespace AddonD3D11State
{
struct Group
{
    const char* name;
    std::vector<uint64_t> values;
};
using Fingerprint = std::vector<Group>;

// Pointers (identity only, every Get* reference is released) and values of the pipeline state of an immediate context.
Fingerprint Capture(ID3D11DeviceContext1* context);
// Comma separated names of the groups that differ, or "none".
std::string Diff(const Fingerprint& before, const Fingerprint& after);
// Comma separated names of the groups that hold anything non-zero, or "none".
std::string Bound(const Fingerprint& state);

// A private context state object for this device (nullptr result on failure).
bool CreateContextState(ID3D11Device* device, ID3DDeviceContextState** state);

// RAII: swaps `state` in; the destructor (also during unwinding) clears it and swaps the previous state object back.
class Scope
{
  public:
    Scope(ID3D11DeviceContext1* context, ID3DDeviceContextState* state);
    ~Scope();
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

  private:
    ID3D11DeviceContext1* _context;
    Microsoft::WRL::ComPtr<ID3DDeviceContextState> _previous;
};

// Declared test mode: add-on-owned objects bound on IA, VS, HS, DS, GS, PS, CS, SO, RS, OM (RTV, DSV, UAVs next to the RTV) and
// predication, constant buffers with offsets, and a CS UAV with a hidden counter.
class Sentinels
{
  public:
    static constexpr unsigned kCounter = 7;

    bool Create(ID3D11Device* device);
    void Release();
    bool Created() const { return _created; }
    // Binds everything; the CS counter UAV is bound with initial count kCounter.
    void Bind(ID3D11DeviceContext1* context);
    // Hidden counter of the CS sentinel UAV, read back through CopyStructureCount (UINT_MAX on failure).
    unsigned ReadCounter(ID3D11DeviceContext1* context);
    // Native pointers of the sentinel output resources (render target, depth, OM UAV buffers, CS UAV buffers).
    std::vector<uint64_t> Resources() const;

  private:
    template <class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    bool _created = false;
    Ptr<ID3D11VertexShader> _vs;
    Ptr<ID3D11PixelShader> _ps;
    Ptr<ID3D11ComputeShader> _cs;
    Ptr<ID3D11InputLayout> _layout;
    Ptr<ID3D11Buffer> _vertex, _index, _constants, _streamOut, _counterStaging;
    Ptr<ID3D11Buffer> _uavBuffer[4];
    Ptr<ID3D11UnorderedAccessView> _uav[4]; // 0 = CS counter, 1 = CS slot 5, 2 and 3 = OM
    Ptr<ID3D11Texture2D> _srvTexture, _rtTexture, _depthTexture;
    Ptr<ID3D11ShaderResourceView> _srv;
    Ptr<ID3D11RenderTargetView> _rtv;
    Ptr<ID3D11DepthStencilView> _dsv;
    Ptr<ID3D11SamplerState> _sampler;
    Ptr<ID3D11RasterizerState> _raster;
    Ptr<ID3D11BlendState> _blend;
    Ptr<ID3D11DepthStencilState> _depthState;
    Ptr<ID3D11Predicate> _predicate;
};
} // namespace AddonD3D11State
#endif
