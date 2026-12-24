# Opción B: ReShade 6.8.0 con la lectura de memoria liberada corregida

Pedido por el usuario el 2026-12-24; corrección de Opus 5.6. Base: `https://github.com/crosire/reshade`, etiqueta `v6.8.0`, commit `18deaa52de0c425a78b329e9cb3c497281cd00ec`. Licencia BSD-3-Clause (`LICENSE-ReShade.md`): hay que conservar el aviso de copyright y no usar el nombre del autor para promocionar esta versión.

Es una versión modificada, **no oficial**. El plan A (volver a la oficial, 6.9.1) está en `STAGE1_PLAN_1C-RESHADE_6.9.1.md` y se hará después de 1_B.

## El fallo

Al soltar un descriptor heap de D3D12, `D3D12DescriptorHeap::Release()` borraba su propio objeto (`delete this`) y después liberaba el original. Esa liberación avisaba a ReShade para dar de baja el heap, y la baja leía el objeto ya borrado.

## La corrección: dar de baja primero y borrar después

La 6.9.1 oficial usa el mismo orden. Son tres archivos, dentro de `source/d3d12/`; aquí están completos y en `reshade-6.8.0-descriptor-heap.patch`.

**1. `d3d12_descriptor_heap.cpp`**, función `Release()`, unas líneas antes de `delete this;`. Añadir:

```cpp
	static_cast<D3D12Device *>(_device)->unregister_descriptor_heap(this);
```

**2. `d3d12_device.cpp`**, función `CreateDescriptorHeap`, justo después de `register_descriptor_heap(descriptor_heap_proxy);`. Quitar el aviso que llegaba tarde:

```cpp
				register_destruction_callback_d3dx(descriptor_heap_proxy, [this, descriptor_heap_proxy]() {
					unregister_descriptor_heap(descriptor_heap_proxy);
				});
```

**3. `d3d12_impl_device.hpp`**, clase `device_impl`, después de `friend class command_queue_impl;`. Dar permiso para esa llamada:

```cpp
#if RESHADE_ADDON >= 2
		friend class ::D3D12DescriptorHeap;
#endif
```

## Aplicarla y compilar

Todo en uno (clona, aplica y compila en una carpeta nueva; unos 75 s en este PC):

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File compilar.ps1 -Destino "C:\Users\USER\Documents\Optiscaler_as_ReShade_Addon\reshade-fork-2"
```

A mano, sobre un clon de `v6.8.0`: `git apply reshade-6.8.0-descriptor-heap.patch`, y compilar `ReShade.sln` en `Release | 64-bit`. Hace falta Python con `Jinja2` en el PATH.

Resultado: `bin\x64\Release\ReShade64.dll`. **El SHA256 cambia en cada compilación**, porque se guarda la fecha; anota siempre el de la DLL que uses.

## Usarla en el proyecto

1. Copiar `ReShade64.dll` como `external\Probe-Diagnostics-ngx_dlss_demo\bin\ngx_dlss_demo\dxgi.dll`. En un juego, junto al `.exe`, con el nombre que ya use allí ReShade.
2. Ojo al hacer commit: esa `dxgi.dll` está en el repositorio del demo desde su primer commit, así que git la sigue aunque `.gitignore` la nombre. La corregida (`550d9cfb`) se subió con permiso del usuario (2026-12-24); si se recompila, cambia el SHA256 y git la verá como modificada.
3. Para volver atrás: la oficial está en `..\reshade-official-6.8.0\dxgi.dll` (SHA256 `0cee63f9c9f13f3ac909c5b4903f4dbb4b719a7ab3b4f13b0deaf83c814b94f7`), fuera del repo.

Solo sin conexión: nunca en juegos en línea o con anti-cheat.

## Resultado (2026-12-24)

DLL en uso: SHA256 `550d9cfb275ea138d44e66c024c211f5c906b720b412f9dafa724ad6e184800a`. Los seis upscalers del puente pasan bajo Application Verifier; con la 6.8.0 sin corregir caen.

## Límites

- Solo se ha compilado la versión de 64 bits.
- Los resultados de las pruebas están en el mapa (`STAGE1_RESOURCE_MAP-NATIVE_ADD-ON_X64.md`, "ReShade 6.8.0 corregido").
- No se ha enviado al autor de ReShade ni se ha creado un fork en GitHub.
