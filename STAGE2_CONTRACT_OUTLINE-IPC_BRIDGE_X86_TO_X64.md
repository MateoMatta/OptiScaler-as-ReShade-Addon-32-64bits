# STAGE 2 — Esbozo de contrato: Puente IPC x86→x64 (transporte D3D11 solo color)

Fecha: 2026-12-21. Estado: **diseño**. Nada de este documento se ha compilado ni ejecutado.
**Pendiente de renovar (2026-12-22):** la próxima sesión, de planificación con Fable, audita y actualiza este documento. El objetivo de la etapa creció ese día (dos implementaciones, sin ReShade): lo de abajo cubre solo el primer escalón, la prueba mínima de transporte. Observaciones, datos ya comprobados en la documentación de Microsoft y precedente DLSS5-Feeder: `STAGE2_HANDOFF-NEXT_STEPS.md`, secciones 5 y 6.
Documento hermano: `STAGE1_RESOURCE_MAP-NATIVE_ADD-ON_X64.md` (Etapa 1) y `ARCHITECTURE_PLAN.md`.

Leyenda:

- ✅✅ verificado (leído en un archivo de este repo o en la cabecera citada)
- ⚙️ diseño o hipótesis: hay que medirlo
- ⛔ no disponible / fuera de alcance en esta etapa

---

## 0. Alcance

Según el prompt de la Etapa 2 del grupo AMPLIADO (`1- Flujo de trabajo con GitHub Copilot.md`):

| Dentro | Fuera (⛔ en esta etapa) |
|---|---|
| Transporte GPU mínimo y medible de un proceso x86 a un host x64 | OptiScaler, upscaling |
| D3D11, **una textura de color** | Profundidad, MV, overlay, HUD-less, máscara |
| `DuplicateHandle` cuando aplique; abrir en el host; sincronizar; cerrar | DX9, DXVK, D3D9On12, DX12, Vulkan |
| Logs con PID, API, dimensiones, formato, HRESULT, esperas, tiempo por frame | Readback de CPU oculto; bloqueo silencioso |
| Varios búferes si el patrón lo permite | Afirmar "Zero-Copy" si no se pudo compartir |
| Compilar x86 y x64 | |

Regla de fallo: si la textura no se puede compartir, se registra la causa con su HRESULT y la prueba **falla**. No hay ruta alternativa por CPU.

---

## 1. Topología de procesos

```
Proceso x86 (juego o productor de prueba)            Proceso x64 (host)
┌──────────────────────────────────────┐             ┌─────────────────────────────────┐
│ D3D11 device A (adaptador LUID L)    │             │ D3D11 device B (mismo LUID L)   │
│ back buffer ─CopyResource─► tex[i]   │  handle NT  │ OpenSharedResource1 ─► tex[i]   │
│ compartida (anillo de N)             │ ──────────► │ lee / copia a destino propio    │
│ canal de control (named pipe) ◄──────┼─────────────┼─► mensajes Hello/Build/Frame    │
└──────────────────────────────────────┘             └─────────────────────────────────┘
```

| Punto | Estado |
|---|---|
| El proyecto actual solo tiene plataformas x64 (`OptiScaler\OptiScaler.vcxproj`); la mitad x86 necesita un proyecto nuevo y pequeño, sin el núcleo | ✅✅ |
| La API de ReShade de este repo (versión 20) ofrece `create_resource(..., shared_handle)`, `create_fence(..., shared_handle)`, `wait`, `signal` y banderas `shared` / `shared_nt_handle` (`external\reshade\include\reshade_api_device.hpp:156-176,363-365,591-624`) | ✅✅ |
| El productor crea la textura compartida y el host la abre (sentido "D3D11 exporta / host abre" del plan DLSS5-Feeder del export del proyecto) | ⚙️ |
| El productor lanza el host y, por tanto, tiene un handle de proceso con permiso para duplicar | ⚙️ |
| Ambos dispositivos deben estar en el mismo adaptador; se compara el LUID antes de abrir y se falla si difiere | ⚙️ |
| Un proceso D3D11 de 32 bits puede abrir una textura compartida de un proceso de 64 bits **en esta máquina** | ⚙️ (es el "spike" de fase 0, etapa S2.0 de la sección 9b y primera etapa de la Etapa 2; no se ha ejecutado) |

Vehículo de prueba (decisión D11 del plan): primero dos ejecutables propios (productor x86 y host x64) sin ReShade; después el mismo productor dentro de un `.addon32` con ReShade de 32 bits.

Aclaraciones acordadas con el usuario (2026-12-21):
- El vehículo de prueba **no es un Artifact** ni un juego: son dos ejecutables mínimos propios que aíslan el transporte.
- Su objetivo es probar **solo el transporte**: que una textura de color creada en un proceso de 32 bits se abra sin copia por CPU desde el proceso de 64 bits (donde vive DLSS), y medir cuánto tarda (PID, API, tamaño, formato, HRESULT, esperas, tiempo por frame).
- **No recoge recursos gráficos de juegos x86.** Profundidad, MV, HUD-less y máscara de juegos x86 se capturan en etapas posteriores (sección 10), cuando el transporte funcione, con las mismas técnicas validadas en la Etapa 1 pero dentro del add-on x86.
- La Etapa 2 empieza solo cuando la Etapa 1 esté cerrada en ✅✅ al 100 % (hasta donde sea posible).
- (2026-12-21) La Etapa 1 incluye ahora E1.14 y E1.15 (puentes **x64** entre APIs: DX9, DX10, DX11, DX12 y Vulkan). La Etapa 2 no los repite: añade el cruce de **proceso x86 → x64**. Al cerrar E1.15 hay que revisar este documento con lo medido allí (texturas compartidas, sincronización, formatos que abren, formato de log común). Las filas "Fuera" de la tabla del alcance siguen valiendo para la Etapa 2.
- Recordatorio pedido por el usuario (2026-12-19): pasar HUD-less y máscara al add-on. En x64 ya se hizo dentro del demo (E1.9, criterio C4); falta llevarlo por el puente cuando el transporte de color funcione. Un juego real no etiqueta sus texturas: localizarlas sigue abierto.

---

## 2. Compartir el handle: opciones

| Opción | Cómo | A favor | En contra | Estado |
|---|---|---|---|---|
| **A. Handle NT sin nombre + `DuplicateHandle`** (recomendada) | Textura con `D3D11_RESOURCE_MISC_SHARED_NTHANDLE \| SHARED_KEYEDMUTEX`; `IDXGIResource1::CreateSharedHandle`; duplicar al host; el host usa `ID3D11Device1::OpenSharedResource1` | Con ciclo de vida y seguridad explícitos; es lo que pide el prompt | Hay que pasar el valor del handle por el canal de control; exige permiso `PROCESS_DUP_HANDLE` | ⚙️ |
| B. Handle NT con nombre | `CreateSharedHandle` con nombre; el host usa `OpenSharedResourceByName` | No necesita `DuplicateHandle` | Espacio de nombres global, colisiones, permisos | ⚙️ |
| C. Handle compartido clásico (global) | `D3D11_RESOURCE_MISC_SHARED`; `IDXGIResource::GetSharedHandle`; `OpenSharedResource` | El más simple; sin duplicar | Sin control de vida ni de acceso; lista de formatos limitada; sin mutex salvo que se pida | ⚙️ |

**Caso más fuerte contra la opción A:** en un juego real el productor (el proceso del juego con el add-on x86) normalmente **no es dueño del proceso host**: el host x64 puede haberlo lanzado otro agente, o el juego puede no poder obtener un handle del host con permisos. `DuplicateHandle` desde el productor exige un handle del proceso receptor con `PROCESS_DUP_HANDLE`. Alternativas si el productor no es dueño del host: (1) el **host** duplica el handle desde el productor con `PROCESS_DUP_HANDLE` sobre el proceso del productor (el productor solo le comunica su PID y el valor del handle); o (2) un handle con nombre (opción B). En el vehículo de prueba de esta etapa el productor sí lanza el host, por lo que A es viable; la decisión se revisa en la etapa 7.

Notas de diseño (⚙️, a confirmar con la documentación de Microsoft antes de implementar):

- Los valores de handle del kernel caben en 32 bits también en Windows de 64 bits; el plan DLSS5-Feeder del export lo usa como premisa. El mensaje de control lleva el handle como `uint32`.
- Se registra qué opción se usó (`share_mode=nt_dup|nt_named|legacy`). Si A falla se registra el HRESULT; pasar a B o C es una **decisión explícita por configuración**, nunca automática.

---

## 3. Sincronización

| Opción | Cómo | Estado |
|---|---|---|
| **Keyed mutex** (base de esta etapa) | Productor: `AcquireSync(0, 0)` (tiempo de espera **0**: nunca espera) → copia → `ReleaseSync(1)`. Host: `AcquireSync(1, t)` con límite → usa → `ReleaseSync(0)` | ⚙️ |
| Fences compartidos en D3D11 | `ID3D11Device5::CreateFence` / `OpenSharedFence`; `ID3D11DeviceContext4::Signal` / `Wait` | ⚙️ segunda fase, solo si el keyed mutex mide mal |
| Evento del kernel + `Flush` | Señal de CPU tras `Flush` | ⛔ no garantiza que la GPU terminó; no usar como sincronización de contenido |

Reglas:

- El `AcquireSync` del productor usa tiempo de espera 0 (nunca espera; si devuelve `WAIT_TIMEOUT` descarta el frame y lo cuenta). Toda otra espera tiene tiempo límite. Nunca `INFINITE`. Al vencer: se descarta el frame, se cuenta (`drop_reason=timeout`) y se sigue.
- `WAIT_ABANDONED` (el otro lado murió con el mutex tomado) se trata como pérdida del par: cierre ordenado.
- Anillo de N texturas (N = 3 por defecto, configurable; N = 1 permitido para medir). El productor nunca espera al host: si no hay búfer libre, descarta y cuenta.
- D3D11 no puede abrir un fence por nombre (nota del plan DLSS5-Feeder); el fence compartido viaja como handle duplicado.
- Dos modelos a medir, no a suponer: (A) mismo frame, el productor espera al host; (B) canalizado, +1 frame de latencia. Esta etapa implementa B.

---

## 4. Canal de control

- Named pipe `\\.\pipe\<prefijo>.<pid del productor>`, mensajes de tamaño fijo con versión.
- ⚙️ Mensajes mínimos:

| Mensaje | Sentido | Campos |
|---|---|---|
| `Hello` | productor → host | versión de protocolo, PID, bits (32/64), LUID del adaptador, API |
| `HelloAck` | host → productor | versión, PID, LUID, resultado |
| `Build` | productor → host | generación, N, ancho, alto, formato DXGI, `share_mode`, handles[N] |
| `BuildAck` | host → productor | generación, HRESULT por búfer |
| `Frame` | productor → host | generación, índice de búfer, id de frame, QPC de envío |
| `FrameAck` | host → productor | id de frame, QPC de recepción, espera de mutex, resultado |
| `Teardown` | cualquiera | generación, motivo |

- El id de frame viaja en el mensaje, no en los píxeles.

---

## 5. Ciclo de vida, cambio de tamaño y pérdida de dispositivo

| Evento | Comportamiento (⚙️) |
|---|---|
| Arranque | `Hello` → comprobar LUID y versión → `Build` generación 1 |
| Cambio de tamaño o de formato | `Teardown` de la generación → ambos lados sueltan sus referencias cuando no tienen el mutex → `Build` con generación + 1. Nunca liberar ni redimensionar hasta que los dos lados estén inactivos (regla de transporte del export) |
| Frames de una generación antigua | Se descartan y se cuentan (`drop_reason=stale_generation`) |
| `DXGI_ERROR_DEVICE_REMOVED` en cualquier lado | Registrar `GetDeviceRemovedReason`, `Teardown`, no reintentar en bucle |
| Muerte del host | El productor lo detecta por el pipe o por `WAIT_ABANDONED`; sigue renderizando sin transporte; registra una sola vez |
| Muerte del productor | El host detecta el cierre del pipe, suelta todo y termina con código distinto de 0 si la prueba no había acabado |
| Vigilante | Si no hay `Frame` en 2 s con la sesión activa: registrar y cerrar (valor del plan DLSS5-Feeder) |
| Cierre | Ambos logs terminan con una línea de resumen y contadores; handles a cero |

---

## 6. Contrato de logs

Mismo estilo que la Etapa 1: `clave=valor`, una línea por evento, logger acotado, línea final de apagado con contadores de pérdida.

| Evento | Campos mínimos |
|---|---|
| `ipc_hello` | `pid`, `peer_pid`, `bits`, `api=d3d11`, `luid`, `protocol` |
| `ipc_build` | `generation`, `buffers`, `width`, `height`, `format`, `share_mode`, `hr_create`, `hr_share`, `hr_dup` |
| `ipc_open` (host) | `generation`, `index`, `hr_open`, `width`, `height`, `format` (leídos del recurso abierto, no del mensaje) |
| `ipc_frame` (productor) | `frame`, `generation`, `index`, `acquire_us`, `copy_us`, `release_us`, `frame_us`, `hr` |
| `ipc_frame` (host) | `frame`, `generation`, `index`, `acquire_us`, `use_us`, `latency_us`, `hr` |
| `ipc_drop` | `frame`, `drop_reason=timeout\|no_free_buffer\|stale_generation\|peer_lost` |
| `ipc_teardown` | `generation`, `reason`, `open_handles` |
| `ipc_summary` | `frames_sent`, `frames_received`, `drops`, `max_acquire_us`, `p50/p99 latency_us`, `handles_leaked` |
| `logger_shutdown` | `dropped=0 file_write_failed=0 truncated=0` |

- `zero_copy=` solo puede valer `1` si `share_mode` es uno de los tres y todos los `hr_*` son `S_OK`. En cualquier otro caso `zero_copy=0` y la prueba falla.
- Si se usa lectura de CPU para verificar contenido, va en un evento aparte (`ipc_verify_readback`) y solo con un indicador de prueba explícito.

---

## 7. Modos de fallo

| Fallo | Detección | Respuesta |
|---|---|---|
| El formato del back buffer no es compartible | `hr_create` o `hr_share` | Registrar y fallar. Sin conversión oculta |
| Back buffer con MSAA | Descripción del recurso | `ResolveSubresource` a la textura compartida; registrar `resolved=1` |
| Adaptadores distintos | LUID en `Hello` | Fallar antes de crear nada |
| `DuplicateHandle` denegado | `hr_dup` / `GetLastError` | Registrar; no pasar a otro modo sin configuración explícita |
| Abrir en 32↔64 bits falla | `hr_open` | Registrar; es el resultado de la fase 0 |
| Interbloqueo de mutex | Tiempo límite en ambos lados | Descartar, contar; vigilante |
| Contenido atrasado o repetido | id de frame en mensajes + verificación opcional | Contar como `stale` |
| Fuga de handles | Contador al cerrar | `handles_leaked` debe ser 0 |
| Interferencia con ReShade o el juego | Estado del contexto D3D11 | Guardar y restaurar; medir `frame_us` con y sin transporte |

---

## 8. Qué se mide

- Tiempo de `AcquireSync`, de copia y de `ReleaseSync` por frame, en ambos lados.
- Latencia productor → host (QPC; ambos procesos comparten reloj).
- Coste total por frame con y sin transporte.
- Frames descartados y su motivo.
- Efecto de N = 1, 2, 3.
- Tiempo de reconstrucción tras un cambio de tamaño.
- ⛔ No se mide tiempo de GPU real (sin consultas de GPU en esta etapa); se declara como límite.

---

## 9. Pruebas de aceptación

| # | Prueba | Criterio falsable |
|---|---|---|
| T0 | Fase 0: abrir en x64 una textura creada en x86 (y al revés) | `hr_open=S_OK` y dimensiones leídas iguales. Si falla, la etapa se detiene con la causa |
| T1 | 600 frames a tamaño fijo | `frames_received ≥ 99 %` de `frames_sent`; `handles_leaked=0`; `zero_copy=1` |
| T2 | Verificación de contenido (modo de prueba declarado) | El productor pinta un patrón que codifica el id de frame; el host lo lee con readback explícito en 1 de cada 60 frames; coincidencia 100 % |
| T3 | Control negativo de contenido | El productor deja de copiar; T2 debe **fallar** |
| T4 | Cambio de tamaño ×5 | 5 generaciones; 0 frames de generación antigua usados; sin fugas |
| T5 | Matar el host a mitad | El productor sigue vivo, registra `peer_lost` una vez, sin bloqueo > tiempo límite |
| T6 | Matar el productor a mitad | El host termina solo en < 3 s con resumen |
| T7 | Formato no compartible forzado | `zero_copy=0`, causa registrada, prueba marcada como fallo esperado |
| T8 | Adaptador distinto simulado (LUID falso) | Fallo en `Hello`, nada creado |
| T9 | Compilación | Productor x86 y host x64 compilan; el build del add-on x64 y el del proxy no cambian |

### 9b. Etapas de trabajo (tamaño de un worker)

Cada etapa se puede terminar desde su resumen y los archivos que nombra. El orden es obligatorio; **S2.0 es la primera etapa y una condición de parada**.

| Etapa | Objetivo | Tamaño | Prueba (falsable) |
|---|---|---|---|
| S2.0 | Spike T0: ¿un proceso D3D11 de 32 bits abre una textura compartida creada por uno x64 en esta máquina, y al revés? Programa mínimo en ambos sentidos | S | T0: `hr_open=S_OK` y dimensiones leídas iguales en ambos sentidos. Si falla, se detiene toda la Etapa 2 y se registra la causa |
| S2.1 | Esqueleto: proyecto productor x86 y host x64 con logger; sin compartir aún | S | T9: ambos compilan; el build del add-on x64 y el del proxy no cambian (comparación de salida de build) |
| S2.2 | Canal de control `Hello`/`HelloAck` con LUID y versión | S | T8: con un LUID falso, fallo en `Hello` y nada creado; sin mutar, `hello` correcto |
| S2.3 | Textura compartida, handle, anillo, `Frame`/`FrameAck`, `ipc_summary` | M | T1: 600 frames, `frames_received ≥ 99 %`, `handles_leaked=0`, `zero_copy=1` |
| S2.4 | Verificación de contenido con readback explícito de prueba | M | T2 (coincidencia 100 % en 1 de cada 60 frames) y T3 (el productor deja de copiar: T2 debe fallar) |
| S2.5 | Cambio de tamaño con generaciones | M | T4: 5 generaciones, 0 frames de generación antigua usados, sin fugas |
| S2.6 | Fallos de pares y de formato | M | T5 (host muerto: productor sigue vivo, `peer_lost` una vez), T6 (productor muerto: host termina en < 3 s con resumen), T7 (formato no compartible: `zero_copy=0`, causa registrada) |

---

## 10. Cómo llevará después profundidad, MV, HUD-less y máscara

Esto **no** se implementa en la Etapa 2. Se deja previsto para que el contrato no haya que rehacerlo.

- El mensaje `Build` pasa a describir **ranuras con rol**: `color`, `output`, `depth`, `motion`, `hudless`, `hud_mask`, `exposure`. Cada ranura con su formato, tamaño y anillo propio. Regla del export: mantener color, salida, profundidad y MV como recursos distintos.
- El mensaje `Frame` añade el contrato temporal que la Etapa 1 ya valida: jitter, escala de MV, reset, sub-rectángulos, planos cercano/lejano, FOV, pre-exposición, tiempo de frame. Los nombres de campo se toman de `event=ngx_dx11_eval_contract` del `MAPA`.

| Recurso | Estado hoy | Etapa donde entra |
|---|---|---|
| Color | ⚙️ esta etapa | 2 |
| Profundidad (D24 / D32) | ✅✅ validada en el demo; ⚙️ los formatos de profundidad pueden no ser compartibles directamente y exigir copia a un formato de color (declarada) | 7 |
| MV del motor | ✅✅ convención validada en el demo (píxeles de render, signo comprobado) | 7 |
| MV sin motor (flujo óptico, NVOFA, tipo SVP) | ⛔ | **3** (proveedores, aislados, con configuración explícita y respaldo etiquetado) |
| HUD-less + máscara de HUD | ✅✅ existen y se validan dentro del demo (`-diagnostic-hud`, caso `hud-resources`); ✅✅ entrega al add-on x64 hecha en E1.9 dentro del demo (caso `hud-observe`); ⚙️ falta el transporte x86 y localizarlos en juegos reales (actualizado por Opus 5.6, 2026-12-21) | 7 (transporte), 8 (referencia HSF DLSS FG) |
| Exposición | ✅✅ en el contrato del demo | 7 |

Recordatorio pedido por el usuario: los recursos de `-diagnostic-hud` del demo deben acabar entregándose al add-on. En x64 se hizo en E1.9 (`ARCHITECTURE_PLAN.md`); en x86 queda pendiente, previsto como ranuras `hudless` / `hud_mask` aquí.

---

## 11. Interoperabilidad con Uplift.fx y Launchpad

Pertenece a la **etapa 10** del grupo ampliado ("opción definitiva": GITC-Uplift). Aquí solo se fijan las costuras.

| Punto | Estado |
|---|---|
| Launchpad exporta `Deferred::MotionVectorsTex`, RG16F, tamaño del back buffer, en delta de UV (`C:\Users\USER\AppData\Local\Temp\claude\s\675211740409\scratchpad\immerse\mmx_deferred.fxh:80`: `texture MotionVectorsTex { Width = BUFFER_WIDTH; Height = BUFFER_HEIGHT; Format = RG16F; }`, comentario "delta UV" en `:79`; notas en `...\immerse\IMMERSE_LAUNCHPAD_NOTES.md:20`) | ✅✅ (grep en esta revisión; no en una instalación en ejecución) |
| `Uplift.fx` de GITC declara `UPLIFT_MV` RG16F a `BUFFER_WIDTH x BUFFER_HEIGHT` y la rellena con `Deferred::get_motion(texcoord) * (BUFFER_WIDTH, BUFFER_HEIGHT)`, es decir, convierte a píxeles | ✅✅ (`C:\Users\USER\AppData\Local\Temp\claude\s\675211740409\scratchpad\gitc\fx_Uplift.fx:62` declara `UPLIFT_MV` RG16F y `:74` devuelve `Deferred::get_motion(texcoord) * float2(BUFFER_WIDTH, BUFFER_HEIGHT)`; grep en esta revisión. Ojo: la textura solo existe bajo `#if UPLIFT_LAUNCHPAD || UPLIFT_LUMENITE`) |
| El flujo de Launchpad se calcula sobre el back buffer final, no en la resolución de render, y no compensa el jitter | ✅✅ (`...\scratchpad\immerse\MartysMods_LAUNCHPAD.fx:188`: comentario del autor "in theory I should be computing the optical flow at the lower TAAU resolution. Maybe later."; texturas de flujo a `BUFFER_WIDTH/HEIGHT` (`:189`); `IMMERSE_LAUNCHPAD_NOTES.md:21,38,59`; grep de "jitter" en `...\immerse\MartysMods_LAUNCHPAD.fx` solo muestra `get_jitter_blue`, ruido azul, no jitter de cámara) |
| Por tanto no es comparable 1:1 con los MV del motor: hay que convertir unidades y resolución antes de mezclarlos | ⚙️ |
| Un add-on puede localizar una textura de efecto con `find_texture_variable` + `get_texture_binding` (`external\reshade\include\reshade_api.hpp:425,512`) | ✅✅ (existe en la cabecera); ⚙️ sin probar con Launchpad |
| En x86 esa textura vive en el proceso del juego: viajaría por el puente como una ranura `motion` con `source=launchpad` | ⚙️ |
| iMMERSE es propietario ("All rights reserved"): solo interoperar con la copia instalada por el usuario; no copiar ni redistribuir código, constantes ni shaders | ✅✅ (`C:\Users\USER\AppData\Local\Temp\claude\s\675211740409\scratchpad\immerse\LICENSE:1`: "Copyright (c) Pascal Gilcher. All rights reserved"; también `MartysMods_LAUNCHPAD.fx:12`) |
| GITC-Uplift es MIT: se puede reutilizar con atribución | ✅✅ (`C:\Users\USER\AppData\Local\Temp\claude\s\675211740409\scratchpad\gitc\LICENSE.txt:1`: "MIT License") |

---

## 12. Etapas posteriores (numeración del grupo AMPLIADO)

| Etapa | Título | Relación con este contrato |
|---|---|---|
| 3 | Flujo óptico y proveedores | Añade proveedores de la ranura `motion` |
| 4 | ReShade como "plugin de OptiScaler" | Consumidor alternativo del mismo contrato |
| 5 | Experimentos con el puente de dxvk-remix | Comparar su transporte con este |
| 6 | Reusar NVOF/profundidad de DLSS5 AIO ReShade | Proveedores de `motion` y `depth` |
| 7 | Implementación del puente x86→x64, DX9→DX11 (idea en Rust) | Este contrato ampliado a todas las ranuras y a DX9 |
| 8 | Referencia: HSF DLSS FG | Uso de `hudless` y `hud_mask` |
| 9 | Referencia: RTX Encore | — |
| 10 | "Opción definitiva": GITC-Uplift, helper64, Uplift.fx, Launchpad | Sección 11 |
| 11 | MinHook | Hooks del lado x86 si hacen falta |
| 12 | 3DGameBridgeProjects | — |
| 13 | Listas de inicialización de ReShade 6.9 | — |
| 14 | BFI (experimento lateral) | — |

---

## 13. Lo que este documento NO afirma

- Que compartir entre 32 y 64 bits funcione en esta máquina (T0 no se ha ejecutado).
- Que el keyed mutex baste para garantizar que el host ve el contenido terminado sin un `Flush` previo (hay que medirlo con T2/T3).
- Que los formatos reales de back buffer de los juegos objetivo sean compartibles.
- Que los fences compartidos de D3D11 estén disponibles en el camino x86 de este sistema.
- Las combinaciones exactas de banderas D3D11 de la sección 2: salen de conocimiento general de la API y deben confirmarse en la documentación oficial antes de implementar.
