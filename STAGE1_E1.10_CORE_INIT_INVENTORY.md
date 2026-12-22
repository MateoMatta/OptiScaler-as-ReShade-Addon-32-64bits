> **Documento histórico de E1.10** (nota de Opus 5.6, 2026-12-21). Lo que aquí queda "para E1.11a" ya se ejecutó: ver E1.11a, E1.11b y E1.11c en `STAGE1_RESOURCE_MAP-NATIVE_ADD-ON_X64.md`. Etapas vigentes, incluidas E1.13, E1.14 y E1.15: `ARCHITECTURE_PLAN.md`, sección 6.

> Nota del double-check (2026-12-21): los numeros de linea de `dllmain.cpp` son de HEAD antes de E1.10 salvo donde se indica; el arbol de E1.10 los desplaza +4.

# E1.10 - Inventario de efectos secundarios de la inicializacion del nucleo (lectura de solo codigo, 2026-12-21)

Alcance: que hacen `CheckWorkingMode`, `PrepareLogger`, `NVSDK_NGX_D3D11_Init_Ext` (y lo que llama), `IFeature_Dx11::Init` y
`FeatureProvider_Dx11::GetFeature`, y que supuestos hacen sobre el arranque del proxy. Todas las rutas relativas a `OptiScaler\`.
Hecho verificado = leido en el codigo fuente (no ejecutado). Lo ejecutado se anota en el mapa de recursos (seccion E1.10).

## 0. Hallazgo previo: el frontend add-on NO ejecuta el DllMain del proxy

- `dllmain.cpp:2770-2887` (`#if defined(OPTISCALER_RESHADE_ADDON)`): `AddonInit/AddonUninit` y un `DllMain` de 5 lineas que solo hace
  `DisableThreadLibraryCalls`. El `DllMain` del proxy (`dllmain.cpp:2889-3330`, rama `#else`) no se compila en el add-on.
- Consecuencia: en el add-on **nada** del arranque del proxy se ejecuta hoy (ni `CheckWorkingMode`, ni `PrepareLogger`, ni los `*Proxy::Init`,
  ni `Config::Instance()` por esa via). `CheckWorkingMode` (`dllmain.cpp:1625-2456`) es `static` y queda sin llamar en el add-on.
- Pero **todo el nucleo se compila y enlaza** en el `.addon64` (`OptiScaler.vcxproj:122` define `OPTISCALER_RESHADE_ADDON` en Release solo para el; nota: Debug (linea 88) y ReleaseDebug (linea 177) lo definen sin condicion; 
  frontend que no es `Proxy`; las demas fuentes de `Config.cpp`, `Logger.cpp`, `inputs\`, `upscalers\`, `hooks\` siguen en el proyecto), por eso
  existen los 53 exports `NVSDK_NGX_*` (`Source.def`, 879 lineas, no se toca) con el nucleo sin inicializar.
- Bug latente (hecho verificado): `dllModule` (`SysUtils.h:73`, `inline HMODULE dllModule = nullptr`) solo se asigna en el DllMain del proxy
  (`dllmain.cpp:2904`). En el add-on es `nullptr`, asi que `Util::DllPath()` (`Util.cpp:299-312`, `GetModuleFileNameW(dllModule, ...)`)
  devolveria la ruta del **.exe del host**, y `Config::Config()` (`Config.cpp:45-49`, `absoluteFileName = Util::DllPath().parent_path() / fileName`)
  leeria `OptiScaler.ini` junto al exe en vez de junto al `.addon64`. Cualquier init del nucleo debe fijar `dllModule` primero.

## 1. `CheckWorkingMode` (`dllmain.cpp:1625-2456`)

Hooks / efectos (todos condicionados al modo proxy; NINGUNO es necesario para Config/State/logger):

| Efecto | Linea | Condicion |
|---|---|---|
| `NtdllHooks::Hook()`, `KernelHooks::Hook()`, `KernelHooks::HookBase()` (Detours sobre `LdrLoadDll`, `LoadLibrary*`, `GetProcAddress`...) | 1641-1646 | `!_passThruMode && EarlyHooking` |
| Carga de la DLL original segun el nombre del fichero (`version/winmm/wininet/dbghelp/winhttp/dxgi/d3d12/...`): `NtdllProxy::LoadLibraryExW_Ldr` + `shared.LoadOriginalLibrary` + `<dll>.LoadOriginalLibrary` (reenvios de `Source.def`) | 1649-2100 (p. ej. 1654, 1688-1689, 1991-1993, 2051-2053) | nombre de la DLL = nombre del proxy |
| `NtdllHooks::Hook()` + `KernelHooks::HookBase()` "para cubrir Agility SDK" | 2013-2014, 2137-2138, 2398-2399 | modo d3d12 / sin d3d12 cargada |
| `DxgiHooks::Hook()` (Detours de `CreateDXGIFactory/1/2`) | 2124, 2130 | dxgi cargado (retorna sin hook si `!OverlayMenu && FGInput==NoFG && !DxgiSpoofing`, `Dxgi_Hooks.cpp:308-324`) |
| `D3D12Hooks::Hook()`, `HookAgility` | 2147, 2153, 2160, 2186 | d3d12 en memoria y `OverlayMenu` |
| `D3D11Hooks::Hook(d3d11Module)` (Detours `D3D11CreateDevice*`, `D3D11On12CreateDevice`; luego `HookToDevice` parchea vtables `Release`/`CreateSamplerState`) | 2195-2198 (`D3D11_Hooks.cpp:555-583,107,146`) | `OverlayMenu && d3d11 cargado` |
| `VulkanHooks::Hook`, `LibraryLoadHooks::LoadNvApi`, `hookGdi32/Wintrust/Crypt32/Advapi32`, `User32Spoofing::Hook`, `StreamlineHooks::hookInterposer`, `HookFSR2*/HookFSR3*Inputs`, `XeFGInputs::Hook` | 2215-2733 | segun modulos cargados / Config |
| `IsDeveloperModeEnabled` Detours temporal (Agility upgrade) | 1376-1441 | `FsrAgilitySDKUpgrade` |
| Hilo `getGpuInfo` (`CreateThread`) | 3279 en HEAD c90cad3b.. / 3283 en el arbol de E1.10 (en DllMain) | proxy |
| Hilo detached de plugins ASI / late-load | 1552-1621 | `LoadAsiPlugins` |

Globals que usa: `Config::Instance()` (`PluginPath`, `MainDllPath`, `EarlyHooking`, `OverlayMenu`, ...), `State::Instance().workingMode`,
`originalModule`, `dllNames/dllNamesW`, los objetos `shared/version/winmm/...` (tablas de reenvio), `_passThruMode`.
Supuestos sobre el proxy: que el nombre del fichero cargado sea uno de los proxies; que exista la DLL original (plugin folder, `*-original.dll`
o System32); que `Source.def` reenvie al original. **Nada de esto aplica al `.addon64`** (nombre `OptiScaler.addon64`, sin DLL original).
Conclusion: `CheckWorkingMode` NO se llama y NO se debe llamar en modo add-on.

## 2. `PrepareLogger` (`Logger.cpp:68-178`)

- Resetea el logger por defecto de spdlog; si `LogToConsole||LogToFile||LogToNGX||LogToDebug`: opcionalmente `InitializeConsole()` (AllocConsole + freopen +
  `WaitForEnter` si `DebugWait`, `Logger.cpp:14-66`) si `OpenConsole`; `spdlog::init_thread_pool` si `LogAsync`; sinks: debug (`OutputDebugString`), consola,
  fichero `basic_file_sink_mt(Config::LogFileName, truncate=true)` y un `callback_sink` hacia el callback NGX (`State::NVNGX_Logger`); nivel = `Config::LogLevel`.
- **No instala hooks ni reenvios.** Efectos de proceso: puede crear consola (se anula forzando `OpenConsole=false`, `DebugWait=false`) y un pool de hilos (se evita con `LogAsync=false`).
- Necesita `Config` (rutas y niveles) y `State` (solo en el callback NGX, inerte con `LogToNGX=false`). `LogFileName` por defecto = `OptiScaler.log` junto a `Util::DllPath()` (`Config.cpp:471-499`).
- Cierre: `CloseLogger()` (`Logger.cpp:180-184`, flush + `spdlog::shutdown()`), llamado en `DLL_PROCESS_DETACH` del proxy (`dllmain.cpp:3319` en HEAD, 3323 en el arbol de E1.10).
- Dos fuentes de log distintas: el add-on usa su propio logger asincrono (`LogAddonEvent`, `dllmain.cpp:81-437`, `OptiScaler-ReShade_<pid>_<ticks>.log`); el logger del nucleo es spdlog (macros `LOG_*`).

## 3. `Config` y `State` (singletons)

- `Config::Instance()` (`Config.cpp:2443-2449`) crea `new Config()` perezosamente; el constructor (`Config.cpp:45-49`) solo fija `absoluteFileName` y llama a `Reload`
  (`Config.cpp:51-895`): lee el ini con SimpleIni, rellena `CustomOptional` y rutas relativas (`Config.cpp:871-877`). Efectos: lectura de fichero, `LOG_INFO` (logger por defecto de spdlog =
  stdout, inocuo), escritura en `State::Instance().nvngxIniDetected` y `fgNvngxCustom` (`Config.cpp:60,123`). **No instala hooks.** Escribir el ini solo ocurre en `Config::Save*` (no se llama).
- `State::Instance()` (`State.h:173-177`) es un singleton estatico con constructor por defecto (`State.h:664`); sin hooks, sin hilos. El proxy fija `startTime` en `dllmain.cpp:2902`.
- Defaults relevantes (`Config.h`): `DLSSEnabled=true` (319), `LogToFile=false` (300), `LogLevel=0` (306), `LogAsync=false` (309), `OverlayMenu=true` SoftDefault (396), `LogSingleFile=true` (308).
  `Config::Instance()->Dx11Upscaler` sin valor => `CreateFeature` usa FSR 2.2 salvo DLSS capaz y `DLSSEnabled`.
- Resolucion `*Proxy::Init` que otros caminos necesitan: `NtdllProxy::Init` (`Ntdll_Proxy.h:80-96`), `KernelBaseProxy::Init` (`KernelBase_Proxy.h:21-44`), `Kernel32Proxy::Init` (`Kernel32_Proxy.h:38-54`),
  `DxgiProxy::Init` (`Dxgi_Proxy.h:23-48`): solo **resuelven punteros** con `GetProcAddress` (no hookean). Los hookean metodos distintos (`Hook_RtlGetVersion`, `Hook_CreateDxgiFactory*`) que no se llaman.
  Los necesita `IdentifyGpu` (`IdentifyGpu.cpp:29-36,215-226,404`).

## 4. `NVSDK_NGX_D3D11_Init_Ext` y lo que llama (`inputs\NVNGX_DLSS_Dx11.cpp:92-161`)

- `_clients.Add(_ReturnAddress())` (97): registra el llamante (solo estado). `UpdateInitPaths` -> `NVNGXProxy::SetFeaturePaths` (85-88, solo si `!_skipInit`).
- Escribe `State` (`NVNGX_ApplicationId`, `ApplicationDataPath`, `NVNGX_Version`, `NVNGX_Logger`, `currentD3D11Device`, `nvngxDx11Inited`) y los globals `D3D11Device`, `_d3d11DeviceDestroyed` (107-158). Solo estado.
- Si `DLSSEnabled && !_skipInit` (112): `NVNGXProxy::InitNVNGX()` carga el `nvngx.dll` real (arrastre de proxy: registro, rutas, `NtdllProxy::LoadLibraryExW_Ldr`) y llama a su `D3D11_Init_Ext`.
  **Evitable**: `_skipInit` (thread_local, 26) se activa con `ScopedInitDx11`; la funcion `NVNGXDx11InputInit` (281-289, no estatica) lo fija y llama a `Init_with_ProjectID -> Init_Ext` (261-279), igual que `NVSDK_NGX_D3D11_Init` (200). Alternativa: `DLSSEnabled=false` volatil.
- No instala hooks: ninguna llamada a `Detour*`/`*Hooks::Hook` en el fichero (grep). Si el modo proxy esta activo, quien hookea es `CheckWorkingMode`, no esta funcion.
- Shutdown (`295-330`): `_clients.Remove`, `UpscalerInputsDx11wDx12::Shutdown()`; con `DLSSEnabled` tambien `NVNGXProxy::D3D11_Shutdown`. Sin hooks.

## 5. Creacion de la feature FSR 2.2 DX11 (para E1.11a; leido, no ejecutado en E1.10)

`NVSDK_NGX_D3D11_CreateFeature` (`NVNGX_DLSS_Dx11.cpp:504-596`) -> `FeatureProvider_Dx11::GetFeature` (`upscalers\FeatureProvider_Dx11.cpp:24-120`) -> `IFeature_Dx11::Init` (`IFeature_Dx11.cpp:60-95`) -> `FSR2FeatureDx11::InitFSR2` (`upscalers\fsr2\FSR2Feature_Dx11.cpp:85-215`).

| Requisito / efecto | Donde | Hook? | Nota |
|---|---|---|---|
| `IFeature::GetNextHandleId`, `ContextData` | 527 | no | estado |
| Eleccion de upscaler: `Config::Dx11Upscaler` o `IdentifyGpu::getPrimaryGpu()` + `DLSSEnabled` + `NVNGXProxy::InitDx11` | 534-539 | NVNGXProxy carga `nvngx.dll` | evitable: `Dx11Upscaler=FSR22` volatil y `DLSSEnabled=false` |
| `IdentifyGpu::getPrimaryGpu()` (siempre, `FeatureProvider_Dx11.cpp:29`) -> `getAllGpus` | `IdentifyGpu.cpp:29-110,372-390` | no hookea; **exige** `DxgiProxy::Init`, `NtdllProxy`, `KernelBaseProxy` (punteros resueltos) y crea una factoria DXGI; nvapi via `LoadLibraryExW_Ldr` (215) | `*Proxy::Init` solo resuelven punteros |
| `CustomProviders::Selected` | `FeatureProvider_Dx11.cpp:32`, `misc\CustomProviders.h:261` | no | lee `Config` |
| `std::make_unique<FSR2FeatureDx11>` y `IFeature` ctor | `FeatureProvider_Dx11.cpp:54-56`, `IFeature.cpp:23-120` | no | lee `Config`/`State` (HDR, profundidad invertida, jitter, ...); parametros `NVSDK_NGX_Parameter` de creacion (Width/Height/OutWidth/OutHeight/PerfQualityValue/flags) |
| `InDevCtx->GetDevice`, `ModuleLoaded()`, `Init(Device, DevCtx, Params)` | 568-583 | no | requiere `ID3D11Device` + contexto inmediato |
| Menu ImGui: `Menu_Dx11(Util::GetProcessWindow(), device)` | `IFeature_Dx11.cpp:81-82` | **si** (ImGui/`WndProc`, `MenuCommon`, hooks de entrada) | solo si `!OverlayMenu`; el default es `OverlayMenu=true` (`Config.h:396`) => no se crea. Forzar `OverlayMenu=true` volatil |
| `OS_Dx11`, `RCAS_Dx11`, `Bias_Dx11`, `Magnifier_Dx11`, `GpuTime_Dx11` | `IFeature_Dx11.cpp:84-91` | no | compilan shaders compute / crean queries en el device (D3DCompile enlazado estaticamente, `d3dcompiler.lib`) |
| `ffxFsr2GetInterfaceDX11`, `ffxFsr2ContextCreate` bajo `ScopedSkipSpoofingGlobal` | `FSR2Feature_Dx11.cpp:99-205` | no | `SkipSpoof` es estado puro; crea recursos DX11 |
| Fallback: `ImGui::InsertNotification` | `FeatureProvider_Dx11.cpp:100` | no | solo si `!ModuleLoaded()` |
| `ReleaseFeature` duerme 500 ms y `Dx11DelayedInit` 500 ms | `NVNGX_DLSS_Dx11.cpp:638,651` | no | latencia, no hooks |

## 6. Recuento de lo que Config + State + logger del nucleo necesitan

- Fijar `dllModule = <hModule del add-on>` (global inline, sin hooks) ANTES del primer `Util::DllPath()`/`Config::Instance()`.
- `Config::Instance()` (lee `OptiScaler.ini` junto al `.addon64`), `State::Instance()` (estampar `startTime`), `PrepareLogger()` tras fijar overrides volatiles
  (`LogToFile=true`, `LogFileName=<dir>\OptiScaler-Core_<pid>.log`, `LogToConsole/Debug/NGX/OpenConsole/DebugWait/LogAsync=false`, nivel).
- Ninguno de los tres instala hooks ni reenvios. Los hooks viven en `CheckWorkingMode`/`*Hooks::Hook`/`HookToDevice`, todos alcanzables solo desde el DllMain del proxy, `LibraryLoadHooks` (que solo existe si
  `KernelHooks/NtdllHooks` estan instalados) o `DxgiFactoryHooks` (solo dentro de factorias ya hookeadas).

## 7. Conclusion (D5)

1. **Inicializar solo Config + State + logger del nucleo es viable (lectura de codigo, ejecutado en run-20261221-121420) sin tocar ni refactorizar nada del proxy**: ninguno instala hooks ni reenvios (seccion 3 y 2); el unico requisito es fijar `dllModule` y
   anular overrides de consola/async. Por tanto **NO se aplica la regla de parada** de la tarea E1.10 (apartado 2): se implementa `AddonCoreInit` (opt-in `OPTISCALER_ADDON_CORE_INIT=1`).
2. **Ruta recomendada de D5 (llamadas en proceso a `NVSDK_NGX_D3D11_*` del propio modulo): VIABLE con condiciones (conclusion de lectura de codigo; se confirma al ejecutar en E1.11a)**, no sorteando hooks sino evitando ramas concretas:
   - Init por `NVNGXDx11InputInit` (o `NVSDK_NGX_D3D11_Init_Ext` bajo `_skipInit`), con lo que se omiten `UpdateInitPaths` y `NVNGXProxy::InitNVNGX` (no se carga `nvngx.dll` ni nada del proxy).
   - Overrides volatiles: `DLSSEnabled=false`, `Dx11Upscaler=FSR22`, `OverlayMenu=true` (evita el menu ImGui/hooks de entrada de `IFeature_Dx11::Init`).
   - `*Proxy::Init` (solo resolucion de punteros, sin hooks) para que `IdentifyGpu::getPrimaryGpu` no desreferencie punteros nulos (`DxgiProxy::CreateDxgiFactory_()`, `NtdllProxy::LoadLibraryExW_Ldr`).
   - Los entrypoints `NVSDK_NGX_D3D11_*` ya son codigo del modulo: llamarlos en proceso evita el cargador y la tabla de exports (no se usa `GetProcAddress`).
   La alternativa `FeatureProvider_Dx11::GetFeature` directo sigue siendo la **reserva** si E1.11a descubre que `CreateFeature` (`NVNGXProxy::InitDx11`, `IFeature::GetNextHandleId`, `Dx11Contexts`)
   arrastra algo no previsto; es una superficie mas estrecha pero se salta la validacion de parametros NGX y requiere `Dx11Contexts` propio.
3. ⚙️ Limites de este inventario (no ejecutado): que `IdentifyGpu::getAllGpus` funcione en el proceso del add-on (hilos/factoria DXGI bajo ReShade), que `FSR2FeatureDx11::InitFSR2` cree sus recursos con el
   dispositivo envuelto de ReShade (E1.11a), y que el `GetProcessWindow`/`ImGui::InsertNotification` del camino de fallback no necesiten un contexto ImGui. Todo ello se decide en E1.11a con evidencia.
4. Medicion de "sin hooks" en E1.10 (apartado 3 de la tarea): no existe contador publico de transacciones Detours, por eso `AddonCoreInit` mide **antes/despues de la inicializacion**
   (a) los primeros 32 bytes de la funcion de 29 entradas (19 nombres distintos en 5 modulos) que el proxy hookearia (kernel32/kernelbase `LoadLibrary*`/`GetModuleHandle*`/`GetProcAddress`/`FreeLibrary`, ntdll `LdrLoadDll/LdrUnloadDll/RtlGetVersion`, dxgi
   `CreateDXGIFactory*`, d3d11 `D3D11CreateDevice*`) y (b) todas las entradas de la IAT del propio modulo. `hooks_installed` = numero de entradas distintas. Detours parchea el prologo (salto) o la IAT, ambos cambiarian.
   Limite: no detecta hooks de vtable/COM ni de APIs fuera de la lista (ninguno es instalable por Config/State/logger, ver 2 y 3).
