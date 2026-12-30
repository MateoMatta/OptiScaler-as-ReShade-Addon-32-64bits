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
  (siguen en `bin`) y DLL > 1 MB por enlace duro. Desde el 2026-12-25 los enlaces (tambien el add-on) salen de `harness-runs\_store`,
  con copia maestra nueva al llegar a los 1024 enlaces de NTFS; los logs del run se enlazan y comprimen al final (`optimize_runs.py`).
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
- ⚙️ Limites de evidencia: (1) un solo escenario (HUD sintetico 640x360, 16320 pixeles, 4 muestras); (2) el add-on lee el back buffer en el evento `present`, despues de que ImGui dibuje, mientras que el demo lo lee justo tras dibujar el HUD: aqui coinciden exactamente (16320/16320), pero una superposicion de ImGui normalmente solo aumentaria los pixeles cambiados (no esta probado); la comprobacion `outside_mismatch` y la de color esperado solo existen en el demo; (3) el mapeo frame del demo = contador de presentes del add-on se asume (los 4 frames coinciden; indirecto); (4) mismo origen de datos: ambos leen las mismas texturas, la igualdad prueba que la etiqueta y la lectura funcionan, no que la HUD de un juego real se pueda localizar asi (Etapa 2: un juego no etiqueta sus texturas); (5) la lectura declarada anade sincronizacion de GPU en los 4 frames; (6) el rastreo guarda todas las texturas 2D vistas mientras el opt-in esta activo (coste de memoria solo en modo de prueba); (7) solo formatos 8 bits RGBA/BGRA; (8) REDUCIDO en E1.11c (no cerrado): `OnPresent` toma una referencia (`AddRef`) de cada textura etiquetada bajo el lock y la conserva hasta terminar las lecturas (`QueryInterface`/`CopyResource`/`Map`); queda la ventana de una destruccion ya en curso en otro hilo, no alcanzable en el demo (un solo hilo). (9) si dos texturas vivas llevan la misma etiqueta de rol (p. ej. una vieja tras un resize), el orden de iteracion decide cual se usa.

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

Revisado en E1.13 (Sonnet 5.6, 2026-12-22). Las lineas originales se conservan; la marca "E1.13:" dice que paso despues. **Siguen abiertos de verdad:** anisotropia fraccional (limite conocido D10), division parcial de `TemporalDiagnostics.cpp` (E1.12), los hallazgos menores de iteracion 4 sobre `ngx_param_readback`/`reset=-1`/`jitter_delta`, el contrato indexado por `frame=`, la antiguedad del exe con `-SkipDemoBuild`, solo el techo opaco del limite y los 27 frente a 70 no explicados (E1.5), la causa de los saltos de hilos del driver y del aviso de refcount de ReShade, y los limites de cada sub-etapa.

- ⚙️ (a) Identidad de primitiva/draw del pase G-buffer original: fuente 1 hecha en E1.6 (ver seccion); falta el oraculo RenderDoc (E1.7b; E1.7a ya dejo la captura). **E1.13:** cerrado para la muestra por E1.7b (`run-20261221-081540`, 300 pixeles); sigue abierto para el resto. **2026-12-22:** cerrado; draw comprobado en los 57 600 píxeles de las dos vistas, triángulo por muestra (ver "D6 ampliado con RenderDoc").
- ✅✅ (b) Empates D24 y limite de 8 capas **clasificados** (iteracion 4, runs `run-20261219-152254` y `152329`, conteos identicos):
  - Nuevas pasadas `main_tie` / `main_deeper` (sin depth test, blend aditivo, RGBA32F) en `material_front_alpha_ps.hlsl`.
  - Empates: por capa, fragmentos con D24 identico al capturado en la capa anterior, clasificados por identidad (material + draw ID + primitiva).
    Sponza (320x180): 9238 empates en 8 capas, **todos `same_primitive`** (el propio fragmento capturado re-rasterizando; invariante
    `same_primitive == prev_covered` en las 8 capas) y **0 `distinct_primitive`**: el descarte estricto no oculta superficies coplanares en esta escena.
    Control: anulando las texturas de identidad previas, 2820/2820 pasan a `distinct`. ⚙️ Solo prueba el termino de **material**
    (id >= 1 vs 0); los terminos de draw ID y primitiva no estan ejercitados por ningun control (hallazgo del double-check).
  - Limite: pasada extra tras la capa 8 → **70 pixeles con fragmentos mas profundos** (132 fragmentos; 46 pixeles con opacidad >= 0.5).
    Ya no es un descarte silencioso: se cuenta y se registran coordenadas (`event=scene_alpha_limit_pixel`, primeras 64).
  - ⚙️ PROJECT_HANDOFF citaba 27 pixeles con capas no observadas (ciclo anterior, captura que no termino); hoy se miden 70 con la **E1.13:** investigado en E1.5: el limite explica como mucho 4 de los 27; sigue sin explicar.
    definicion "cualquier fragmento estrictamente mas profundo". Diferencia de definicion/vista sin investigar.
  - ⚙️ El camino `distinct_primitive` solo se ejercita con el control de mutacion (no hay empates reales en Sponza). Pendiente: controles que anulen **E1.13:** cerrado por E1.4 (32 controles material/draw/primitiva); el orden de draws cambia entre corridas sin cambiar los conteos.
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

## E1.11a - Conexion: crear y liberar la feature FSR 2.2 nativa DX11 (2026-12-21) (criterio K2 parcial; decision D4 y D5)

- **Ruta usada: la RECOMENDADA de D5** (llamadas en proceso a las entradas `NVSDK_NGX_D3D11_*` del propio modulo); la ruta de reserva (`FeatureProvider_Dx11::GetFeature` directo) NO hizo falta. Por que: en ejecucion la ruta recomendada no requirio hooks ni refactor: `NVNGXDx11InputInit` (Init bajo `_skipInit`, sin `nvngx.dll` ni `UpdateInitPaths`) + `AllocateParameters` + `CreateFeature` (super sampling) + `ReleaseFeature` + `DestroyParameters` + `Shutdown`, con overrides volatiles `DLSSEnabled=false`, `Dx11Upscaler=FSR22`, `OverlayMenu=true` (sin menu ImGui) y `KernelBaseProxy/NtdllProxy/Kernel32Proxy/DxgiProxy::Init` (solo resuelven punteros). Esto confirma en ejecucion la lectura de codigo de `STAGE1_E1.10_CORE_INIT_INVENTORY.md` seccion 7 (limite 3 de ese inventario resuelto de forma indirecta: ninguna linea de log prueba que `IdentifyGpu` corriera, solo que `CreateFeature` tuvo exito, ⚙️; `FSR2FeatureDx11::InitFSR2` crea sus recursos con el dispositivo envuelto de ReShade).
- Implementacion: `OptiScaler\AddonUpscaler.{h,cpp}` (opt-in `OPTISCALER_ADDON_UPSCALE_CREATE=1`, exige la init del nucleo `OPTISCALER_ADDON_CORE_INIT=1`; off por defecto; solo frontend add-on). Se ejecuta en el callback `present` de ReShade sobre el dispositivo y el contexto inmediato del demo, un ciclo crear/liberar por present tras 30 presents de calentamiento (cada `ReleaseFeature` duerme 500 ms dentro del nucleo: 100 ciclos ~ 51 s). Tamanos de C1 (320x180 -> 640x360, `size_source=c1_constant`, constantes: el observador NGX no se activa a la vez para no anadir un Detours). Sin evaluacion. Extras en `AddonCoreInit`: `IsActive()` y `HooksChangedSinceBaseline()` (la medicion de hooks de E1.10 se repite con el mismo snapshot previo a la init del nucleo).
- Exito de un ciclo (no solo el codigo de retorno: `CreateFeature` devuelve `Success` aunque el backend falle y caiga a un cambio de backend): objeto `State::currentFeature` existente, `IsInited()`, `GetUpscalerType()==FSR22` y tamanos de render/display exactamente los pedidos.
- V3: selector `-AddonUpscaleCreateOnly` (caso `upscale-create`, `-aamode temporal`, requiere `-SecondsPerCase 120`), control negativo `-AddonUpscaleCreateOff` (variable sin definir). Lineas: `addon_upscale_route`, `addon_upscale_handles` (ciclos 1,2,5,10,20..100; desde la correccion de E1.11b el calentamiento es de 30 ciclos, `warmup_cycles=30`, y la igualdad exacta se exigia sobre los ciclos 30..100; E1.11c sustituyo esa igualdad por una regla de censo por tipo de objeto, ver E1.11c), `addon_upscale_create` (principal + control `control=zero_output`), `addon_upscale_cycle` (solo error). El resto de casos no deben mostrar ninguna `addon_upscale_*`.
- Evidencia: ✅✅ positivo `run-20261221-125321`: `event=addon_upscale_create result=ok backend=fsr22 cycles=100 handles_before=956 handles_after=956 hooks_installed=0 route=ngx_in_process render=320x180 display=640x360 warmup_cycles=10 handles_init=913 handles_cycle1=936 hooks_before=0 ... elapsed_ms=51494` y `event=addon_upscale_create result=error control=zero_output backend=fsr22 out=0x0 reason=zero_output_size create_result=1 core_feature_inited=1`; `core_shutdown hooks_installed=0`, `logger_shutdown` limpio, core log sin lineas `[E]`. Repetido con el mismo tipo de resultado (PASS, valores distintos) en `run-20261221-125803` (handles 978/978). ✅✅ control negativo `run-20261221-125928` (variable sin definir): FAIL `expected exactly one valid addon_upscale_route line ... saw 0`, 0 lineas `addon_upscale_*`. ✅✅ `SCHEMA_OK` (events-schema 247 eventos). ✅✅ `MUTATION_SUITE killed=72/72 controls_pass=6/6 hung=0` (10 mutaciones nuevas: backend!=fsr22, handles_after distinto, hooks_installed=1, hooks_before=2, sin control negativo, control negativo ok, linea principal result=error, cycles=99, sin linea de ruta, deriva de la serie de handles; texto completo del fallo verificado con `-ReplayDir` sobre las copias). ✅✅ regresion `regression-20261221-130411.md`: 9/9 pasos OK, suite `run-20261221-130559` 18/18; `Compare-RunMetrics -Golden` ciclo (`130411`) strict_diff=0 y suite (`130559`) strict_diff=0 (golden sin refrescar). Build del proxy (`/p:OptiScalerFrontend=Proxy`, Release x64, sln) compila.
- **Handles (hecho medido, no tolerancia inventada)**: el conteo de handles del proceso crece en un calentamiento unico al principio (en estas ejecuciones hasta los ciclos 5-10; en `153858` hasta el ciclo 20) (`run-20261221-124318` 917->961->978; `124634` 963->989->992 plano desde el ciclo 5; `125019` 970->993->1003->1004 plano desde el ciclo 10; `125321` 913->936->956 plano) y despues queda plano salvo un unico muestreo de +2 en el ciclo 50, presente en TODAS las ejecuciones con serie completa (6 al cerrar la primera ronda de E1.11b: `124634`, `125019`, `125321`, `125803`, `153858`, `154154`; 9 con las tres posteriores) (la causa, "transitorio de otro hilo", era una hipotesis no verificada; E1.11c midio por tipo que es actividad del proceso ajena a la creacion de features). Por eso `handles_before` se toma en estado estable tras 30 ciclos de calentamiento (10 hasta la correccion de E1.11b; documentado en el evento: `warmup_cycles=30 handles_init handles_cycle1`) y se compara con `handles_after` en el ciclo 100 (minimo de 5 muestras a 20 ms); la V3 exigia entonces igualdad exacta mas serie plana (tolerancia 4 por muestra suelta, no en los extremos); E1.11c sustituyo ambas por la regla por tipo de objeto con censo (ver E1.11c), que es la vigente. Tres ejecuciones de iteracion (`124318`, `124634`, `125019`) fallaron esa aserción mientras se medio el calentamiento: evidencia conservada.
- ⚙️ Limites: (1) El control negativo 0x0: el propio nucleo (FSR 2.2 DX11) ACEPTA 0x0 (`core_feature_inited=1`, sin `[E]` en el core log); el `result=error` lo da la validacion de tamanos del add-on tras `CreateFeature`, no el nucleo. (2) `handles_before` se mide tras 30 ciclos (calentamiento observado: plano desde el ciclo 2 al 20 segun la ejecucion); un fallo que solo ocurra en los primeros ciclos no se detecta por handles. (3) Solo un escenario (320x180 -> 640x360, un dispositivo, un contexto, hilo de render); no cubre cambio de tamano ni recrear el dispositivo; sin evaluacion (E1.11b); la restauracion de estado llego en E1.11c, pero esta sonda (desde `present`) no queda aislada. (4) Cada ciclo bloquea el hilo de render ~0,5 s (sueno de 500 ms de `ReleaseFeature`): el caso es de medicion, no apto para produccion; con `-SecondsPerCase` menor (20 s) el cierre llega a medias y se registra `reason=incomplete cycles=36` (`run-20261221-125616`, sin cuelgue, `logger_shutdown` limpio). (5) La IAT del modulo pasa de 473 a 475 entradas (atribuido sin verificar a los dos imports nuevos `GetProcessHandleCount`/`K32GetProcessMemoryInfo`); la medicion de hooks usa el mismo snapshot antes/despues dentro de cada ejecucion, asi que no se ve afectada. (6) `private_kb_before/after` es solo informativo (el demo libera memoria por su cuenta: 1025168 -> 896500 KB). No se midieron objetos vivos de D3D11. (7) `hooks_installed=0` esta acotado a la lista de sondas de E1.10 (prologos + IAT): no detecta hooks de vtable/COM. (8) El control negativo 0x0 no se comprueba contra fugas (`handles_after` se mide antes de el), y la V3 exige exactamente `reason=zero_output_size` (endurecido en E1.11b; antes aceptaba 4 razones). (9) CORREGIDO en la ronda de correccion de E1.11b: el calentamiento de 10 ciclos era fragil (ultimo cambio de handles en el ciclo 2, 5, 5, 10, 10 y 20 en seis ejecuciones; `153858` fallo); ahora son 30 ciclos y la igualdad exacta se mantuvo sobre los 70 restantes hasta E1.11c, que la sustituyo por la regla por tipo. Ejecuciones positivas: 6 en total (`125321`, `125803`, `154154` con 10 ciclos; `161712`, `161918`, `162124` con 30, seguidas). La estabilidad sigue sin cuantificarse mas alla de esas ejecuciones. (10) `NVNGX_DLSS_Dx11.cpp:637` y `:651` muestran dos suenos de 500 ms (probablemente condicionales); no verificado cual se ejecuta.

## E1.11b - Conexion: evaluar la feature FSR 2.2 a una textura propia (2026-12-21) (criterio K3 verificado; K2 verificado para creacion y evaluacion en un unico escenario)

- Codigo: `OptiScaler\AddonUpscaleEval.{h,cpp}` (nuevo, solo frontend add-on). Opt-in `OPTISCALER_ADDON_UPSCALE_EVAL=1`; exige `OPTISCALER_ADDON_CORE_INIT=1` y `OPTISCALER_ADDON_NGX_OBSERVE=1` (si falta uno: `addon_upscale_eval_error stage=initialize` y queda apagado; tambien se apaga si `OPTISCALER_ADDON_UPSCALE_CREATE` esta definida). Sin la variable no se crea, llama ni registra nada. Init/overrides compartidos con E1.11a (`AddonUpscaler::StartNgxLayer`).
- Donde se evalua: en el gancho del observador, DESPUES de que el evaluate original del demo ha retornado, una vez por evaluate, con el contexto recibido. El original recibe los mismos argumentos y bloque y su resultado se devuelve sin cambios; el add-on usa su PROPIO `NVSDK_NGX_Parameter` y copia punteros y valores (color, depth, MV, exposure, subrect 320x180, jitter, escala MV con 0->1, reset, pre-exposure con 0->1, frame time; el demo envia 0 y el nucleo usa su reloj). Salida: textura propia 640x360 fmt 10, nunca presentada ni enlazada al demo.
- Flags de creacion: se leen en ejecucion del bloque del demo (`DLSS.Feature.Create.Flags`, el demo reutiliza el bloque de creacion): `create_flags=0x3 flags_source=eval_param_block` (IsHDR, MVLowRes; sin DepthInverted, AutoExposure ni MVJittered; con textura de exposicion). V3 exige igualdad con `ngx_dx11_create_flags` del demo y flags efectivos de la feature iguales. Si la clave faltara NO se adivina: `addon_upscale_eval_error stage=create reason=create_flags_missing` y no se evalua (rama no ejercitada). Si los flags no tienen AutoExposure y no hay textura de exposicion se anade AutoExposure (`flags_source=auto_exposure_added`, no ejercitado; la V3 lo rechazaria).
- Senal `feature_success` (`NVSDK_NGX_D3D11_EvaluateFeature` devuelve Success aunque falle): resultado real de `IFeature_Dx11::Evaluate` del handle (accesor aditivo `NVNGXDx11AddonLastUpscale` en `NVNGX_DLSS_Dx11.cpp`, solo add-on) + la feature del handle sigue registrada, inited, FSR22 (el add-on NO guarda el puntero `IFeature*`: lo pide cada vez con `NVNGXDx11AddonFeature`, porque `ChangeFeature` destruye el objeto) + sin peticion de cambio de backend (se comprueba antes y despues de evaluar) + `FrameCount` avanza 1; en frames muestreados ademas la salida (rellenada antes con el centinela -7) queda totalmente escrita. No detecta pixeles escritos pero erroneos (eso lo acotan las metricas). Ante el primer fallo de evaluate, o si el nucleo pide cambio de backend, el add-on libera la feature, registra el error y no vuelve a evaluar (`release reason=evaluate_failure`; rama no ejercitada en ejecucion).
- Medicion (modo de prueba declarado): evaluates 120/240/480/960/1920 se leen salida, color y salida DLSS del demo; metrica en [0,1] con x/(1+x); diferencia media absoluta RGB frente a un bilineal CPU (centros de medio pixel, en lineal) del region de render del mismo color. Controles de discriminacion sobre las mismas imagenes (`addon_upscale_trivial`): bilineal simple, bilineal compensado de jitter (+jitter, convencion FSR), bilineal con jitter opuesto y vecino mas cercano, cada uno contra el bilineal simple y contra la salida DLSS; `addon_upscale_edge` repite la distancia a DLSS solo en pixeles de borde (informativo, no se asevera; en 3 de 5 frames no hay pixeles sobre el umbral). La linea registra ademas el puntero de la textura de salida del add-on (distinto de los cuatro recursos del demo y estable mientras no se recrea). Control de entrada constante en el evaluate 360: segunda feature, color (0.5,0.25,0.75), depth 0.5, MV 0, exposure 1, 16 evaluates, liberada despues.
- Liberacion: en `destroy_swapchain` (resize=false; tambien `destroy_device`), hilo de render, dispositivo vivo (~0,5 s por feature, sueno del nucleo); `addon_uninit` queda solo como respaldo (V3 exige `destroy_swapchain`). La liberacion por perdida de swapchain/dispositivo no depende de que el evaluate siga activo (tambien tras una excepcion). Si cambian el tamano de render, el de salida, el formato o los flags, se libera la feature y su textura y se crean otras (`addon_upscale_eval_recreate`, con muestra adicional 30 evaluates despues).
- V3: selector `-AddonUpscaleEvalOnly` (caso `upscale-eval`, `-aamode dlss -diagnostic-camera`), control `-AddonUpscaleEvalOff`; incluye las aserciones de `ngx-observe` y de core_init/core_shutdown; sin el modificador `-AddonUpscaleActive`, los demas casos exigen 0 eventos de evaluacion. Modificador nuevo `-AddonUpscaleActive` (para cualquier selector con un caso DLSS, p. ej. `-ResizeDlssOnly`; lo necesita E1.11c): define las tres variables, convierte esas comprobaciones de cero en comprobaciones de la evaluacion en los casos DLSS (desde E1.11c los casos sin DLSS exigen ademas que la evaluacion habilitada quede inactiva: 0 evaluates y 0 ventanas) y exige que las features sigan los tamanos (render>salida) de las lineas `event=frame` del demo (en `resource-resize*`: ida y vuelta); en ese modo NO se aplica la regla de discriminacion (calibrada solo en `upscale-eval`). `upscale-create`: el control 0x0 ahora exige exactamente `reason=zero_output_size` (limite 8 de E1.11a cerrado).
- Umbrales. Cordura (calibracion `153641`): `0.00015 < bilinear_mad < 0.02` solo descarta una salida igual al bilineal simple dentro del redondeo y basura gruesa; NO separa FSR de otros escalados triviales (vecino mas cercano o bilineal desplazado dan 0.0003..0.0014 y pasarian). Control constante: std-dev `< 0.005`, media a menos de `0.01` de los valores FIJOS 0.333333/0.2/0.428571. Muestras: distinct_values `>= 8`; `reason=none` y `dlss_mad >= 0` en toda muestra. Discriminacion (calibracion `run-20261221-161313`, datos vistos antes de fijar la regla): en los frames con `input_stddev > 0.03` (120, 240, 1920), y al menos 3, FSR esta mas cerca de la salida DLSS del demo que los cuatro escalados triviales por un factor `>= 1.10` (`min(triviales) >= 1.10 * fsr`). Medido: calibracion factor minimo 1.20; validaciones 1.20 y 1.21. En los frames casi planos (480, 960) tambien fue menor (1.5..1.7) pero no se exige.
- Evidencia (primera ronda): ✅✅ positivo `run-20261221-153735` (2599/2599 evaluates con exito, 5 muestras, control mean=0.333333,0.200000,0.428571 igual a la entrada, `hooks_installed=0`, `logger_shutdown` limpio) y `153803` (2608/2608, mad 0.000400..0.001661). ✅✅ `dlss_mad` 0.000251..0.001174 (solo informativo). ✅✅ control negativo `153830` (sin la variable): FAIL `expected exactly one addon_upscale_eval_mode line, saw 0`, 0 eventos de evaluacion. ✅✅ `ngx-observe` `154103`, `core-init` `154124`, `upscale-create` `154154` PASS; `upscale-create` `153858` FALLO por `handles_after=979 != handles_before=976` (el calentamiento de handles llego al ciclo 20 y luego quedo plano; es la fragilidad del limite 9 de E1.11a, la ruta de creacion no cambio de comportamiento; la asercion NO se relajo). ✅✅ `SCHEMA_OK` en las 8 ejecuciones. ✅✅ `MUTATION_SUITE killed=107/107 controls_pass=7/7 hung=0`; valores justo dentro de los limites (0.000160 y 0.019900) PASAN en replay. ✅✅ build del proxy (`/p:OptiScalerFrontend=Proxy`, Release x64) compila.
- ✅✅ Regresion `regression-20261221-155233.md`: 9/9 pasos OK (ciclo `155249`, 7 selectores `155319`..`155437`, suite `155446` 18/18); `Compare-RunMetrics -Golden` ciclo `strict_diff=0` (13 info, hashes incluidos) y suite `strict_diff=0` (20 info); golden sin refrescar; `SCHEMA_OK` en las 9. `Test-RepoHygiene -Changed` OK.
- Estado del contexto (para E1.11c): `addon_upscale_state` (solo lectura, punteros enlazados antes/despues de crear y de los 5 evaluates muestreados) dio `changed=none`; antes habia enlazados om_rtv, ps_srv, vs, ps, rs_state, blend y depth_state, y NADA en CS, por lo que no se ejercita la restauracion de CS. Leido en codigo (⚙️ no observado): `IFeature_Dx11::Evaluate` guarda CS shader/SRV/sampler/CB/UAV y RTV+DSV; no restaura UAV de OM (`OMSetRenderTargets`), restaura UAV de CS (conservando el contador: pasa puntero nulo; corregido en E1.11c, antes decia contador 0) y CB sin offsets de 11.1 (la restauracion completa esta en E1.11c), y no guarda class instances; la creacion del contexto FSR2 no esta cubierta por ese guardado.
- **Ronda de correccion (2026-12-21, dos verificadores en frio)**: controles triviales y regla de discriminacion; no se guarda `IFeature*`; parada ante fallo; recreacion por cambio de tamano; liberacion no condicionada; V3 con medias fijas, `reason=none`, `dlss_mad>=0` y puntero de salida; flags sin adivinar; calentamiento de E1.11a 10 -> 30.
  - ✅✅ `upscale-eval`: calibracion `161313`, validaciones `161554` (2761/2761) y `161623` (2705/2705) PASS; control negativo `161652` FAIL `expected exactly one addon_upscale_eval_mode line, saw 0`.
  - ✅✅ resize con evaluacion `run-20261221-161517` (`-ResizeDlssOnly -AddonUpscaleActive`): 320x180>640x360 (frame 1) -> 400x225>800x450 (frame 122) -> 320x180>640x360 (frame 242), 3 features creadas y 3 liberadas, 2428/2428 evaluates, muestras correctas en 152 y 272, control en 360, sin cambios de estado observados.
  - ✅✅ `upscale-create` tres veces seguidas: `161712` 968/968 (serie 1:962 2..100:968), `161918` 972/972 (1:969 2:969 5..100:972), `162124` 969/969 (1:963 2:966 5..100:969), las tres con +2 solo en el ciclo 50. `ngx-observe` `162329` y `core-init` `162350` PASS. `SCHEMA_OK` en esas 9 ejecuciones (258 eventos).
  - ✅✅ `MUTATION_SUITE killed=140/140 controls_pass=8/8 hung=0` (incluye cada control trivial ocupando el lugar de FSR en los frames 120, 240 y 1920: 12 mutaciones, todas FAIL; y las del modo resize). Build add-on y build del proxy (`/p:OptiScalerFrontend=Proxy`) compilan. `Test-RepoHygiene -Changed` OK. ✅✅ Regresion: ciclo `163236` y 7 selectores `163303`..`163419` PASS, suite completa `164058` 18/18 PASS con `SCHEMA_OK`; golden ciclo y suite `strict_diff=0` (sin refrescar). ⚠️ El orquestador `Invoke-StageRegression` fue detenido por el sistema por falta de memoria durante la primera suite (`163428`, 18/18 pero sin codigo de salida: queda como `NEEDS_FULL_READ` por `exitcode_missing` y no se uso como evidencia de cierre); no hay tabla `regression-*.md` de esta ronda y la suite se repitio aparte (`164058`).
  - Re-verificacion en frio de las correcciones: codigo y V3 PASS; se corrigieron textos obsoletos de E1.11a y el filtro de "0 eventos" de V3, que no incluia `addon_upscale_trivial`/`addon_upscale_edge` (2 mutaciones nuevas, 142 en total). ✅✅ `upscale-eval` repetido con el binario final del add-on (SHA256 `BBF7FCA0EFB6...`, el mismo de la regresion): `run-20261221-170640` PASS, 2648 evaluates sin fallos, factor minimo 1.199, `SCHEMA_OK`.
- ⚙️ Limites: (1) un unico escenario de imagen (camara del demo, RTX 5070; el resize solo cambia a 400x225 -> 800x450); (2) la regla de discriminacion demuestra que FSR difiere de cuatro escalados triviales en la direccion de DLSS en 3 frames de esta escena; NO mide calidad ni valida DepthInverted (mitigado por la comprobacion de flags/jitter), usa DLSS como referencia (no hay verdad de campo), el margen en el frame 1920 es pequeno (1.20..1.21 frente a 1.10) y no esta probada en otras escenas; (3) en los frames casi planos (960, 480) las diferencias absolutas son pequenas y no entran en la regla; (4) camara FSR por defecto del nucleo (FOV 60, near 0.1, far 100000; el demo usa 59.49 y far ~200): el add-on no puede leerlas del bloque NGX; (5) leer los flags del bloque de evaluate depende de que la app reutilice el bloque de creacion; (6) el control provoca un tiron de ~0,5 s en el hilo de render y el log del nucleo (nivel trace) crece ~3 MB en 15 s: modo de diagnostico, no de produccion; (7) handles del proceso 946->978 / 858->918 entre antes de crear y despues de liberar: informativo, no atribuido; (8) la liberacion ocurre en cualquier `destroy_swapchain` sin resize (tambien de un swapchain secundario) y `destroy_device`, y el siguiente evaluate vuelve a crear (no ejercitado); no cubre recreacion de dispositivo ni varios swapchains; cada recreacion bloquea ~0,5 s el hilo de render y con resolucion dinamica habria una por cambio; las ramas de error (fallo de evaluate, cambio de backend, clave de flags ausente, excepcion) no se ejercitaron en ejecucion; (9) los logs de las ejecuciones de fallo esperado (controles negativos `153830`, `161652` y `upscale-create` `153858`) se revisaron por plantilla de linea con recuentos, no linea a linea.

## E1.11c - Conexion: no interferencia y restauracion del estado D3D11 (2026-12-21) (criterios K4 y K5 verificados en los escenarios listados)

- Codigo: `OptiScaler\AddonD3D11State.{h,cpp}` (nuevo), `AddonUpscaleEval.{h,cpp}`, `dllmain.cpp` (sonda `bind_targets`), `AddonHudResources.cpp`. Solo frontend add-on. El aislamiento del estado y la ventana de la sonda solo actuan con `OPTISCALER_ADDON_UPSCALE_EVAL`; el `AddRef` del HUD actua con `OPTISCALER_ADDON_HUD_OBSERVE`; el censo de handles y los modos de prueba actuan con `OPTISCALER_ADDON_UPSCALE_CREATE`.
- Diseno: aislamiento con `ID3D11DeviceContext1::SwapDeviceContextState` y un `ID3DDeviceContextState` propio (no un guardado/restauracion ranura a ranura). Motivo: el estado del demo nunca se lee ni se vuelve a enlazar, asi que sobrevive tambien lo que la API Get* no reporta (offsets de stream output) o lo que un guardado manual suele perder (offsets de constant buffers, UAV de OM, contadores, class instances). Leido en el fuente de ReShade v6.8.0 (`source\d3d11\d3d11_device_context.cpp`, `d3d11_device.cpp`): el proxy reenvia `CreateDeviceContextState`/`SwapDeviceContextState` sin eventos de add-on; `ClearState` (se llama antes de devolver el estado, para que el objeto propio no retenga recursos del demo) SI emite eventos de bind. Seccion RAII: restaura tambien si el trabajo falla o lanza. Objetos de estado liberados con la feature (son hijos del device). Si el aislamiento no se puede crear (sin Device1 o contexto diferido) la creacion y el evaluate no se ejecutan (`reason=isolation_unavailable`); la liberacion, en cambio, se ejecuta sin aislar a proposito, para no dejar la feature viva (`AddonUpscaleEval.cpp`, `if (!isolated)`). Ramas no ejercitadas.
- Que se aisla: creacion (init NGX, parametros, feature, textura de salida, recreacion), evaluate (limpieza centinela, FSR, lecturas), control de entrada constante y liberacion en `destroy_swapchain` / `evaluate_failure`.
- Comprobacion: `addon_upscale_state phase=create|evaluate|control|release ... changed= host_changed= uav_counter= threw=` compara una huella de todo lo que reportan las Get* (IA, VS/HS/DS/GS/PS/CS con class instances, 128 SRV, 16 samplers, 14 CB con offsets, UAV de CS y de OM, SO, RS, viewports, scissors, RTV/DSV, blend, depth-stencil, predication) alrededor de la seccion. Modo de prueba declarado `OPTISCALER_ADDON_UPSCALE_STATE_SENTINEL=1`: la seccion se entra con objetos propios enlazados (CB con offset 16, UAV de OM junto al RTV, UAV de CS con contador oculto 7, SO, predication, etc.) puestos en un estado sustituto; `host_changed` compara el estado del demo antes y despues de todo.
- Ventana en la sonda: los binds que hace el propio add-on (y el nucleo) llegan a sus propios eventos, lo que confirma que el contexto del gancho es el proxy de ReShade. Ya no consumen secuencia de `bind_targets`: se registran como `addon_upscale_window_bind` y se cuentan (`addon_upscale_window_summary`). Con `-AddonUpscaleActive`, `all-target-bindings` exige ademas que ningun `bound_view` fuera de la ventana use un recurso del add-on (salida y centinelas); esa comprobacion casi no puede fallar (la salida no tiene bind flags de RTV/DSV), por eso desde la ronda 4 exige tambien que los `bind_targets` del host por present sean los de las corridas sin evaluacion: 23 en cada present desde el 3, y 621, 639 o 657 sumando los presents 0..2 (el reparto del arranque varia entre corridas tambien sin evaluacion). Son cifras de esta escena y este demo. "El add-on no deja binds nuevos fuera de la ventana" queda probado por esas dos cosas juntas: la huella de estado y este recuento. Un desfase de exactamente 18 binds en el arranque no se detectaria.
- V3: `-AddonUpscaleStateSentinel`, `-AddonUpscaleStateNoRestore` (control negativo), `-AddonUpscaleInjectFailure fail|throw`.
- ✅✅ `all-target-bindings` con evaluacion: sin centinelas `run-20261221-171948` PASS y con centinelas `run-20261221-172135` PASS (8 secciones cada una: `changed=none host_changed=none`, `uav_counter=7` con centinelas; `addon_resources_on_host=0`).
- ✅✅ Control negativo del plan: sin aislamiento + centinelas `run-20261221-172320` FAIL `context state not restored after evaluate on frame 120: changed=cs_cb_range,om_uav`. **Solo se alcanza con los centinelas**: sin aislamiento y sin centinelas `run-20261221-172453` PASA (`changed=none`), porque en este demo no hay nada enlazado en lo que el nucleo perturba. Medido: el nucleo (`IFeature_Dx11::Evaluate`) pierde los offsets de CB de CS y los UAV de OM. **Correccion a E1.11b**: el nucleo NO pone a 0 los contadores de UAV de CS (pasa puntero nulo como `pUAVInitialCounts`; medido `uav_counter=7` tambien sin aislamiento).
- ✅✅ Rutas de error con centinelas: fallo forzado `run-20261221-172843` (`evaluate` 240 `changed=none`, `release reason=evaluate_failure`) y excepcion forzada `run-20261221-172903` (`changed=none threw=1`, liberacion en `destroy_swapchain`). Ambos casos FAIL a proposito; `logger_shutdown` limpio.
- ✅✅ Recreacion por resize (3 features): sin centinelas `run-20261221-173022` y con centinelas `run-20261221-173053` PASS, 12 secciones `changed=none`.
- ✅✅ Endurecimiento HUD (limite 8 de E1.9): `OnPresent` toma una referencia (`AddRef`) de cada textura etiquetada bajo el lock y la conserva hasta terminar las lecturas. `hud-observe` `run-20261221-173128` PASS; `-AddonHudNoTag` `173147` FAIL `status=missing ... demo hud_tag status=skipped`.
- ✅✅ Casos propios: `upscale-eval` `172948` (2654 evaluates, factor minimo 1.2025, como en E1.11b), `ngx-observe` `173207`, `core-init` `173227` PASS. `upscale-create`: `173246` FAIL (`handles_after=942 != handles_before=918`; +25 en la muestra del ciclo 50, +24 neto desde el ciclo 60) y la repeticion `173500` PASS (+2 en el ciclo 50 que vuelve); la ruta de creacion no usa el codigo nuevo; la causa se investigo en la segunda ronda (abajo).
- ✅✅ Builds: add-on y proxy (`/p:OptiScalerFrontend=Proxy`, Release x64) compilan. ✅✅ (primera ronda) `MUTATION_SUITE killed=168/168 controls_pass=10/10 hung=0` (26 mutaciones nuevas; baselines `upeval`/`upactive` actualizados al formato nuevo, `atbstate` e `idle` nuevos). `Test-LogSchema` `SCHEMA_OK` (261 eventos).
- ✅✅ No interferencia, suite completa sin `-FastExit`: sin evaluacion `run-20261221-181201` 18/18, con `-AddonUpscaleActive` `run-20261221-180212` 18/18 (esta comparacion detallada se hizo con el binario de la primera ronda; no se repitio con los posteriores). En los frames comunes, los eventos de la traza del demo solo difieren en tiempos (`frame_pacing`/`frame_timing` y el `duration_ms` de `readback_complete`, 7 casos, 8 lineas cada uno) y en un `full_hash`: `camera-temporal` frame 3, `readback label=motion` (`10C82CE1...` frente a `C54C9FD0...`); los dos valores aparecen tambien en corridas sin evaluacion (`195928` y `183831`), asi que es variacion entre corridas. Los binds del host solo se pueden comparar de forma completa en `all-target-bindings`, el unico caso que registra todos: coinciden en presents 1..100 y 130..230 salvo el reparto present 0/1 (185/431 frente a 197/419, suma 616 en ambos, tambien variable sin evaluacion). `frame1-mv`, `multi-swapchain`, `shader-bindings` y `static-temporal` registran una muestra y difieren por un desplazamiento de los presents muestreados, que tambien aparece entre dos corridas sin evaluacion (`181201` frente a `183831`). Lo que difiere son conteos por tiempo: en los 7 casos DLSS la corrida de 15 s rinde ~5% menos frames (p. ej. 2963 frente a 2807; `resource-resize-dlss` 2954 frente a 2539, ~14%, con 3 features y el control), y por eso las muestras NGX son 29/28 (31/30 `stencil-reset`, 33/30 resize); los 60 campos estrictos distintos de `Compare-RunMetrics` entre ambas son esos conteos. No se midio que parte del coste es el aislamiento y cual FSR, lecturas y control. La primera corrida activa `175000` fallo en 11 casos sin DLSS porque la V3 les exigia evaluaciones: corregido (`ADDON_UPSCALE_IDLE`: en esos casos la evaluacion habilitada debe quedar en 0).
- ✅✅ Ciclo obligatorio (`-SceneJitterOnly -SceneCoverageCapture`) con evaluacion: **PASS** en la segunda ronda (`run-20261221-185011`, y con el binario de la segunda ronda `run-20261221-193236`), con **calidad NO medida**. Historia: en la primera ronda fallo (`run-20261221-181947`): el perfil de escena rinde `R8G8B8A8_UNORM` (formato 28), la V3 rechazo la linea `addon_upscale_eval_create` (`format=28`) y el add-on registro `reason=readback` (sus lecturas solo admitian `R16G16B16A16_FLOAT`). Ahora, con formato 28, el add-on limpia la salida a magenta, evalua y comprueba que no quedan pixeles sin escribir y que hay al menos 8 colores distintos (`cleared_pixels=0`, `distinct_values` minimo 16450 en `193236`), registra `quality=not_measured quality_reason=format_28` y la V3 lo resume como `written=checked`. La feature y las texturas del control de entrada constante son siempre FP16 (independientes del formato del demo; `control_mean_error=0`). La V3 solo acepta formato 28 con `-AddonUpscaleActive`, nunca en `upscale-eval`.
- ⚙️ Limites del formato 28: no hay `bilinear_mad`/`dlss_mad`, ni lineas `addon_upscale_trivial`/`edge`, ni comprobacion de NaN/Inf o de la imagen: "escrita y con varios colores" no prueba que el escalado sea correcto. La calidad solo esta medida con formato 10 (E1.11b).
- ✅✅ Ciclo activo `193236` frente a inactivo `193154` (mismo binario): 10 campos estrictos distintos, todos derivados del conteo de muestras NGX (89 frente a 90, por tiempo); informativos: `trace_end_lines` y `draw_order_hash` y sus hashes derivados (cambian en cada corrida); en el activo `state_changed=none`.
- **Salto de handles de `upscale-create` (segunda ronda): ✅✅ verificado el mecanismo de hilos del driver en corridas con censo; ⚙️ el +24 original de `173246` sigue siendo hipotesis.** Herramienta: censo por tipo de objeto en cada ciclo (`OptiScaler\AddonHandleCensus.{h,cpp}`, sin consultar nombres; solo para los handles de tipo `Thread`, hilo propietario y modulo de arranque; handles nuevos y desaparecidos, hilos y modulos nuevos; autocomprobacion: 50 instantaneas no cambian el conteo). Modos `OPTISCALER_ADDON_UPSCALE_CREATE_MODE=control|leak` (V3 `-AddonUpscaleCreateControl` = mismos ciclos sin crear feature; `-AddonUpscaleCreateLeak` = fuga inyectada).
  - **Hecho verificado**: el driver D3D11 de NVIDIA anade hilos de trabajo en momentos arbitrarios (arranque en `nvwgf2umx.dll`), cada uno con +1 `Thread`, +1 `Semaphore`, +1 `Timer`. En el control sin features `run-20261221-191614` fueron +51 (17 hilos) en el ciclo 5; en `191955` hubo uno en el ciclo 68, dentro de la ventana medida (la igualdad total anterior habria fallado). El "+2 hacia los ciclos 43..50" es del proceso y no de la feature: +1 `Event` +1 `IoCompletion` en el 43 y despues -1 `Event` -1 `Thread` entre los ciclos 46 y 50; aparece en todos los controles. No se vio crecimiento por ciclo atribuible a crear/liberar la feature. `190903` muestra ademas una liberacion del proceso (`ALPC Port` -4 en el ciclo 100).
  - **Hipotesis (no verificada)**: el +24 de `run-20261221-173246` (918 -> 942) serian 8 hilos del driver x 3 (la muestra del ciclo 50 dio 943, +25; el +24 neto se mantiene desde el ciclo 60). Solo coincide la aritmetica: esa corrida no tiene censo. Que `Semaphore` y `Timer` pertenecen a los hilos del driver se deduce de que cambian a la vez, no esta probado handle a handle (solo los `Thread`).
  - **Desconocido**: que dispara los hilos del driver y si tienen tope; quien abre el `IoCompletion`; un cambio de +1 `Timer` +1 `Semaphore` sin hilo neto en el control `191614` (ciclo 14); quien hace el uso de handle no valido que aparecio al activar el rastreo de handles de Windows (`run-20261221-192448`, caida `0xC0000008` en el ciclo 48; el rastreo no daba pilas de usuario y se quito).
- ✅✅ **Regla nueva (sustituye a la igualdad total; no es una tolerancia sobre el total)**, `Test-UpscaleHandleCensus`: los ciclos 80, 90 y 100 deben ser iguales al ciclo 30 **tipo por tipo**, restando los hilos de `nvwgf2umx.dll` a `Thread`, `Semaphore` y `Timer`; excepciones nombradas, vistas tambien sin features o propias de liberaciones del proceso: `IoCompletion` 0..+1, `Thread` -2..0, `ALPC_Port` -8..0; cualquier otra diferencia es FAIL. La linea resumen de la V3 lista lo excluido. Evidencia: PASS `run-20261221-193718`, `193924`, `194129` (binario de la segunda ronda), control PASS `194334`, fuga inyectada (un handle duplicado cada 10 ciclos) FAIL `194540` `Process:5`; las mutaciones de replay de fuga (1 por ciclo y 1 cada 10) fallan.
- ⚙️ Limites de la regla: exige el censo de los 100 ciclos (los censos antiguos no se pueden evaluar); no detecta una fuga de `IoCompletion` de 1; una fuga de `Semaphore`/`Timer` igual a una reduccion simultanea de hilos del driver quedaria oculta; una fuga de `Thread` ajeno al driver de hasta 2 podria compensarse con el margen -2..0; no ve nada anterior al ciclo 30 ni, salvo por las reglas de escalones (abajo), lo que ocurra solo entre los ciclos 80/90/100 y se deshaga; los hilos que no se pueden consultar (`unknown`) cuentan como no-driver; los demas tipos exigen igualdad exacta, asi que un handle transitorio del proceso en 80/90/100 daria un falso FAIL; los margenes salen de corridas de un solo equipo y driver.
- ✅✅ **Ronda 4 (correcciones tras dos verificadores en frio), crecimiento en el tiempo**: la regla por tipo resta los hilos del driver, asi que una ruta que hiciera al driver arrancar un hilo (con `Semaphore` y `Timer`) por ciclo o cada 10 ciclos pasaba (`driver_threads_delta` 70 o 7). Ahora, entre los ciclos 31 y 100, es FAIL que los hilos del driver crezcan en mas de 2 escalones separados o que crezcan a la vez en los intervalos 80->90 y 90->100; y que `ALPC_Port` suba en mas de 2 escalones (fuga tapada por liberaciones del proceso). Evidencia de los umbrales, todos los censos del 2026-12-21: escalones del driver al principio (ciclos 1 a 6, 11 y 15), y dentro de la ventana nunca mas de uno por corrida (`191955` ciclo 68, `214017` ciclo 79, `214633` ciclo 40); `ALPC_Port` nunca subio. La linea de la V3 anade `driver_growth_steps`. Mutaciones: un hilo por ciclo, uno cada 10, uno en el 85 y otro en el 95, y `ALPC_Port` en diente de sierra: FAIL; control con un unico escalon de +3 hilos en el ciclo 60: PASS.
- ✅✅ Censo (`AddonHandleCensus.cpp`, ronda 4): el propietario de un `Thread` se guarda con el id del hilo y se vuelve a resolver si el valor de handle se reutiliza para otro hilo (antes conservaba el propietario viejo y las lineas `new`/`gone` lo omitian); el nombre de un tipo solo se cachea si una segunda instantanea confirma que el handle consultado sigue teniendo ese indice; la autocomprobacion de 50 instantaneas tambien ejercita la apertura de hilos (`ThreadStart`/`ThreadOwners`). Formato de log sin cambios. Las dos correcciones de reutilizacion no tienen un caso que las provoque a voluntad: verificadas por lectura de codigo, no en ejecucion.
- ⚙️ Formas de fuga que siguen pasando: crecimiento de los hilos del driver en 2 escalones como mucho dentro de la ventana y sin caer en los dos intervalos (depende de la fase: en replay, cada 24 ciclos es FAIL; cada 30 con escalones en 31/61/91 es FAIL; cada 26, 30 o 35 con otra fase es PASS; solo con un periodo de unos 35 ciclos o mas quedan siempre 2 escalones como mucho); la regla cuenta escalones, NO su tamano: un unico escalon de +100 hilos del driver (+300 handles) en el ciclo 60 es PASS (tope de tamano pendiente para E1.13); una fuga de `ALPC_Port` cuyo neto frente al ciclo 30 quede en cero o menos por liberaciones del proceso, con 2 subidas visibles como mucho, o cancelada dentro de la misma muestra (una subida neta de `ALPC_Port` en los ciclos 80, 90 o 100 si es FAIL por la regla por tipo); y las ya listadas (`IoCompletion` de 1, `Thread` ajeno al driver de hasta 2). Un driver que creciera en 3 escalones legitimos daria un falso FAIL. **E1.13:** el tope de tamano ya existe (17 hilos por ciclo); un escalon de +100 ahora es FAIL.
- Otros cambios de aserciones de E1.11c respecto a E1.11b: los casos sin DLSS con `-AddonUpscaleActive` exigen la evaluacion inactiva; la linea de creacion admite formato 10|28 (28 solo con `-AddonUpscaleActive`, nunca en `upscale-eval`); en el esquema de eventos `bilinear_mad`, `dlss_mad`, `input_stddev`, `nonblack`, `nonblack_pixels`, `nonfinite` y `sentinel_pixels` pasan a opcionales porque las lineas de formato 28 no los llevan, y la V3 los sigue exigiendo con formato 10 (mutacion `upeval-drop-dlss-mad`: borrar `dlss_mad` de una muestra es FAIL, aunque `Test-LogSchema` no lo veria); se quito la comprobacion de presencia de la serie `addon_upscale_handles` (la sustituye el censo de los 100 ciclos).
- ✅✅ Segunda ronda, evidencia con su binario (`OptiScaler.addon64` SHA256 `39e40da2e7ffb9c3...`): ciclo inactivo `193154` y activo `193236` PASS, `upscale-eval` `193327` PASS (factor minimo 1.2065), `all-target-bindings` con centinelas `193358` PASS y sin aislamiento `193544` FAIL (intencionado), `upscale-create` x3 + control PASS y fuga FAIL (arriba), suite activa `194745` 18/18, regresion `regression-20261221-195739` 9/9 OK con `strict_diff=0` frente al golden en ciclo (`195739`) y suite (`195928`); golden no actualizado. Selectores opcionales repetidos en serie con el mismo binario: `ngx-observe` `205533`, `hud-observe` `205553`, `core-init` `205612` PASS, `SCHEMA_OK` y sin `NEEDS_FULL_READ`. Builds de add-on y proxy correctos (segunda ronda).
- ✅✅ Cierre de la ronda 3 (sustituido por la ronda 4, 193/193): `MUTATION_SUITE killed=184/184 controls_pass=11/11 hung=0` (tras corregir 9 mutaciones que una limpieza de comas habia estropeado: la pasada anterior dio 175/184). Esquema de eventos ampliado con los 7 `addon_upscale_census*`; `Test-LogSchema` sobre las 59 corridas de ambas rondas y de la regresion: `SCHEMA_OK` salvo `181947` (lineas de error sin los campos del caso correcto y una linea de consola partida) y `190903`/`191158`/`191409`/`191614` (formato de censo anterior, sin `thread_owners`). `Get-RunSummary`: 15 corridas `NEEDS_FULL_READ` (`172320`, `172843`, `172903`, `173147`, `173246`, `175000`, `181947`, `185409`, `185453`, `185454`, `190903`, `192235`, `192448`, `193544`, `194540`); sus logs se leyeron completos por plantillas de linea (un script recorrio todas las lineas, normalizo numeros y punteros, y se leyeron todas las plantillas distintas; las filas de datos de imagen de identidad se agruparon en una), no linea a linea. Cada FAIL tiene explicacion, pero no todos eran intencionados. Intencionados: controles negativos y fallos/fugas inyectados (`172320`, `172843`, `172903`, `173147`, `185409`, `192235`, `193544`, `194540`). No intencionados: formato 28 (`181947`), dos fallos del propio harness ya corregidos (`175000`: 10 casos sin DLSS con `ngx_d3d11_create_flags` 0 y `shader-bindings` con "no add-on log"), dos lanzamientos con `-SecondsPerCase` duplicado (`185453`/`185454`), la regla de cola provisional (`190903`), el escalon de handles (`173246`) y la caida del rastreo (`192448`, sin `logger_shutdown`; se atribuye al rastreo porque no reaparecio al quitarlo, sin probarlo).
- ✅✅ **Ronda 4, binario vigente** (`OptiScaler.addon64` SHA256 `fe89b59c31e392a5...`, builds de add-on y proxy con salida 0; el que queda en `x64\Release\a` es el del add-on). Corridas en serie, sin tocar despues harness ni C++: ciclo inactivo `213246` y activo `213329` PASS (`strict_diff=0` entre ambos; 12 campos informativos, entre ellos hashes y +-1 pixel en `SCENE_SUBPIXEL[frame=123]`); `upscale-eval` `213421` PASS (factor minimo 1.199); `all-target-bindings` con centinelas `213452` PASS (arranque 639, 23 por present en 2734 presents) y sin aislamiento `213639` FAIL intencionado por la huella (`changed=cs_cb_range,om_uav`; el recuento de binds pasa); `upscale-create` `213811`, `214017` (un escalon legitimo del driver), `214222` PASS, control `214427` PASS, fuga inyectada `214633` FAIL intencionado (`Process:5`); `hud-observe` `214838`, `ngx-observe` `214857`, `core-init` `214917` PASS; suite activa `214936` 18/18; regresion `regression-20261221-215919` 9/9 OK con `strict_diff=0` frente al golden en ciclo (`215920`) y suite (`220109`), golden no actualizado. `Test-LogSchema` `SCHEMA_OK` en todas; `Get-RunSummary` sin `NEEDS_FULL_READ` salvo las dos FAIL intencionadas, cuyos logs se leyeron por plantillas de linea (un script recorrio todas las lineas y se leyeron todas las plantillas distintas), no linea a linea: sin errores del nucleo ni eventos inesperados. `MUTATION_SUITE` de la ronda 4: 193/193 mutaciones muertas y 12/12 controles correctos (11 de referencia y la mutacion de control del escalon de +3 hilos), `hung=0`; se ejecuto por grupos con `-Throttle 2` porque el sistema detuvo la pasada unica en segundo plano por falta de memoria; las repeticiones de `all-target-bindings` tardan cerca de 1 min cada una. Reverificacion en frio (Sonnet nuevo): repitio 39 mutaciones y los controles de sus grupos (no los de `hudobs` y `ldr`), todos correctos; el total 193/193 es del worker.
- ✅✅ (primera ronda, anterior a la ronda 4) Regresion completa `regression-20261221-183641` (9 pasos, evaluacion apagada): todo PASS; frente al golden `strict_diff=0` en ciclo (`183642`) y suite (`183831`); golden no actualizado.
- ⚙️ Limites: (1) un solo escenario (demo, RTX 5070, device FL 11.x, contexto inmediato, un hilo); sin prueba con otros add-ons de ReShade: los binds del add-on/nucleo y el `ClearState` les llegan como eventos, pero el retorno al estado del demo (swap) no, asi que un add-on que siga el estado por eventos podria quedar desfasado. (2) La huella solo ve lo que dan las Get*: no los offsets de stream output, ni contadores ocultos salvo el del UAV centinela, ni queries abiertas; la cobertura de eso descansa en la documentacion de `SwapDeviceContextState`. Los centinelas no enlazan objetos shader en HS/DS/GS ni class instances. (3) No aislados: liberacion por `destroy_device`, `addon_uninit` o `device_changed`; la sonda `upscale-create` de E1.11a (desde `present`); las lecturas de E1.8b/E1.9 (solo CopyResource/Map, no enlazan nada). (4) La ventana es por hilo y la sonda solo la aplica a `bind_targets` (no a `shader_bind`; el caso `shader-bindings` usa TAA y no evalua). (5) HUD: `AddRef` no resucita una textura cuya destruccion ya este en curso en otro hilo (bloqueada en `OnDestroyResource`); esa ventana queda abierta y no es alcanzable en el demo. (6) Una excepcion SEH (no C++) no pasa por los destructores. (7) Coste por evaluate (dos swaps y un `ClearState`) no medido por separado.

## E1.13 - Cierre (2026-12-21/22) ✅✅ (cerrada el 2026-12-22, con los límites listados)

Seccion escrita por Sonnet 5.6 (worker de E1.13). Binario sin cambios de C++: `OptiScaler.addon64` SHA256 `fe89b59c31e392a5...` (build de la ronda 4 de E1.11c, `-SkipOptiBuild -SkipDemoBuild` en todas las corridas). Harness, herramientas y C++ congelados antes de las corridas (hashes comprobados al terminar). Los ids `233133`..`235920` son `run-20261221-*`; `0033xx`..`0036xx` son `run-20261222-*`.

### Endurecimiento previo a las corridas

- **Tope al tamano de cada escalon de hilos del driver** (`Test-UpscaleHandleCensus`, `Harness.Assert.Hud.ps1`): ningun aumento en un solo ciclo de los ciclos 31..100 puede pasar de **17** hilos. Evidencia (19 censos del 2026-12-21, con y sin feature): dentro de la ventana el mayor aumento legitimo fue +1 (`191955` c68, `214017` c79, `214633` c40); fuera de ella +1, +2, +4, +5 (`213811` c6) y una rafaga de +17 sin ninguna feature (`191614` c5). El tope es esa mayor observacion, sin margen adicional. Mutaciones: +18 y +100 en el ciclo 60 FAIL (`driver threads grew by 100 in one step at cycle 60; at most 17 accepted`); controles +3 y +17 PASS. La linea de la V3 anade `driver_max_step`. ⚙️ Sigue pasando una fuga de hasta 17 hilos por escalon en 2 escalones como mucho (y sin caer en los dos intervalos de control).
- **`first_failure` truncado:** `Invoke-ReplayMutation.ps1` lanza V3 con `-ContinueOnError` (mismo veredicto, mensaje en una linea `HARNESS_FAILURE`); `Invoke-MutationSuite.ps1` muestra el inicio y guarda el texto completo en `mutsuite-<sello>-first_failures.txt`. Probado con `upeval-drop-dlss-mad` (antes `nonblack=1 ...`, ahora `upscale-eval: malformed addon_upscale: ...`), `hudobs-alter-hud-pixels` y `hudobs-check-status-error`.
- **Aviso de `shader-bindings` ausente:** el resumen de la V3 imprime `SHADER_BINDINGS_NOT_IN_RUN cases=N` si el caso no forma parte de la corrida. No cambia PASS/FAIL.
- **Re-asercion de las corridas `upscale-create` PASS** con `-ReplayDir`: las 8 con el formato de censo vigente (`193718`, `193924`, `194129`, `194334`, `213811`, `214017`, `214222`, `214427`) PASAN. Las 15 anteriores a ese formato (desde `125321` hasta `192856`) FAIL en comprobaciones previas al codigo nuevo (calentamiento de 10 ciclos, sin modo de censo o linea `census_start` antigua): no son evaluables, como ya decia E1.11c.

### Corridas de cierre

| Run | Que es | Resultado |
|---|---|---|
| `233133`, `233200`, `233211`, `233232`, `233241`, `233259`, `233308`, `233316` | ciclo obligatorio y 7 selectores (`regression-20261221-233133.md`) | 8/8 PASS |
| `233325` | suite completa, `shader-bindings` encendido (con `-FastExit`, como lo configura `Invoke-StageRegression`) | 18/18 |
| `235920` | suite completa sin `-FastExit`, sin evaluacion (referencia de no interferencia) | 18/18 |
| `233934`, `233954`, `234013`, `234031`, `234236` | `ngx-observe`, `hud-observe`, `core-init`, `upscale-create` (120 s), `upscale-eval` | PASS |
| `234306` | suite completa con `-AddonUpscaleActive` | 18/18 |
| `235227` | `hud-observe` con `-AddonUpscaleActive` (C1-C4 y evaluacion a la vez) | PASS |
| `003328` / `003517` | `all-target-bindings` activo con centinelas / ademas sin aislamiento (control) | PASS / FAIL intencionado |
| `235259`, `235317`, `235336`, `235354`, `235601`, `235622` | controles negativos: NgxObserveOff, HudNoTag, CoreInitOff, UpscaleCreateOff, UpscaleEvalOff, UpscaleCreateLeak | los 6 FAIL por su razon propia |
| `003648` | control `-DiagnosticHideDlss` sobre el ciclo | FAIL `demo fell back from DLSS (1 aa_fallback event(s))` |

- Razones de los controles: `add-on logged 0 addon_ngx_evaluate events`; `addon_hud_resources status=missing on frame 30`; `expected exactly one core_init line, saw 0`; `expected exactly one valid addon_upscale_route line`; `expected exactly one addon_upscale_eval_mode line, saw 0`; `handle leak: cycle 80 against cycle 30: Process:5`; sin aislamiento `context state not restored after evaluate on frame 120: changed=cs_cb_range,om_uav`.
- `Compare-RunMetrics -Golden` (golden sin refrescar): ciclo `233133` `strict_diff=0`; suite `233325` `strict_diff=18`, todos conteos de muestras NGX de `objects-dlss-camera` y `all-target-bindings` (28 frente a 29; con `-FrameCountTolerance 1` da `strict_diff=0`); suite activa `234306` `strict_diff=60`, conteos de muestras (no usa `-FastExit`, el golden si). Los selectores sueltos no tienen perfil golden (`COMPARE_ERROR no golden profile matches`), salvo el ciclo.
- `Test-LogSchema`: `SCHEMA_OK` en las corridas de cierre B1-B3, `235920` y los tres controles de `2026-12-22`.
- Mutaciones (grupos por linea base, `-Throttle 2`): `killed=195/195 controls_pass=13/13 hung=0` (11 controles de linea base y 2 mutaciones de control).
- Build del proxy (`/p:OptiScalerFrontend=Proxy`, Release x64): exit 0, `x64\Release\OptiScaler.dll`; el `.addon64` conserva SHA256 y fecha. `Test-RepoHygiene -Changed`: `HYGIENE_OK files=4`.
- RAM libre antes de cada suite: 7,2 a 9,8 GB.

### Criterios de salida (estado al cierre)

En la columna de corridas, lo que va tras **Final** usa los binarios finales (`53e10f53...`, ver "C6 cerrado"); sus ids son `run-20261222-*`. Lo anterior a esa marca usa el add-on `fe89b59c...`, salvo en D6: `081540` usó `824fadd1...` y las corridas de RenderDoc van sin add-on. Las líneas citadas son de las corridas antiguas, salvo en C6; las finales pasan las mismas aserciones.

| Criterio | Estado | Runs | Linea / asercion | Limites |
|---|---|---|---|---|
| D1 contrato DLSS | verificado | `233133`, `233325`<br>**Final:** `021155`, `023551` | `DLSS_EVAL_CONTRACT case=scene-jitter frames=72 cross_checked=1 aspect_negative_control=rejected`; una linea por cada caso DLSS | un equipo y escena; `inf` aceptado para planos infinitos |
| D2 readback NGX | verificado | `233133`, `233325`<br>**Final:** `021155`, `023551` | `NGX_PARAM_READBACK case=scene-jitter frames=72 mismatches=0 missing_key_control=not_found` | 11 claves (sin sharpness, subrects ni mascaras) |
| D3 MV finitos y convencion | verificado | `233133`, `233325`<br>**Final:** `021155`, `023551` | `MV_SANITY ... nonfinite=0 out_of_range=0 max_abs=0.001965`; `motion_reprojection_check ... compared=256 mismatches=0` y `motion_convention_controls informative=248 reversed_rejected=248 normalized_rejected=248` (`camera-temporal`) | la convencion se comprueba bajo TAA y en geometria estatica |
| D4 jitter y razones | verificado | `233133`, `233232`, `233325`<br>**Final:** `021155`, `021255`, `023551` | `JITTER_DELTA ... reasons=first:1,ok:71`; `first:1,ok:11,size_change:2`; `first:1,ok:9,reset:2` (`stencil-reset`) | delta respecto al evaluate anterior, no al frame anterior |
| D5 capas alfa y limite | verificado | `233133`<br>**Final:** `021155` | `SCENE_ALPHA_TIE_SUMMARY layers=8 same_primitive=9238 distinct_primitive=0`; `SCENE_ALPHA_TIE_CONTROL ... controls=32`; `remaining_after_limit=70` | a 320x180 `distinct_primitive` solo se ejercita con los controles; a 640x360 aparecen 4 casos reales (`003648`) |
| D6 identidad en la pasada original | verificado (draw en todos los píxeles; triángulo por muestra) | `233133`; RenderDoc: `run-20261221-081540` (E1.7b) y, el 2026-12-22, `005513`, `005706`, `005839-s3`, `010226-s3`<br>**Final:** `021155` (comparación `EQUAL` del demo; la parte de RenderDoc no se repitió) | `DEPTH_OWNER compared=57600 equal=57600 mismatches=0 no_owner=0` en las dos vistas; `IDENTITY_ORACLE compared=1063` y `compared=1270`, `draw_mismatches=0 prim_mismatches=0 unresolved=0` | triángulos: 1 325 de 8 502 pares draw/triángulo visibles (directa) y 1 397 de 10 162 (inversa); captura TAA con el sesgo LOD de DLSS |
| D7 HUD-less + mascara en el demo | verificado | `233308`<br>**Final:** `021331` | `HUD_RESOURCES case=hud-resources samples=4 hud_pixels=16320 ... outside_mismatch=0 ... status=pass` | HUD sintetico |
| D8 sin PASS sin evaluaciones | verificado | `233325`, `003648`<br>**Final:** `023551`, `022459` | `TRACE_INTEGRITY case=objects-dlss-camera ... ngx_evaluations=28 min_ngx_evaluations=20`; `003648` FAIL por `aa_fallback` | el control vivo se corrio solo sobre el caso del ciclo |
| C1 el add-on observa la evaluacion NGX | verificado | `233934`, `234236`<br>**Final:** `022112`, `022212` | `ADDON_NGX_OBSERVE ... demo_sampled=28 addon_total=2764 paired=28 pointers_equal=4/4` | ordinal del add-on = frame del demo (indirecto) |
| C2 coincide con el contrato | verificado | `233934`<br>**Final:** `022112` | `ADDON_NGX_PARAMS ... frames=28 values_equal=196 resource_descs_equal=112 bases_equal=112 not_reported=none` | 28 evaluaciones muestreadas, un escenario |
| C3 contenido de depth y MV | verificado | `233934`<br>**Final:** `022112` | `ADDON_MV_SANITY ... equal=28`; `ADDON_DEPTH_SANITY frames=28 ... nonfinite=0 out_of_range=0 ... demo_counterpart=none` | las estadisticas de depth no tienen contraparte del demo |
| C4 recibe HUD-less y mascara | verificado | `233954`, `235227`<br>**Final:** `022132`, `020920` | `ADDON_HUD_OBSERVE ... paired=4 pointers_equal=2/2 hud_pixels=16320 addon_changed_min_pct=100 ... status=pass` | texturas etiquetadas por el demo (un juego no lo hace) |
| C5 logger limpio | verificado | todas las de la tabla<br>**Final:** todas las finales | `event=logger_shutdown dropped=0 file_write_failed=0 ... truncated=0`: 1 por log del add-on (19 por suite; `late-addon-resource` tiene dos logs) | - |
| C6 ciclo de vida con C1-C4 activos | verificado para resize y varios swapchains; límites en "C6 cerrado" | **Final:** `020920`, `021653` | `ADDON_LIFECYCLE case=resource-resize-dlss ... duplicates=0 features_created=3 releases=3 d3d11_devices=1 ... device_end_remaining=0`; `case=multi-swapchain ... features_created=1 releases=1 d3d11_devices=2` | fugas de handles no medidas en estos casos; swapchains y dispositivo secundarios sin `Present`; la copia tardía del add-on no llega a observar nada |
| K1 nucleo sin hooks | verificado | `234013`<br>**Final:** `022152` | `event=core_init config=1 state=1 hooks_installed=0 ... probes=29 iat_entries=487 changed_prologues=0 changed_iat=0` | no detecta hooks de vtable/COM |
| K2 crear y evaluar la feature DX11 | verificado | `234031`, `234236`<br>**Final:** `022919`, `022212` | `addon_upscale_create result=ok backend=fsr22 cycles=100 handles_before=923 handles_after=923`; `addon_upscale_eval_summary evaluates=2582 succeeded=2582 failures=0` | 320x180 a 640x360 (resize 400x225 solo en la suite activa) |
| K3 salida propia no trivial | verificado | `234236`<br>**Final:** `022212` | `quality=measured ... min_ratio=1.202797 margin=1.1`; control constante `stddev=0.000001,... nonfinite=0` | no mide calidad contra verdad de campo |
| K4 no interferencia | verificado en los 18 casos | `234306` frente a `235920`<br>**Final:** `024206` frente a `023551` | 18/18 en ambas; los eventos de la traza del demo en frames comunes (sin `frame_pacing`/`frame_timing`, punteros y duraciones normalizados) son iguales salvo un `gpu_sync_complete wait_ms` en `shader-bindings` | comparacion por script, no asercion del harness; dos pares de corridas (el segundo, con los binarios finales: `024206` frente a `023551`: 0 cuadros distintos en los 18 casos) |
| K5 estado D3D11 restaurado | verificado | `003328`, `003517`, `234306`<br>**Final:** `022542`, `022736`, `024206` | `state_probes=8 state_changed=none restore=swap sentinel=1`; `host_binds_per_present=23 addon_resources_on_host=0`; sin aislamiento FAIL | las Get* no lo reportan todo (ver E1.11c) |
| K6 build del proxy | verificado | build del cierre (sin run)<br>**Final:** build repetido el 2026-12-22 | `OptiScaler.vcxproj -> ...\x64\Release\OptiScaler.dll`, exit 0 | solo compila; no se ejecuta el proxy |

**C6, que estaba activo en cada caso de la suite activa `234306` (leido en sus logs del add-on):**

| Caso | C1-C3 (observador + lectura) | Evaluacion | C4 (HUD) |
|---|---|---|---|
| `resource-resize-dlss` | activos y ejercitados (1489 evaluaciones, 3 features) | activa | no |
| `resource-resize` | gancho instalado, 0 evaluaciones (TAA) | inactiva (`ADDON_UPSCALE_IDLE`) | no |
| `multi-swapchain` | gancho instalado, 0 evaluaciones (TAA) | inactiva | no |
| `late-addon-resource` (2 logs) | gancho instalado, 0 evaluaciones (TAA) | inactiva | no |

(Estado anterior a la parte 2; lo vigente está en "C6 cerrado".) No existe un switch que encienda el HUD observe fuera del selector `hud-observe` (excluyente con los selectores de resize/multi-swapchain/late), ni que haga usar DLSS a `multi-swapchain` o `late-addon-resource`. C1-C4 juntos solo se ejercitaron en `235227`, sin cambio de tamano ni varios swapchains. Las fugas no se miden en estos casos. **C6 no se declara cerrado.**

### C6 cerrado: ciclo de vida con C1-C4 y la evaluación activos (parte 2, 2026-12-22)

Código inicial: Sonnet 5.6. Revisión, corrección tras el double-check, corridas finales, lectura de logs y esta sección: Opus 5.6. Los ids sin fecha son `run-20261222-*`. **Binarios finales:** `OptiScaler.addon64` SHA256 `53e10f5343f6ac24...` y demo `0a7525b1ba029727...`; todas las corridas de la tabla de abajo los usan.

- **Selector nuevo** `-AddonLifecycleOnly` (implica `-AddonUpscaleActive`): `resource-resize-dlss`, `multi-swapchain` y `late-addon-resource` con DLSS, HUD y evaluación. La suite por defecto no cambia. Muestras de HUD cada 30 cuadros de 30 a 300, solo con las variables `*_HUD_EXTRA_FRAMES`.
- **Defecto encontrado y corregido** (`dllmain.cpp`, `AddonUpscaleEval.cpp`): el add-on liberaba la feature de escalado al destruirse un swapchain o un dispositivo ajeno. Tres versiones, cada una con su prueba:
  - Original: la liberaba al destruirse un swapchain secundario del mismo dispositivo (`010707`, FAIL).
  - Primer arreglo (add-on `cf9e041e...`): aún la liberaba al destruirse **otro dispositivo**. Lo encontró el double-check leyendo el código; se confirmó en vivo con una sonda nueva del demo (`020746`, FAIL: 2 creaciones en vez de 1).
  - Final: el dispositivo dueño lleva una marca (`SetPrivateData`) y solo se libera con él o con su último swapchain. Si el add-on no vio nacer el dispositivo, espera a `destroy_device` o a su propio cierre.
- ✅✅ 3/3 en `020920` y `021653`. Tras cada cambio de tamaño el add-on encuentra las texturas nuevas: 10 de 10 muestras emparejadas con el demo en puntero, tamaño y `hud_pixels`. Una creación de feature por tamaño, cada una con su liberación; un `addon_ngx_evaluate status=ok` por cuadro del demo; `resource_lifetime_device_end remaining=0`, también en el segundo dispositivo.
- ✅✅ Controles: sin etiqueta (`021836`) 0/3, `status=missing on frame 30`; sin etiqueta tras el cambio de tamaño (`021942`) falla solo el caso de resize, en el cuadro 150; sin observador (`022244`) 0/3: el harness informa `expected exactly one addon_upscale_eval_mode line, saw 0`, y la causa (`ngx_observer_not_enabled`) está en el log del add-on.
- ✅✅ **Aviso `ID3D11Device0 ... inconsistent (15)`:** era del demo; desaparece al soltar `hudState` antes de cerrar el dispositivo. El de `IDXGIAdapter0 (2)` sigue; causa no investigada.
- ⚙️ **Límites:**
  1. Los swapchains y el dispositivo secundarios se crean y destruyen dentro de un cuadro, sin `Present` ni evaluación: solo se prueba que no molestan a los principales.
  2. La copia tardía del add-on también vive dentro de un cuadro: solo se comprueba que se inicia y se cierra bien. La liberación con un add-on cargado tarde **no se ha ejecutado**; se revisó en el código, y depende de que ReShade avise con `destroy_device`. Tampoco se ha probado destruir dispositivos desde varios hilos: `AddonUpscaleEval` no tiene cerrojo propio.
  3. Los handles de la evaluación suben entre 5 y 81 (`020920`, `021653` y el control `021942`) y solo se informan: un par antes/después no separa una fuga del crecimiento del driver. La medida de fugas es la de `upscale-create`.
  4. C1-C3 se comprueban aquí por las aserciones de la evaluación, no por el emparejamiento de `ngx-observe`.
  5. En `late-addon-resource`, solo con este selector, la creación del recurso se busca por tamaño y formato, porque con DLSS la dirección se reutiliza.

**Corridas de cierre con los binarios finales**

| Run | Qué es | Resultado |
|---|---|---|
| `021155`, `021223`, `021233`, `021255`, `021304`, `021323`, `021331`, `021340` | ciclo y 7 selectores | 8/8 PASS |
| `023551` | suite completa, `shader-bindings` encendido | 18/18 |
| `022112`, `022132`, `022152`, `022212`, `022919` | `ngx-observe`, `hud-observe`, `core-init`, `upscale-eval`, `upscale-create` | PASS |
| `024206` | suite completa con `-AddonUpscaleActive` | 18/18 |
| `022542` / `022736` | `all-target-bindings` activo con centinelas / además sin aislamiento | PASS / FAIL intencionado (`changed=cs_cb_range,om_uav`) |
| `022340`, `022400`, `022419`, `023331`, `022439`, `023125` | controles: NgxObserveOff, HudNoTag, CoreInitOff, UpscaleCreateOff, UpscaleEvalOff, UpscaleCreateLeak | los 6 FAIL por su razón propia |
| `022459` | control `-DiagnosticHideDlss` sobre el ciclo | FAIL intencionado (`aa_fallback`) |

- Las corridas `010919`..`014532` (add-on `cf9e041e...`) son del primer arreglo y quedan como historia. En `014104` faltó la opción de los centinelas: sin ellos el control pasa sin comprobar nada.
- **K4 con los binarios finales:** `024206` frente a `023551`: 0 cuadros distintos en los 18 casos. Control del comparador: con un solo valor alterado en una copia, señala 1 cuadro.
- Golden (sin refrescar): `strict_diff=0` en el ciclo y en la suite. `Test-LogSchema`: `SCHEMA_OK` en las 29 corridas, tras registrar los dos eventos de la sonda nueva. Build del proxy: exit 0, y el `.addon64` conserva su SHA256.
- Mutaciones (en tres grupos, con el harness final): `killed=212/212 controls_pass=16/16 hung=0` (14 controles de línea base y 2 mutaciones de control).
- **Double-check** (Sonnet 5.6): dos verificadores en frío y una re-verificación. Encontraron el segundo caso del defecto de la feature y varias frases inexactas de este mapa; corregido. La re-verificación confirmó código, corridas y K4; sus correcciones de texto las comprobó después Opus 5.6.
- **Lectura:** mecánica completa (`read_all_logs.py --brief --baseline`, unos 15,4 millones de líneas) + manual de lo destacado. Frente a la corrida equivalente anterior solo aparecen los eventos de la sonda nueva y, al cerrar su dispositivo, los avisos de ReShade `ID3D11Device0 (1)` e `IDXGIFactory0 (3)`: salen igual con el binario anterior (`020746`) y sin ninguna feature creada (`022244`), así que son de la sonda y no del add-on. Todos los `logger_shutdown` limpios.

### D6 ampliado con RenderDoc (2026-12-22, Opus 5.6)

Pedido por el usuario: una prueba única, al principio con 3 intentos como máximo y después con 6; se usaron 3. Herramienta: `DEMO\tools\HARNESS_EXTRACT_FOR_UNIQUE_TEST.ps1` (extracto de la V3; no forma parte de ninguna suite). Genera una copia modificada de `renderdoc_identity_oracle.py` en la carpeta de la corrida; el original no cambia.

- **Método nuevo (`DEPTH_OWNER`):** RenderDoc lee la profundidad tras cada draw de `GBufferFill`; el último draw que cambia un píxel es su autor. Solo se comparan píxeles donde un único fragmento coincide en profundidad (`count==1` en el mapa del demo): en esas vistas son los 57 600, así que un segundo draw con la misma profundidad queda descartado. Un draw que escribiera color sin cambiar la profundidad solo lo detectarían las muestras de `PixelHistory`. El triángulo sale de `PixelHistory` (unos 0,2 s por píxel), por eso va por muestra.
- ✅✅ Directa (captura de `081540`, mapa DLSS de `run-20261221-074830`): 57 600/57 600, los 68 draws visibles de 95. Triángulos: `005513` 300/300 (los 68 draws) y `005839-s3` 1 063/1 063; 1 325 pares distintos sumando ambas.
- ✅✅ Inversa (captura nueva en `005706`, mapa DLSS de `run-20261221-075024`): 57 600/57 600, los 88 draws visibles de 117. Triángulos: `005706` 145/145 (los 88 draws) y `010226-s3` 1 270/1 270; 1 397 pares distintos. La captura equivale a la referencia: `points=446/446 point_diff=0 jitter_common=70 jitter_diff=0 reshade_modules=0`.
- ✅✅ Controles negativos: `ShiftX` (`005709`) FAIL con 2 657 desacuerdos de draw; `SwapHash` (`005715`) FAIL con exactamente 2.
- Límites: el triángulo no se comprueba en todos los píxeles; la definición del hash de draw está replicada en Python (como en E1.7b); los draws tapados no tienen píxeles que comparar; NGX no arranca bajo RenderDoc, así que la captura es TAA, aunque el mapa con el que coincide sale de corridas DLSS; `ambiguous`/`background` siguen sin ejercitarse.
- Se hicieron con el demo anterior (`b77eb823...`) y no se repitieron: los cambios posteriores del demo son opt-in o de cierre y no tocan la pasada `GBufferFill`.
- Estas corridas no tienen log del add-on (van sin ReShade), así que `logger_shutdown` no aplica.

### Como se leyo cada log

- **Ninguno se leyo linea a linea en este cierre.** Metodo aprobado por el usuario el 2026-12-21 como excepcion: lectura mecanica completa + manual parcial.
- Lectura del hilo principal (Opus 5.6): un script recorrio todas las lineas de las corridas de la tabla de cierre (20 029 301) y de las 17 corridas con FAIL de E1.11c (9 336 109; 15 con resultados). Agrupa por evento, campos y estado; da minimo y maximo de cada campo numerico, todas las lineas de los tipos con 3 apariciones o menos, inicios y cierres. A mano se leyo un ejemplo de los tipos del add-on, del nucleo y del demo (recortados a 330-430 caracteres); en `ReShade.log`, sobre todo avisos y errores. Puede escapar una rareza con formato, valores y orden normales.
- Resultado: todos los logs del add-on cierran con `logger_shutdown` limpio, salvo `192448` (caida `0xC0000008` ya explicada en E1.11c; es la unica salida anomala de ese tipo entre todas las corridas guardadas).
- **Dato nuevo:** en `003648` (TAA, 640x360) hay 4 empates reales con `distinct_primitive=1` (capas 1, 5 y 6; 11 276 empates en la capa 1). A 320x180 son 0. La frase "no hay empates reales en Sponza" solo vale para 320x180; el efecto de esos 4 pixeles no se investigo.
- Lectura mecanica completa: `Get-RunSummary.ps1` en las corridas B1-B3, `235920`, los 6 controles y los 3 de `2026-12-22`; escalado `NEEDS_FULL_READ` solo en los FAIL intencionados (`235259`..`235622`, `003517`, `003648`).
- Plantillas de linea: un script leyo todas las lineas de todos los `.log`/`.txt` de cada corrida y agrupo por plantilla. El worker leyo las 288 plantillas de los 6 controles negativos (un ejemplo por plantilla, primeros ~170 caracteres; los `.ini` no entran) y, del resto, solo las que casan con error/aviso. Tabla de tamano, lineas y plantillas por archivo: `harness-runs\metrics-E1.13-logs.tsv`.
- Avisos vistos en `ReShade.log`: `ID3D11Device0/1 ... inconsistent (15)` en `233308`, `233954`, `235227` y `235317` (los cuatro casos con HUD), e `IDXGIAdapter0 ... inconsistent (2)` en muchas corridas. No hacen fallar ningun caso. El de `ID3D11Device` era del demo y se corrigio en la parte 2 (ver "C6 cerrado"); el de `IDXGIAdapter0` sigue sin investigar.

### Lo que hereda la Etapa 2

> Uso previsto (2026-12-22): entrada de la sesión de planificación de la Etapa 2, `STAGE2_HANDOFF-NEXT_STEPS.md`.

- **Validado (solo en el demo, RTX 5070, ReShade 6.8, DX11 x64):** gancho sobre `NVSDK_NGX_D3D11_EvaluateFeature` (punteros, parametros y contenido de depth/MV); init minima del nucleo sin hooks; crear, evaluar y liberar FSR 2.2 DX11 desde el add-on hacia una textura propia; aislamiento de estado con `SwapDeviceContextState`; recreacion al cambiar de tamano; localizacion de HUD-less y mascara **etiquetadas**.
- **Convenciones:** color `R16G16B16A16_FLOAT` (10; `R8G8B8A8_UNORM` sin medir calidad), depth R24G8 (44), MV R16G16_FLOAT (34), render 320x180 dentro de texturas 640x360 (leer subrect), escala MV/pre-exposicion 0 = 1.0, flags de creacion leidos del bloque de evaluate (0x3: HDR, MV de baja resolucion; depth no invertido), opt-ins `OPTISCALER_ADDON_*` apagados por defecto.
- **Limites:** una escena sintetica y un equipo; un device, contexto inmediato y un hilo; camara FSR por defecto del nucleo (FOV 60, far 100000); cada liberacion bloquea ~0,5 s el hilo de render; creacion cientos de veces probada solo en `upscale-create`; el censo de handles tiene las formas de fuga descritas en E1.11c y arriba.
- **No probado fuera del demo:** juegos reales (sin DLSS nativo, sin etiquetas de HUD, reversed-Z), otros add-ons de ReShade, varios swapchains o dispositivos que presenten a la vez, recreacion del device con la evaluacion activa, otras GPUs/drivers, x86 e IPC, DX9/DX10/DX12/Vulkan y FG (E1.14/E1.15).

## E1.14 - Trabajo previo con el proxy (2026-12-23) ⚙️ (NO es evidencia de cierre ni prueba del add-on)

Medido por Opus 5.6 con OptiScaler como **proxy** (`dxgi.dll`) + `ReShade64.dll`, demo DX11 1600x900, un proceso limpio por variante. Datos en `%TEMP%\opti-panel\medidas` (temporal). El demo se limita a 240 fps y mide unos 222.

- **Upscalers, backend real segun el log:** `dlss`, `dlss_12`, `fsr22`, `fsr31`, `ffx_12` (FSR 3.X), `fsr22_12`, `fsr21_12` y `xess_12` crearon el pedido. `xess` nativo: `xessD3D11CreateContext error: Unsupported Device` y caida a FSR 2.2.1. Calidad de imagen: sin medir (E1.14a/b).
- **Fallo 1 (corregido):** con `OverrideVsync`, `Dx11wDx12SC::ResizeBuffers` pasaba al swapchain DX11 oculto los flags del juego sin `ALLOW_TEARING`; DXGI devolvia `80070057`, el demo no presentaba y moria al cerrar (`0xC0000409`). Arreglo: `KeepTearingFlag` en `with_dx12\dx11_with_dx12_sc.cpp`.
- **Fallo 2 (corregido):** XeFG sin tearing queda atado al refresco (monitor a 120 Hz: 120,0 base y 240,0 presentados en PresentMon; 64/128 en otra corrida). FSR-FG ya presenta con tearing por su cuenta. Arreglo: el puente crea el swapchain de XeFG con `ALLOW_TEARING` y lo pide si el juego presenta sin V-Sync. Despues: 222/444. Control con `ForceVsync=true`: 60/120. FSR-FG: 222/444, sin cambio.
- **Tearing de XeFG solo en ventana, medido (2026-12-23, sesion `d8bbd1dc`, proxy `ff56fd71...`):** ventana 222,9 base / 445,8 presentados; `ForceVsync=true` 60,0 / 120,0; todos con `exit=0`.
- **XeFG a pantalla completa exclusiva:** 224,6 / 224,6, sin frames generados. Causa en el log: `Interpolation is not supported in fullscreen mode` (limite de `libxess_fg.dll` 1.3.1). Con `[XeFG] ForceBorderless=true` (opcion que ya trae OptiScaler, apagada por defecto): 222,7 / 445,3. FSR-FG a pantalla completa, sin opcion: 222,2 / 444,5. A tener en cuenta en el panel de E1.14e.
- **Pendiente:** al cerrar, XeFG avisa `Swap Chain reference counter is not 0`; ya salia antes de los cambios.
- **E1.14-prep:** V3 archivado en `DEMO\archive\V3-pre-E1.14\` (22 archivos, `V3_HASHES.txt`). Lector: `ReadAllLines` en `Harness.Case.Load.ps1`; `-ReplayDir` con salida identica en `022542` (1309 a 597 MB, 94 a 68 s) y `023551` (1190 a 442 MB, 109 a 87 s).

## E1.14-prep - "Autor de cada pixel" (2026-12-23) ✅✅

Metodo: el add-on (`OPTISCALER_ADDON_DEPTH_OWNER=1`, `AddonDepthOwner.cpp`) lee la profundidad y el render target 0 tras cada draw de la pasada G-buffer original del frame 120; el ultimo draw que cambia un pixel es su autor. `DEMO\tools\Test-AddonDepthOwner.ps1` lo compara con el mapa de identidad del demo. DLSS real, sin RenderDoc. Add-on `e9e95f05...`, demo `dbb650cc...`.

| Corrida (`run-20261223-*`) | Render | Vista | Iguales | Draws con pixeles | Control `-ShiftPixels 1` |
|---|---|---|---|---|---|
| `094330` | 320x180 | directa | 57 600 / 57 600 | 68 de 95 | FAIL, 2 828 distintos |
| `094357` | 320x180 | inversa | 57 600 / 57 600 | 88 de 117 | - |
| `094426` | 640x360 | directa | 230 400 / 230 400 | 70 de 95 | FAIL, 6 747 distintos |
| `094519` | 640x360 | inversa | 230 400 / 230 400 | 89 de 117 | - |

- **Total: 576 000 de 576 000.**
- **Fallos previos, conservados:** `093731` no capturo nada (el codigo esperaba 5 render targets; la pasada usa 4). `094011` y `094104` (version que solo miraba la profundidad) dieron 1 pixel distinto cada una: `(138,290)` y `(431,163)`, ambos marcados `A` (ambiguo, 2 fragmentos) por el demo. Son empates de profundidad: el segundo draw pinta encima sin cambiar la profundidad. Se corrigio leyendo tambien el color, sin relajar la comparacion.
- **Limites:** draws, no triangulos; no distingue un draw con la misma profundidad **y** el mismo color; independencia parcial (la referencia sale del demo); solo este demo, frame 120 y profundidad de 24 bits.
- **Mutaciones** con el lector `ReadAllLines`: `killed=212/212 controls_pass=16/16 hung=0` (1585 s, `-Throttle 2`).
- **Harness:** `OPTISCALER_HARNESS_WINDOW=<ancho>x<alto>` (opcional) cambia la ventana del demo; sin ella, 640x360. Se anadio despues de las mutaciones: solo afecta al lanzamiento real, no a `-ReplayDir`.

## E1.14-prep - Cierre (2026-12-23, sesion `d7d88c35`, Opus 5.6)

Binarios de todas las corridas `run-20261223-094330` en adelante: add-on `e9e95f05...`, demo `dbb650cc...`.

| Comprobacion | Resultado |
|---|---|
| Regresion `regression-20261223-094645.md` | 10/10 OK; suite `094904` 18/18 |
| `ngx-observe` `095447`, `upscale-eval` `095507` | PASS; `strict_diff=0` frente a `022112` y `022212` |
| Suite con `-AddonUpscaleActive` `095538` | 18/18; frente a `024206`, `strict_diff=8` |
| `Test-LogSchema`, 22 corridas `20261223-*` | `SCHEMA_OK` en las 22 |
| Proxy (`/p:OptiScalerFrontend=Proxy`, K6) | compila, 0 errores, `af2f3caf...`; el `.addon64` conserva su SHA256 |
| Higiene (`Test-RepoHygiene -Changed`) | `HYGIENE_OK files=32` |

Lectura mecanica completa + manual de lo destacado (corridas `094330` a `095538`). Lo destacado, explicado:

- **`strict_diff=8` de `095538`:** todas en `all-target-bindings`, 27 muestras en vez de 28. Se muestrea cada 120 cuadros y la corrida acabo en el 2672, sin llegar al 2760; la referencia acabo en el 2820.
- **`addon_ngx_evaluate present=0` (referencia: 1):** son los cuadros de carga que el demo presenta antes de la escena, distintos en cada arranque (0, 1 o 2 en `095447`, `022112` y `233934`). `frame=1` no cambia.
- **Vista inversa (`094834`, `094357`):** el empate `(122,135)` y la diferencia A2C `(32,106)` ya salian en corridas anteriores. Frente a `run-20261221-075024` (misma vista) no hay tipos nuevos ni ausentes, salvo los de la herramienta.
- **640x360 (`094426`, `094519`):** no hay corrida anterior buena de ese tamano con DLSS; se compararon con el ciclo de 320x180, asi que los cambios de tamano y de cantidad no dicen nada.
- **Handles de la suite activa:** crecen entre 25 y 60 por caso (antes entre 2 y 58). El total del proceso no sirve para juzgar fugas (hilos del driver); el censo por tipo es el de `upscale-create`, que **no se repitio** con este binario. `AddonUpscaler.cpp` y `AddonUpscaleEval.cpp` no han cambiado.
- **Riesgos menores vistos por el verificador (sin arreglar):** si un juego crea su swapchain en pantalla completa exclusiva y luego pasa a ventana, XeFG no recibe el flag de tearing y sigue atado al refresco (revisar en E1.14b/d). Un log del add-on vacio ya no da `$null`, pero `Harness.Assert.Generic.ps1` lo rechaza igual por falta de `logger_shutdown`.
- **Lector:** `ReadAllLines` baja la RAM, pero sigue cargando el archivo entero; no es lectura en flujo.

## E1.14a - Backends nativos DX11 en el add-on (2026-12-23, sesion `42aee7cd`, Opus 5.6 + worker Sonnet 5.6)

El add-on elige el backend con `OPTISCALER_ADDON_UPSCALER` (`fsr22`, `fsr31`, `dlss`, `dlssd`, `xess`) y, solo en `dlss`, el preset con `OPTISCALER_ADDON_DLSS_PRESET` (A-O). Sin la variable sigue siendo FSR 2.2. En V3: `-AddonUpscaleEvalOnly -AddonUpscaler <x> [-AddonDlssPreset <letra>]`. La linea `addon_upscale_backend` (solo cuando se pide un backend) sale del objeto creado, no de lo pedido; si no coinciden, la corrida falla. `unified-dx11-harness.ps1 -StageOverlay <carpeta>` copia archivos extra junto al demo y registra su version y SHA256 (se uso para `nvngx_dlssd.dll`).

Tabla en frio: un proceso limpio por variante, 320x180 a 640x360, corridas `run-20261223-*`, binarios congelados (add-on `c389b90d...`, demo `bb51bda3...`).

| Variante pedida | Backend y version reales | Corrida | Resultado | `dlss_mad` | Causa / arreglo |
|---|---|---|---|---|---|
| (sin variable) | FSR 2.2 | `144127` | PASS | .000251-.001151 | - |
| `fsr22` | FSR 2.2.1 | `144157` | PASS | .000251-.00115 | - |
| `fsr31` | FSR 3.1.2 | `144228` | PASS | .000227-.00111 | - |
| `dlss` | DLSS 310.9.16 | `144251` | PASS | 0 | arreglado: el demo apaga NGX antes de destruir su swapchain y el add-on liberaba despues (caida `131149`); ahora libera en el `Shutdown` de NGX |
| `dlss` J / K / L / M / F | DLSS 310.9.16 | `144314` / `144337` / `144359` / `144422` / `144444` | PASS | 0 | preset pedido, **sin diferencia observada**; causa probable, sin comprobar: el perfil global de NVIDIA (abajo) |
| `xess` | - | `144507` | FAIL | - | `xessD3D11CreateContext error: Unsupported Device`. Limite de Intel: XeSS en DX11 solo funciona en su hardware (`xess_d3d11.h`). Alternativa: `xess_12` (E1.14b) |
| `dlssd` (Ray Reconstruction) | - | `144526` | FAIL, rechazado sin caida | - | fallo de la DLL de NVIDIA (abajo). Alternativa: DX12 (E1.14b) |

- **`dlss_mad`** es la diferencia media con el DLSS del propio demo. 0 significa que las muestras son iguales, lo esperado con el mismo modelo y las mismas entradas; no mide calidad.
- **Presets:** el perfil global del driver de este PC tiene activada la sustitucion de DLSS-SR (`0x10E41E01=1`) con el preset "Latest" (`0x10E41DF3=0x00FFFFFF`); leido con NVAPI, sin cambiarlo. Que el add-on escribe el preset pedido consta en el log del nucleo. **No se ha comprobado que un preset cambie la imagen**: haria falta desactivar esa sustitucion, decision del usuario.
- **Ray Reconstruction en DX11:** la creacion funciona, pero la primera evaluacion se cae con `0xc0000005` en `160_E658700.bin+0xc4ff2` (DLSS-RR 310.9.16): puntero nulo dentro de `NGXCubinD3D11::MarkBufferResourceAsAccessWrittenD3D11`. Pasa igual con el G-buffer real del demo (`OPTISCALER_DEMO_DLSSD_GUIDES=1`), y **tambien en un programa minimo con el SDK oficial, sin add-on, ReShade ni demo**, en seis configuraciones; DLSS-SR funciona en ese programa. Prueba: `..\E1.14-downloads\ngx-dx11-minimal-test\RESULT.txt`. Solo se probo esta version, este driver (`_nvngx.dll` 32.0.16.2147), esta GPU y con la sustitucion de DLSS-RR del driver activada (`0x10E41E02=1`, preset "Latest"): el modulo que se cae es el que carga el driver desde `ProgramData`, no la `nvngx_dlssd.dll` entregada. **Repetido el 2026-12-23 con esa sustitucion desactivada** (perfil del driver solo para las pruebas, `app-archive\nvidia-test-profile`): el programa minimo se cae igual, ahora dentro de la DLL entregada (`nvngx_dlssd.dll+0xc0ea2`), con 310.9.16 y con 310.9.1.
- **Bloqueo:** el add-on rechaza `dlssd` antes de llamar a NGX (`dlssd_dx11_blocked`) y el demo sigue hasta el final. `OPTISCALER_ADDON_DLSSD_DX11_FORCE=1` (`-AddonDlssdForce`) lo quita para probar versiones futuras. Forzado y sin los datos del G-buffer, da `missing_dlssd_inputs` sin llamar a NGX (`144018`); forzado y con ellos, se cae (`144052`).

| Comprobacion | Resultado |
|---|---|
| Regresion `regression-20261223-144601.md` | ciclo y 7 selectores PASS; suite `144749` 18/18; golden `strict_diff=0` |
| `ngx-observe` `145325`, `hud-observe` `145345`, `core-init` `145404`, `upscale-create` `145422` | PASS |
| Suite con `-AddonUpscaleActive` `145627` | 18/18; golden `strict_diff=26`: solo recuentos de muestras, una menos en cada recuento que difiere (28 en vez de 29, o 27 en vez de 28), en 3 casos: `objects-dlss-camera`, `frame-correlation`, `all-target-bindings` |
| Mutaciones / replay de `095507` | 225/225, controles 19/19, colgadas 0 / PASS |
| Esquema / higiene | `SCHEMA_OK` en 25 corridas / `HYGIENE_OK files=16` |
| Proxy (`/p:OptiScalerFrontend=Proxy`) | compila (`e65f31df...`) |

- **Caidas conservadas:** `131149` (orden de cierre de NGX, arreglada); `131755`, las de la ronda 2 (13:55-14:35) y `144052` (Ray Reconstruction).
- **Lectura:** mecanica completa + manual de lo destacado, cada corrida frente a una buena del mismo caso.
- **Limites:** una escena y una resolucion de entrada y salida; `dlssd` nunca ha dado imagen, asi que sus comprobaciones de contenido y calidad no se han ejercido; no se ha probado un juego que apague NGX y lo vuelva a iniciar (si ademas recarga `_nvngx.dll`, el add-on podria quedarse con punteros viejos); `OnHostNgxShutdown` no captura excepciones de C++, por endurecer al empezar E1.14b; la especular del demo es F0 y no la que pide la guia de NVIDIA.

## E1.14b1 - Upscalers DX12 por el puente DX11->DX12 (2026-12-23, sesion `42aee7cd`, Opus 5.6 + worker Sonnet 5.6)

`OPTISCALER_ADDON_UPSCALER` acepta ademas `fsr21_12`, `fsr22_12`, `ffx_12`, `xess_12`, `dlss_12` y `dlssd_12`; en `ffx_12`, `OPTISCALER_ADDON_FFX_INDEX` elige la version de la DLL. En V3: `-AddonUpscaler <x>_12 [-AddonFfxVersion <n>]`, con `-AddonUpscaleEvalOnly` o `-AddonUpscaleCreateOnly`. La salida sigue en una textura propia, sin presentar. `dlssd_12` usa una clase nueva (`DLSSDFeature_Dx11On12`): OptiScaler no tenia Ray Reconstruction por este puente.

Tabla en frio: un proceso limpio por variante, 320x180 a 640x360, corridas `run-20261223-*`. "Ratio" = mejor escalado trivial / `dlss_mad`; se exige 1.1. "Ciclos" = 100 veces crear, evaluar, liberar y desmontar el puente.

| Variante | Version y modulo reales | Imagen | `dlss_mad` | Ratio en 1920 | Ciclos |
|---|---|---|---|---|---|
| `dlss_12` | 310.9.16, `nvngx_dlss.dll` | `195746` PASS | 0 | - | `203707` PASS |
| `dlssd_12` | 310.9.16, `nvngx_dlssd.dll` | `195813` PASS | .000136-.000914 | 1.539 | `204501` PASS |
| `ffx_12` indice 0 | 3.1.6, `amd_fidelityfx_upscaler_dx12.dll` | `195658` PASS | .000229-.001057 | 1.544 o mas | `201017` PASS |
| `ffx_12` indice 1 | 2.3.4, misma DLL | `195722` **FAIL** (1920) | .001454 en 1920 | 0.958 | `201223` PASS |
| `fsr22_12` | 2.2.1, add-on | `195548` **FAIL** (1920) | .001396 en 1920 | 0.986 | `200359` PASS |
| `fsr21_12` | 2.1.2, add-on | `195611` **FAIL** (1920) | .002234 en 1920 | 0.610 | `200605` PASS |
| `xess_12` | 2.0.2, `libxess.dll` | `195634` **FAIL** (1920) | .001350 en 1920 | 1.004 | `200811` PASS |

- **Los cuatro FAIL de imagen, causa NO demostrada:** crean el backend pedido, escriben la salida entera y superan todas las demas comprobaciones (verificado en copias: cambiando solo ese valor, las cuatro pasan). Solo falla "parecerse al DLSS del demo mas que un escalado trivial" en el 1920. El criterio no se ha cambiado. Indicios de que el criterio no sirve para otros algoritmos: DLSS con los presets F, J y K falla en el mismo punto (abajo), y `dlss_12` da `dlss_mad=0`, luego las entradas que usa DLSS llegan bien por el puente (no prueba como las usan FSR y XeSS). En contra: `fsr22` nativo pasa (ratio 1.206) y `fsr22_12` no; su `dlss_mad` en ese fotograma es un 20 % mayor (.001396 frente a .001156) y se repite en todas las corridas. Hipotesis sin probar: otras permutaciones de shader en DX12. Pendiente: referencia con supermuestreo del mismo fotograma (aprobada por el usuario).
- **Presets de DLSS, con el perfil de pruebas de NVIDIA (sustituciones desactivadas):** ahora cambian la imagen. M da `dlss_mad=0`, igual que el valor por defecto; F, J, K y L difieren. Pasan L (`200218`) y M (`200241`); F, J y K fallan solo en el fotograma 1920 (`200111`, `200134`, `200156`). `dlss_12`: M pasa (`200331`), J falla igual (`200304`). Con las sustituciones activadas (E1.14a) todos daban 0: apoya que el driver los anulaba.
- **Puente:** mismo adaptador, 0 referencias al cerrar en el dispositivo y la cola. Sin cambios en los 8 prologos de sistema vigilados ni en los exports de `libxess.dll` y de la DLL de FSR (medido una vez, al quedar listo el puente); las DLL de NVIDIA no se midieron. Al listar versiones, `ffx_12` instalaba detours en el driver de AMD (`amdxc64`, por la iGPU): desactivado en modo puente, con asercion y mutacion.
- **Pendientes de E1.14a cerrados:** `OnHostNgxShutdown` captura excepciones; si el juego recarga `_nvngx.dll`, el add-on lo registra y no vuelve a arrancar sobre ella, pero la liberacion aun puede usar punteros viejos (limite 3). Ninguno de los dos casos se ha provocado en una corrida.
- **Censo de handles, tolerancias nuevas, solo a la baja (las anteriores de `IoCompletion` +1 y de los hilos del driver no cambian):** `File` -1 unicamente si el log nombra `ShadowPlay\CaptureCore.log`. En `203707` ese archivo se cerro en el ciclo 54 sin que el total bajara; que fuera el mismo en `201428` (-1, sin nombres, sigue en FAIL) es una inferencia, y ninguna corrida real ha usado aun esta tolerancia; `Event` -1, de dueno sin identificar (tambien con el add-on de E1.14a, `194903`); en el puente, ademas, `Event` hasta -6, `Thread` -5, `Semaphore` -1 y `Timer` -1. `202038` (`dlssd_12`) queda en FAIL: subida unica en el ciclo 43, al cargarse `CoreUIComponents.dll`; no se repitio en `204501` y puede volver. **Punto ciego:** un crecimiento menor que la bajada tolerada de su tipo no se ve (probado: +2 `Event` o `Thread`, +1 `Semaphore` o `Timer`). `204501` ya llega a `Thread` -5, el limite.

| Comprobacion | Resultado |
|---|---|
| Variantes ya cerradas | sin variable `195841`, `fsr22` `195913`, `fsr31` `195945`, `dlss` `200009` PASS; `xess` `200032` y `dlssd` `200052`, FAIL esperado (limites de E1.14a) |
| Regresion `regression-20261223-205112.md` | 9/9 pasos; suite `205259` 18/18. Golden: ciclo `strict_diff=0`; suite `strict_diff=8` sin tolerancia (una evaluacion mas en `mode-transitions`, 13 en vez de 12) y 0 con `-FrameCountTolerance 1` |
| `ngx-observe`, `hud-observe`, `core-init`, `upscale-create` (`205933`) | PASS |
| Suite con `-AddonUpscaleActive` `210138` | 18/18 |
| Mutaciones | 254/254 y controles 22/22; tras el double-check, endurecidos la tolerancia `File` y el motivo del control 0x0: repetidas las del censo y del puente y anadidas 3 (257 en total). Los ciclos del puente y `205933` se repitieron en modo replay con el harness final, posterior a las corridas |
| Esquema / logs / higiene | `SCHEMA_OK` en 41 / 41 corridas leidas por script / `HYGIENE_OK files=28` |
| Proxy (`/p:OptiScalerFrontend=Proxy`) | compila (`64bb4f85...`) |

- **Binarios:** add-on final `ea09d4ba...`. Las corridas de imagen y cinco de ciclos usan el anterior, `e35ef7c8...`; el unico cambio posterior del add-on es el registro de archivos del censo, que solo actua en `upscale-create`.
- **Limites, por arreglar al empezar E1.14e1:** (1) si la GPU no termina en 5 s, el puente se desmonta igualmente; (2) si falla la preparacion de los datos de Ray Reconstruction, pueden quedar punteros del fotograma anterior en el bloque de parametros; (3) si el juego descarga `_nvngx.dll` sin apagar NGX, liberar `dlss*` llamaria a codigo que ya no existe; (4) texturas de prueba sin liberar si el dispositivo se destruye a mitad de los ciclos (solo en `upscale-create`). Ninguno se ha visto en una corrida.
- **Otros limites:** una escena y una resolucion; umbrales de `_12` copiados de FSR 2.2; no se comparo la salida N con las referencias N-1 y N+1; ReShade ve y envuelve el dispositivo DX12 del add-on.

## E1.14e1 - Add-on usable en DX11: salida visible, panel y eleccion de upscaler (2026-12-24, sesion `42aee7cd`, Opus 5.6 + workers Sonnet 5.6)

Alcance aprobado por el usuario (2026-12-23): la imagen del add-on llega al juego, con vuelta a la imagen original si algo falla; ajustes en la configuracion de ReShade; opciones de creacion tomadas de la creacion NGX del juego; panel en ReShade; el cambio de upscaler se aplica al reiniciar. Sin FG, HDR, x86 ni juegos sin DLSS. Corridas `run-20261224-*` salvo que se indique. Add-on que se entrega: `455e370f` ("Pasada de cierre definitiva"). Las tablas siguientes, hasta "Repeticion", son del binario anterior `523c65de...57dd` (Proxy `713e6bbb...4f07`).

**Que hace:** tras una evaluacion NGX correcta del juego, el add-on copia su imagen a la textura de salida de DLSS y restaura el estado D3D11. Si falla, no toca la salida y registra el motivo. Por defecto usa FSR 3.1.2 nativo (decision del usuario, 2026-12-24). Si el upscaler elegido no carga, se rechaza (`backend_mismatch`) y queda la imagen original: no hay cambio automatico a otro.

### Imagen visible y calidad

"Visible": el harness comprueba en los fotogramas 120, 240, 480, 960 y 1920 que la salida del juego pasa a ser la del add-on. Las dos ultimas columnas dan el error del mejor escalado trivial dividido por el error del upscaler (mas de 1 = mejor que todos los triviales). Criterio antiguo: cercania al DLSS del demo, exige 1.10 (`nj` = no juzgado, sin contraste). Criterio nuevo: cercania a una referencia de 64 muestras por pixel, exige mas de 1, fijado antes de ver resultados.

| Variante | Visible | Capas DirectX | Antiguo 120 / 240 / 1920 | Nuevo 120 / 240 / 480 / 960 / 1920 |
|---|---|---|---|---|
| fsr22 (2.2.1, DX11) | `042139` PASS | `045136` PASS, con errores #361 y #2097372 | `050320` PASS 1.42 / 1.51 / 1.20 | `083434` FAIL 1.11 / 1.17 / 1.32 / 1.31 / 0.08 |
| fsr31 (3.1.2, DX11, por defecto) | `042055` PASS, `042230` PASS | `045054` PASS | `050422` PASS 1.56 / 1.63 / 1.21 | `083528` FAIL 1.29 / 1.34 / 1.36 / 1.39 / 0.05 |
| dlss (310.9.16, DX11) | `042602` PASS | `045515` PASS | `050507` PASS, identica al juego | `083857` FAIL 1.47 / 1.45 / 1.63 / 1.73 / 0.05 |
| fsr21_12 (2.1.2, puente) | `042312` PASS | `045227` PASS | `050700` FAIL 1.54 / 1.61 / 0.62 | `083610` FAIL 1.24 / 1.29 / 1.33 / 1.32 / 0.03 |
| fsr22_12 (2.2.1, puente) | `042354` PASS | `045309` PASS | `050743` FAIL 1.41 / 1.48 / 0.99 | `083652` FAIL 1.15 / 1.21 / 1.33 / 1.33 / 0.07 |
| ffx_12 (3.1.6, puente) | `042437` PASS | `045351` PASS | `050826` PASS 1.54 / 1.61 / 1.64 | `083734` FAIL 1.30 / 1.35 / 1.36 / 1.40 / 0.04 |
| ffx_12 indice 1 (2.3.4, puente) | sin corrida propia | sin corrida | `051053` FAIL 1.42 / 1.49 / 0.95 | `084028` FAIL 1.14 / 1.21 / 1.33 / 1.33 / 0.07 |
| xess_12 (2.0.2, puente) | `042520` PASS | `045434` PASS, aviso #971 | `050912` FAIL 1.78 / 1.76 / 1.00 | `083816` FAIL 1.42 / 1.45 / 1.40 / 1.42 / 0.40 |
| dlss_12 (310.9.16, puente) | `042641` PASS | `045554` PASS | `050955` PASS, identica al juego | `083936` FAIL 1.46 / 1.46 / 1.63 / 1.72 / 0.05 |
| dlssd_12 (Ray Reconstruction, puente) | `042735` PASS | `045649` PASS | `051136` PASS 2.56 / 2.43 / 1.55 | `084110` FAIL 1.79 / 1.79 / 1.63 / 1.72 / 0.13 |
| DLSS del propio demo, add-on apagado | no aplica | no aplica | no aplica | `083357` FAIL 1.46 / 1.46 / 1.63 / 1.73 / 0.05 |

**Lectura:** con la referencia, las 10 variantes y el DLSS del demo superan a todos los escalados triviales en 120, 240, 480 y 960, y todos fallan en 1920. El veredicto literal del criterio es FAIL para todos y asi queda: no se ha ajustado nada. En 1920 la camara ya salio de Sponza (x=19.19) y no hay bordes ni detalle que reconstruir: solo se ve cielo liso, que se oscurece hacia abajo hasta una franja negra, y un bilineal compensado es casi exacto (0.000072). Los cuatro fallos del criterio antiguo son de ese mismo fotograma. Sin explicar: por que las salidas temporales conservan alli un error de 0.0002 a 0.0023, entre 2.5 y 32 veces el de ese bilineal; no se descarta un defecto real sobre el cielo.

- `dlss` y `dlss_12` se hacen visibles con `force_reset`, porque sin el dan una imagen identica a la del juego y la copia no se distingue. Sus valores nuevos se midieron sin `force_reset`: miden el DLSS del juego. En esas dos corridas (`083857`, `083936`) el harness se detuvo antes, porque la copia no se distinguia de la imagen del juego, y no llego a juzgar la referencia: su FAIL en 1920 sale de aplicar el criterio a los valores del log.
- **Control de la referencia:** 16 frente a 64 muestras queda por debajo de todo trivial en los 5 fotogramas; la referencia movida 1 pixel se rechaza en los 5 (en 960 solo por un 1 %). La referencia con la camara del fotograma anterior NO se rechaza en ninguno (el movimiento es menor que un pixel): se informa y no decide, cambio hecho despues de verlo. El criterio no detecta errores de referencia de ese tamano.
- La referencia no altera el fotograma: cada corrida con referencia da los mismos hashes de color, profundidad y movimiento que una de las dos que solo calculan hashes (`063641`, `084328`). Esas dos difieren entre si solo en el fotograma 120, en color y movimiento: es una variacion del demo entre corridas, anterior a la primera referencia. El SSAO, el bloom y el ruido del filtro de sombras se calculan por muestra a tamano de salida.

### Comportamiento y fallos provocados

- Ajustes: `042828` PASS (configuracion de ReShade), `042906` PASS (parametros separados), `042948` PASS (registro reducido), `043101` PASS (apagado), `043136` PASS (solo observar), `043218` PASS (cambio de modo), `043255` PASS (cambio de tamano).
- Usos del juego: `043336` PASS (tamano de render variable), `043418` PASS (subrectangulo de salida), `043500` PASS, `043541` PASS y `043620` PASS (dos features), `043702` PASS (exposicion alterna), `043743` PASS (contexto diferido), `044721` PASS (escala de exposicion).
- Fallos provocados con vuelta a la imagen original: `043938` PASS (formato), `044020` PASS (tamano), `044101` PASS (falla el juego), `044305` PASS (falla el upscaler), `044341` PASS (sin datos de creacion).
- Recarga simulada del modulo NGX: `044142` PASS; los hooks se reinstalan y la imagen del add-on sigue visible (la descarga real no se probo).
- Errores hallados por el revisor y corregidos, con el fallo provocado antes: `002326` a `005831` (antes, una creacion en cada una de las 58 evaluaciones que duro la corrida; despues, 2 en una corrida completa), `002436` a `005954`, `005751` a `010035` (vuelve tras cerrarse NGX), `002638` a `010217`, `002804` a `010349`. Repetidos en el cierre: `044417` PASS, `044459` PASS, `044540` PASS, `044630` PASS.
- Puente abandonado a proposito: `044802` PASS y `044840` PASS. El add-on queda fijado en memoria, por eso no escribe `logger_shutdown`; su resumen da 0 perdidas hasta ese momento.
- Application Verifier sin paradas: `045823` PASS (fsr31) y `050057` PASS (dlss). Las rutas por puente quedan sin cubrir: `CreateFeature` consulta la GPU AMD integrada y el proceso cae dentro de ReShade. La misma caida sale con el add-on inactivo si el demo hace esa consulta (`010721`, binario anterior); crear solo un dispositivo D3D12 en la GPU del juego no cae (`001209`), lo que no separa el dispositivo en la GPU AMD de la consulta. **Causa hallada despues, y es otra:** ver "Pasada de cierre definitiva".
- **Corridas con error esperado:** `043023` (variable de entorno gana a la configuracion), `043857` (sin copia) y `044224` (falla la primera creacion y se recupera en el fotograma 601): el harness no sabe que el fallo es provocado, el log muestra lo correcto. `050549` (XeSS DX11, solo Intel) y `050624` (Ray Reconstruction DX11 bloqueado): limites de E1.14a.
- Cierre brusco del proceso (`043825`, `044917`, `044950`, `045022`): salida 0 y sin caida registrada en Windows, pero el log se corta antes de `logger_shutdown`. El cierre limpio no esta verificado.

### Regresion de cierre

`regression-20261224-052227.md` sin fallos (suite `052447` PASS 18/18, `shader-bindings` encendido), suite con el add-on activo `053024` PASS 18/18, ciclo de vida `051332` PASS, `051233` PASS, `051253` PASS, `051313` PASS, creaciones repetidas `051655` PASS y `051900` PASS. Golden `strict_diff=0`. Mutaciones 289/289, controles 42/42. Tras anadir la referencia al demo y al harness se repitieron regresion y mutaciones: ver "Repeticion" mas abajo.

### Repeticion

`regression-20261224-085220.md`: 10 pasos sin fallos. Ciclo `085220` PASS, suite `085439` PASS 18/18 (`shader-bindings` encendido), suite con el add-on activo `090015` PASS 18/18. Golden `strict_diff=0` en ciclo y suite. Mutaciones 301/301, controles 45/45. Esquema de eventos e higiene (38 archivos) correctos. Todos los logs terminan con `logger_shutdown` sin perdidas; frente a la pasada anterior solo cambian tiempos, contadores y hashes informativos del orden de dibujo. El add-on es el mismo binario congelado y ningun archivo congelado cambio durante la repeticion. Las corridas de variantes y de fallos provocados (`042055` a `053024`) no se repitieron: son anteriores al cambio del demo y del harness, que queda apagado por defecto.

### Juegos reales (2026-12-24, sin conexion, V-sync desactivado en las medidas de FPS)

| Upscaler | Baldur's Gate 3 (add-on `523c65de`): diferencia add-on/juego frente a variacion normal | Sons Of The Forest (add-on `561a2df5`): FPS con el add-on / apagado, dos vueltas |
|---|---|---|
| fsr31 (por defecto) | 0.0259 / 0.0021 | 142.6, 141.9 / 144.1, 144.4 |
| ffx_12 3.1.6 | 0.0253 / 0.0018 | 174.8, 170.3 / 174.5, 171.8 |
| ffx_12 indice 1 (2.3.4) | 0.0268 / 0.0036 | sin probar |
| xess_12 | 0.0225 / 0.0034 | sin error; FPS no valido (varia con el add-on apagado) |
| fsr22, fsr21_12, fsr22_12 | 0.0265 / 0.0023, 0.0239 / 0.0034, 0.0267 / 0.0034 | sin probar |
| dlss, dlss_12 | sin error; imagen indistinguible de la del juego: no demuestra de quien son los pixeles | dlss_12: 175.2, 180.5 / 174.6, 178.5; dlss sin probar |
| dlssd_12 | el juego no da sus entradas: imagen original y motivo en el panel | sin probar |

- **Pixeles en pantalla:** en Baldur's Gate 3, siete combinaciones cambian la imagen presentada mucho mas que la variacion normal. En Sons Of The Forest la medida no fue concluyente (sombras en movimiento).
- **Los FPS miden el coste, no una ganancia:** en la Etapa 1 el DLSS del juego sigue ejecutandose. Entre filas no se comparan (vistas distintas). En Baldur's Gate 3 el coste si se nota: apagado 393, fsr22 373, fsr22_12 330, fsr21_12 321, dlss 307 (leidos en pantalla y anotados en la sesion; no quedo archivo de medida).
- **Calidad en juego:** en movimiento, fsr31 se ve algo mas blando que el DLSS del juego; valoracion a ojo, sin medir.
- **Cierre:** Sons Of The Forest, 6 de 6 sesiones con `logger_shutdown` sin perdidas. Baldur's Gate 3 mata su proceso y no lo escribe. Windows aviso una vez de memoria (RADAR_PRE_LEAK_64) en Baldur's Gate 3; en muestras de 1-2 minutos fue plana, lo que no descarta una fuga lenta.
- Los dos juegos quedaron restaurados. Detalle: `..\E1.14e1-notes\games\RESULTS.md`.

### Fallo G1, hallado en Sons Of The Forest

El juego pide los ajustes optimos sobre el mismo bloque con el que evalua. Esa consulta deja el tamano de render donde estaba el de salida, y el add-on recreaba el upscaler a ese tamano.

- **Primer arreglo** (`561a2df5`): mandan el tamano y la calidad de la creacion. Comprobado en el juego.
- **Segundo arreglo** (`e33efa51`), hallado por el revisor en frio: sin creacion vista, la guarda solo reconocia algunas respuestas. Provocado en `112910` (640x360 pasa a 371x209). Ahora, si `Width` del bloque supera a `OutWidth`, es una consulta y queda la imagen original: `113131` PASS, `113016` PASS. No se repitio en el juego.
- Casos legitimos: `113037` PASS, `113100` PASS, `113215` PASS, `113238` PASS, `113301` PASS, `113421` PASS, `113346` PASS.
- La prueba podia aprobar sin que la consulta ocurriera; ahora se exige (`113152` FAIL esperado: con un bloque separado la consulta no se responde).

### Pausa del escalado al abrir un menu (pedido del usuario, 2026-12-24)

Algunos juegos dejan de escalar, o crean un segundo DLSS, al abrir el menu o el inventario. Es normal: no debe cerrar nada y solo se registra como INFO.

- **Antes** (`e33efa51`): no cerraba nada, pero dejaba `secondary_host_feature` como error en el panel (`114229` FAIL) y no registraba la pausa (`114206` FAIL).
- **Ahora:** `addon_upscale_pause level=INFO state=paused` tras 0,5 s y 30 fotogramas sin escalado, y `state=resumed` al volver, con historial nuevo. El segundo DLSS y su relevo son INFO y no dejan error. El panel muestra "State".
- **Defecto hallado por el revisor en frio** (binario `03d1f45e`): si el juego soltaba el DLSS, se registraba como pausa (`115135` FAIL) y habria quedado asi hasta que lo creara de nuevo. Ahora soltar el DLSS, apagar el modo o un fallo real la terminan (`state=ended`), y "State" distingue parado, apagado, en espera y en marcha.
- Demo, add-on `455e370f`: pausa `115251` PASS; DLSS soltado `115227` PASS; segundo DLSS `115313` PASS y `115336` PASS; cambio de tamano `115359` PASS; cierre de NGX `115422` PASS y `115446` PASS; cambio de modo `115510` PASS. Con el binario anterior: pausa por el puente `114637` PASS (ffx_12) y `114700` PASS (dlss_12).
- **En Sons Of The Forest** (`455e370f`, fsr31): cuatro relevos de DLSS al abrir y cerrar el inventario, todos INFO, con `last_error=none` y "State: running"; la imagen original dura unos 0,1 s. Al volver al menu principal, `paused` y `ended`. Cierre limpio.
- Los fallos reales siguen registrandose como error. `catch (...)` no captura una violacion de acceso: un fallo asi dentro de una libreria del fabricante puede cerrar el juego. Una pantalla de carga tambien cuenta como pausa.

### Pasada de cierre definitiva (add-on `455e370f`, Proxy `138f520b`)

Las pasadas anteriores son del binario `523c65de`; esta es la que vale para lo que se entrega.

- `regression-20261224-120019.md`: 10 pasos sin fallos. Ciclo `120019` PASS, suite `120241` PASS 18/18 (`shader-bindings` encendido), suite con el add-on activo `121133` PASS 18/18. Golden `strict_diff=0` en ciclo y suite.
- `120821` PASS (ciclo de vida), `121001` PASS, `121021` PASS, `121041` PASS (observadores y arranque del nucleo), `121101` PASS (evaluacion), `122917` PASS (creaciones repetidas).
- Imagen visible: fsr22 `122037` PASS, fsr31 `122104` PASS, dlss `122127` PASS, fsr21_12 `122149` PASS, fsr22_12 `122211` PASS, ffx_12 `122235` PASS, xess_12 `122258` PASS, dlss_12 `122320` PASS, dlssd_12 `122851` PASS.
- Usos del juego y fallos provocados: `122407` PASS, `122429` PASS, `122450` PASS, `122513` PASS, `122536` PASS, `122559` PASS, `122621` PASS, `122644` PASS, `122706` PASS, `122728` PASS, `122751` PASS.
- **Dos corridas mal lanzadas, repetidas bien:** `121100` FAIL (opcion pasada dos veces) y `122347` FAIL (faltaba `nvngx_dlssd.dll`; el add-on rechazo el FSR 2.2 que ofrecio el nucleo y dejo la imagen original).
- Comportamiento repetido con el binario final: ajustes guardados `134747` PASS, `134810` PASS, `134830` PASS; observe `134849` PASS; cambio de modo en vivo `134912` PASS; cambio de tamano `134933` PASS; recarga del modulo `134955` PASS; puente abandonado a proposito `135018` PASS (sin `logger_shutdown`; `addon_upscale_abandon_summary` con `dropped=0 truncated=0`); parada por fallo `135040` PASS; creacion fallida y reintento `135100` PASS; tamano distinto `135123` PASS; sin datos de creacion `135405` PASS (`135147` FAIL: faltaba `-AddonVisibleSeparateParams`); consulta de ajustes `135209` PASS, `135232` PASS; `135253` PASS.
- Cierre brusco del proceso: `135316` FAIL y `135334` FAIL, esperados: el proceso sale con 0 y Windows no registra caida, pero el harness lo ve como salida temprana y el log se corta sin `logger_shutdown`. El cierre limpio en ese caso sigue sin verificar.
- Detectores: capas de DirectX en las 9 variantes, `123450` PASS, `123519` PASS, `123542` PASS, `123605` PASS, `123628` PASS, `123651` PASS, `123715` PASS, `123738` PASS y `123805` PASS, y en las dos pausas, `123832` PASS y `123855` PASS. Los mismos avisos ya conocidos: #361 y #2097372 en fsr22, #971 en xess_12. Application Verifier sin paradas: `124050` PASS (pausa, fsr31) y `124325` PASS (dlss). `123918` FAIL y `123957` FAIL son las mismas dos con 15 s de corrida: el demo no llego a cerrarse en los 20 s de espera.
- **Puente DX12 bajo Application Verifier (pedido del usuario: todo el tiempo que haga falta):** con el add-on que se entrega, `124932` FAIL (ffx_12), `125617` FAIL (xess_12) y `130301` FAIL (dlss_12): caida `c0000005` en ReShade 6.8, `dxgi.dll+0x1595df`, sin paradas del Verifier. Con una copia solo de prueba que se salta la consulta a la GPU AMD (`87a0abf1`, no se entrega), los seis upscalers del puente arrancan, evaluan y copian la imagen, pero ninguno termina la corrida (una normal llega al fotograma 2368); caen en el mismo punto de ReShade. Cuatro caen en el fotograma 360, al soltar el upscaler temporal del control; dlss_12 y dlssd_12 pasan esa liberacion y caen hacia el 603, evaluando (causa probable, sin demostrar: liberacion diferida de sus objetos): `130950` FAIL (ffx_12), `131635` FAIL (xess_12), `132319` FAIL (fsr21_12), `133003` FAIL (fsr22_12), `133647` FAIL (dlss_12) y `134527` FAIL (dlssd_12).
- **Causa, corrige la anotada en "Detectores": es un defecto de ReShade 6.8, no la consulta a AMD.** `D3D12DescriptorHeap::Release()` borra su objeto (`delete this`) y despues libera el original; eso dispara `unregister_descriptor_heap`, que lee el objeto ya borrado (codigo publico v6.8.0 y desensamblado; la direccion que falla es su campo 0x20). Pasa al soltar un descriptor heap D3D12 de los tipos que ReShade envuelve (CBV/SRV/UAV y sampler, no RTV ni DSV); la consulta a AMD solo era la primera en hacerlo. Es una lectura de memoria liberada: sin el Verifier no se ha visto fallar. **Queda sin cubrir** bajo el Verifier todo lo posterior al fotograma 360 (o 603) y el desmontaje del puente. La pila solo se leyo en ffx_12, fsr22_12 y dlss_12; en las otras, la misma direccion de caida. `134332` se corto por falta de memoria del PC, sin resultado; `134527` la repite. Evidencia: `..\E1.14e1-notes\close3-2026-12-24\verifier-bridge\`.
- Mutaciones 320/320, controles 50/50, ninguna colgada. Esquema de eventos correcto salvo `jitter_projection` en `render_vary`, esperado: el demo cambia el tamano a proposito. Lectura mecanica completa de las dos suites: ningun tipo de linea nuevo ni ausente; lo sospechoso ya estaba en la referencia.
- **No repetido con este binario:** comparacion de calidad y referencia de todas las variantes, Baldur's Gate 3 (hecho con `523c65de`), los FPS y pixeles de Sons Of The Forest (`561a2df5`), `create_fail_once` sin cambio de ajustes (`044224`), y `eval_pause` con las variantes fuera de fsr31, ffx_12 y dlss_12 (`140002` PASS, repetida despues de la pasada). La referencia de fsr31 si se repitio con `e33efa51` (`113521`): los mismos valores salvo diferencias en la sexta cifra, y el mismo FAIL ya explicado en el fotograma 1920.

### ReShade 6.8.0 corregido (2026-12-24, pedido del usuario; correccion de Opus 5.6)

ReShade `v6.8.0` con tres archivos cambiados: da de baja el descriptor heap antes de borrar su objeto, como hace la 6.9.1. Codigo, parche e instrucciones: `app-archive\Opcion B - correccion Reshade`. DLL `550d9cfb...800a` (compilada aqui, no oficial); la oficial es `0cee63f9...94f7`. Mismo add-on `455e370f`, sin recompilar.

- **Fallo provocado con el mismo compilador:** `160644` FAIL (ffx_12, Verifier), con la 6.8.0 sin tocar compilada igual (`9de68196`): `c0000005` en `dxgi.dll`. Descarta que lo arregle solo el recompilar.
- **Puente bajo Application Verifier con la corregida, sin paradas y con cierre limpio:** `160830` PASS (ffx_12, fotograma 46532), `161556` PASS (xess_12, 8144), `161757` PASS (fsr21_12, 14970), `162008` PASS (fsr22_12, 14977), `162218` PASS (dlss_12, 6124) y `162432` PASS (dlssd_12, 6661). Antes caian en el 360 o hacia el 603. Cubre tambien el desmontaje del puente.
- **Pasada de cierre repetida con la DLL corregida:** `regression-20261224-162646.md`, 10 pasos sin fallos, suite `162906` PASS 18/18 con `shader-bindings`; suite con el add-on activo `163756` PASS 18/18. Golden `strict_diff=0` en ciclo y suite.
- Selectores del add-on: `163444` PASS, `163624` PASS, `163644` PASS, `163704` PASS, `163724` PASS y `170042` PASS.
- Las 9 variantes: `164702` PASS, `164729` PASS, `164752` PASS, `164814` PASS, `164837` PASS, `164900` PASS, `164923` PASS, `164946` PASS y `170248` PASS (dlssd_12). Comportamiento: `165033` PASS, `165055` PASS, `165116` PASS, `165139` PASS, `165203` PASS, `165226` PASS, `165248` PASS, `165311` PASS, `165333` PASS, `165356` PASS y `165418` PASS.
- Capas de DirectX: `165443` PASS, `165511` PASS, `165534` PASS, `165556` PASS, `165619` PASS, `165642` PASS, `165705` PASS, `165727` PASS, `165754` PASS, `165821` PASS y `165843` PASS, solo con los avisos ya conocidos. Verifier: `170314` PASS (pausa) y `170547` PASS (dlss).
- **Mal lanzadas, repetidas bien:** `163723` FAIL (opcion repetida), `165013` FAIL (faltaba `nvngx_dlssd.dll`), `165906` FAIL y `165944` FAIL (15 s de corrida bajo el Verifier).
- Lectura mecanica completa de las dos suites contra `120241` y `121133`: ningun tipo de linea nuevo ni ausente. Evidencia: `..\E1.14e1-notes\reshade-fork-2026-12-24\`.
- Los 17 casos de comportamiento, con el mismo resultado que con la oficial: `171402` PASS, `171423` PASS, `171443` PASS, `171503` PASS, `171526` PASS, `171547` PASS, `171610` PASS (ajustes, modos, tamano y recarga); `171633` PASS (puente abandonado, sin `logger_shutdown` a proposito); `171654` PASS, `171715` PASS, `171737` PASS, `171800` PASS, `171821` PASS, `171844` PASS, `171905` PASS; cierre brusco `171928` FAIL y `171945` FAIL, esperados (el proceso sale con 0).
- **No repetido con esta DLL:** mutaciones (el harness no cambio), comparacion de calidad y juegos reales. Solo se compilo la version de 64 bits.

### Limites

- **Panel:** en los juegos reales se dibuja, informa y cambia el modo en vivo. En Sons Of The Forest el upscaler se eligio en `ReShade.ini` antes de arrancar, no desde el panel. El combo "Mode" sale en blanco si no hay nada configurado (cosmetico).
- **Sin probar:** descarga real de `_nvngx.dll`, recarga del add-on con NGX ya en uso, carrera R2, cierre del proceso (B2), recuperacion al destruir dispositivo o swapchain (B4). El puente bajo Application Verifier ya esta cubierto con ReShade corregido; con la 6.8.0 oficial sigue cayendo en el fotograma 360 o 603. Del arreglo G1 quedan anotados, sin corregir: carrera al soltar y crear a la vez con la misma direccion de handle; sin reintento tras 3 creaciones fallidas si solo cambia la calidad; y creacion sin calidad con consultas alternas.
- **Defecto conocido, decision del usuario de dejarlo documentado:** FSR 2.2 en DX11 declara `unorm` unas texturas que su libreria precompilada crea como `R16G16_FLOAT`. Recompilar la libreria queda para el final de la Etapa 1.
- Lectura de logs: mecanica completa mas manual de lo destacado.

## E1.14b2 S0/S1 - Frame generation DX12 en el add-on (2026-12-24, worker Sonnet 5.6) ✅✅ (cerrada; ver "E1.14b2 - Cierre")
Solo con `OPTISCALER_ADDON_FG=<salida>[+<reemplazo>]` (entrada de pruebas); sin la variable no hay hook ni linea de log. Demo DX11, ventana
1600x900, sin V-sync, PresentMon 2.6.1 (FPS presentados). Evidencia y corridas: `..\E1.14b2-notes\` (`stages.md`).

| Variante | Base / presentado | Resultado |
|---|---|---|
| sin FG (control) | 225 | 1x |
| fsrfg | 223 / 446 | ✅✅ genera; sin errores de capas de depuracion |
| xefg | 224 / 448 | ✅✅ genera; al salir XeFG avisa referencias vivas de su swapchain |
| dlssg | 226 / 449 | ✅✅ genera sin capas de depuracion y con la ventana enfocada; ⚙️ con capas D3D12 y DLSS-G activo desde el primer frame el dispositivo se retira (ERROR 541) |
| dlssg+ffx / +nukems / +arturs | 226 / 449 | El reemplazo se carga pero nunca recibe llamadas NGX: corre el DLSS-G real (faltan los hooks de carga). arturs ademas no tiene su DLL |
| reprojection | 225 / 225 | No genera: deforma cada frame y exige HudlessColor, que no hay con HUD fix apagado. Con capas D3D12: recurso liberado en vuelo (ERROR 921) y salida 0x87D |
| flipmeter+ffx | 224 / 224 | No disponible: E_NOINTERFACE (solo AMD); cae al swapchain normal |

Limites nuevos: DLSS-G solo genera con la ventana enfocada (Streamline); redimensionar, Alt+Enter, fullscreen exclusivo y descarga/recarga sin probar (S2).

## E1.14b2 S2/S3 - Riesgos y harness de frame generation (2026-12-24, worker Sonnet 5.6) ✅✅ (cerrada; ver "E1.14b2 - Cierre")
Corridas en `..\E1.14b2-notes\` (`stages.md`). Lo de la tabla S0/S1 sobre capas D3D12, reprojection y reemplazos queda sustituido por:

| Punto | Estado | Evidencia |
|---|---|---|
| Frames generados sin tearing (V-sync 1, base 15 fps) | ✅✅ 30/30/28 imagenes distintas por segundo sobre 14.9 de base, a mitad de camino (r=0.50; en dlssg, 29 de 30). Medido con compilaciones anteriores a la final, no repetido; controles FG off y frames repetidos | R1c, R1d |
| DLSS-G con capas D3D12 (ERROR 541) | ✅✅ corregido: era nuestro, el valor de fence de la lista de UI se tomaba en Reset y se senalaba desordenado (solo build del add-on) | R6-* |
| Reemplazos de nvngx_dlssg | Rechazados con `replacement_needs_ngx_redirection`: necesitan los detours de LoadLibrary del proxy. Desde el 2026-12-26, `arturs` y `custom` funcionan sin ellos (seccion "Frame generation por encima de x2") | R7 |
| reprojection | Rechazada con `reprojection_needs_hudless` | R9 |
| Redimensionar, minimizar, fullscreen y volver | ✅✅ reanudan; XeFG fallaba al redimensionar (flags forzados a 0), corregido; XeFG no genera mientras dura el fullscreen exclusivo | S2-win2, S2-fse |
| Upscalers del puente (ffx_12, xess_12, dlss_12) con las tres salidas | ✅✅ tras corregir dlss_12 + dlssg (NGX lo arrancaba Streamline sin la ruta de la DLL de DLSS) | S2-up, S2-dlss-fixed |
| Ventanas secundarias, segunda swapchain, fallos inyectados | ✅✅ swapchain normal, sin caidas | R3, R5, S2-multi2 |
| Detours de swapchain | 7 (XeFG 9) mientras genera, 0 al descargar (antes no se quitaban) | S2-hooks |
| Application Verifier (fsrfg, xefg, dlssg) | ✅✅ 0 entradas; bajo el verificador el arranque tarda mas de un minuto | S2-av* |
| Harness V3 `-AddonFrameGenOnly` | ✅✅ 5 casos; 16/16 mutaciones mueren por su motivo, 6/6 controles | `run-20261224-224231`, `run-20261224-224521` (capas) |
| Sin `OPTISCALER_ADDON_FG` | caso `visible` sin tipos nuevos frente a `run-20261224-213049` | `run-20261224-224745` |

Limites: DLSS-G solo genera con la ventana enfocada; Alt+Enter no se puede probar en el demo (tampoco cambia con FG off; con FG,
PresentMon pierde 3-4 s los presents de la cadena del programa tras la tecla, sin explicar); descargar el add-on con la swapchain
viva no se alcanza (ReShade no lo descarga, igual con FG off) y entonces los detours quedan (modulo fijado); no provocado el
aviso `untracked_device` (`stereo` se provoco en S4); DLSS-RR con FG sin probar; ningun juego real.

## E1.14b2 S4 - Hallazgos de la revision, provocados y corregidos (2026-12-24, worker Sonnet 5.6) ✅✅ (cerrada; ver "E1.14b2 - Cierre")
Cada fallo se provoco antes de corregirlo, salvo la perdida de foco a mitad de medida (vista en el codigo). Las corridas `S4F-*` son de compilaciones previas a la final; las repeticiones con el binario congelado estan en "E1.14b2 - Cierre" (`..\E1.14b2-notes\stages.md`, corridas `S4P-*` antes y `S4F-*` despues).

| Punto | Estado | Antes -> despues |
|---|---|---|
| Hook de otro componente sobre el nuestro y descarga/recarga; dos hilos creando el primer device | ✅✅ | recursion (exit 77 / 0xC00000FD) -> sin ciclo, FG activa |
| Fallback blt en una ventana que ya tuvo swapchain FG | ✅✅ DISCARD: se crea flip model. ⚙️ MSAA o formato sin flip: la ventana queda congelada, solo aviso `blt_may_not_show` | imagen congelada con S_OK -> visible |
| `CreateSwapChainForHwnd` con Scaling o AlphaMode | ✅✅ omitidas con motivo (`scaling`, `alpha_mode`); `stereo` ya se omitia | descartados en silencio -> como sin FG |
| Swapchain creada en un hilo que termina | ✅✅ la ventana oculta es de un hilo propio | exit 0xC0000409 -> genera |
| Ventana pequena primero; dos hilos a la vez | ✅✅ minimo 320x200 tambien visible; el segundo hilo se omite (`concurrent_creation`) | FG perdida para la ventana del juego -> correcta |
| Camino DX11->DX12 que no se puede crear | ✅✅ se crea antes de devolver el wrapper; si falla, swapchain normal (`step=interop`). Si falla mas tarde: imagen atrasada, `copy_failed` y contador (no hay vuelta atras) | pantalla en blanco -> normal |
| NGX apagado y vuelto a arrancar (DLSS-G) | ✅✅ el add-on reinicia NGX D3D12 para Streamline y reactiva | sin generacion -> 452 fps sobre 226, 0 errores |
| Release del feature en otro hilo durante el Present | ✅✅ exclusion entre Present de FG y borrado; Application Verifier 0 entradas | 0xC0000005 -> exit 0 |
| Harness | ✅✅ exige frames copiados/generados y 0 errores en el log del core; `PASS_LOG_ONLY` / `UNVERIFIED` aparte; `-AddonFrameGenCase`; 23/23 mutaciones, 6/6 controles | `run-20261224-231613` (PresentMon), `-231810` (sin), `-232007` (capas) |
| Sin `OPTISCALER_ADDON_FG` | caso `visible` sin tipos nuevos | `run-20261224-233226` vs `-224745` |

Limites: `untracked_device` no provocado; `scaling`/`alpha_mode` de ventanas que no son del juego sin probar; DLSS-G tras reinicio de NGX probado solo en
el demo (usa el application id que el add-on da a Streamline); ningun juego real.

## E1.14b2 - Cierre (2026-12-25, sesion `42aee7cd`, Opus 5.6 + workers Sonnet 5.6) ✅✅ (en el demo, con los limites listados)

**Resultado:** el add-on genera frames por DX12 en un programa DX11 con FSR-FG, XeFG y DLSS-G: en el demo, unas 2 veces los frames del programa, contados por PresentMon. Esta apagado por defecto y solo se activa con la entrada de pruebas `OPTISCALER_ADDON_FG`; en el panel entra con E1.14e2. Detalle de cada fallo: secciones S0/S1, S2/S3 y S4.

Congelado: 32 archivos de codigo y harness sin cambios al terminar (`FREEZE_INTACT`). Binarios usados: add-on `26d1edf0...6299`, Proxy `ca50d679...168b` (compila; no ejecutado), demo `fa53d696...e78a` (carpeta `build`; el `.exe` de `bin` que esta en el repo es antiguo y no es el que corre), ReShade corregida `550d9cfb...800a`. Pasada de 23:35 a 00:30. Despues se corrigio solo el harness de FG (abajo) y se repitieron sus corridas; los binarios no cambiaron.

| Prueba | Corrida | Resultado |
|---|---|---|
| FG con PresentMon | `run-20261224-233531`, `run-20261225-005837` | PASS 5/5 las dos. Presentados/programa, con las de capas: fsrfg 2.02-2.08, xefg 2.02-2.06, dlssg 2.03-2.08; sin FG y con fallo inyectado, una sola cadena |
| FG sin PresentMon | `run-20261224-233746`, `run-20261225-010051` | `PASS_LOG_ONLY` 5/5 (solo logs, no cuenta como PASS) |
| FG con capas de DirectX | `run-20261224-233957`, `run-20261225-010302` | PASS 5/5 las dos, sin errores de capas |
| Imagen visible, 8 variantes y defecto | `run-20261224-234211` a `-234753` | PASS 9/9 |
| Reinicio de NGX, hilo de cierre, pausa | `run-20261224-234848`, `-234939`, `-235030` | PASS |
| Evaluacion fsr31, dlss, ffx_12, dlss_12 | `run-20261224-235112` a `-235325` | PASS 4/4 |
| Observadores, nucleo, ciclo de vida, creaciones | `run-20261224-235424`, `-235444`, `-235503`, `-235523`, `-235845` | PASS |
| Regresion con vista inversa | `regression-20261225-000050.md` | 10 pasos sin fallos; suite `run-20261225-000311` PASS 18/18 (`shader-bindings` encendido) |
| Suite con el add-on activo | `run-20261225-000848` | PASS 18/18 |
| Fallos provocados otra vez | `runs\20261225-0017..0018-CL-*` | dlssg tras reinicio de NGX, liberacion en otro hilo, redimensionar xefg y gancho ajeno: salida 0, ganchos 0, log limpio |
| Resto de fallos de S4, con el binario congelado | `runs\20261225-0043..0047-FB-*` (14) | salida 0, ganchos 0, log limpio y el resultado esperado en todos; MSAA sigue congelada (solo aviso) |
| Application Verifier con el binario congelado | `runs\20261225-0049..0056-FB-av-*` (4) | fsrfg, xefg, dlssg y liberacion en otro hilo: 0 entradas, salida 0. En dlssg no se comprobo el foco, asi que no consta que generase |
| FG con ffx_12, xess_12 y dlss_12, binario congelado | `runs\20261225-0106..0108-FC-up-*` (9) | las 9 combinaciones: unos 222 -> 440 FPS, sin fallos de evaluacion ni errores del nucleo |
| Minimizar, redimensionar, pantalla completa y volver, binario congelado | `runs\20261225-0109..0110-FC-win-*` (3) | las tres salidas vuelven a 2x; XeFG se queda en 1x durante la pantalla completa y lo avisa en su log |
| Mutaciones afectadas | `mutations.log` | 176/176 mueren, controles 19/19; tras corregir el harness, las de FG: 26/26, controles 6/6 |

- Golden `strict_diff=0` en ciclo y suite; esquema de eventos correcto en las 38 corridas; higiene correcta.
- **Lectura de logs:** mecanica completa mas manual de lo destacado, cada corrida contra una buena del mismo caso. Ningun tipo de linea sospechoso nuevo. Lo unico distinto: textos de creacion de swapchain de dlssg (cambia el identificador de ventana), un valor de tiempo de frame, y la linea `addon_upscale_backend`, que no sale en la corrida por defecto porque no se pidio ningun upscaler (igual que en `run-20261224-213049`).
- **`dispatch_failed` al soltar el upscaler desde otro hilo:** 1 con el modo que retiene el Present y 60 sin el (dlssg). Es lo esperado: la prueba imita una pantalla de carga y presenta 300 ms sin datos nuevos; con log detallado (`FB-M2-dlssg-debug`), 59 de los 60 son el mismo frame, sin nada que generar. El otro queda sin explicar.
- **Harness, hallado por los verificadores y provocado:** daba PASS si faltaba `debug-layers.txt` y salia con 0 si la lista de casos estaba vacia. Ahora falla en los dos, si el archivo quedo sin terminar y si `dispatch_failed` no es 0 en un caso normal. Una carpeta de caso ausente tambien falla, comprobado. `PASS_LOG_ONLY` y `UNVERIFIED` siguen saliendo con codigo 0: hay que leer el resumen.

**Limites de E1.14b2:**
- Solo una ventana genera a la vez, la primera que crea su swapchain: en la prueba de dos hilos se la quedo una ventana de prueba y la del juego siguio sin FG (`fg_swapchain_exists`), sin caidas.
- Ningun juego real con FG: toca a mitad y al final de 1_B.
- DLSS-G solo genera con la ventana enfocada. XeFG no genera mientras dura el fullscreen exclusivo. Alt+Enter no se puede probar en el demo; con FG, PresentMon pierde 3-4 s los presents del programa tras la tecla, sin explicar.
- DLSS-G tras reiniciar NGX esta probado solo en el demo; al reanudar tras una pausa, la base baja un instante (unos 40 FPS).
- No repetida con el binario final: la comprobacion de imagenes a mitad de camino (S2/S3).
- MSAA o un formato sin flip en una ventana que ya tuvo FG: la imagen puede quedar congelada; solo hay aviso `blt_may_not_show`.
- Si la copia de DX11 a DX12 falla con el juego ya en marcha, la imagen queda atrasada: se registra, no se recupera.
- Reprojection y los reemplazos de `nvngx_dlssg` se rechazan con motivo; flipmeter no esta disponible en NVIDIA. El arreglo del ERROR 541 de DLSS-G es solo del add-on: el Proxy conserva el fallo.
- La variante dlssd_12 (Ray Reconstruction) no se repitio en esta pasada; su ultima corrida es la de 1_A. Sin probar: Ray Reconstruction con FG, `untracked_device`, Scaling/AlphaMode en ventanas que no son del juego, y descargar el add-on con la swapchain viva.

## E1.14c1 - Puente DX11 -> Vulkan para upscalers (2026-12-25, worker Sonnet 5.6) ⚙️ EN PAUSA (el usuario adelanto E1.14e1b; codigo fuera del arbol, en `..\E1.14c-notes\parked-2026-12-25`; faltan los puntos V1-V9 de la revision, el congelado y el cierre)

- ✅✅ Nombres nuevos `fsr21_vk`, `fsr22_vk`, `ffx_vk`, `xess_vk`, `dlss_vk`, `dlssd_vk` (variable, panel y ajustes). Codigo: `upscalers/IFeature_Dx11wVk.*`, `with_vk/AddonVkDevice.*`. `*_on12` Vk->DX12 no se hizo. FG con `_vk` se rechaza (`addon_fg ... reason=vk_backend_unsupported`; FG Vulkan es c2).
- ✅✅ Texturas: compartidas D3D11 (NT handle) importadas en Vulkan, una copia de entrada y una de salida; depth D24/D32S8 por DepthTransfer. Sincronizacion: fence D3D11 importado como semaforo timeline, sin espera de CPU (`cpu_wait_max_ms=0.000`); alternativa keyed mutex (forzada con `vk_no_fence`: espera maxima 0.3 ms).
- ✅✅ Corridas finales (add-on `d1c96411`, demo `fa53d696`): eval PASS `022220` ffx, `022243` fsr21, `022306` fsr22, `022352` dlss (mad 0 contra el DLSS de la app), `022419` y `030020` dlssd; visible PASS `022709`..`022903` (dlss con preset J), keyed `022929`; censo de 100 ciclos PASS `023552` ffx, `023758` fsr22, `024004` fsr21, `024210` xess, `024416` dlss y `024956` dlssd (estos dos por replay tras admitir la baja de 2 semaforos).
- FAIL conocido: `xess_vk` frame 1920 (`022329`, .001336 contra .001341 trivial), igual que `xess_12` (`022557`), `fsr22_12` y `fsr21_12` en esta misma tanda.
- Calidad, dlss_mad min..max (contra el DLSS de la app), `_vk` / `_12`: ffx .000230-.001059 / .000230-.001061; fsr21 .000238-.001044 / FAIL 1920 .002228; fsr22 .000250-.001152 / FAIL 1920 .001379; dlss 0 / 0; dlssd .000141-.000885 / .000136-.000888.
- ✅✅ Fallos provocados (y repetidos en el add-on final): LUID erroneo, importacion, submit y device lost dejan la imagen del juego con una linea; `vk_no_fence` funciona.
- ✅✅ Corregido (antes -> despues): caida en `_nvngx.dll` al iniciar NGX Vulkan (corridas de notas `E1.14c-notes\runs`, `012601` -> `012747`; el export `Init_ProjectID` no tiene ese orden de argumentos, se usa `_Ext`); keyed mutex sin adquirir (de notas, `013648` -> `013724`); fuga de 3 eventos por ciclo (`014558` -> `023552`; el driver deja 5 handles por cada VkDevice creado y destruido, medido con `E1.14c-notes/vkleak.py`: el dispositivo ahora vive todo el proceso); caida al salir tras abandonar el puente (`021612`, sin cierre de log por la caida, -> `021742`); 4 errores de validacion en FFX (faltaba `VK_KHR_compute_shader_derivatives`; capa 1.4.370: 4 -> 0).
- ✅✅ Capa de validacion (LunarG, `..\E1.14-downloads\vulkan-sdk`, copia sin instalar; instalador SHA256 `05b984f7...`, firma LunarG): 0 errores en los seis y en keyed mutex. Quedan 10 avisos `Undefined-Value-StorageImage-FormatMismatch` en imagenes internas de FSR (codigo de terceros).
- ✅✅ Application Verifier: `ffx_vk` y `dlss_vk` limpios (0 entradas).
- Aserciones nuevas o relajadas (V3): censo `_vk` admite un escalon unico (Semaphore -4..3, Timer -4..1, EtwRegistration/Mutant 0..1, File -1..1); el control 0x0 de `dlss*_vk` es `zero_output_size` (NGX Vulkan acepta 0x0). Mutaciones `vk-*` 16/16, `br-*` 30/30.
- Limites: sin juego real; sin medida de FPS ni de VRAM; memoria privada sube en el censo (xess_vk +210 MB, dlss +66/+79 MB; `_12` sube 110-240 MB); `exit_process` y `shutdown_inline`+`ngx_reload` no son probables con el harness (igual en `_12`); un cambio de adaptador con el dispositivo ya creado y la descarga del modulo no se provocaron; capa ReShade Vulkan no instalada en este PC.

## E1.14e1b - Menu original de OptiScaler en el add-on (2026-12-25, worker Sonnet 5.6) (antes del congelado; sin double-check)

Propuesto y aprobado por el usuario (menu original, un solo panel, tecla de ReShade, nombre nuevo, boton en la pestana Add-ons, tarjeta "Detected"); construido por Sonnet 5.6. Binario: add-on `64623790...dede` (b27), demo `345c8a66...b5dd`; Proxy compila y su vista del codigo solo difiere de HEAD en 3 comentarios (`unifdef.py`). Notas, corridas y capturas: `..\E1.14e1b-notes` (`stages.md`, `options.md`, `runs\`).

- Que hace (verificado en el demo): Insert o el boton abren el menu original dentro de ReShade (dibujo en `reshade_present`, estado D3D11 aparte). Nunca hay dos paneles abiertos. El add-on se llama "OptiScaler as ReShade Add-on" y tiene linea de estado y el mismo boton en la pestana Add-ons. Quien hubiera desactivado el nombre viejo lo vera activado de nuevo (`DisabledAddons` guarda nombre@archivo).
- Defectos hallados al provocar y corregidos: cambio de panel fallido (Insert sobre ReShade: ReShade no avisa a quien llama `open_overlay`); peticion de reconstruccion ajena perdida (M1); excepcion dejaba el menu abierto (M2); posicion de la lupa (M3, por construccion, NO provocada).
- Tarjeta "Detected": verde = archivo disponible (no "probado"); tabla en `options.md`. Apagadas con motivo al pasar el raton: FSR4 GPU, FSR hooks, OptiPatcher, Linux. Vulkan: archivos presentes, ruta en pausa.
- Harness `-AddonMenuOnly` (14 casos): 12 en `run-20261225-052605` y `menu-lifecycle`, `menu-bgra8` en `run-20261225-053200`, con capas de DirectX, todos PASS. Replay: 3 copias limpias PASS y 12 mutaciones FAIL (`mutate.py`).
- Sin menu: `run-20261225-052411` frente a `run-20261224-234211` y `run-20261225-052527` frente a `run-20261224-235112`: tipos nuevos o ausentes solo en las 3 lineas con el nombre del add-on; 0 lineas `addon_menu`. Las mias duran menos (menos evaluaciones). Logs: lectura mecanica completa + manual de lo destacado.
- Application Verifier: `runs\20261225-053852-av`, 0 entradas, salida 0.
- Aserciones nuevas o relajadas: umbral "menu visible" 0.03 (medido: ruido 0.0003, menu 0.065 en escena oscura, 0.17-0.22 en clara): aun pasaria un menu dibujado a medias. `menu-lifecycle` ya no hace `second` (falla en el demo y da error de capas DXGI 297) ni `recreate_msaa` (el demo queda colgado al cerrar, tambien con el modo Off y sin menu). El replay de estos casos no funcionaba (`Harness.Cases.ps1`) y el harness tomaba logs de un PID reutilizado: corregidos.
- NO provocado: MSAA, segunda ventana/runtime, HDR real, perdida de foco (Alt+Tab), gamepad, M3, juego real. Sin probar: opciones FSR 3.x de ffx_12, camara cerca/lejos, FSR input values, MAS/depth-adaptive, Open Wiki.
- Limites: la tira lateral dice "FSR (2.00)" con 3.1.2; celdas cortadas en Status; Ctrl+clic en un deslizador acepta valores fuera de rango (igual que el original).

### E1.14e1b - Ronda de arreglos A (2026-12-25, worker Sonnet 5.6) (antes del congelado; sin double-check)

Sustituye lo de arriba donde choque. Binario: add-on `5be044a5...b835` (b34), demo `0bf8eee2...d856`. Detalle por fallo: `..\E1.14e1b-notes\fixA-REPORT.md`.

- F1-F7 de la revision en frio: provocados en b27 y corregidos (abrir el menu antes de DLSS; tecla pendiente; Save escribe solo lo cambiado; aviso de .ini de solo lectura; texto de nvngx_dlssd; textos cortados; rueda sin foco).
- `-AddonMenuOnly` (17 casos): 17/17 en una sola corrida, `run-20261225-093952`, con capas de DirectX. Visible: `run-20261225-094631` PASS. Replay: 4 copias limpias PASS, 24 mutaciones FAIL. Logs: lectura mecanica completa + manual de lo destacado.
- El umbral unico 0.03 ya no existe: cuatro zonas; medio menu falla.
- Proxy compila. Su codigo ya no difiere solo en comentarios: el cuerpo de `Config::SaveIni` pasa a `FillIni` (misma escritura).
- Visto y no corregido: `IFeature.cpp` llama a `Config::SaveXeFG()` sin que se pulse Save (FG Upscaler) y reescribe el .ini (viene de E1.14b2).

### E1.14e1b - Ronda de arreglos B (2026-12-25, worker Sonnet 5.6) (antes del congelado; sin double-check)

Binario: add-on `e94cfb05...2058` (b36), demo `0bf8eee2...d856`. Detalle: `..\E1.14e1b-notes\fixB-REPORT.md`.

- Save: un .ini ilegible ya no se reescribe y la escritura es atomica; el .ini no cambia sin pulsar Save (`menu-save`).
- Multiplicador en caliente (x2/x4/x2, 5 veces, un proceso): DLSS-G ofrece hasta x6 (5 generados) y mide 2.00 / 4.00; XeFG (en NVIDIA) y FSR-FG ofrecen solo un fotograma: `ONLY_X2`, x4 sin probar en ellos.
- `-AddonFrameGenOnly` 6 PASS + 2 ONLY_X2 (`run-20261225-103032`); `-AddonMenuOnly` 18/18 (`run-20261225-102330`); Visible PASS (`run-20261225-104106`).
- ⚙️ **Abierto:** sin `SaveXeFG()`, cada arranque crea XeFG con DepthInverted=true (valor por defecto) antes de conocer las banderas del juego (el demo no es invertido); antes quedaban bien desde el segundo arranque porque se escribian en el .ini. Decidir como recordarlas.

- Ronda C (2026-12-25, worker Sonnet 5.6; add-on `48385e61...f26b`, b37; `..\E1.14e1b-notes\fixC-REPORT.md`): cierra el punto abierto anterior: las tres banderas de XeFG se guardan en ReShade.ini y se aplican en el arranque siguiente (`fg-xefg-restart`, `run-20261225-104929`); Save sin cambios ya no escribe el .ini. Calidad de imagen con la bandera equivocada: no medida. Sin congelar ni suites completas.

### E1.14e1b - Ronda de arreglos D (2026-12-25, worker Sonnet 5.6) (antes del congelado; sin double-check)

Binario: add-on `7fb54e22...89ba` (b40), demo sin recompilar. Detalle: `..\E1.14e1b-notes\fixD-REPORT.md`.

- ✅✅ Provocado en b37 y pasa en b40: tecla de ReShade = modificador + tecla del menu (`menu-ctrlkey`, se decide al pulsar); overlay de ReShade abierto al cambiar tamano / pantalla completa (`menu-reset`, ya no se abren los dos); aviso "read-only" solo con el atributo, si no "cannot write (Windows error N)" (`menu-save`).
- ✅✅ Con `InputProcessing` 0 o 1 de ReShade el juego recibe la entrada (comprobado con 1: llega la tecla con el menu abierto). El API de add-on no permite forzarlo: aviso en el pie del menu (`menu-inputproc`). Limite, no arreglado.
- ✅✅ `menu-mouse`: clic en casilla, Save, rueda, Close y ningun boton/rueda/movimiento al juego con el menu abierto. Limite: la posicion del puntero la pone el token `menu_mouse` (ReShade la toma del cursor real, no del mensaje); el boton "Open OptiScaler menu" y la conversion de posicion real no tienen prueba automatica; probados a mano con raton real (ver el cierre).
- ✅✅ `_store`: un maestro alterado ya no se enlaza (`STORE_MASTER_BAD`). `fg-live-dlssg` falla si DLSS-G ofrece menos de x4.
- ⚙️ Sin prueba: un segundo runtime no D3D11 en la misma ventana (arreglo de `_lastToggle` solo por codigo) y la perdida del dispositivo con el menu abierto (D3D11 no tiene `RemoveDevice`; solo un TDR del driver, no hecho).

## E1.14e1b - Cierre (2026-12-25, sesion `4027c7a9`, Opus 5.6 + workers Sonnet 5.6) ✅✅ (en el demo, con los limites listados)

**Resultado:** el menu original de OptiScaler se abre dentro del add-on con Insert o con el boton de la pestana de ReShade, en programas con DLSS y sin DLSS. En la ventana del demo nunca quedaron dos paneles abiertos y, con el ajuste normal de ReShade (`InputProcessing=2`), no le llego ningun mensaje de raton ni teclado con el menu abierto. F1-F7 del revisor en frio: provocados y corregidos (F5 y F6 comprobados con capturas). De lo hallado despues: provocado y corregido lo de las rondas B-D, salvo lo corregido solo en codigo (M3 y segundo runtime no D3D11), lo que el add-on no puede arreglar (`InputProcessing` 0 o 1) y el primer arranque de XeFG; todo ello en los limites.

Congelado: 32 archivos sin cambios al terminar (`FREEZE_INTACT`). Binarios: add-on `7fb54e22...89ba` (b40), Proxy `dcd1f8f8...d6fd` (compila; no ejecutado), demo `0bf8eee2...d856`. Pasada unica de 12:01 a 13:24; salida en `..\E1.14e1b-notes\close\results.txt`.

| Prueba | Corrida | Resultado |
|---|---|---|
| Menu, con capas de DirectX | `run-20261225-120118` | PASS 22/22 en una sola corrida, 0 errores de capas |
| FG con PresentMon | `run-20261225-121044` | 7 PASS + 2 `ONLY_X2` (XeFG y FSR-FG en caliente), 0 fallos |
| FG sin PresentMon | `run-20261225-121916` | 1 PASS (`fg-xefg-restart`) + 8 `PASS_LOG_ONLY` (solo logs, no cuentan como PASS) |
| FG con capas de DirectX | `run-20261225-122630` | 7 PASS + 2 `ONLY_X2`, 0 errores de capas |
| Imagen visible, 8 variantes y defecto | `run-20261225-123503` a `-124054` | PASS 9/9 |
| Reinicio de NGX, hilo de cierre, pausa | `run-20261225-124150`, `-124242`, `-124334` | PASS |
| Evaluacion fsr31, dlss, ffx_12, dlss_12 | `run-20261225-124417` a `-124630` | PASS 4/4 |
| Observadores, nucleo, ciclo de vida, creaciones | `run-20261225-124729`, `-124750`, `-124810`, `-124830`, `-125155` | PASS |
| Regresion con vista inversa | `regression-20261225-125401.md` | 10 pasos sin fallos; suite `run-20261225-125628` PASS 18/18 (`shader-bindings` encendido) |
| Suite con el add-on activo | `run-20261225-130213` | PASS 18/18 |
| Fallos provocados de E1.14b2, otra vez | `..\E1.14e1b-notes\close\go-*.txt` | salida 0, ganchos 0 y cierre del log sin perdidas en los cuatro modos; `M2-hold` da `dispatch_failed=1`, igual que en E1.14b2 (sin explicar) |
| Mutaciones | `mutations.log` | 179/179 mueren, controles 19/19. Las del menu, repetidas sobre las corridas de cierre con el harness congelado (`close\menu-mutations.log`): 74/74 mueren, 17/17 copias limpias pasan |

- Multiplicador en caliente, 11 fases con el menu abierto y cerrado: DLSS-G x2 = 2.00 y x4 = 3.99-4.01 (unos 225 -> 450 / 805-900 FPS); XeFG (DLL oficial, en NVIDIA) y FSR-FG solo ofrecen x2.
- Golden `strict_diff=0` en ciclo y suite; esquema de eventos correcto en las 36 corridas; higiene: solo los 6 bytes no ASCII que `menu_common.cpp` ya traia.
- **Lectura de logs:** mecanica completa mas manual de lo destacado, cada corrida contra una buena del mismo caso. Lo nuevo son los casos y lineas de las rondas C y D, identificadores de ventana y valores de tiempo. En las 32 corridas que ya existian solo cambian las tres lineas con el nombre del add-on y, en tres, un valor de tiempo de frame.
- `menu-exit` es el unico log sin `logger_shutdown`: el programa sale con `ExitProcess` y Windows no descarga el add-on (previsto por el caso).
- Raton real (manual, b40): los dos botones "Open OptiScaler menu" abren el menu (`..\E1.14e1b-notes\runs\20261225-115916-D-btn-b40`); un clic real marca una casilla y Close cierra (`20261225-120009-D-mouse-b40`).

**Limites de E1.14e1b:**
- Con `InputProcessing` 0 o 1 en ReShade el juego recibe la entrada con el menu abierto; el add-on solo puede avisar (0 no se ejecuto). Un boton del raton pulsado al abrir deja pasar la entrada hasta soltarlo (a proposito). El mando no se bloquea: ReShade no lo hace (leido en su codigo, no ejecutado). Solo se probaron mensajes de ventana; lectura directa del teclado o raw input, no.
- Sin prueba: perdida de la GPU con el menu abierto (haria falta un reinicio del driver), segundo runtime no D3D11 en la misma ventana, dos ventanas presentando en hilos distintos, escribir en un cuadro de texto, posicion de la lupa (M3), MSAA, HDR real, mando y descarga en caliente del add-on.
- Application Verifier: 0 entradas en 27 procesos, pero a esa velocidad solo 6 de 22 casos completaron sus comprobaciones; con espera larga, 5/5. `menu-reset` nunca paso con el.
- El primer arranque de XeFG en cada juego puede usar la bandera de profundidad equivocada; se corrige en el siguiente. Un cambio de banderas del juego se aplica al crear otra swapchain. Calidad de imagen en ese caso: no medida.
- DLSS-G: x3, x5 y x6 sin probar; tampoco cambiar el multiplicador con la ventana sin foco.
- Guardar: sin probar con un `OptiScaler.ini` enlazado ni con dos programas guardando a la vez (no hay bloqueo entre ellos).
- Dudas del revisor en frio, solo leidas: el menu no tiene bloqueo entre hilos; un `.ini` mayor que la memoria libre dejaria un archivo abierto; un valor que cambie el propio menu se guardaria como cambio del usuario.
- Opciones sin probar: FSR 3.x de ffx_12, camara cerca/lejos, FSR input values, MAS/depth-adaptive, Open Wiki; solo leidas en el codigo: modelo de XeSS, presets de DLSS y Apply, Generic App Id y casillas de init_flags; pestana Quirks oculta. Ctrl+clic en un deslizador acepta valores fuera de rango (igual que el original) y la tira lateral dice "FSR (2.00)" con 3.1.2.
- Ningun juego real: toca a mitad y al final de 1_B.

## E1.14f1 - NativeSR: Cierre (2026-12-25, sesiones `4027c7a9` y siguiente, Opus 5.6 + workers Sonnet 5.6) ✅✅ (en el demo, con los limites listados)

**Resultado:** en un programa DX11 x64 sin upscaler, el add-on muestra la imagen del juego (por ejemplo 1280x720) al tamano de la ventana o del monitor, dentro de la misma ventana. Envuelve la swapchain: buffer del juego oculto mas una swapchain flip real en la misma ventana, y escala en Present con FSR1 EASU+RCAS, bicubico o bilineal. Selector "Upscaler Input" (Auto, Game, NativeSR); solo actua con NativeSR elegido antes de arrancar. Con Auto (o sin ajuste) no hay ninguna linea `addon_nativesr` en las regresiones; con Game solo la del ajuste (`phase=config`), sin envolver nada (`nsr-game`). Aprobada por el usuario el 2026-12-25.

Congelado: 22 archivos, sin cambios al terminar (`FREEZE_INTACT`). Binarios: add-on `4b622fda...7615`, Proxy `7e857a0c...3ef7` (compila; no ejecutado), demo `dd395073...5021`. Salida en `..\E1.14f-notes\close\results.txt`.

| Prueba | Corrida | Resultado |
|---|---|---|
| NativeSR, con capas de DirectX | `run-20261225-193136` | PASS 40/40 en una sola corrida |
| Menu, con capas de DirectX | `run-20261225-195036` | PASS 22/22 |
| FG con PresentMon | `run-20261225-200004` | 7 PASS + 2 `ONLY_X2`, 0 fallos |
| FG sin PresentMon | `run-20261225-200836` | 1 PASS + 8 `PASS_LOG_ONLY` (solo logs, no cuentan como PASS) |
| FG con capas de DirectX | `run-20261225-201551` | 7 PASS + 2 `ONLY_X2` |
| Imagen visible, 8 variantes y defecto | `run-20261225-202424` a `-203017` | PASS 9/9 |
| Reinicio de NGX, hilo de cierre, pausa | `run-20261225-203114`, `-203206`, `-203258` | PASS |
| Evaluacion fsr31, dlss, ffx_12, dlss_12 | `run-20261225-203342` a `-203559` | PASS 4/4 |
| Observadores, nucleo, ciclo de vida, creaciones | `run-20261225-203658`, `-203719`, `-203740`, `-203800`, `-204123` | PASS |
| Regresion con vista inversa | `regression-20261225-204330.md` | 10 pasos sin fallos; suite `run-20261225-204556` PASS 18/18 (`shader-bindings` encendido) |
| Suite con el add-on activo | `run-20261225-205144` | PASS 18/18 |
| Fallos provocados de E1.14b2, otra vez | `..\E1.14f-notes\close\go-*.txt` | salida 0, ganchos 0, cierre del log sin perdidas; `M2-hold` da `dispatch_failed=1`, igual que en los cierres de E1.14b2 y E1.14e1b (sin explicar) |
| Mutaciones de NativeSR | `close\nsr-mutations.log`, `close\bgra-rerun.txt` | 33/34 en la pasada; `bgra` sobrevivio porque la mutacion no cambiaba nada; corregida y repetida aparte, detectada, y tambien la nueva `bgra-colour` |
| Mutaciones generales | `close\mutations.log` | 179/179 mueren, controles 19/19, mismos motivos de fallo que en el cierre de E1.14e1b. Las 74 del menu no se repitieron (`Harness.Menu.ps1` no cambio) |

- Corridas repetidas, conservadas: `run-20261225-190610` dio 39/40 (una barra de microfono de otro programa tapaba el demo en `nsr-bicubic`) y `run-20261225-192644` quedo incompleta (se movio el raton). La suite general de mutaciones se paro dos veces (pausa del usuario; cambio a 3 procesos en paralelo) y se repitio entera.
- Capas de DirectX en NativeSR: 0 errores, salvo el id=365 de `nsr-otherchain` (ver limites).
- Fallos inyectados (N8, `nsr-inject`): al fallar cada paso de la creacion queda la swapchain normal del juego; al fallar el escalado en Present queda el estirado simple. Sin cierres inesperados.
- Golden `strict_diff=0` en ciclo y suite; esquema de eventos correcto en las 37 corridas.
- **Lectura de logs:** mecanica completa mas manual de lo destacado, cada corrida contra una buena del mismo caso (E1.14e1b; NativeSR contra `run-20261225-183550`). Ninguna linea sospechosa que no este tambien en la referencia. Lo nuevo o ausente son identificadores de ventana, filas sueltas de PresentMon, una linea del actualizador de NGX y un tiempo de frame; los rangos distintos son contadores, tiempos, direcciones, handles y muestras tomadas en otro momento. `iat_entries` pasa de 476 a 493: el add-on importa mas funciones de Windows, `changed_iat=0`.
- `menu-exit` es el unico log sin `logger_shutdown`, previsto por el caso (`ExitProcess`).

**Imagen (contra el nativo 1920x1080, PSNR en dB; captura de pantalla):**

| Caso | NativeSR EASU | Estirado de Windows (add-on en Off) |
|---|---|---|
| Quieta (bicubico 32,62; bilineal 32,40) | 32,65 | 32,39 |
| En movimiento, fotogramas 240 / 420 / 600 | 33,85 / 35,82 / 36,04 | 33,70 / 35,54 / 35,89 |
| HUD, mismos fotogramas | 23,17 / 23,63 / 24,19 | 23,17 / 23,60 / 24,27 |

Solo se midio de 1280x720 a 1920x1080: en este monitor 1920x1080 es 1:1 y no hay nada que escalar. La mejora es pequena (+0,1 a +0,3 dB) y el HUD no gana nada: se escala con la imagen. f1 es la base; la calidad tiene que venir de f3.

**FPS y latencia (N6; 1280x720 a 1920x1080, V-sync apagada, monitor a 120 Hz; `close\n6-table.txt`):**

| Modo | FPS libre | Latencia de pantalla libre (ms) | FPS con carga | Latencia con carga (ms) |
|---|---|---|---|---|
| Nativo 1920x1080, sin add-on | 240 | 8,18 | 92 | 16,87 |
| Add-on en Off, flip | 240 | 8,16 | 180 | 9,84 |
| Add-on en Off, blt | 610 | 9,79 | 185 | 18,15 |
| NativeSR EASU | 625 | 0,75 | 189 | 7,24 |
| NativeSR bilineal | 606 | 0,67 | 191 | 7,12 |
| NativeSR 1:1 | 622 | 1,18 | 92 | 12,50 |

| Modo | GPU libre / carga (ms) | Espera de CPU libre / carga (ms) | Fotogramas no mostrados libre / carga |
|---|---|---|---|
| Nativo | 1,12 / 10,82 | 3,96 / 10,65 | 50 % / 0 % |
| Add-on en Off, flip | 0,62 / 5,29 | 3,54 / 5,40 | 50 % / 33 % |
| Add-on en Off, blt | 0,58 / 5,47 | 0,06 / 5,23 | 80 % / 35 % |
| NativeSR EASU | 0,74 / 5,29 | 0,06 / 5,07 | 0 % / 0 % |

La swapchain real usa, al crearla, los buffers que pide el juego, con un minimo de 2; un ResizeBuffers posterior conserva ese numero. En 100 cambios de tamano: memoria privada 1195, 1138, 1124 y 1118 MB; GPU 566, 503, 545 y 499 MB (cambios 10, 40, 70 y 100), sin crecimiento; no se contaron los handles por tipo de objeto.

EASU cuesta unos 0,10 ms de GPU. Los FPS con carga suben de 92 a 189 porque el juego dibuja a 1280x720; el add-on en Off con el mismo tamano da 180-185. Con V-sync apagada NativeSR presenta con tearing, y parte de la mejora de latencia viene de ahi; la medida va del Present a la pantalla, no es latencia de entrada.

**Los cuatro problemas de DLSS5-AIO, en el demo:** raton desplazado, PASS (`nsr-w3`, `nsr-fill`, `nsr-window`: 9 clics, 1 pixel como maximo; control `nsr-w3-nomouse`, 320 pixeles de error); obligar al modo ventana, PASS (ventana, sin bordes y pantalla completa, y devuelve la ventana; control `nsr-w3-norestore`); imagen negra o vieja al cambiar de tamano, PASS (`nsr-lifecycle`, `nsr-resizes`; control negativo `nsr-black`); latencia anadida, UNVERIFIABLE como prueba automatica: medida con PresentMon (N6) y menor que con el add-on en Off, pero sin caso del harness ni control negativo.

**Revision en frio, F1 a F15 (`..\E1.14f-notes\f1-FIX-B-REPORT.md`):**
- Provocados y corregidos: F1 (tamano equivocado en WM_SIZE), F2 (ventana movida o ResizeTarget), F3 (cambio de tamano rechazado), F4 (cierre con 0xC000041D), F7 (GetCursorInfo y GetMessagePos), F10 (ventana que quedaba minimizada), F12 (avisos repetidos) y F13 (WM_SIZE repetido).
- Corregidos en codigo, sin provocar: F6 (hace falta DPI distinto de 100 %), F14 y F15. En F14 queda en principio una carrera estrecha.
- Limites aceptados: F5, F8, F9 y F11 (abajo). A4 (carrera al desenganchar) tampoco se reprodujo.

**Limites de E1.14f1:**
- Solo el demo, ningun juego real (toca a mitad y al final de 1_B).
- Una segunda swapchain blt, MSAA o sRGB en la misma ventana no muestra nada (Windows; el motivo queda en el log) (F5). `WM_POINTER` y raw input sin convertir. Arrastres capturados, recortados al borde (F8). Con proporciones no enteras puede haber 1 pixel de error (F9). Un juego que cambia su procedimiento de ventana sin encadenar no se atiende (F11).
- Alt+Enter no hace nada con NativeSR. Con frame generation pedida NativeSR se niega (hasta f4).
- Legibilidad del menu y del panel de ReShade a baja resolucion: sin evaluar. Sin caso propio o sin probar: DirectInput, efectos de ReShade con NativeSR, clics en el panel de ReShade con bandas negras, limite del raton tras Alt+Tab, tamano restaurado de una ventana maximizada, stereo, ventana menor que el buffer y ventana de herramientas.
- Sin probar: DPI distinto de 100 %, HDR/FP16, segundo monitor, cambio de monitor, MSAA en la swapchain del juego, juego que recrea su propio dispositivo.
- El error de capas id=365 aparece con una swapchain MSAA tambien sin el add-on; origen sin determinar. El harness lo ignora solo ahi.
- Handles en 100 cambios de tamano: estables dentro de cada corrida (961-963 aqui); el valor inicial cambia entre corridas (942 a 988).

## E1.14f - Banco de escenas del demo, grupo 1: Cierre (2026-12-26, sesiones `2fdea951` y siguiente, Opus 5.6 + workers Sonnet 5.6) ✅✅ (solo en el demo, con los limites listados)

**Resultado:** el demo puede dibujar una escena de prueba determinista (variable `OPTISCALER_DEMO_SCENE_BENCH`; apagada si no esta) con vigas moviles, HUD con texto, particulas, fuego, luces y sombras fijas o dinamicas, cables, cristal, pared, corte de camara y paneos y giros en horizontal, vertical y las dos diagonales. Junto a cada imagen guarda los motion vectors verdaderos y a que region pertenece cada pixel. Es la referencia para medir f2, f3 y f4. No cambia el add-on.

Congelado: 10 archivos, sin cambios al terminar (`FREEZE_INTACT`). Binarios: add-on `4b622fda...7615` (el mismo de f1), demo `8f115467...a2ee`, demo de referencia `30a17b3e...02fc`. Salida en `..\E1.14f-notes\close-bench\results.txt`.

| Prueba | Corrida | Resultado |
|---|---|---|
| Banco de escenas, con capas de DirectX | `run-20261225-233155` | PASS 41/41 |
| NativeSR, con capas | `run-20261225-233606` | PASS 40/40 |
| Menu, con capas | `run-20261225-235507` | PASS 22/22 |
| FG con PresentMon | `run-20261226-000435` | 7 PASS + 2 `ONLY_X2` (XeFG y FSR-FG en caliente), 0 fallos |
| Imagen visible (2), evaluacion ffx_12, observadores (2), nucleo, ciclo de vida, creaciones | `run-20261226-001308` a `-002000` | PASS (ciclo de vida 3/3) |
| Regresion con vista inversa | `regression-20261226-002207.md` | 10 pasos sin fallos; suite `run-20261226-002433` PASS 18/18 (`shader-bindings` encendido) |
| Suite con el add-on activo | `run-20261226-003019` | PASS 18/18 |
| Fallos provocados del banco | `close-bench\bench-mutations.log` | 61/61 detectados |
| Mutaciones generales | `close-bench\mutations.log` | 179/179 mueren, controles 19/19, mismos motivos de fallo que en el cierre de f1 |

- Golden `strict_diff=0` en el ciclo; esquema de eventos correcto en las 23 corridas (`close-bench\golden-schema.txt`).
- **Lectura de logs:** mecanica completa mas manual de lo destacado, cada corrida contra la del mismo paso del cierre de f1. Ninguna linea sospechosa que no este tambien en la referencia; lo nuevo o ausente son identificadores de ventana y filas sueltas de PresentMon y un tiempo de frame (`FrameTimeDeltaInMsec`, `-001447`); los rangos distintos son contadores, tiempos, direcciones, handles, medidas de imagen (`*_dlss_mad`, 1 pixel en `nonblack`) y muestras de vistas (formato 61, texturas de 1024x1024 con mipmaps: su numero cambia entre corridas, tambien en las antiguas; origen de la textura sin determinar). En las dos suites la cola del registro se lleno una vez (`queue_waits` 0..1, `queue_high_water` 4096) y espero: `dropped=0`. El banco no tiene referencia anterior (`base=NONE`): se reviso todo lo que muestra el script. Sus avisos son el recuento de referencias de D3D12 al cerrar (41 casos, el mismo aviso de las corridas de menu) y 6 logs sin `logger_shutdown`, que son los 6 valores invalidos con los que el demo debe salir con error; esos 6 dejan ademas los avisos "Add-ons are still loaded" (ReShade) y "Process is terminating" (D3D11), propios de esa salida.

**Vectores verdaderos por direccion** (desplazamiento medio en px x/y; error de imagen sin vectores -> con ellos):

| Camara | Horizontal | Vertical | Diagonal 1 | Diagonal 2 |
|---|---|---|---|---|
| Paneo | 3,18/0 (5,67 -> 1,42) | 0/2,99 (5,66 -> 1,56) | 3,10/3,10 (6,59 -> 1,75) | 3,27/3,27 (6,87 -> 1,81) |
| Giro | 30,9/0 (14,51 -> 1,98) | 0/25,8 (11,86 -> 1,70) | 26,9/25,8 (14,46 -> 1,93) | 26,8/25,7 (21,60 -> 2,00) |

**Limites del banco:**
- Las luces, cables y pared del banco no proyectan sombras; las "vigas" parecen columnas; las llamas son discos con dibujo; la letra del HUD es propia y tosca.
- La zona `light_changed` es aproximada y solo vale si render = pantalla. Sin banco, un pixel de una escena quieta puede variar entre corridas (orden de dibujo).
- La referencia de B1 es el demo anterior mas una sonda de captura.
- B4 esta muy justo en la viga aleatoria (0,845 con maximo 0,85; las corridas son identicas byte a byte): si cambia esa escena, reajustarlo. En el fotograma 45 se salta algunas escalas en cristal y HUD movil.
- El arreglo 11 de la revision en frio (pixeles que destapa la barra de vida) detecta su fallo provocado, pero su recuento nuevo no se ejecuto contra el programa viejo.
- El demo con el banco solo compila con DX11 encendido (`DONUT_WITH_DX11`, el caso actual): `DemoMain.cpp` 1140 usa `m_Bench` fuera de `#if USE_DX11` (leido por el verificador, sin compilar). Arreglarlo cuando se vuelva a abrir ese archivo, a mas tardar antes de E1.15 (`-dx12`, `-vk`).
- Unos 770 MB por corrida completa. Falta el grupo 2 (antes de f4).

## E1.14f - Frame generation por encima de x2 (XeFG y FSR-FG): Cierre (2026-12-26, sesion `869a904b`, Opus 5.6 + workers Sonnet 5.6) ✅✅ (en el demo, con los limites listados)

**Resultado:** con DLL de la comunidad, **no oficiales y sin firma**, el add-on genera a x4 donde XeFG y FSR-FG se quedaban en x2. Las DLL anuncian hasta x6 (5 generados); por encima de x4 no se ha probado. Pedido del usuario: solo se sustituyen esas dos variantes. DLSS-G y los casos oficiales no cambian; los nuevos van aparte.

| Variante | DLL (fuera de los repos) | FPS del demo -> pantalla, x2 | x4 | Relacion | Capas de DirectX |
|---|---|---|---|---|---|
| XeFG, `dlssg+custom:XeMFG XMX` | realdody `dlssg-to-xefg-xmx` build-10 (`4c135fc9...`) | 226 -> 451 | 226 -> 903 | 2,00 / 3,99-4,01 | sin errores |
| FSR-FG, `dlssg+arturs` | DLSS Enabler 4.8.11 (`e2e3805b...`) | 225 -> 450 | 225 -> 901 | 2,00 / 3,99-4,00 | errores 527 y 538 de la propia DLL |

Medias de la pasada de cierre (secuencia x2/x4 en caliente, x4 cinco veces, un proceso). Miden cadencia, no calidad de imagen.

**Como funciona:** se elige con `OPTISCALER_ADDON_FG` (entrada de prueba; el panel es E1.14e2). Streamline pide el nucleo NGX (`_nvngx.dll`) al arrancar y es ese nucleo quien carga `nvngx_dlssg`. `AddonNgxRedirect` cambia, solo en las tablas de importacion de Streamline cargadas (incluida la copia que NVIDIA descarga en `ProgramData`), la carga del nucleo en `sl.common` y la busqueda de `nvngx_dlssg` en `sl.common` y `sl.dlss_g`, para que respondan con el propio add-on: la generacion va a la DLL elegida y lo demas al nucleo real. Sin ganchos en todo el proceso, sin tocar archivos, se deshace al cerrar (si la cadena de imagenes de FG ya no existe) y no hace nada si no se elige una de estas DLL. Los demas reemplazos (`nukems`, `ffx`, `combo`) siguen rechazados bajo Streamline.

**Prueba de que no genera NVIDIA** (DLSS-G tambien llega a x4, asi que x4 solo no prueba nada): ruta de la DLL que genera, llamadas contadas en la DLL en cada fase, indice 3 alcanzado en x4 y ninguna linea "Creating feature" de DLSS-G en el log de NGX (si aparece en `run-20261226-014606`, sin redireccion).

Congelado: 15 archivos, sin cambios al terminar (`FREEZE_INTACT`). Binarios: add-on `cf567c84...dd80`, proxy `2966e787...4702`, demo `a05d8353...6aed`. Salida en `..\E1.14f-notes\close-mfg\results.txt`.

| Prueba | Corrida | Resultado |
|---|---|---|
| FSR-FG x2/x4 en caliente | `run-20261226-035106` | PASS |
| XeFG x2/x4 en caliente | `run-20261226-035308` | PASS |
| FG oficial con PresentMon | `run-20261226-034211` | 7 PASS + 2 `ONLY_X2`, como en `run-20261226-000435` |
| Banco de escenas, con capas | `run-20261226-030044` | PASS 41/41 |
| NativeSR, con capas | `run-20261226-030456` | PASS 40/40 |
| Menu, con capas | `run-20261226-032355` | PASS 22/22 |
| Imagen visible (2), evaluacion ffx_12, observadores (2), nucleo, ciclo de vida, creaciones | `run-20261226-035512` a `-040217` | PASS (ciclo de vida 3/3) |
| Regresion con vista inversa | `regression-20261226-040426.md` | 10 pasos sin fallos; suite `run-20261226-040657` PASS 18/18 (`shader-bindings` encendido) |
| Suite con el add-on activo | `run-20261226-041255` | PASS 18/18 |
| Fallos provocados del banco | `close-mfg\bench-mutations.log` | 61/61 detectados |
| Mutaciones generales, en dos mitades | `close-mfg\mutations-0.log`, `-1.log` | 179/179 mueren (90 + 89), controles 16/16 y 17/17, mismos motivos que en el cierre anterior |

Antes del congelado, con el mismo add-on (compilado a las 02:26):

| Prueba | FSR-FG | XeFG |
|---|---|---|
| El programa apaga y arranca NGX con la FG encendida | `run-20261226-022729` PASS | `run-20261226-022759` PASS |
| Otro modulo llama a NGX del add-on | `run-20261226-022831` PASS | no probado |
| Capas de DirectX | `run-20261226-023724` PASS con aviso | `run-20261226-024027` PASS |
| Cambios de tamano (compilacion anterior, fuera del harness) | 42 creaciones, 0 fallos | 47 creaciones, 0 fallos |

**Revision en frio (Sonnet), 7 arreglos con su fallo provocado:** errores de capas ocultos por anotar solo el primero de cada codigo (ahora por textura); la DLL no se enteraba de un reinicio de NGX; se aceptaba una DLL sin alguna funcion necesaria; una sin maximo, o cuyo arranque o creacion falla, se quedaba encendida; el add-on podia decir "ok" mientras generaba NVIDIA; un tercero podia apagar la DLL; casos omitidos sin decirlo. Provocaciones finales: `run-20261226-025100` a `-025758`, todas detectadas; con el add-on viejo, `run-20261226-021743` a `-022134`.

- Golden `strict_diff=0` en el ciclo; esquema correcto en las 25 corridas, tras ampliar `requested` de `addon_fg` a texto (`references/events-schema.json`): en los casos nuevos lleva el nombre de la DLL. `close-mfg\golden-schema.txt` conserva el aviso previo de las dos corridas nuevas.
- **Lectura de logs:** mecanica completa mas manual de lo destacado, 25 corridas contra la del mismo paso del cierre anterior (los dos casos nuevos, contra su primera corrida buena, `-014032` y `-014233`). Ninguna linea sospechosa que no este en la referencia; lo nuevo son las lineas de este cambio (`provider_*`, `resource_keys`), identificadores de ventana, dos tiempos de frame y filas sueltas de PresentMon. Todos los `logger_shutdown` con `dropped=0` y `truncated=0`.
- `run-20261226-033321` quedo huerfana: Claude Code paro la pasada por falta de memoria; se conserva y se repitio entera en `run-20261226-034211`. Primeros intentos fallidos (redireccion tarde): `run-20261226-013342` y `-013417`.

**Limites:**
- FSR-FG: DLSS Enabler deja mal el estado de 8 texturas propias `FI_*` (interpolacion de FSR 3): unos 485.000 avisos 527/538 en una corrida de capas. DLL cerrada, sin arreglo aqui; sin cierres ni fotogramas fallidos en el demo. El harness solo admite esos dos codigos, solo si todos los recursos son `FI_*`, y lo imprime (`FG_LIBRARY_ERRORS`). Entre las dos, Opus 5.6 recomienda XeFG.
- Calidad de imagen sin medir: solo se miro un fotograma reducido por generador. Ningun juego real todavia. Autorizada por el usuario en juegos reales (2026-12-26), pendiente.
- Sin probar: x3, x5 y x6; que el juego recree el dispositivo D3D12 al reiniciar NGX; un juego con su propio Streamline (si ya esta cargado se rechaza; si se carga justo entre la seleccion y el parche, tambien se redirigiria).
- `FakeMichau/dlssg-to-xefg` build-29 y `MFG-Unlocker` 1.8.1 estan descargados, sin ejecutar: la primera opcion funciono.

## E1.14f - Comparativa del demo: NativeSR frente a nativo, estirado, DLSS, FSR 3.1 y XeSS (2026-12-26, sesion `869a904b`, Opus 5.6 + worker Sonnet 5.6) ✅✅ (medida; codigo cerrado con la ronda de diagnostico, seccion siguiente)

Salida 1920x1080. Calidad = 1280x720 y Ultra Rendimiento = 640x360, tamanos reales leidos del programa. Escena del banco completa, fotogramas 113 a 120. Referencia: la misma escena a 3840x2160 reducida en luz lineal. Media de los paneos en horizontal, vertical y las dos diagonales. PSNR en dB: mas es mejor.

| Fila | PSNR escena | Nitidez de bordes (1 = referencia) | PSNR del HUD | FPS sin tope | Latencia ms |
|---|---|---|---|---|---|
| Nativo sin AA | 33,52 | 0,93 | 41,92 | 577 | 3,27 |
| Nativo + TAA del demo | 28,43 | 0,54 | 36,69 | 542 | 3,49 |
| Calidad, estirado de Windows | 28,51 | 0,48 | 22,90 | 1057 | 1,53 |
| Calidad, NativeSR (f1) | 28,76 | 0,59 | 23,25 | 998 | 1,69 |
| Calidad, DLSS | 30,25 | 0,80 | 35,98 | 604 | 3,01 |
| Calidad, FSR 3.1 | 28,32 | 0,64 | 34,66 | 500 | 3,49 |
| Calidad, XeSS (`xess_12`) | 29,80 | 0,57 | 36,22 | 371 | 3,94 |
| Ultra Rendimiento, estirado | 25,20 | 0,28 | 19,03 | 1193 (limite de CPU) | 0,45 |
| Ultra Rendimiento, NativeSR (f1) | 25,17 | 0,32 | 19,04 | 1140 (limite de CPU) | 0,57 |
| Ultra Rendimiento, DLSS | 28,66 | 0,69 | 33,55 | 835 | 2,08 |
| Ultra Rendimiento, FSR 3.1 | 24,44 | 0,44 | 31,81 | 679 | 2,43 |
| Ultra Rendimiento, XeSS | 27,12 | 0,48 | 33,72 | 458 | 3,44 |

- **NativeSR (f1)** es algo mas nitido que el estirado, pero en error medio casi empata: +0,25 dB en Calidad y -0,03 dB en Ultra Rendimiento, con algo mas de parpadeo. Cuesta unos 0,11 ms. El HUD se dibuja a la resolucion baja y pierde lineas finas. Es la marca que f3 debe superar.
- **DLSS** es el mejor en los dos modos. **FSR 3.1** queda por debajo de NativeSR en el promedio por particulas y cristal, que se mueven sin motion vectors ni mascara reactiva: deja estelas (mapa de error con la camara quieta, `errmap.ps1`). En geometria fija es mas nitido. Si algun ajuste del add-on influye, sin investigar.
- La escena es ligera (1,7 ms por fotograma nativo): el coste fijo de FSR y XeSS pesa mas que lo que ahorra bajar la resolucion. En un juego pesado la relacion de FPS cambia; se vera en Baldur's Gate 3.
- Trampa de medida: sin permiso de tearing, la ventana del demo se queda en 240 FPS (2 x 120 Hz). Las cifras de 240 FPS de f1 son ese tope. Todas las filas de velocidad usan ahora la opcion `tearing`.
- Comprobado: las filas espaciales se capturan con la escena detenida y muestran el mismo fotograma que las demas (MAD 0,002-0,007; con un fotograma de diferencia, 15-16). Caso `compare` PASS en `run-20261226-053621`, 7/7 fallos provocados detectados; banco 41/41 en `run-20261226-054241` con el demo cambiado.
- Limites: una escena y un PC; las filas de pixeles 0 a 47 no se miden (barra del controlador; medidas despues dentro del add-on, seccion siguiente); el parpadeo es aproximado. DLSS = `nvngx_dlss.dll` local 310.9.16.0. Datos por region y direccion en `..\E1.14f-notes\compare-demo\table.csv`; imagenes en `..\E1.14f-notes\comparativas\demo\` y en el album.

## E1.14f - Ronda de diagnostico con el banco de escenas y cierre de la comparativa (2026-12-26, Opus 5.6 + worker Sonnet 5.6) ✅✅ (solo en el demo; ningun juego real)

Pedida por el usuario (prompt P4j, paso 1). Cierra tambien el codigo de la "Comparativa del demo" de arriba.

**Que escribe cada efecto** (caso `writes`, `run-20261226-143258`; fotograma 40, 1920x1080, camara quieta y paneo horizontal; tabla completa en `writes.csv` y `..\E1.14f-notes\diag\REPORT.md`):

| Efecto | Profundidad | Vector de movimiento | Vector del juego en esos pixeles |
|---|---|---|---|
| Vigas, cables, pared (control) | si | si (cables y pared: cero con camara quieta, como debe ser) | correcto |
| Particulas, fuego, cristal | no | no | equivocado en todos los pixeles con vector verdadero (error medio 1,5 a 9,4 px; en el fuego, el 90 % de sus pixeles lo tiene) |
| Luces y sombras, fijas y dinamicas | no | no | correcto para la superficie; el color cambia |
| HUD opaco y translucido | no | no | correcto con camara quieta; 4 a 5 px de error en paneo |
| HUD movil | no | no | 0,65 px con camara quieta; 5,3 px en paneo |

- **Mascaras:** ninguna. El demo no entrega mascara reactiva, de transparencia ni de sesgo.
- **DLSS de la comparativa:** la `nvngx_dlss.dll` local 310.9.16.0 (lista de modulos del proceso). El ensayo A3 de f2 uso el modelo del controlador, porque su ejecutable no esta en el perfil de prueba.
- **Observadores del add-on:** el localizador de HUD no ve el HUD del banco (solo reconoce texturas que el juego marca). El autor de profundidad acierta en vigas, cables y pared; no puede nombrar particulas, fuego ni cristal, que se dibujan despues de la pasada observada.
- **Salida de NativeSR capturada dentro del add-on** (`OPTISCALER_ADDON_NATIVESR_CAPTURE`, apagada por defecto). Filas 0 a 47, media de los cuatro paneos: 37,39 dB en Calidad y 33,61 en Ultra Rendimiento; parpadeo 1,61 y 1,72. Filas 48 en adelante: parpadeo en movimiento 3,18 y 3,85, igual que en la comparativa, que sostenia cada fotograma (con camara quieta es 0,93 y 1,28).

**Revision en frio (Sonnet) antes de congelar:** 14 observaciones. 11 defectos provocados, arreglados y repetidos; los demas quedan como limites. Los tres mas serios estaban en el harness: una comprobacion pasaba sin datos validos, otra con imagenes de distinto tamano, y repetir el analisis reescribia `writes.csv` en la evidencia (no llego a pasar con una corrida real).

Congelado: 10 archivos, sin cambios al terminar (`FREEZE_INTACT`). Binarios: add-on `4818ff6d...480d`, proxy `42d787f8...0d57`, demo `877b4cd9...a03f`. Salida en `..\E1.14f-notes\close-compare\results.txt`.

| Prueba | Corrida | Resultado |
|---|---|---|
| Banco de escenas, con capas | `run-20261226-142823` | PASS 41/41 |
| Diagnostico (`writes`, `capture`) | `run-20261226-143258` | PASS 2/2 |
| Comparativa, con PresentMon | `run-20261226-143818` | PASS 1/1 |
| NativeSR, con capas, en cuatro partes | `run-20261226-144204`, `run-20261226-144831`, `run-20261226-145310`, `run-20261226-145843` | 40 casos distintos en PASS |
| Menu, con capas | `run-20261226-150353` | PASS 22/22 |
| FG oficial con PresentMon | `run-20261226-151333` | 7 PASS + 2 `ONLY_X2`, como en el cierre anterior |
| FSR-FG x2/x4 en caliente | `run-20261226-152209` | PASS |
| XeFG x2/x4 en caliente | `run-20261226-152409` | PASS |
| Imagen visible (2), evaluacion ffx_12, observadores (2), nucleo, ciclo de vida, creaciones | `run-20261226-152612` a `-153310` | PASS (ciclo de vida 3/3) |
| Regresion con vista inversa | `regression-20261226-153524.md` | sin fallos; suite `run-20261226-153752` PASS 18/18 (`shader-bindings` encendido) |
| Suite con el add-on activo | `run-20261226-154340` | PASS 18/18 |
| Fallos provocados del diagnostico y de la comparativa | `close-compare\diag-mutations.log`, `close-compare\compare-mutations.log` | 15/15 y 7/7 detectados, con el codigo congelado y sobre las corridas de esta tabla |
| Fallos provocados del banco | `close-compare\bench-mutations.log` | 61/61 detectados |
| Mutaciones generales, en dos mitades | `close-compare\mutations-0.log`, `-1.log` | 179/179 mueren (90 + 89), controles 16/16 y 17/17 |

- Golden `strict_diff=0` en el ciclo; esquema correcto en las 30 corridas (`close-compare\golden-schema.txt`). `check_map_table.py` avisa de `-143258` y `-143818` ("no logger_shutdown") porque no busca en sus subcarpetas; comprobado aparte: sus 51 logs del add-on cierran limpios.
- **Lectura de logs:** mecanica completa mas manual de lo destacado, 30 corridas contra su referencia. Ninguna linea sospechosa que no este en la referencia. Lo nuevo son identificadores de ventana, tiempos, rutas temporales y filas de PresentMon.
- `nsr-bicubic` salio UNVERIFIED en `run-20261226-144204` porque el reparto dejo fuera las imagenes con las que compara; repetido en `run-20261226-144831`, PASS. `run-20261226-142335` termino sus 41 casos, pero Claude Code paro la tarea por falta de memoria antes de cerrar la corrida; se conserva y se repitio entera.

**Limites:** una escena sintetica y un PC. La captura solo funciona si NativeSR se elige al arrancar. El formato no admitido de la captura se provoco por inyeccion, no con un juego HDR. `Test-AddonDepthOwner.ps1` no sirve con el banco encendido (2812 pixeles del dibujo que la repeticion del demo no incluye).

## Previsto: E1.14 y E1.15 (2026-12-21) ⚙️ (sin ejecutar, salvo E1.14-prep, E1.14a, E1.14b1, E1.14e1, E1.14b2, E1.14e1b, E1.14f1, el grupo 1 del banco de escenas y la FG por encima de x2)

- **E1.13 (cierre):** ejecutada; ver la seccion "E1.13 - Cierre" (evidencia, criterios y lo que queda pendiente).
- **E1.14:** todas las variantes de XeSS, DLSS, FSR y FG; una corrida limpia por variante (propuesta por el usuario; detalle de Opus 5.6). Partes: **E1.14-prep** (respaldo de V3 y lector de logs con menos RAM; hecha, ver "E1.14-prep - Cierre"); **E1.14a** (backends nativos DX11; hecha, ver "E1.14a - Backends nativos DX11"); **E1.14b1** (upscalers por DX12; hecha, ver "E1.14b1"); **E1.14e1** (add-on usable; hecha, ver "E1.14e1"); **E1.14b2** (FG por DX12; hecha, ver "E1.14b2 - Cierre"); pendientes: **E1.14c** (puente DX11 a Vulkan, con FG), **E1.14d** (cambio en caliente). Traspaso vigente: T4d, retomado con P4e. **Regla del usuario (2026-12-23):** se prueban todas las variantes de upscalers y FG, y las que fallen se intentan arreglar antes de darlas por imposibles (plan, E1.14). Sus tablas 2 (en frio) y 3 (en caliente) van al final de este archivo; la tabla 1 es la de E1.11b.
  - "Autor de cada píxel" (idea del usuario, aprobada el 2026-12-22; redactada por Opus 5.6): **hecho**, ver la sección "E1.14-prep".
- **E1.14e** (pedida por el usuario el 2026-12-23; redactada por Opus 5.6; partida el mismo dia: e1, sin FG, va despues de E1.14b1 y cierra 1_A; e2, con FG, va despues de E1.14f1-f3 desde el 2026-12-25; alcance de e1 aprobado, el de e2 por ensenar al usuario antes de programar)**:** salida visible, panel en ReShade y eleccion de upscaler/FG en el add-on. Detalle: plan, E1.14e.
- **E1.14e1b** (propuesta del usuario, 2026-12-24; redactada por Opus 5.6; aprobada por el usuario el 2026-12-25, en 1_B, adelantada a E1.14c por el usuario; cerrada el mismo dia, ver "E1.14e1b - Cierre"): abrir el menu original de OptiScaler desde un boton en la pestana de ReShade o con la tecla Insert.
- **E1.14f3, segundo intento** (decision del usuario, 2026-12-26; redactada por Opus 5.6; ronda de diagnostico hecha; ronda B1 hecha fuera del add-on, supera a NativeSR + EASU pero no cumple el parpadeo con camara quieta; B2 hecha, 3 de 4 condiciones sin imagenes extra del juego, pero en una tercera posicion de camara (B3, a medias y sin verificar) falla tambien d por el fuego; sonda para juegos probada solo en el demo): ronda de diagnostico con el banco de escenas, detector de camara quieta, HUD y mira separados con opciones, vectores del propio juego y pruebas con y sin V-sync. Tambien, del usuario: tope de 240 FPS del demo quitado solo al medir velocidad o latencia; FSR 4 no oficial en las pruebas; lo aprendido del HUD guardado en disco por juego y resolucion; niveles de calidad de NativeSR (propuesta); al final de 1_B, "Motor de movimiento de NativeSR" con AeonSR, EDAA y FrameWarp. En prueba: mejora i), mascara de transparencias y capa de HUD con copias de la imagen antes y despues de dibujarlas (idea de Opus 5.6, a sugerencia del usuario). Prototipos sin integrar para bordes de fotogramas generados y eleccion de la profundidad: `..\E1.14f-notes\f3\limits\REPORT.md`. Detalle: `ARCHITECTURE_PLAN.md`, "E1.14f", y prompt P4j.
- **E1.15** (propuesta por el usuario; detalle de Opus 5.6; pendiente)**:** puentes x64 por API de juego (DX9, DX10, DX11, DX12, Vulkan) y DX9-DX12 hacia Vulkan. Mide compatibilidad; el rendimiento se compara al final del proyecto (paso 7 "Comparar").
- **E1.16** (propuesta del usuario, 2026-12-30; sin aprobar)**:** acabado y facilidad de uso, y comprobación de las líneas ✅✅ que no salen en los logs. Detalle: `ARCHITECTURE_PLAN.md`, "E1.16".
- Comprobado en este PC, solo por cabecera PE, DLL importada o `config.ini` (sin ejecutar los juegos con el add-on): x64 `bg3.exe` (Vulkan), `bg3_dx11.exe` (D3D11), `re8.exe` y `re9.exe` (DirectX 12). Resident Evil 4 (2005) y el lanzador de Resident Evil 5 son x86: fuera de E1.15. Falta un juego x64 confirmado para DX9 y DX10.
- Comentarios de `Harness.Assert.Hud.ps1` y `Harness.Assert.GBuffer.ps1` corregidos tras cerrar E1.11c (solo comentarios, sin cambio de logica): su fecha es posterior a las corridas de la ronda 4; E1.13 las repite.
- Detalle y comprobaciones: `ARCHITECTURE_PLAN.md`, seccion 6.
