# Etapa 1 (DX11 x64) — Mapa de recursos capturados y requisitos para Etapa 2

Ambito: demo `external/Probe-Diagnostics-ngx_dlss_demo` (Sponza, 640x360 display, 320x180 render, DLSS Performance),
RTX 5070, ReShade 6.8, `OptiScaler.addon64` como sonda. No generaliza a otros juegos, GPUs, APIs ni drivers.

Leyenda: ✅✅ verificado por el harness V2 con evidencia en `harness-runs\run-*` · ⚙️ en investigacion · ⛔ no disponible en el demo.

## Evidencia de esta entrega (2026-12-19)

| Run | Selector | Resultado |
|---|---|---|
| `run-20261219-053529` | `-SceneJitterOnly -SceneCoverageCapture -ContinueOnError -FastExit` (con build Release x64 del addon y del demo) | PASS, `HARNESS_SUMMARY passed=1 failed=0`, ExitCode 0 |
| `run-20261219-053554` | `-SceneSamplingOnly` | PASS, ExitCode 0 |
| `run-20261219-053607` | `-CombinedOnly` | PASS, ExitCode 0 |
| `run-20261219-053631` | `-ResizeDlssOnly` | PASS, ExitCode 0 |
| `run-20261219-053644` | `-MultiSwapOnly` | PASS, ExitCode 0 |
| `run-20261219-053706` | `-GpuPipelineOnly` | PASS, ExitCode 0 |

Iteracion 3 (2026-12-19, HUD + iMMERSE; double-check 2x Sonnet, 0 FAIL):

| Run | Selector | Resultado |
|---|---|---|
| `run-20261219-135623` | ciclo obligatorio (build addon + demo, scene-jitter con cobertura) | PASS, ExitCode 0 |
| `run-20261219-135645` | `-HudOnly` (control negativo endurecido: changed_in_hud >= 99%, opaco+translucido = HUD) | PASS, ExitCode 0 |
| `run-20261219-135210` / `135221` / `135243` / `135255` / `135315` | Sampling / Combined / ResizeDlss / MultiSwap / GpuPipeline | PASS, ExitCode 0 |

Todos: `logger_shutdown dropped=0 ... truncated=0`, ReShade.log archivado identico byte a byte, 0 `status=error` en trazas.

Iteracion 4 (2026-12-19, tecnicas inspiradas en GITC-Uplift; evidencia del worker, double-check pendiente al cierre de la iteracion):

| Run | Selector | Resultado |
|---|---|---|
| `run-20261219-150923` / `150946` / `151007` / `151028` | `-SceneJitterOnly -SceneCoverageCapture` (4 seguidas, tras corregir MV del frame 1) | PASS, ExitCode 0 |
| `run-20261219-151053` | `-CombinedOnly` | PASS, ExitCode 0 |
| `run-20261219-151115` | `-ResizeDlssOnly` (ejercita `size_change`) | PASS, ExitCode 0 |
| `run-20261219-151125` | `-HudOnly` | PASS, ExitCode 0 |
| `run-20261219-151139` | suite por defecto (17 casos) | PASS, ExitCode 0 |

Iteracion 4 — ciclo final (2026-12-19, GITC + D24; builds addon + demo + shaders):

| Run | Selector | Resultado |
|---|---|---|
| `run-20261219-152543` | ciclo obligatorio (scene-jitter + cobertura + empates/limite) | PASS, ExitCode 0 |
| `run-20261219-152606` / `152618` / `152640` / `152652` / `152712` / `152722` | Sampling / Combined / ResizeDlss / MultiSwap / GpuPipeline / Hud | PASS, ExitCode 0 |
| `run-20261219-153205` | suite por defecto (17 casos) | `HARNESS_SUMMARY passed=17 failed=0`, ExitCode 0 (328 s) |
| `run-20261219-152732` | suite por defecto, primer intento | interrumpido por el host (memoria baja); se conserva como evidencia, no cuenta como PASS |

Demo compilado desde fuentes en `external/Probe-Diagnostics-ngx_dlss_demo/build` (CMake 4.4.4, VS 18, NGX SDK 310.9.16,
NVAPI de `external/nvapi`); exe SHA-256 `2C88EB503694001D6D52F71E8DB7E326EFB6695B5312348F55A8F419B10012E0`.

## Plan de arquitectura (2026-12-21)

Revision unica con Fable 5.2 (arquitectura + auditoria adversarial + causas raiz), auditada por Opus y por double-check (2x Sonnet + 1 re-check, 0 FAIL):
`ARCHITECTURE_PLAN.md` (criterios de salida de Etapa 1 D/C/K, hoja de ruta E1.1–E1.13 en etapas del tamano de un worker) y
`STAGE2_CONTRACT_OUTLINE-IPC_BRIDGE_X86_TO_X64.md` (contrato de la Etapa 2, etapas S2.0–S2.6). Hallazgos clave verificados:
el addon aun NO inicializa el nucleo de OptiScaler (`OptiScaler/dllmain.cpp:2868-2873`); `m_CameraPreviousMatrix` sin inicializar
(`DemoMain.cpp:505`, usada en `:952`) es defecto confirmado y causa probable de los MV del frame 1; V2 puede pasar en vacio si DLSS
no arranca (aserciones nuevas bajo `if ($evalInputs.Count)`); el harness no tiene timeout (4 runs colgados con stdout vacio);
`harness-runs` ocupa ~29,3 GB.

## E1.1 — Harness a prueba de cuelgues (2026-12-21) ✅✅

- `unified-dx11-harness.ps1`: hijo con `-NoProfile -NonInteractive -InputFormat None`, stdin desde archivo vacio, `WaitForExit` con
  `-TimeoutMinutes` (90 por defecto) / `-TimeoutSeconds`; al vencer escribe `harness-hang-<sello>.txt` (arbol de procesos + `harness-phase.log`)
  y mata solo el arbol del hijo (exit 124). MSBuild `/nr:false`; busqueda del addon solo en `x64\Release`; staging sin los 8 exes historicos
  (siguen en `bin`) y DLL > 1 MB por enlace duro.
- V2: latidos en `results\harness-phase.log` (`v2_start`, `case_start`, `summary`).
- Evidencia: `run-20261221-013546` (PASS, `logger_shutdown ... truncated=0`); control `run-20261221-013606` (`-TimeoutSeconds 1` →
  volcado con powershell hijo + `ngx_dlss_demo.exe`, exit 124, sin procesos huerfanos); 30 ejecuciones seguidas `-HudOnly -FastExit`
  → 30/30 `HARNESS_SUMMARY passed=1 failed=0`, 0 cuelgues; ~87 MB nuevos por run (antes ~350-1170 MB).
- Double-check (Sonnet): R1–R6 PASS. ⚙️ `STAGING_SIZE`/`HARNESS_TIMEOUT` solo iban a consola → se persisten en E1.2.
  ⚙️ La mitad "sin arreglo" del experimento de cuelgues no se corrio: la hipotesis de stdin (H1) sigue sin confirmar.

## E1.2 — V2 sin PASS vacios (2026-12-21) ✅✅

- V2: minimo de evaluaciones NGX por caso DLSS (6 por defecto; scene-jitter 68, resize 12, ...); `status=error` denegado por defecto en todo
  el trace (lista de excepciones vacia); contrato/readback/MV_SANITY/JITTER_DELTA ya no se saltan si faltan entradas (caso DLSS sin entradas = FAIL);
  razones de jitter exigidas (`first`, `size_change` en resize, `reset` en stencil/history/mode); regex del contrato acepta `inf`;
  `event=trace_end lines=N write_failed=0` obligatorio como ultima linea; modo `-ReplayDir` (no lanza ni escribe).
- Demo: `event=aa_fallback from=dlss to=temporal status=error` en los dos puntos de caida a TAA (`DemoMain.cpp` ~1256 y ~1931);
  `OPTISCALER_DEMO_HIDE_DLSS=1` / `-DiagnosticHideDlss` lo fuerza para pruebas.
- U: `unified-console.log` por run (STAGING_SIZE, ExitCode, tiempos); rechaza carpeta de run ya existente.
- Evidencia: ciclo `run-20261221-020232`; selectores 020253/020305/020329/020339/020400/020411; suite 020423 `passed=17 failed=0`
  (18 `logger_shutdown` limpios, 17 `trace_end`); control vivo 020157 (DLSS oculto → FAIL por `aa_fallback`, y sin esa linea FAIL por minimo NGX);
  mutaciones de repeticion sobre copias → FAIL en cada una.
- Double-check (Sonnet): R1–R8, C1–C7 PASS. ⚙️ `diag_frame=` (A12) diferido. ⚙️ margen minimo en scene-jitter (68 vs 72 observados).
  ⚙️ FastExit muestra `trace_io_errors>0` (sondeo de archivo bloqueado; preexistente).

## E1.3 — MV del frame 1: causa (2026-12-21) ✅✅

- Arreglo: `m_CameraPreviousMatrix` inicializada (`DemoMain.cpp:506`) y vista previa = matriz actual cuando no hay vista previa valida (`:956`).
  El borrado de MV del camino por defecto se mantiene. Nuevo interruptor `-diagnostic-no-mv-clear`, eventos `mv_sanity stage=pre_clear` /
  `stage=post_render_mv` (tambien aparece `pre_clear` en el camino por defecto; la agregacion MV_SANITY los ignora), selector V2 `-Frame1MvOnly`
  (caso `frame1-mv`, umbral `max_abs<=0.01`, en la suite por defecto → 18 casos).
- A/B: sin arreglo 5/10 FAIL (`run-20261221-021815`…`021927`: 65504/28800, 65504/28800, 65504/27749, 159.5, 159.5; nonfinite=0 siempre);
  con arreglo 10/10 PASS (`022127`…`022241`, `max_abs=0.001953`). **Confirmado con alta confianza** (p≈0,016), no prueba causal absoluta:
  un solo par de binarios y lotes no intercalados. ⚙️ El umbral se subio de 0,001 a 0,01 **despues** de ver 0,001953 (redondeo 2^-9);
  la basura queda >=16000x por encima.
- Regresion: ciclo `022255` (MV_SANITY `frames=72 max_abs=0.001965`, identico a `run-20261219-152543`); selectores 022320/022330/022350/
  022359/022419/022427 PASS; suite `022440` `passed=18 failed=0`; 47 logs `logger_shutdown` limpios, 48 traces con `trace_end write_failed=0`.
- Double-check (Sonnet): R1–R5, C1–C4, C6 PASS; C5 diff de build UNVERIFIABLE (formulacion corregida aqui).

## E1.4 — Controles de empate por termino y coordenadas completas (2026-12-21) ✅✅

- 32 controles (8 capas x material/draw/primitiva/positivo): cada control mutado vuelve `distinct` todos los empates de su capa
  (capa 1: 2820), el positivo reproduce la linea base; V2 lo recalcula desde los conteos (no se fia del campo `status`).
  Centinela de primitiva = textura RGBA32F a -1 (SV_PrimitiveID es sin signo). Hash FNV-1a del orden de draws por pasada (49 por run, iguales dentro del run).
  Sin tope de 64: 9238 pixeles de empate en 1276 tramos `scene_alpha_tie_run`, 70 filas `scene_alpha_limit_pixel` == `remaining_after_limit`.
- Evidencia: `run-20261221-023558` / `023706` (lineas base por capa 2820, 2149, 1585, 1141, 743, 436, 243, 121 = `run-20261219-152543`);
  mutacion de shader `023643` (termino draw vacio → solo los 8 controles draw fallan); HLSL restaurado (SHA256 `a58c3312…506e`);
  selectores 025125/025136/025157/025206/025225/025233/025241; suite `025250` `passed=18 failed=0`; repeticion con fila borrada → FAIL.
- Double-check (Sonnet): R1–R6, C1–C5 PASS.
- ⚙️ Hallazgo nuevo: el **orden de draws y los firstInstance cambian entre ejecuciones** (hash distinto en cada run); los conteos de empate
  no cambian, asi que son independientes del orden en la practica. Causa no investigada (probable carga de escena asincrona).
- La pasada de identidad del objetivo (a) sigue pendiente (E1.6/E1.7).
- Cierre de controles de replay (2026-12-21, mismo dia; E1.4 sigue ✅✅, nada debilitado): se anaden 3 mutaciones a `mutations.json` (linea base cycle `run-20261221-081933`): `cycle-drop-first-alpha-limit-pixel` (borra SOLO la primera fila `scene_alpha_limit_pixel`; el `cycle-drop-alpha-limit-pixel` previo borra todas) → FAIL `scene-jitter: alpha limit pixel evidence count mismatch`; `cycle-drop-first-tie-run-layer3` (borra la primera `scene_alpha_tie_run layer=3`) → FAIL `scene-jitter: alpha tie pixel evidence disagrees with layer 3 result`; `cycle-tie-control-draw-error` (`status=pass`→`status=error` en el control draw de la capa 1) → FAIL en la aserción `alpha tie control failed or malformed` (first_failure impreso: la linea `... status=error`). Nota: la mutacion `drawpass` original (error→pass) era un no-op sobre esta linea base (0 lineas `status=error`), por eso se invierte el sentido. Suite: `MUTATION_SUITE killed=18/18 controls_pass=2/2 hung=0` (58 s). Timeout por replay nuevo (`-TimeoutSec`/`-ReplayTimeoutSec`, 300 s): expirar = `VERDICT=HUNG`, mata solo el arbol del hijo y hace FALLAR la suite; probado con un script que duerme (timeout 20 s): `hung=2`, exit 1, sin procesos huerfanos. Causa del cuelgue de >6 h (reproducida): el V2 archivado referencia la variable automatica `$input` (`archive\dx11-diagnostic-harness-V2.ps1:1261,1263,1271`); un script que la referencia hace que powershell.exe -File conecte el stdin del host al script y, al terminar (con exito o error), espere EOF de stdin: con stdin abierto (pipe/tarea en segundo plano) el proceso queda colgado a 0 % CPU tras imprimir el ultimo evento. Con stdin=/dev/null termina en ~15 s (FAIL); con stdin abierto (sin `-InputFormat None`) → colgado hasta el timeout (reproducido 3 veces, tambien con `-NonInteractive`). Con `-InputFormat None` no se cuelga. V3 NO tiene el problema: su script principal no referencia `$input` (solo `harness\Harness.Assert.Resize.ps1:223-233` la asigna, y V3 con stdin abierto termina con exit 1); `Invoke-ReplayMutation.ps1` ya lanzaba con `-NonInteractive -InputFormat None` y ahora ademas con stdin cerrado + timeout. V3 sin cambios.

## E1.5 — "27 frente a 70" y oclusion opaca (2026-12-21) ✅✅ (parcial: ver abierto)

- Demo: pasada de profundidad opaca previa (`DiagnosticOpaqueDepthPass`) + conteo `main_deeper_visible` (fragmento mas alla de la capa 8 cuenta solo si NO esta estrictamente detras de la profundidad opaca; empate = visible). Interruptor de control `-SceneOpaqueCeilingOff` (techo = far). Vista inversa diagnostica `-SceneReverseView`.
- Las 89 coordenadas se **regeneraron** (no se parsearon de logs viejos, que no existen en `harness-runs`): perfil temporal por aplicacion `PS_TEXFILTER_DISABLE_TRILIN_SLOPE` 0 vs 1 sobre `ngx_dlss_demo.exe` (`tools\NvDrsProfile.cpp`), 2 repeticiones por configuracion con filas identicas; publicadas en `evidence\scene-profile-changed-pixels.txt` (`tools\New-ProfileChangedPixels.ps1`). Reproduce el README: 30 directa + 59 inversa, aciertos por capa `25,4,1,0..` y `37,15,5,1,0,1,0,0`, 5+22 = 27 con capa >= 1. Generacion: `032027/032052` (dir. v0), `032209/032233` (dir. v1), `032732/032800` (inv. v0), `032829/032857` (inv. v1). Sin perfil == valor 0 (hash de cobertura identico).
- `LIMIT_VS_CHANGED` directa (`033008`): `limit=70 limit_visible=31 changed=89 intersection=1`, `intersection_visible=0`; de los 27, 5 son de la vista directa y 1 cae en los 70 (0 en los 31 visibles). Inversa (`033046`): `limit=646 limit_visible=358 intersection=7 intersection_visible=4`, 3 de los 22 en el limite. Control sin techo: `033115` (70/70) y `033139` (646/646). Con perfiles 0/1 los conteos son identicos (`033215`..`033333`).
- Prediccion refutada/confirmada: K es pequeno (1 de 30) y la oclusion opaca reduce los 70 a 31: A5 SI afecta a esta escena. **Probado:** el conjunto del limite cubre como mucho 4 de los 27 no resueltos (1 de 5 directa, 3 de 22 inversa); ese solapamiento es compatible con azar dentro de los pixeles con alfa (esperado ~0,74 directa / ~4,2 inversa), asi que el limite **no explica** los no resueltos. No se ha probado que sean poblaciones independientes. **Abierto:** solo se aplica el techo al conteo del limite (no a las 8 capas); empates con la profundidad opaca cuentan como visibles; la vista inversa es una **reconstruccion** (camara girada 180 grados en la misma posicion); la coincidencia de 59/28 y del histograma `37,15,5,1,0,1,0,0` con el README es fuerte evidencia circunstancial, no prueba del encuadre original.
- Regresion: selectores `033609`..`033726` PASS; suite `033739` `passed=18 failed=0`; perfil restaurado (8060 perfiles, ajuste ausente, `get-app` = NO_PROFILE verificado en frio; conjunto de cadenas UTF-16 de la base identico; los volcados difieren solo en sangria de 8 lineas de otras apps). Pruebas copiadas a `harness-runs\e15-drs-proof\` (local, ignorado por git).
- Double-check (Sonnet): R1–R5, C1–C7 PASS; redaccion de "27 vs 70" y de la vista inversa corregida aqui.

## E1.6 - Identidad de la pasada ORIGINAL del G-buffer (2026-12-21) (fuente 1; oraculo RenderDoc = E1.7)

- Demo: `DiagnosticGBufferIdentityPass` (DemoMain.cpp) + `passes/gbuffer_identity_ps.hlsl` (`main_identity`, `main_count`). Tras el G-buffer original, misma geometria/vista/VS, profundidad ORIGINAL de solo lectura con `EQUAL`, `clip(opacity-0.5)` replicado y alpha-to-coverage replicado para materiales alpha-tested (SV_Target0 = textura propia del formato del slot 0; el G-buffer original nunca se enlaza). Identidad en RGBA32_UINT = (materialID, SV_PrimitiveID, ordinal de draw, 1); segunda pasada aditiva RGBA32F cuenta fragmentos que pasan `EQUAL` (>1 = ambiguo). Diferencias: sin batching (el observador lo desactiva; misma rasterizacion). Hash de draw normalizado = FNV-1a64 plegado a 32 bits de (materialID, SHA-256 de index/position/uv del grupo de buffers, indexStart, vertexStart, indexCount, SHA-256 de la transformada de instancia); no incluye ordinal, grupo ni firstInstance.
- Resultado (vista directa, 320x180): `identified=57600 ambiguous=0 background=0 unidentified=0` (95 draws, 95 hashes distintos, 27 materiales); inversa: 57600/0/0/0 (117 draws). Los caminos ambiguous/background no se ejercitan en estas escenas (interior cerrado, sin solapes exactos).
- `IDENTITY_CROSSCHECK` contra la captura alfa de capa 0: directa compared=976 mismatches=0; inversa compared=3640 mismatches=0. Ejemplo de normalizacion: los 300 filas de muestra son identicas byte a byte entre dos runs cuyo hash de orden de draws difiere (330b73bf... vs 6e9d68b8...).
- Hash slot 0 / profundidad+stencil identico antes/despues de la pasada y con/sin pasada (`-GBufferIdentityOff`): slot0 1b970cf9..., depth 9a2e83da... en runs con y sin pasada.
- Evidencia: ciclo `run-20261221-035840` (tambien `040211` tras revertir); inversa `035912` (59 cambiados muestreados); sin pasada + referencia `035949` (`IDENTITY_HASH_CONTROL slot0_equal=1 depth_stencil_equal=1`); mutacion en el demo (primitiva +1 tras validar) `040120` FAIL `mismatches=976 of compared=976` (la mutacion en el shader `040029` falla antes por el chequeo de rango de primitiva); revertido con SHA256 identico (shader 4e33f27b..., TD.cpp 9aa1de56...). Controles V2 offline: hash distinto vs referencia FAIL, totales alterados FAIL. Muestras (70 limite + cambiados de la vista + 200 aleatorios semilla 20261221) en `results\scene-jitter\gbuffer-identity-sample.txt`.
- Regresion: selectores SceneSampling/Combined/ResizeDlss/MultiSwap/GpuPipeline/Hud/Frame1Mv PASS (`040244`..`040401`); suite `040414` `passed=18 failed=0`; 18 `logger_shutdown` limpios y 18 `trace_end write_failed=0`.
- Abierto: el oraculo externo (E1.7) sigue pendiente; la identidad es del demo, no verificada contra la pasada original real por una herramienta independiente. A2C se replica via driver; si el driver cambiara el criterio de cobertura, apareceria como `unidentified`.

- Double-check de E1.6 (Sonnet, 2026-12-21): R1–R6, C1–C7 PASS. Precisiones: la verificacion cruzada independiente cubre solo los pixeles marcados (976 directa / 3640 inversa), no los 57600 (una mutacion en un pixel no marcado pasa); la lectura de profundidad es de solo lectura por estado (EQUAL, sin escritura), no por vista DSV de solo lectura; el cruce comparte la funcion de hash de draws con la pasada de identidad, asi que no es totalmente independiente. **El objetivo (a) NO esta cerrado** hasta el oraculo externo (E1.7). Sin ejercitar: caminos `ambiguous`/`background` (0 en ambas vistas). Validacion externa contra la pasada original real: E1.7 (RenderDoc).

## E1.7a - Captura RenderDoc de la pasada ORIGINAL del G-buffer, sin ReShade (2026-12-21)
- Metodo: captura en proceso (API `renderdoc_app.h` 1.6, copiada a `ngx_dlss_demo\renderdoc_app.h`) tras `-diagnostic-renderdoc-capture-frame N`; `renderdoccmd capture` no puede apuntar a un numero de frame, asi que no se usa. Selector V2 `-RenderDocCaptureOnly` (stage propio `<run>\renderdoc-app`: exe + DLL sin `dxgi.dll` de ReShade ni add-on). Ayudante `tools\renderdoc_list_events.py` (`qrenderdoc --python`) lista acciones.
- ⚙️ NGX/DLSS NO arranca bajo RenderDoc: `aa_fallback from=dlss to=temporal` en el frame 1 (run-20261221-065357); control sin RenderDoc y sin ReShade: 0 `aa_fallback`, 83 evaluaciones NGX. Causa raiz de NGX bajo RenderDoc: no investigada (limitacion de evidencia).
- Alternativa usada: `-aamode temporal` a 320x180 = tamano de render DLSS de E1.6 (misma rejilla de 57600 pixeles). Jitter identico a la corrida DLSS de E1.6 (run-20261221-040211, scene-jitter): 70 frames comunes, 0 diferencias, frame 120 incluido (-0.390625,0.191358). Limitacion: sesgo de LOD de texturas (DLSS lo baja) puede diferir en modo temporal; no verificado y relevante para `clip`/alpha-a-cobertura en E1.7b.
- ✅✅ Captura utilizable: run-20261221-065656, `RDC_CAPTURE frame=120 rdc_bytes=457773100 events=2187 draws=2087 reshade_loaded=0`; grupo `GBufferFill` con 95 draws; driver D3D11. El `.rdc` pesa ~437 MB (no se borra: evidencia).

- Double-check de E1.7a (Sonnet, 2026-12-21): R1, R2, R4–R6 y C1–C4 PASS; R3 (NGX falla *por* RenderDoc) solo como correlacion: en `065357` V2 conto `reshade_modules=1` sin nombrar el modulo, y el control sin RenderDoc se lanzo a mano (fuera de V2).
- ⚙️ **La captura TAA NO equivale al G-buffer en modo DLSS:** frente a `040211`, `lod` +2,0 en 268/281 puntos (falta el sesgo LOD negativo de DLSS), `normal` distinto en 281/281, `id` distinto en 7/281 y `depth` en 14/281. Solo coinciden jitter y tamano de render. Correccion antes de E1.7b: aplicar el sesgo LOD de DLSS en la captura y repetir la comparacion.
- Control `065612`: falla tras la espera de 10 s (11,7 s en total), exit 1, `frame_not_reached`.

## E1.7a-fix - La captura TAA reproduce el G-buffer de DLSS (2026-12-21)
- Mecanismo: DLSS usa `lodBias = log2(renderX / displayX) - 1` (DemoMain.cpp, formula de la guia de DLSS) y lo aplica como `mipBias` de los 4 samplers (`CreateRenderPasses`); en TAA vale 0. Con render 320x180 y display 640x360 el sesgo es **-2** (de ahi el +2,0 de la captura anterior). Nuevo `-diagnostic-lod-bias-like-dlss <displayWidth>` (TD `diagnostic_lod_bias_like_dlss`) calcula la misma formula en el camino TAA; V2 `-RenderDocCaptureOnly` lo pasa por defecto (`-RenderDocLodDisplayWidth 640`). Traza: `event=diagnostic_lod_bias like_dlss=1 status=ok render_width=320 display_width=640 bias=-2`.
- ✅✅ `RDC_GBUFFER_EQUIV` (run-20261221-071304 vs DLSS run-20261221-040211): 282 puntos `scene_implicit_point`, `id`/`depth`/`lod`/`name`/`normal` iguales en 282/282. Las diferencias previas de `id`, `depth` y `normal` eran consecuencia del LOD (normal map muestreado con otro mip, `clip`/alpha); no hay otra causa.
- NGX bajo RenderDoc: el DLSS arranca `nvngx_dlss.dll` pero, frente al control sin RenderDoc, no se cargan `nvcuda.dll`/`nvcuda64.dll` ni los modelos NGX (`rdc-modules.txt`): NGX falla antes de inicializar CUDA. El `reshade_modules=1` de `065357` no se reprodujo en 5 corridas (0 en todas); limitacion de evidencia.
- Control reproducible en V2 (`-RenderDocControlNoCapture`, DLSS 640x360 sin RenderDoc): `RDC_CONTROL ngx_evaluations>0 aa_fallback=0`.

- Double-check (Sonnet, 2026-12-21): R1, R2, C1, C2, C4 PASS (recalculo independiente: 282/282 en id/depth/lod/name/normal frente a `040211`); `diagnostic_lod_bias` anadido a known-events (071304 ahora RUN_OK).
  Precisiones: la lista de modulos del control con `nvcuda.dll` esta en `run-20261221-071411` (071324 solo informa `modules=94`); en la ejecucion DLSS bajo RenderDoc la lista no tiene `nvcuda.dll` y NGX cae a TAA, pero **la causa no esta establecida**; `reshade_modules=1` de `065357` sigue **sin explicar**. Los runs RenderDoc no tienen log del addon (sin ReShade), asi que la regla `logger_shutdown` no aplica a ellos.

## E1.7b - Oraculo RenderDoc de identidad de draw / primitiva en la pasada ORIGINAL del G-buffer (2026-12-21)

- Herramienta: `tools\renderdoc_identity_oracle.py` (`qrenderdoc --python`, RenderDoc 1.47, D3D11) + selector V3 `-RenderDocIdentityOracle -RenderDocIdentitySample <gbuffer-identity-sample.txt>` (captura + oraculo; falla si hay cualquier desacuerdo, `unresolved>0` o `compared<300`; `-RenderDocOracleMutation None|ShiftX|SwapHash` para los controles). Salidas por corrida: `identity-oracle.txt`, `identity-oracle-pixels.txt` (una linea por pixel), `identity-oracle-mismatches.txt`.
- Metodo: (1) grupo `GBufferFill` de la captura (95 draws); (2) para cada draw se reconstruye el **mismo** hash normalizado de E1.6 (FNV-1a64 plegado a 32 bits sobre materialID, hash del grupo = FNV de los SHA-256 hex del indice completo / POS completo / UV completo, indexStart, vertexStart, indexCount, SHA-256 de los 48 bytes de transformada en `byteOffset + instanceOffset*96`) a partir de lo que RenderDoc enlaza (IB, VB de `POS`/`UV`/`TRANSFORM0`, argumentos del draw, bloque constante `c_Material` del PS: `materialID` = ultimo int de 64 bytes); (3) para cada pixel de la muestra `PixelHistory` sobre el target slot 0 (RT0 `R8G8B8A8_SRGB` 320x180) y sobre la profundidad: ultimo evento de `GBufferFill` con `Passed()` = draw que escribio el valor final, y su `primitiveID` (= `SV_PrimitiveID`, relativo al draw); (4) comparacion con `draw_hash` / `primitive` / `material` del volcado del demo. `PixelHistory` solo informa eventos hasta el evento actual: se fija el ultimo draw de `GBufferFill` antes de consultar (sin eso solo aparece el primer draw).
- Mapeo de coordenadas: el `x,y` del volcado de E1.6 es columna/fila de la rejilla de render 320x180, origen arriba-izquierda, sin offset; `PixelHistory` usa x,y arriba-izquierda en todas las APIs y el RT0 de la captura mide 320x180 con viewport 0,0,320,180: mismos numeros, sin transformacion. Mismo fotograma: el volcado de identidad es del frame de traza 119 y la captura empieza en el frame de traza 119 (`renderdoc_capture_start frame=119`, fin en 120); sus 282 `scene_implicit_point` coinciden con el run DLSS (`RDC_GBUFFER_EQUIV` 282/282).
- Muestra (`run-20261221-074830`, vista directa): 70 del limite + 30 cambiados (los 89 cambiados son 30 de la vista directa + 59 de la inversa; la inversa no esta en la captura) + 200 aleatorios (semilla 20261221) = 300. `compared=300` (todos resueltos; no hay pixel sin draw ganador en la vista directa, asi que `unresolved=0` por ausencia de cielo/fondo, no porque el camino este ejercitado).
- ✅✅ `IDENTITY_ORACLE compared=300 draw_mismatches=0 prim_mismatches=0 unresolved=0` (run-20261221-081540; `material_mismatches=0`; la historia de profundidad coincide con la de color en 300/300). Tambien `RDC_JITTER_EQUAL` 70 frames, `RDC_GBUFFER_EQUIV` 282/282 contra la corrida de ciclo `074830`. La atribucion pixel -> draw / primitiva la hace RenderDoc sobre la pasada original reproducida, no la pasada EQUAL del demo: concuerdan en 300/300, incluidos 54 pixeles alfa-testeados (`alpha_flag=1`).
- ✅✅ Estabilidad del hash entre corridas: en 081540 / 081655 / 081804 la tabla de 95 draws es identica (hash, material, indexStart, vertexStart, indexCount) pero `firstInstance` y los eventos cambian de corrida en corrida (el culling del mapa de sombras cambia el orden de instancias): el hash normalizado no depende del orden y el oraculo lo reconstruye igual.
- ✅✅ Controles de mutacion (solo se perturba la entrada de la comparacion): `SwapHash` (intercambia el hash esperado de 2 filas) run-20261221-081655 FAIL `draw_mismatches=2 prim_mismatches=0`; `ShiftX` (consulta x+1) run-20261221-081804 FAIL `draw_mismatches=29 prim_mismatches=189`. Un intento previo (`081535`) fallo por comillas en los argumentos (sin casos, se conserva como evidencia).
- Limites de evidencia: solo 300 de 57600 pixeles y solo la vista directa; la captura es modo TAA con sesgo LOD -2 (NGX no arranca bajo RenderDoc), la muestra viene de otro proceso (DLSS); la definicion del hash esta replicada en Python (no es una definicion independiente: lo independiente es de donde salen los buffers/argumentos y quien atribuye el pixel); caminos `ambiguous`/`background`/`unresolved` no ejercitados con datos reales; la captura incluye ademas las pasadas diagnosticas del demo (`SceneJitterDiagnostic`, etc.), que no se usan. El offset de transformada replica `firstInstance*96` desde 0 suponiendo `byteOffset=0` del VB `TRANSFORM` (el python suma `byteOffset` y no lo asevera). La muestra toca 28 de los 95 draws (229 pares draw/primitiva). El hash esperado sale del propio volcado del demo. Double-check (Sonnet): R1–R3, C1–C4 PASS con estas precisiones.
- Regresion (`Invoke-StageRegression -SkipBuild`, `regression-20261221-081933.md`): ciclo `081933` y los 7 selectores (`082001`..`082117`) OK, suite `082126` `passed=18 failed=0`; `Compare-RunMetrics` frente a `074830`: `strict_diff=0` (12 diferencias informativas = hashes de orden de draws). El demo (C++) no cambio en E1.7b: no hubo build nuevo.
- Objetivo (a): primitiva/draw verificados para la muestra por una herramienta independiente de la pasada de identidad del demo; **no** se verifican los 57600 pixeles.

## E1.8a - Add-on: punto de enganche y punteros de la evaluacion NGX (2026-12-21) (criterio C1 parcial; A8 parcial)

- Codigo: `OptiScaler\AddonNgxObserver.{h,cpp}` (solo bajo `OPTISCALER_RESHADE_ADDON`), enganche Detours (el nucleo ya lo enlaza; sin MinHook) sobre `NVSDK_NGX_D3D11_EvaluateFeature` exportado por `_nvngx.dll`; opt-in con `OPTISCALER_ADDON_NGX_OBSERVE=1`; el original se llama siempre con los argumentos originales. Lee solo los cuatro punteros (Color, Output, Depth, MotionVectors) del bloque de parametros; **no** lee valores ni contenido (eso es E1.8b).
- ✅✅ Positivo `run-20261221-110935` (caso `ngx-observe`, selector `-AddonNgxObserveOnly`): `ADDON_NGX_OBSERVE demo_sampled=29 addon_total=2942 paired=29 pointers_equal=4/4 hook=_nvngx.dll!NVSDK_NGX_D3D11_EvaluateFeature`, `LOGGER_SHUTDOWN clean=1`, `PASS`. Anterior `run-20261221-090617` (26/26 de 2599, igual resultado). Enganche instalado una vez (`addon_ngx_hook status=installed`), `addon_ngx_observe_summary evaluates=N missing=0 hook_installed=1` con N igual al numero de lineas `addon_ngx_evaluate`.
- ✅✅ Control negativo `run-20261221-110908` (variable sin poner, `-AddonNgxObserveOnly -AddonNgxObserveOff`): 0 eventos `addon_ngx_evaluate`; el caso falla por esa razon (`add-on logged 0 addon_ngx_evaluate events`); `logger_shutdown` limpio.
- ✅✅ Mutaciones (`mutations.json`, base `ngxobs` = 110935, 7 entradas nuevas: punteros color (frame 1), mv (frame 2), output (frame 120) y depth (frame 2880), borrar evaluates, borrar linea de enganche, resumen incoherente): `MUTATION_SUITE killed=25/25 controls_pass=3/3 hung=0 elapsed_s=54.8` (ejecucion del 2026-12-21 ~11:40 en el double-check; replay sobre `run-20261221-110935`, sin carpeta de run propia).
- ✅✅ Casos sin la variable (suite completa `run-20261221-111331`, 18/18 PASS, y 7 selectores): el V3 exige 0 `addon_ngx_evaluate` y se cumple. Regresion `regression-20261221-111143.md`: 9 pasos OK; `Compare-RunMetrics -Golden` (cycle 111143 y suite 111331) `strict_diff=0`. Build del proxy (`/p:OptiScalerFrontend=Proxy`, Release x64) compila (exit 0); salida `x64\Release\a\OptiScaler.dll` (11:11:35; el proxy es el unico frontend con `TargetExt=.dll`).
- Esquema: 4 eventos nuevos en `events-schema.json`/`known-events.txt`; `Test-LogSchema` `SCHEMA_OK` en 110908, 110935 y 111331.
- Emparejamiento (hecho verificado, con limite): el demo registra solo los frames muestreados (29 de 2942 evaluaciones); el conteo igual se exige sobre esos frames (emparejados = contratos del demo = lecturas NGX). El `frame` del add-on es el ordinal de la evaluacion y se asume igual al frame del demo (DLSS desde el frame 1). ⚙️ Limite de evidencia: en este demo los cuatro punteros son constantes entre frames, por lo que la igualdad de punteros no prueba por si sola la alineacion del ordinal; la prueba del ordinal es indirecta (ordinales contiguos 1..N y N = evaluaciones totales). No hay total de evaluaciones del demo para igualar con `addon_total`.
- Abierto: valores de parametros y validacion de contenido (C2, C3) = E1.8b; A8 sigue parcial (punteros independientes; valores aun no).

## E1.8b - Add-on: valores de parametros y validacion de contenido (2026-12-21) (criterios C1 completo, C2 y C3 verificados en el caso `ngx-observe`; A8 cerrado para DX11 solo en el escenario 320x180 dentro de 640x360, 29 de 2891 evaluaciones muestreadas, un unico escenario)

- Codigo: `OptiScaler\AddonNgxObserver.cpp` (lector tolerante `ReadScalar`: cada clave se intenta por separado con los `Get()` de `NVSDK_NGX_Parameter` -uint, int, ull / float, double-; una clave ausente se lista por nombre en `missing=` y marca `status=partial`, nunca falla; un fallo de acceso se trata como ausente; idea tomada de GITC-Uplift, MIT, con comentario de atribucion; codigo original). Evento nuevo `addon_ngx_params` (mismo `frame` que `addon_ngx_evaluate`): render, bases de subrect (color, depth, mv, output), jitter, escala MV, reset, pre-exposicion, escala de exposicion, tamano y formato DXGI de color/salida/profundidad/MV (de los `D3D11_TEXTURE2D_DESC`). Siempre activo cuando el observador esta activo (`OPTISCALER_ADDON_NGX_OBSERVE=1`).
- Lectura propia **declarada** (modo de prueba, segunda variable `OPTISCALER_ADDON_NGX_READBACK=1`, exige el observador; apagada por defecto): en las evaluaciones 1..5 y cada 120, copia a texturas staging propias (CopyResource + Map READ + Unmap en el contexto inmediato que recibe el gancho; no enlaza nada ni cambia estado, solo anade una sincronizacion de GPU en esos frames) y emite `addon_mv_sanity` (mismos campos y clasificador que el `mv_sanity` del demo; R16G16_FLOAT) y `addon_depth_sanity` (R24G8/D24/D32F/D16; min, max, mean, nonfinite, fuera de [0,1]). Eventos auxiliares: `addon_readback_mode`, `addon_ngx_readback`, `addon_ngx_readback_summary`. Variable cableada en `Harness.Case.Env.ps1` y `Harness.Prelude.ps1` (V3).
- V3 (`Harness.Assert.NgxHud.ps1`, caso `ngx-observe`): en cada frame muestreado por el demo exige `addon_ngx_params` con render, jitter, escala MV (0 se trata como 1.0: verificado en el run real para pre-exposicion y escala de exposicion, contrato `0.000000` -> add-on `1.000000`; para la escala MV solo por analogia con `external/nvngx_dlss_sdk/nvsdk_ngx_helpers_vk.h:180`, porque `nvsdk_ngx_helpers_d3d.h` no esta en el repo y el contrato usa escala 1.0), reset, pre-exposicion y escala de exposicion **exactos** frente a `ngx_dx11_eval_contract` (ambos lados imprimen un float32 con `%.6f`: sin tolerancia), bases de subrect iguales y tamano/formato de color/salida/profundidad/MV iguales a `resource_contract` del demo; `addon_mv_sanity` igual campo a campo a `mv_sanity` del demo (regla de emparejamiento: mismo ordinal de evaluacion = `frame=` del demo; el add-on muestrea 1..5 y cada 120 y debe cubrir todos los frames del demo; conteo igual); `addon_depth_sanity` con formato/tamano/offset iguales al demo y estadisticos coherentes. Se mantienen todas las comprobaciones de E1.8a; con la variable sin poner, cualquier evento E1.8b es FAIL en los demas casos.
- ✅✅ Positivo `run-20261221-113042` (`-AddonNgxObserveOnly`, build del add-on nuevo): `ADDON_NGX_OBSERVE demo_sampled=29 addon_total=2891 paired=29 pointers_equal=4/4`, `ADDON_NGX_PARAMS frames=29 values_equal=203 resource_descs_equal=116 bases_equal=116 not_reported=none`, `ADDON_MV_SANITY demo_frames=29 addon_frames=29 equal=29 max_abs=5.394531`, `ADDON_DEPTH_SANITY frames=29 format_equals_demo_resource_contract=1 nonfinite=0 out_of_range=0 max_seen=1 demo_counterpart=none`, `LOGGER_SHUTDOWN clean=1`, `PASS`; `addon_ngx_readback_summary sampled_frames=29 params_partial=0`; `logger_shutdown dropped=0 file_write_failed=0 ... truncated=0`. Valores: render 320x180 dentro de texturas de 640x360 (color/salida fmt 10, profundidad fmt 44 = R24G8_TYPELESS, MV fmt 34 = R16G16_FLOAT), bases 0,0, escala MV 1,1, jitter y reset como el contrato.
- ✅✅ Control negativo `run-20261221-113251` (ambas variables sin poner): 0 eventos `addon_ngx_evaluate`/`addon_ngx_params`/`*_sanity`/`addon_readback*`; el caso falla por `add-on logged 0 addon_ngx_evaluate events`; `logger_shutdown` limpio (`NEEDS_FULL_READ` de Get-RunSummary = FAIL esperado; stdout y logs revisados).
- ✅✅ Mutaciones (`mutations.json`, base `ngxobs` ahora = `run-20261221-113042`, 16 entradas nuevas: jitter frame 120, escala MV, reset, tamano de render, tamano de salida, formato de profundidad, borrar un `addon_ngx_params`, estadistico y pixeles de `addon_mv_sanity` del add-on, estadistico de `mv_sanity` del demo, borrar todos/uno de `addon_mv_sanity`, borrar `addon_depth_sanity`, estadistico de profundidad, `status=error` de profundidad, borrar el resumen): `MUTATION_SUITE killed=41/41 controls_pass=3/3 hung=0 elapsed_s=65`. Cada una falla por su razon (p. ej. `frame 120: add-on jitter_x=0.123456 != demo contract -0.390625`).
- ✅✅ Esquema: 6 eventos nuevos (`addon_ngx_params`, `addon_mv_sanity`, `addon_depth_sanity`, `addon_readback_mode`, `addon_ngx_readback`, `addon_ngx_readback_summary`; 236 eventos en total); `Test-LogSchema` `SCHEMA_OK` en 113042, 113251, 113339 y 113527.
- ✅✅ Regresion `regression-20261221-113339.md` (-AutoSkipBuild): ciclo `113339`, 7 selectores (`113404`..`113518`) y suite `113527` 18/18, 9 pasos OK; `Compare-RunMetrics -Golden` ciclo `strict_diff=0` (12 info) y suite `strict_diff=0` (19 info: conteos de lineas de trace_end y hashes); Get-RunSummary sin escalado salvo el control negativo. Builds: add-on (build del harness en 113042) y proxy (`/p:OptiScalerFrontend=Proxy`, Release x64) compilan; no se toco `Source.def` ni se renombro ninguna DLL. `Test-RepoHygiene` `HYGIENE_OK`.
- C1 completo: el add-on observa por si mismo recursos (E1.8a), dimensiones, jitter, escala MV, reset y formatos (E1.8b). C2 verificado: valores y direcciones iguales al contrato del demo en los 29 frames muestreados. C3 verificado para MV (igual al demo) y profundidad (validacion de contenido propia).
- ⚙️ Limites de evidencia: (1) el demo no imprime estadisticos de profundidad, asi que `addon_depth_sanity` no tiene contraparte para igualar; solo se contrasta formato/tamano/offset con `resource_contract` y se comprueba coherencia interna (finito, [0,1], min<=max<=1, media entre ambos, pixeles = area de render) -> UNVERIFIABLE la igualdad estadistica con una fuente independiente; (2) mismo origen de datos: demo y add-on leen el mismo bloque `NVSDK_NGX_Parameter` y el mismo recurso, la igualdad prueba que el gancho lee bien, no que el contrato sea correcto frente a una tercera fuente; (3) solo 29 de 2891 evaluaciones (1..5 y cada 120) y un solo escenario (320x180 de 640x360, DLSS desde el frame 1, MV R16G16_FLOAT); el ordinal del add-on se asume igual al `frame` del demo (indirecto, como en E1.8a); (4) la lectura de profundidad solo soporta D24/D32F/D16 (otros formatos dan `status=error stage=unsupported_desc`, sin ejercitar); (5) la lectura declarada anade una sincronizacion de GPU en los frames muestreados.

## E1.9 - Add-on: HUD-less y mascara (2026-12-21) (criterio C4 verificado en el caso `hud-observe`; A13 decidido)

- Mecanismo (decision D6): el demo etiqueta la copia HUD-less y la mascara con `ID3D11Resource::SetPrivateData` (`TD_Hud.cpp`, GUID de proyecto `{6F0D4C1A-7B2E-4A53-9C8D-1E5F2A3B4C6D}`, carga de 8 bytes = version 1 + rol 1 hudless / 2 mascara; el mismo GUID esta declarado en `OptiScaler\AddonHudResources.h/.cpp`) y registra `event=hud_tag` una vez. `OPTISCALER_DEMO_HUD_NO_TAG=1` omite la etiqueta (control negativo). El add-on (`OptiScaler\AddonHudResources.{h,cpp}`, solo bajo `OPTISCALER_RESHADE_ADDON`, opt-in `OPTISCALER_ADDON_HUD_OBSERVE=1`, apagado por defecto) rastrea las texturas 2D que ya ve por los eventos `init_resource`/`destroy_resource` de ReShade y en los frames de presente 30/60/90/120 (los mismos del demo) lee la etiqueta con `GetPrivateData`; registra `event=addon_hud_resources frame=N hudless=0x.. mask=0x.. status=ok|missing`. Con ambas encontradas repite la comprobacion del demo en modo de prueba declarado (copias staging propias del back buffer, de la HUD-less y de la mascara; CopyResource + Map READ + Unmap en el contexto inmediato; sin enlazar nada ni cambiar estado) y emite `event=addon_hud_check ... hud_pixels opaque_pixels translucent_pixels mask_invalid changed_in_hud changed_pct`; mismas reglas que el demo (mascara 0 fuera, >=250 opaco, 120..136 translucido, cambiado = RGB distinto de la HUD-less). Eventos auxiliares: `addon_hud_observe`, `addon_hud_observe_summary`.
- V3: caso `hud-observe` (selector `-AddonHudObserveOnly`, control `-AddonHudNoTag`; no esta en la suite por defecto, igual que `ngx-observe`), `Assert-AddonHudObserve` en `Harness.Assert.Hud.ps1`: punteros del add-on == punteros del demo en cada muestra, mismos conteos de pixeles, `changed_in_hud` del add-on >= 99 % de `hud_pixels` y a menos del 1 % de `hud_pixels` del valor del demo; el resto de casos exige 0 eventos `addon_hud_*`.
- A13 (decision): la condicion de PASS en C++ del demo sigue siendo `changed_in_hud > 0` (`TD_Hud.cpp`); la verdad del umbral esta en V3: 99 % en `Assert-HudResources` (demo) y en `Assert-AddonHudObserve` (add-on, `$script:AddonHudMinChangedPercent`).
- ✅✅ Positivo `run-20261221-115141`: `ADDON_HUD_OBSERVE demo_samples=4 paired=4 pointers_equal=2/2 hud_pixels=16320 addon_changed_min_pct=100 max_changed_delta_vs_demo=0 threshold_pct=99 demo_tag=tagged status=pass`, `PASS hud-observe`, `LOGGER_SHUTDOWN clean=1`; punteros hudless `0x292811AE120` y mascara `0x292811AAA20` iguales en demo y add-on en los 4 frames; `addon_hud_observe_summary samples=4 ok=4 missing=0 errors=0`.
- ✅✅ Control negativo `run-20261221-115206` (`-AddonHudNoTag`): `hud_tag status=skipped`, `addon_hud_resources ... hudless=0x0 mask=0x0 status=missing` en los 4 frames; el caso falla (`addon_hud_resources status=missing on frame 30 ... demo hud_tag status=skipped`); `logger_shutdown` limpio.
- Evidencia de desarrollo conservada: `run-20261221-115059` FAIL (el add-on exigia el mismo `DXGI_FORMAT`; el back buffer es R8G8B8A8_UNORM (28) y la copia del demo R8G8B8A8_UNORM_SRGB (29); se corrigio a misma familia de canales). Los `NEEDS_FULL_READ` de 115059 y 115206 son esos FAIL esperados (stdout y logs leidos).
- ✅✅ Mutaciones: baseline `hudobs` = 115141, 13 entradas nuevas (puntero hudless/mascara del add-on, puntero del demo, status=missing, borrar una/todas las `addon_hud_resources`, borrar un `addon_hud_check`, `changed_in_hud` por debajo del 99 %, `hud_pixels` alterado, `status=error`, borrar observe/summary, summary incoherente): `MUTATION_SUITE killed=54/54 controls_pass=4/4 hung=0 elapsed_s=71.6`. El texto completo de las tres entradas cuyo `first_failure` sale truncado se verifico con `-ReplayDir` en copia: `frame 30: add-on mask pixels hud=16321 ... != demo hud=16320`, `addon_hud_check failed or malformed` (status=error), `expected exactly one addon_hud_observe_summary with missing=0 errors=0, saw 0`.
- ✅✅ Esquema: 5 eventos nuevos (`hud_tag`, `addon_hud_observe`, `addon_hud_resources`, `addon_hud_check`, `addon_hud_observe_summary`; 241 en total); `Test-LogSchema` `SCHEMA_OK` en 115141, 115206, 115509, 115640 y 115657.
- ✅✅ Regresion `regression-20261221-115509.md`: ciclo `115509`, 7 selectores (`115535`..`115649`) y suite `115657` 18/18 PASS, 9 pasos OK sin escalado; `Compare-RunMetrics -Golden` ciclo `strict_diff=0` (11 info) y suite `strict_diff=0` (20 info: conteos de lineas de trace_end y hashes); sin eventos `addon_hud_*` en los demas casos (asercion V3). `logger_shutdown` limpio en todos los logs de las corridas. Builds: demo (C++) y add-on por el harness, proxy (`/p:OptiScalerFrontend=Proxy`, Release x64, sobre `OptiScaler.sln`) compila sin errores; no se toco `Source.def` ni se renombro ninguna DLL. `Test-RepoHygiene` `HYGIENE_OK`.
- C4 verificado: el add-on recibe HUD-less y mascara del demo y repite `changed_in_hud` (100 % en 4 frames, solo en el escenario sintetico del demo).
- ⚙️ Limites de evidencia: (1) un solo escenario (HUD sintetico 640x360, 16320 pixeles, 4 muestras); (2) el add-on lee el back buffer en el evento `present`, despues de que ImGui dibuje, mientras que el demo lo lee justo tras dibujar el HUD: aqui coinciden exactamente (16320/16320), pero una superposicion de ImGui normalmente solo aumentaria los pixeles cambiados (no esta probado); la comprobacion `outside_mismatch` y la de color esperado solo existen en el demo; (3) el mapeo frame del demo = contador de presentes del add-on se asume (los 4 frames coinciden; indirecto); (4) mismo origen de datos: ambos leen las mismas texturas, la igualdad prueba que la etiqueta y la lectura funcionan, no que la HUD de un juego real se pueda localizar asi (Etapa 2: un juego no etiqueta sus texturas); (5) la lectura declarada anade sincronizacion de GPU en los 4 frames; (6) el rastreo guarda todas las texturas 2D vistas mientras el opt-in esta activo (coste de memoria solo en modo de prueba); (7) solo formatos 8 bits RGBA/BGRA; (8) `OnPresent` copia los handles de HUD-less/mascara fuera del lock y la lectura (`QueryInterface`/`CopyResource`/`Map`) corre sin lock: si otro hilo destruyera la textura entre medias seria un uso tras liberar; no alcanzable en el demo (un solo hilo), pendiente de endurecer (lock o AddRef durante la lectura) antes de usarlo con juegos; (9) si dos texturas vivas llevan la misma etiqueta de rol (p. ej. una vieja tras un resize), el orden de iteracion decide cual se usa.

## Herramientas `stage-harness` (2026-12-21) ✅✅

- Skill del proyecto `.claude\skills\stage-harness\`: `Get-RunSummary.ps1` (lee todos los logs completos; `NEEDS_FULL_READ` ante FAIL,
  apagado sucio, sin `trace_end`, `status=error`, cuelgue o eventos desconocidos frente a `references\known-events.txt`, 220 nombres),
  `Invoke-StageRegression.ps1` (ciclo + 7 selectores + inversa opcional + suite), `Invoke-ReplayMutation.ps1`, `Test-RepoHygiene.ps1`,
  `Compare-RunMetrics.ps1` (MV_SANITY `max_abs` estricto con tolerancia 1e-4), plantillas de brief y politica de lectura (modo A/B por Etapa).
  `unified-dx11-harness.ps1`: aviso `BUILD_REUSE_WARNING`. Hooks del proyecto: `pre-guard.ps1` y `post-hygiene.ps1` (requieren `/hooks` o reinicio).
- Double-check (Sonnet): R1–R9, C1–C6 PASS; correcciones aplicadas (ruta de trabajo por defecto `%TEMP%\stage-harness`, tolerancia MV).
- Etapa 1 en modo (A): lectura completa en E1.1, E1.7b (posicion 8 de 17) y E1.13. En E1.7b fue lectura mecanica de todas las lineas (`Get-RunSummary` + tabla de formas por linea) + lectura manual de los archivos del oraculo y logs pequenos; un log de trazas (~270k tokens) no cabe en una lectura manual literal. Calibracion: `Get-RunSummary` sin falsos negativos; no analiza los archivos del oraculo.

## Recursos y parametros DLSS (punto del frame: justo antes de `NGX_D3D11_EVALUATE_DLSS_EXT`, `NGXWrapper.cpp`)

Nuevo evento `event=ngx_dx11_eval_contract` (`TemporalDiagnostics.cpp: log_dlss_eval_contract`), una linea por evaluate
muestreado. V2 exige una por cada `ngx_dx11_evaluate_inputs` del mismo frame, con render/jitter/motion_scale/reset identicos,
proyeccion perspectiva finita y aspecto `m11/m00` igual al viewport (control negativo: aspecto invertido rechazado).
Controles offline: contrato ausente, jitter alterado y `status=error` son rechazados.

| Recurso / parametro | Estado en el demo | Evidencia | Requisito Etapa 2 (juego real) |
|---|---|---|---|
| Color, depth, motion vectors, output, exposure | ✅✅ presentes (ya verificados antes) | `ngx_dx11_evaluate_inputs`, `resource_contract` | Identificar los mismos 5 recursos por hooks NGX o heuristica de bindings |
| Jitter, MV scale, reset, subrects | ✅✅ cruzados contra `evaluate_inputs` | `DLSS_EVAL_CONTRACT cross_checked=1` | Leer del juego; si no hay DLSS nativo, deducir de la proyeccion |
| Pre-exposure (`InPreExposure`) | ✅✅ `0.0`; el helper del SDK envia 1.0 cuando es 0 (`nvsdk_ngx_helpers_d3d.h`) | `pre_exposure=0.000000` | Juegos con pre-exposicion: leerla o asumir 1.0 explicitamente |
| Exposure scale | ✅✅ `0.0` (no usado) | `exposure_scale=0.000000` | Idem |
| Mascara reactiva (`pInBiasCurrentColorMask`) | ✅✅ nula (el demo no la crea) | `reactive_mask=0…` | El demo NO ofrece referencia; Etapa 2 necesita generarla o capturarla |
| Mascara de transparencia (`pInTransparencyMask`) | ✅✅ nula; el SDK la marca "Unused/Reserved" | `transparency_mask=0…` | No requerida por DLSS SR actual |
| Particle / animated-texture / MV3D / depth hi-res / position VS / hit distance / MV reflections | ✅✅ nulas | campos del contrato | Opcionales de investigacion; no bloquean |
| Frame time delta (`InFrameTimeDeltaInMsec`) | ✅✅ DLSS recibe `0.0` (el demo no lo rellena; el helper del SDK siempre lo envia) | `frame_time_delta_ms=0.000000` | El tiempo real existe en `event=frame_timing` (`frame_start_interval_ns`) |
| FOV / planos | ✅✅ FOV vertical 59.4898°, horizontal 90.9023°, aspecto 1.777778; z de ndc 0 = 0.1, ndc 1 = 199.97 (Z no invertido) | `fov_y_x_deg`, `planes_ndc0_ndc1` | Derivable de la matriz de proyeccion del juego; reversed-Z/infinite dan `inf` |
| ID de frame / corte de camara | ✅✅ `frame=` en cada linea; `diagnostic_cut`/`reset` en `event=frame` (verificado en history) | trazas | Etapa 2 debe detectar cortes si el juego no envia reset |
| Tonemapper / indicator invert | ✅✅ 0 / 0,0 | contrato | Informativo |
| Lectura tolerante de parametros NGX (inspirado en GITC) | ✅✅ tras `NGX_D3D11_EVALUATE_DLSS_EXT`, se releen del mismo `NVSDK_NGX_Parameter` jitter, MV scale, reset, pre-exposure, exposure scale, subrect y punteros color/MV/depth/output con fallback de tipos; modela que el helper guarda 1.0 cuando el valor es 0 | `event=ngx_param_readback mismatches=0 missing_key_control=not_found` (clave nunca escrita no se encuentra) | Base del hook de Etapa 2: leer los parametros del juego con el mismo lector |
| Saneado de motion vectors (inspirado en GITC `motion_cs`) | ✅✅ readback completo del MV R16G16_FLOAT: nonfinite=0, fuera de ±2 lienzos=0, max_abs≈0.002 px en scene-jitter; autotest con NaN/±Inf/65504 detecta exacto | `event=mv_sanity`, `event=mv_sanity_selftest` | Control de calidad de MV del juego antes de pasarlos al upscaler |
| Bug encontrado y corregido: MV basura en frame 1 | ✅✅ **Causa corregida en E1.3** (matriz previa inicializada; ver seccion E1.3). Historico: sin vista previa valida el demo no rellenaba MV (hasta 28.800 px a 65504, en ~2 de 7 runs, segun el worker); ahora se limpian a 0 en ese frame (DLSS hace reset ahi). ⚙️ Es una mitigacion: oculta el origen (matriz previa no inicializada en el pase G-buffer) y `log_gbuffer` muestrea MV antes del clear | `mv_sanity` estable en 4/4 runs; frame 1 `max_abs=0` | Etapa 2: tratar MV del primer frame / tras corte como no fiables |
| Delta de jitter (inspirado en GITC `MotionJitterTracker`) | ✅✅ delta_norm = (jitter − anterior)/render, `valid=0` en first / size_change / reset; V2 lo recalcula y cruza `prev_jitter` con el contrato del frame anterior | `event=jitter_delta`, `JITTER_DELTA reasons=first:1,ok:11,size_change:2` (ResizeDlss) | Necesario para compensar MV con jitter en Etapa 2 |
| HUD-less / UI | ✅✅ con `-diagnostic-hud` (caso V2 `-HudOnly`): HUD sintetico (rect opaco 200,40,40 + rect 50% alfa 40,120,220) dibujado en el backbuffer tras el blit final y antes de ImGui; recurso 1 = copia HUD-less del backbuffer (mismo formato, SRGBA8) tomada justo antes del HUD; recurso 2 = mascara de opacidad RGBA8 (0 fuera, 1.0 opaco, 0.5 translucido) | `event=hud_resources` en frames 30/60/90/120: outside_mismatch=0, opaque/translucent_mismatch=0, control negativo changed_in_hud>0 | Etapa 2: el addon debe recibir HUD-less + mascara (hoy solo existen dentro del demo; no se pasan a OptiScaler.addon64) |

## Referencia externa revisada: GITC-Uplift (solo extraccion de recursos)

Leido via `raw.githubusercontent.com` (main, 2026-12-19): `fx/Uplift.fx`, `shaders/motion_cs.hlsl`,
`src/ngx_hooks/dlss_capture.cpp`, `src/ngx_hooks/ngx_parameters.cpp`.

- Juegos con DLSS: engancha el evaluate NGX y LEE los parametros del juego (`Color`, `Output`, `MotionVectors`, `Depth`,
  `ExposureTexture`, `Jitter_Offset_X/Y`, `MV_Scale_X/Y`, `DLSS_Pre_Exposure`, `DLSS_Exposure_Scale`, `Reset`, subrects);
  valores escalares no definidos o 0 se tratan como 1.0. Lectura tolerante de tipos (uint/int/u64, float/double, recurso/void*).
- Juegos sin DLSS: motion vectors de iMMERSE Launchpad (`Deferred::get_motion`, offset UV actual→anterior, ×resolucion) o
  de Lumenite Kernel (flujo 1/8 de resolucion RG16F + confianza R16F, upsample bilateral 3x3). No usa NVIDIA Optical Flow en lo leido.
- Saneado de MV (`motion_cs.hlsl`): no finitos → 0, clamp a ±2 lienzos, `flip_y`, compensacion de jitter (actual − anterior, NGX guide 3.6/3.7).
- iMMERSE Launchpad (`martymcmodding/iMMERSE`, main, leido 2026-12-19; notas completas del worker en scratchpad `immerse/IMMERSE_LAUNCHPAD_NOTES.md`):
  - MV: optical flow propio por piramide de 8 niveles de luma (R16F), block matching por descenso de gradiente con SAD y filtro guiado por profundidad/confianza; salida `Deferred::MotionVectorsTex` RG16F a resolucion de BACKBUFFER, delta UV (`mmx_deferred.fxh:80`, `MartysMods_LAUNCHPAD.fx:1429`). Confianza interna, no exportada. No compensa jitter de camara.
  - Normales: desde depth (8 vecinos, producto vectorial), octaedricas RG16; `SmoothNormals2` y `CopyNormals` son *passes* de la technique (`LAUNCHPAD.fx:1478-1479`), no archivos.
  - Depth: `DepthInputTex : DEPTH` + macros `RESHADE_DEPTH_*`; FOV fijo `_MARTYSMODS_GLOBAL_FOV`=60 (`mmx_camera.fxh:23-24`), no lee la proyeccion real.
  - ReShade: el README pide 5.x+; no se encontraron inicializadores struct/vector/matriz (no hay evidencia de que requiera 6.9).
  - Licencia propietaria ("All rights reserved", sin redistribucion): solo referencia conceptual; NO copiar codigo.
  - Aplicable (inferencia): validacion cruzada de MV del motor en Etapa 1 (warp de t-1 con MV del motor y error de luma; normales desde depth para validar linearizacion); fallback de MV en Etapa 2 solo con implementacion propia.

Aplicable a nuestra sonda: (1) lectura tolerante de parametros NGX para el hook de Etapa 2; (2) saneado de MV como
control adicional; (3) rastreo de delta de jitter para MV con jitter. **Implementadas las tres (iteracion 4)** con codigo
propio; atribucion MIT en `NgxParamReader.h`, README y `LICENSE.txt` del demo. Fuera de alcance Etapa 1: wrapper/helper/IPC.

## Abiertos (no cerrados por esta entrega)

- ⚙️ (a) Identidad de primitiva/draw del pase G-buffer original: fuente 1 hecha en E1.6 (ver seccion); falta el oraculo RenderDoc (E1.7b; E1.7a ya dejo la captura).
- ✅✅ (b) Empates D24 y limite de 8 capas **clasificados** (iteracion 4, runs `run-20261219-152254` y `152329`, conteos identicos):
  - Nuevas pasadas `main_tie` / `main_deeper` (sin depth test, blend aditivo, RGBA32F) en `material_front_alpha_ps.hlsl`.
  - Empates: por capa, fragmentos con D24 identico al capturado en la capa anterior, clasificados por identidad (material + draw ID + primitiva).
    Sponza (320x180): 9238 empates en 8 capas, **todos `same_primitive`** (el propio fragmento capturado re-rasterizando; invariante
    `same_primitive == prev_covered` en las 8 capas) y **0 `distinct_primitive`**: el descarte estricto no oculta superficies coplanares en esta escena.
    Control: anulando las texturas de identidad previas, 2820/2820 pasan a `distinct`. ⚙️ Solo prueba el termino de **material**
    (id >= 1 vs 0); los terminos de draw ID y primitiva no estan ejercitados por ningun control (hallazgo del double-check).
  - Limite: pasada extra tras la capa 8 → **70 pixeles con fragmentos mas profundos** (132 fragmentos; 46 pixeles con opacidad >= 0.5).
    Ya no es un descarte silencioso: se cuenta y se registran coordenadas (`event=scene_alpha_limit_pixel`, primeras 64).
  - ⚙️ PROJECT_HANDOFF citaba 27 pixeles con capas no observadas (ciclo anterior, captura que no termino); hoy se miden 70 con la
    definicion "cualquier fragmento estrictamente mas profundo". Diferencia de definicion/vista sin investigar.
  - ⚙️ El camino `distinct_primitive` solo se ejercita con el control de mutacion (no hay empates reales en Sponza). Pendiente: controles que anulen
    SOLO draw o SOLO primitiva, o una escena sintetica con dos quads coplanares; y validar que el orden de draws coincide entre pasadas (hoy solo el conteo).
  - Borde teorico: un fragmento a D24 = 16777215 (un cuanto del far) no se captura en la capa 0 (clear 1.0 + LESS); no alcanzable con near/far 0.1/200.
- ⚙️ Hallazgos menores del double-check (iteracion 4), sin impacto en los PASS actuales: `ngx_param_readback` verifica 11 claves (no sharpness,
  frame delta, subrects, mascaras); el lector uint vería un `reset=-1` como 0xFFFFFFFF (latente); `jitter_delta` usa "evaluate anterior", no
  "frame anterior", y V2 no comprueba que `reason=reset/size_change/first` correspondan a su causa; estado estatico de cobertura no se reinicia.
- ⚙️→limite conocido (D10, 2026-12-21): anisotropia fraccional (`status=issue` en `-SceneSamplingOnly`) es comportamiento del driver NVIDIA (`PS_TEXFILTER_ANISO_OPTS2`; con el ajuste en 1 los desajustes 47/36 pasan a 0). Aceptado como limite fuera de nuestro control en juegos reales; en pruebas se puede alternar el ajuste para sacar datos.
- Limites conocidos del harness: el contrato se indexa por `frame=` (dos evaluates en el mismo frame fallarian como duplicado);
  `-SkipDemoBuild` usa el exe de `build\` sin comprobar su antiguedad (el log imprime su SHA-256).
- `-FastExit`: `TemporalInputs_*.log` se abre con `_wfopen_s(..., L"wx")` (sin lectores concurrentes); el cierre rapido usa
  el contador de presents del log del addon y se re-verifica contra la traza completa (`FAST_EXIT_VERIFY`).

## E1.12 - Refactor "divide y venceras" + harness V3 (2026-12-21)

- Archivados (SHA256 en `DEMO\archive\ARCHIVE_HASHES.txt`, protegidos por `pre-guard.ps1` y `Test-RepoHygiene`): V2 `f99a0b9f…71de4`, `TemporalDiagnostics-pre-E1.12.cpp` `9cbe9cf2…db881`, `.h` `8c9749f0…cce99`.
- Harness activo: `DEMO\dx11-diagnostic-harness-V3.ps1` (entrada de 220 lineas) + 20 partes dot-sourced en `DEMO\harness\`. Extraccion mecanica **salvo** `$PSScriptRoot`→`$DemoRoot` y el traspaso del codigo de salida de RenderDoc (`exit` dentro de un archivo dot-sourced solo termina ese archivo).
- `TemporalDiagnostics.cpp` dividido parcialmente: `TD_Internal.h` (Logger unico, inline), `TD_Hud.cpp`, `TD_RenderDoc.cpp`; el .cpp baja de 7075 a 6521 lineas; `TemporalDiagnostics.h` sin cambios. ⚙️ Pendiente: scene-sampling, alpha/identidad, taa-history/influence, output, combined, NGX/mv_sanity.
- Antes/despues ✅✅: ciclo `071428` vs `074830` strict_diff=0 (197 iguales); suite `075055` 18/18, con 4 diferencias ±1 en el conteo de cuadros TAA muestreados, que tambien aparecen entre dos suites previas al refactor (`065906` vs `071620`: 5) → ahora informativo (`^PASS\[case=…\]\.taa$`); RenderDoc `075741` RDC_GBUFFER_EQUIV 282/282; replay de V3 sobre copia de `071428` = misma salida (salvo `IDENTITY_SAMPLE file=none(replay)`).
- Run `073929` es **hibrido**: captura RenderDoc + suite completa de 18 casos en la misma ejecucion, por el `exit` previo al arreglo. Se conserva; no es evidencia de ninguna de las dos cosas por separado.
- Double-check (Sonnet): R1–R3, R5, C1–C4 PASS; R4 (referencia activa a V2 en `ARCHITECTURE_PLAN.md:13`) corregido. La equivalencia V2-vs-V3 en `040211` y `071602` la afirmo el worker; el checker solo reprodujo `071428`.

## E1.10 - Inicializacion minima del nucleo en modo add-on (2026-12-21) (criterio K1; decision D5)

- Inventario escrito (solo lectura de codigo): `STAGE1_E1.10_CORE_INIT_INVENTORY.md`. Hallazgos: el DllMain del proxy no se compila en el add-on; `CheckWorkingMode`, `PrepareLogger`, `NVSDK_NGX_D3D11_Init_Ext` e `IFeature_Dx11::Init` se analizaron con file:linea. Config + State + logger del nucleo **no instalan hooks ni reenvios** (los hooks viven en `CheckWorkingMode`/`*Hooks::Hook`/`HookToDevice`); regla de parada NO aplicada. Bug latente corregido por la init solo con el opt-in activo (por defecto sigue presente): `dllModule` es `nullptr` en el add-on, asi que `Util::DllPath()` apuntaria al exe del host.
- **Decision D5**: la ruta recomendada (llamadas en proceso a `NVSDK_NGX_D3D11_*` del propio modulo) es **viable con condiciones** (init por `NVNGXDx11InputInit`/`_skipInit`, `DLSSEnabled=false`, `Dx11Upscaler=FSR22`, `OverlayMenu=true`, `*Proxy::Init` solo resolucion de punteros); `FeatureProvider_Dx11::GetFeature` directo queda como reserva para E1.11a. ⚙️ Solo leido, no ejecutado (E1.11a lo decide).
- Implementacion: `OptiScaler\AddonCoreInit.{h,cpp}` (opt-in `OPTISCALER_ADDON_CORE_INIT=1`, off por defecto; solo frontend add-on). Fija `dllModule`, crea State/Config y arranca spdlog (`OptiScaler-Core_<pid>.log` junto al `.addon64`; V3 lo copia a results). Emite `event=core_init config=1 state=1 hooks_installed=0 ...` y `event=core_shutdown`; limpieza en `AddonUninit`.
- "Sin hooks" **medido**: hash de 32 bytes del prologo de 29 APIs que el proxy hookearia (kernel32/kernelbase/ntdll/dxgi/d3d11) y de las 473 entradas de la IAT del modulo, antes/despues (y de nuevo al cierre); `hooks_installed` = entradas distintas.
- V3: selector `-AddonCoreInitOnly` (caso `core-init`, `-aamode temporal`), control negativo `-AddonCoreInitOff`; el resto de casos no deben mostrar `core_init`.
- Evidencia: ✅✅ positivo `run-20261221-121420` (`ADDON_CORE_INIT ... probes=29 iat_entries=473 changed_prologues=0 changed_iat=0`, core log 126 bytes, `logger_shutdown` limpio). ✅✅ control negativo `run-20261221-121737` FAIL (`expected exactly one core_init line, saw 0`). ✅✅ regresion por defecto `regression-20261221-121801.md`: 9/9 pasos OK, suite `run-20261221-121950` 18/18; `Compare-RunMetrics -Golden` ciclo (`121801`) strict_diff=0, suite (`121950`) strict_diff=0 (golden sin refrescar). ✅✅ MUTATION_SUITE killed=62/62 controls_pass=5/5 hung=0 (8 mutaciones nuevas + control `coreinit`). Build del proxy (`/p:OptiScalerFrontend=Proxy`, Release x64, sln) compila.
- ⚙️ Limites: (1) la medicion no detecta hooks de vtable/COM ni de APIs fuera de la lista de 29; un hook de otro modulo (p. ej. ReShade) entre las dos instantaneas daria un falso positivo (no observado). (2) Las lineas de log de `Config::Config()` (`Trying to load ini...`) salen antes de `PrepareLogger` al logger por defecto de spdlog y no estan en el core log. (3) No se ejecuta `IdentifyGpu`, `CreateFeature` ni `*Proxy::Init`: la viabilidad de D5 en ejecucion es de E1.11a. (4) `core-init` usa un caso temporal (sin DLSS); no prueba coexistencia con el observador NGX (E1.8a, que si instala un Detours) activado a la vez.
