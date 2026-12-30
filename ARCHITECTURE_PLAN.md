# ARCHITECTURE_PLAN — OptiScaler como ReShade Add-on (Etapa 1: Add-on nativo x64)

Fecha de la revisión: 2026-12-21. Autor: Fable 5.2, ejecución única de arquitecto/auditor, auditada por Opus; los cambios posteriores y su autor están al final (no se compiló ni se ejecutó el harness; solo herramientas de lectura: dumpbin, renderdoccmd --help, grep).
Estado revisado: repo principal en `2b5b38c3` + cambios sin commit; submódulo del demo en `565e08d` + cambios sin commit (`TemporalDiagnostics.cpp` +699 líneas, V2 sin seguimiento).

Abreviaturas de ruta usadas en todo el documento:

| Abrev. | Ruta |
|---|---|
| `DEMO\` | `external\Probe-Diagnostics-ngx_dlss_demo\` |
| `TD.cpp` | `DEMO\ngx_dlss_demo\TemporalDiagnostics.cpp` |
| `DemoMain` | `DEMO\ngx_dlss_demo\DemoMain.cpp` |
| `V3` | `DEMO\dx11-diagnostic-harness-V3.ps1` (desde E1.12; V2 archivado en `DEMO\archive\dx11-diagnostic-harness-V2.ps1`; las menciones a "V2" de este plan describen el harness anterior a E1.12) |
| `unified` | `unified-dx11-harness.ps1` |
| `MAPA` | `STAGE1_RESOURCE_MAP-NATIVE_ADD-ON_X64.md` |

Etiquetas de evidencia: **[V]** = verificado leyendo el archivo/log citado en esta revisión; **[V-resumen]** = verificado leyendo solo las líneas de resumen (`HARNESS_SUMMARY`, `harness-stdout.log`), no los logs completos de `results\`; **[I]** = inferencia razonada, no comprobada; **[H]** = hipótesis que necesita experimento.

---

## 1. Resumen ejecutivo

> **Foto del plan antes de E1.1.** Varios puntos ya se trataron después: 2 (E1.10), 3 (E1.3), 4 (E1.5, cierre parcial), 5 (E1.2), 6 (E1.1) y 7 (E1.4). El estado actual está en la tabla de la sección 6 y la evidencia en `MAPA`. (Nota: Opus 5.6, 2026-12-21.)

1. La Etapa 1 tiene una **sonda de demo muy sólida** (contrato DLSS, readback de parámetros NGX, sanidad de MV, jitter, capas alfa, HUD-less + máscara) y un **add-on que solo observa** enlaces y swapchain. Casi todo lo "probado" lo prueba el demo, no el add-on.
2. El add-on **no inicializa el núcleo de OptiScaler**: su `DllMain` solo hace `DisableThreadLibraryCalls`. El binario exporta 53 funciones `NVSDK_NGX_*`, pero llamarlas hoy sería usar un núcleo sin `Config`/`State`/logger.
3. **MV basura del frame 1: defecto confirmado en el código, vínculo causal pendiente.** `m_CameraPreviousMatrix` no se inicializa (`DemoMain:505`), se usa en el frame 1 (`DemoMain:952`) antes de su primera asignación (`DemoMain:1149`). Que ese defecto sea la causa de la basura observada es una **hipótesis** que debe confirmar E1.3. El borrado actual solo la tapa.
4. **"27 frente a 70": son métricas distintas, no una contradicción probada.** 27 = píxeles cuyo candidato alfa más cercano no era la superficie elegida (5+22, resueltos después); 70 = píxeles de la vista directa con fragmentos más allá de la capa 8 (`152543`). El solapamiento entre ambos **no se ha calculado** (límite de 64 coordenadas): punto abierto (E1.4/E1.5).
5. **Hallazgo más grave de la auditoría:** V2 puede dar `PASS` vacío. Todas las aserciones nuevas del contrato viven dentro de `if ($evalInputs.Count)`; si DLSS no arranca, el demo cae a TAA en silencio y varios casos pasan sin comprobar nada.
6. El **cuelgue silencioso** del harness está documentado en 4 ejecuciones (stdout de 0 bytes, sin carpeta `results`). La causa no está probada; la hipótesis principal es el arranque del `powershell.exe` hijo con stdin heredado y sin tiempo límite.
7. El control del clasificador de empates solo ejercita el término de **material**; faltan los controles de **draw** y de **primitiva**, y las coordenadas se cortan en 64 de 70.
8. Hoja de ruta: 17 etapas de tamaño Sonnet (E1.1-E1.13, con E1.7, E1.8 y E1.11 divididas), **ampliada por el usuario el 2026-12-21 con E1.14 (todos los upscalers y FG) y E1.15 (puentes x64 DX9/DX10/DX11/DX12/Vulkan)**; ver sección 6. Primero robustez del harness y aserciones no vacías, luego causas raíz, luego captura del lado del add-on, y al final la conexión mínima con el núcleo (FSR 2.2 nativo DX11, salida a textura propia, sin presentar).
9. La Etapa 2 (puente IPC x86→x64, solo color, D3D11) tiene su contrato en `STAGE2_CONTRACT_OUTLINE-IPC_BRIDGE_X86_TO_X64.md`; lo renovará una sesión de planificación con Fable (T6, sección 9).
10. Hay 11 decisiones tuyas en la sección 7; las más urgentes son el checkpoint en git y la política de disco (`harness-runs` ocupa 30 GB).

---

## 2. Revisión de arquitectura

### 2.1 Componentes

| Componente | Qué es | Evidencia |
|---|---|---|
| Add-on `OptiScaler.addon64` | Build `Release\|x64` por defecto, con `OPTISCALER_RESHADE_ADDON`. Exporta 971 símbolos (dumpbin): `NAME`, `DESCRIPTION`, `AddonInit`, `AddonUninit`, los reenvíos del proxy y 53 `NVSDK_NGX_*`. | [V] `OptiScaler\OptiScaler.vcxproj:76-82,122-123`; `OptiScaler\dllmain.cpp:2761-2836` |
| Frontend proxy `.dll` | Mismo proyecto con `/p:OptiScalerFrontend=Proxy`; usa el `DllMain` completo. | [V] `OptiScaler.vcxproj`; `dllmain.cpp:2875+`; `README.md` sección "Experimental ReShade add-on build" |
| Núcleo OptiScaler | Entradas NGX (`inputs\NVNGX_DLSS_Dx11.cpp`), proveedores (`upscalers\FeatureProvider_Dx11.*`), `IFeature_Dx11`, `Config`, `State`. | [V] `NVNGX_DLSS_Dx11.cpp:92,360,435,504,598,694`; `FeatureProvider_Dx11.h:13-17`; `IFeature_Dx11.h:53-54` |
| Demo de sonda | `ngx_dlss_demo` (Donut/nvrhi, Sponza, 640x360 → render 320x180, DLSS Performance) con `temporal_diagnostics::*`. | [V] `DemoMain`, `TD.cpp`, `NGXWrapper.cpp:610-760` |
| Harness | `unified` compila, copia a `harness-runs\run-<sello>\app` y lanza `V2` como `powershell.exe` hijo. | [V] `unified:42,60,78,137-138`; `V2` |
| Registro vivo | `MAPA`. | [V] |

### 2.2 Flujo de datos

```
demo (Donut/nvrhi, D3D11)
  ├─ G-buffer + MV ─► DLSS (NGX real del driver) ─► blit ─► HUD de diagnóstico ─► Present
  │        └─ temporal_diagnostics ─► TemporalInputs_<pid>_*.log   (abierto con "wx", flush por línea)
  └─ ReShade 6.8 (API 20) intercepta D3D11
           └─ add-on: init/destroy device, resource, view, swapchain; bind_render_targets; present
                    └─ logger asíncrono propio ─► OptiScaler-ReShade_<pid>_*.log
V2: une los dos logs (punteros del demo ↔ `bound_view`/`back_buffer` del add-on), aplica aserciones, HARNESS_SUMMARY
```

- [V] El add-on **no decide** qué recurso es color, profundidad o MV. El demo publica los punteros (`event=ngx_dx11_evaluate_inputs`, `TD.cpp:5554-5566`) y V2 los busca en los eventos del add-on. La identificación es del harness, no del add-on.
- [V] `OnAddonPresent` solo trata D3D11 y solo registra (`dllmain.cpp:1175-1245`). El add-on anuncia `ngx_callback=unsupported` en `AddonInit`.
- [V] El add-on no llama a ninguna entrada NGX (`README.md`: "this diagnostic does not call an NGX entry point").

### 2.3 Lo sólido

- [V] Logger del add-on acotado (cola 4096) con contadores de pérdida y `logger_shutdown`; V2 exige `dropped=0 file_write_failed=0 ... truncated=0` (`V2:928,3016`).
- [V] El trace del demo se abre en exclusiva (`_wfopen_s(..., L"wx")`, `TD.cpp:197`) y hace `fflush` por línea (`TD.cpp:231`): no hay pérdidas por búfer.
- [V] Invariante de empates **sí** impuesta: `same_primitive == prev_covered` o V2 lanza error (`V2:1228-1247`).
- [V] Controles negativos reales: aspecto del contrato, clave NGX nunca escrita (`missing_key_control=not_found`), `mv_sanity_selftest` (9 píxeles sintéticos), `changed_in_hud` ≥ 99 % de los píxeles del HUD (`V2:239-262`).
- [V] Convención de MV comprobada por reproyección con controles de signo y de normalización (`TD.cpp:4672-4858`, `V2:2350-2371`).
- [V-resumen] Evidencia de iteración 4 (solo se leyeron las líneas de resumen de `harness-stdout.log`, no los logs completos de `results\`): ciclo obligatorio `152543` PASS; selectores `152606/152618/152640/152652/152712/152722` PASS; suite de 17 casos `153205` con `HARNESS_SUMMARY passed=17 failed=0`.

### 2.4 Lo frágil

- [V] **Aserciones condicionales.** Ver A1 en la sección 3.
- [V] **Acoplamiento por número de frame.** Los eventos de cobertura llevan `frame=119` porque `begin_frame(..., ++m_DiagnosticFrame, ...)` ocurre después (`DemoMain:1932`); V2 los busca con `frame=119` fijo (`V2:1060-1072`).
- [V] **Muestreo.** Contrato, readback, `mv_sanity` y `log_gbuffer` solo corren en frames muestreados (`TD.cpp:1124-1130`, `if (!log.sampled) return;`).
- [V] **FastExit a ciegas.** Como el trace está en exclusiva, V2 no puede leerlo en vivo (`observed_frame=-1`, `trace_io_errors=12..16`) y termina por conteo de presents del add-on (`target_frame+300`).
- [V] **Sin marcador de fin en el trace del demo.** El archivo termina en la última línea escrita (`frame_pacing frame=614` en `152543`); si `writeFailed` se activa (`TD.cpp:216-236`) el trace calla sin dejar rastro dentro del propio archivo.
- [V] **Harness sin tiempo límite** (`unified:137`).

### 2.5 Deuda técnica

- [V] Tres monolitos: `TD.cpp` 6411 líneas, `V2` 3075 líneas, `dllmain.cpp` 3318 líneas.
- [V] El `.addon64` arrastra todo el proxy: 971 exports (dumpbin sobre `x64\Release\a\OptiScaler.addon64`), incluidos los reenvíos de `Source.def` y 53 `NVSDK_NGX_*`. Los `NVSDK_NGX_*` salen por `__declspec(dllexport)` (`external\nvngx_dlss_sdk\nvsdk_ngx_defs.h:29-33`), no por `Source.def` (que no contiene ninguno).
- [V] Solo existen plataformas x64 en `OptiScaler.vcxproj`. La mitad x86 de la Etapa 2 necesita un proyecto nuevo y pequeño.
- [V] Estado estático que nunca se reinicia en `TD.cpp` (`sceneAlphaCovered*`, `sceneAlphaTieBaseline` en 3201-3203; estado de `track_dlss_jitter` en 5527; `hudState` global en 6152 con handles nvrhi).
- [V] `harness-runs`: 70 ejecuciones, ~29,3 GB. El staging `app\` ocupa 352-403 MB por ejecución de un caso (el `bin` de origen pesa 351,5 MB); una ejecución de un caso suma ~455 MB en total (`152543`) y la de 17 casos `153205` ~2020 MB. `unified:78` copia todo `bin`, que contiene 10 ejecutables: `ngx_dlss_demo.exe` y 9 de diagnóstico (`ngx_dlss_demo_diagnostics.exe` sin sufijo y 8 con sufijo A, A2, B, C, D, E, F, F2).
- [V] Mucho trabajo sin commit en los dos repos (ver decisión D1).

---

## 3. Auditoría adversarial

Regla aplicada: cada hallazgo se comprobó en el archivo antes de anotarlo. La columna "Etapa" remite a la sección 6.

| # | Sev. | Dónde | Escenario concreto de fallo | Arreglo propuesto | Etapa |
|---|---|---|---|---|---|
| A1 | **Alta** | `V2:2898,2940` (bloques `if ($evalInputs.Count)`); `V2:2547-2559`; `V2:933`; `DemoMain:1918-1923` | DLSS no inicializa (driver, DLL, licencia). El demo cambia a TAA con solo un aviso. No hay líneas `ngx_dx11_evaluate_inputs`, así que desaparecen las aserciones de contrato, readback, `mv_sanity` y `jitter_delta`. `ngx.Count -eq 0` solo es fatal en 3 casos. Además, la búsqueda genérica de `status=error` es una lista de eventos permitidos que no incluye ninguno de los eventos nuevos. Resultado: `PASS` sin haber comprobado nada. Hoy no ocurre (`hud-resources` muestra `ngx=10`), pero nada lo impide. | Mínimo de evaluaciones NGX por cada caso con `-aamode dlss`; búsqueda de `status=error` para **todos** los eventos (denegar por defecto, con lista de excepciones explícita); fallar si el demo registra la caída a TAA. | E1.2 |
| A2 | **Alta** (causa raíz) | `DemoMain:505`, `:952`, `:1145-1150`, `:1954-1962`; `donut\include\donut\core\math\affine.h:17` | `m_CameraPreviousMatrix` no tiene inicializador y el constructor por defecto de `affine` está vacío. En el frame 1 se pasa a la vista previa del G-buffer; los MV salen de memoria sin inicializar. El borrado de 1961 lo oculta. `log_gbuffer` (1940) muestrea los MV **antes** del borrado. | Inicializar la matriz; conservar el borrado como defensa; medir antes del borrado. | E1.3 |
| A3 | Media | `DemoMain:1777-1778`; `material_front_alpha_ps.hlsl:59-60` | El control de mutación pone a cero las tres texturas de identidad a la vez. Como el `materialID` ya difiere, el resultado sería `distinct` aunque las comparaciones de primitiva o de draw estuvieran rotas (por ejemplo, comparando siempre `true`). | Controles separados: solo-draw y solo-primitiva (ver E1.4). Comprobar también que el **orden** de draws coincide entre pasadas; hoy solo se compara el número (`DemoMain:1707`). | E1.4 |
| A4 | Media | `TD.cpp:3461,3529`; `V2:1267` y `V2:1291` (`Min(64, ...)`) | Con 70 píxeles en el límite solo se registran 64 coordenadas (verificado: 64 líneas `scene_alpha_limit_pixel` en `152543`). 6 píxeles quedan sin coordenada. Contradice "sin descarte silencioso" e impide cruzar los 70 con los 89. | Registrar todas las coordenadas (o un mapa de bits por fila) y que V2 exija `filas == remaining`. | E1.4 |
| A5 | Media | `DemoMain:361-365` (`SetupMaterial` solo dibuja `MD_ALPHA_TESTED`) | Las pasadas de peel/tie/deeper no dibujan geometría opaca. Las 8 capas pueden gastarse en follaje tapado por un muro. "70 píxeles" no significa "70 píxeles visibles afectados". | Variante con oclusión opaca (profundidad opaca previa) y reportar ambas cifras. | E1.5 |
| A6 | Media | `unified:137-138`, `:42`, `:49`, `:78` | `Start-Process -Wait` sin tiempo límite; la salida de V2 no se ve hasta que termina; 4 ejecuciones colgadas sin evidencia. Búsqueda recursiva del add-on sobre todo el repo (incluye 30 GB). Copia de ~350-400 MB de staging por ejecución. | Latido, vigilante con tiempo límite, `-NonInteractive`, stdin cerrado, `/nr:false`, búsqueda acotada, staging sin ejecutables viejos. | E1.1 |
| A7 | Media-baja | `TD.cpp:1124-1130`, `:5266`, `:5453`; `V2:2895-3012` | Basura transitoria en un frame no muestreado es invisible. Las razones de `jitter_delta` (`size_change`, `reset`) se imprimen pero no se exigen: si `-ResizeDlssOnly` dejara de provocar `size_change`, seguiría pasando (hoy imprime `size_change:2`). | Exigir razones esperadas por caso; modo opcional "muestrear todo" para un caso corto. | E1.2 |
| A8 | Media-baja | `NGXWrapper.cpp:610-760`; `V2:2895+` | El "cross-check" contrato ↔ `evaluate_inputs` compara dos impresiones de la misma estructura en el mismo proceso. Detecta deriva de formato, no error de captura. | Observación independiente desde el add-on (hook de `EvaluateFeature`). | E1.8a/E1.8b |
| A9 | Baja | `DEMO\ngx_dlss_demo\NgxParamReader.h`; `TD.cpp:5384` | Los getters de reserva (int, ull, double, void*) nunca se ejecutan en el demo: el primero siempre acierta. `reset=-1` daría falso desajuste (lectura uint `0xFFFFFFFF` frente a esperado de 64 bits). `log_ngx_param_readback` comprueba 13 claves (jitter x/y, escala MV x/y, reset, pre_exposure, exposure_scale, render ancho/alto, color, output, depth, motion) más 1 clave de control nunca escrita. | Autotest del lector con un `NVSDK_NGX_Parameter` simulado que solo responda a un tipo; normalizar `reset` a 32 bits. | E1.8b |
| A10 | Baja | `TD.cpp:3201-3203`, `:5527`, `:6144-6152` | Estado estático que sobrevive a cambios de tamaño o de modo; `hudState` libera handles de GPU en la destrucción estática, después del apagado del dispositivo [I]. | Reinicio explícito en cambio de tamaño; liberar `hudState` en un `shutdown()` llamado antes de destruir el dispositivo. | E1.12 |
| A11 | Baja | `material_front_alpha_ps.hlsl` (`round(saturate(z)*16777215.0)`) | La emulación de D24 en float32 puede diferir de la conversión del hardware en otra GPU. Hoy la valida la invariante de A-empates, solo en la RTX 5070. | Documentar como límite; el autotest ya existente basta para detectar el fallo en otra GPU. | — |
| A12 | Baja | `DemoMain:1932`; `V2:1060-1072`; regex de contrato `[-0-9.]+` en `V2:2895+` | Etiqueta `frame=119` para datos del frame 120 (falla cerrado, pero confunde). La regex rechaza `inf`: un juego con Z invertida o plano lejano infinito daría "malformed". | Añadir campo `diag_frame=` explícito; aceptar `inf` en la regex. | E1.2 |
| A13 | Baja | `TD.cpp:6296-6356` (`changedInHud > 0` en `:6339`) | La condición de PASS en C++ del HUD es solo `changedInHud > 0`; V2 la endurece al 99 %. Solo se verifica en los frames 30/60/90/120. | Mover el umbral al C++ o documentar que la verdad está en V2. | E1.9 |
| A14 | Baja | `TD.cpp:216-236` | Si falla una escritura, el trace queda mudo y sin marca final; V2 ve "faltan eventos", no "fallo de E/S". | Evento final `event=trace_end lines=N write_failed=0` y exigirlo en V2. | E1.2 |
| A15 | Baja | `V2` casos con `Readback`; `TD.cpp:4684,5646` (`captures >= 8`) | Los readbacks de reproyección se cortan a 8 capturas por proceso sin evento que lo diga. | Registrar `event=readback_budget_exhausted` una vez. | E1.12 |

Comprobado y **no** es un fallo: el `mv_sanity` del frame 1 (`max_abs=0.000000 status=pass` en `152543`) se mide después del borrado, porque `log_mv_sanity` corre dentro de `EvaluateSuperSampling`. Es coherente; lo que falta es la medida **previa** al borrado (A2).

---

## 4. Causas raíz

### 4.1 MV basura en el frame 1

> **Estado tras E1.3 (2026-12-21):** vinculo causal **confirmado con alta confianza** por A/B en el camino diagnostico `-diagnostic-no-mv-clear`: sin arreglo 5/10 ejecuciones con basura finita en frame 1 (65504 / 159,5; `run-20261221-021815`…`021927`), con arreglo 0/10 (`022127`…`022241`, `max_abs=0.001953`); exacto unilateral p≈0,016. Limites: un solo par de binarios, lotes no intercalados, sin diff de fuente archivado entre ambos exes. Lineas actuales: `DemoMain.cpp:506` (inicializacion), `:956` (vista previa = actual si no hay vista previa valida), `:1153` (AdvanceFrame).


- **Evidencia [V]:**
  - `DemoMain:505`: `dm::affine3 m_CameraPreviousMatrix;` sin inicializador. `affine.h:17`: `affine() { }`.
  - `DemoMain:952`: `renderPlanarViewPrevious->SetMatrices(m_CameraPreviousMatrix, projection);`
  - `DemoMain:1145-1150`: la primera asignación ocurre en `AdvanceFrame()`, al final del frame 1.
  - `DemoMain:998,1480-1486`: el G-buffer se dibuja con `enableMotionVectors = true` y la vista previa.
  - `DemoMain:1954-1962`: si `!m_PreviousViewsValid`, se borra la textura de MV a 0.
- **Defecto confirmado en el código:** el frame 1 usa una matriz sin inicializar (`DemoMain:505`, usada en `:952` antes de la primera asignación en `:1149`). **Vínculo causal con la basura observada: hipótesis [H]**, a confirmar con E1.3. Si es la causa, explicaría la intermitencia (depende de lo que hubiera en esa memoria), pero eso no está medido.
- **Hipótesis [H]:** que sea la causa de la basura observada y la **única** fuente. Los reinicios posteriores (`m_PreviousViewsValid=false` en `DemoMain:866,1082,1197`) usan una matriz antigua pero válida, no basura.
- **No verificado:** la cifra del worker ("28 800 px a 65504, ~2 de 7 ejecuciones").
- **Experimento falsable:**
  1. Añadir `event=prev_view_matrix frame=1 finite=<0|1> hash=<fnv>` y un `mv_sanity stage=pre_clear`.
  2. Interruptor de diagnóstico `-diagnostic-no-mv-clear` (solo para la prueba).
  3. Sin el arreglo, 10 ejecuciones con el interruptor: se espera al menos una con `pre_clear` `nonfinite>0` o `max_abs` enorme. Si las 10 salen limpias, la hipótesis de frecuencia queda en duda (no la existencia del defecto, que está en el código).
  4. Con la matriz inicializada, 10 ejecuciones con el interruptor: las 10 deben dar `pre_clear max_abs=0` en el frame 1. Una sola que falle refuta "única fuente".

### 4.2 "27 frente a 70 píxeles"

- **Evidencia [V]:**
  - `PROJECT_HANDOFF.md`: 89 píxeles cambian entre dos valores de perfil NVIDIA (30 en vista directa + 59 en inversa). Aciertos por capa: directa `25,4,1,0,0,0,0,0`; inversa `37,15,5,1,0,1,0,0`.
  - `DEMO\README.md:186-215`: "27" = 5 + 22 = píxeles cuyo candidato alfa más cercano no era la superficie elegida. Aritmética: directa 4+1 = 5; inversa 15+5+1+1 = 22.
  - `152543`: `SCENE_ALPHA_LIMIT remaining_after_limit=70 extra_fragments=132 remaining_opacity_ge_half=46`.
- **Conclusión [V] parcial:** son métricas distintas, no una contradicción probada:
  - "27" en `DEMO\README.md:202` = píxeles previamente sin resolver cuyo cambio de candidato (5+22) se explicó después al encontrar los candidatos.
  - Ojo: `PROJECT_HANDOFF.md:80` **también** usa "27", pero para "píxeles cuyas capas posteriores no se observaron" en un ciclo cuya captura no terminó. Es otra población con el mismo número.
  - "70" = píxeles actuales de la vista directa con fragmentos más allá de la capa 8 (`run-20261219-152543`).
  - El solapamiento entre los conjuntos **no se calcula** (tope de 64 coordenadas, A4): punto abierto.

| | "27" | "70" |
|---|---|---|
| Población | Píxeles antes sin resolver entre los 89 que cambian entre perfiles (el handoff usa también "27" con otro significado) | Todos los 57 600 píxeles de la vista directa |
| Vistas | Directa + inversa | Solo directa |
| Criterio | El candidato coincidente está en la capa ≥ 1 | Queda al menos un fragmento alfa más profundo que la capa 8 |
| Oclusión opaca | No aplica | No se considera (A5) |

- **Pendiente [H]:** cuántos de los 70 caen dentro de los 89. Hoy no se puede calcular: faltan 6 coordenadas (A4).
- **Experimento falsable (E1.5):** con todas las coordenadas registradas, V2 imprime `LIMIT_VS_CHANGED limit=70 changed=89 intersection=K`. Predicción a refutar: `K` es pequeño y la variante con oclusión opaca reduce los 70. Si la variante con oclusión da 70 exactos, A5 no afecta a esta escena.

### 4.3 Cuelgue silencioso de V2 al arrancar

- **Hechos [V]:**
  - 4 ejecuciones con `harness-stdout.log` y `harness-stderr.log` de 0 bytes y sin carpeta `results`: `run-20261219-134427`, `-144535`, `-150115`, `-150625`. V2 no llegó a su `New-Item $OutputPath` (~línea 107).
  - `unified:137-138`: `Start-Process powershell.exe ... -Wait -PassThru -NoNewWindow -RedirectStandardOutput ... -RedirectStandardError ...`. Sin redirección de stdin, sin `-NonInteractive`, sin tiempo límite.
  - Transcripción de un worker (`...\subagents\agent-a3e75b4b49ce7f9a9.jsonl`): el `powershell.exe` hijo tenía CPU 0, sin procesos hijo y sin demo; hubo que matarlo.
  - Los cuelgues ocurrieron con el harness lanzado desde cadenas de Git Bash con salida redirigida; dos justo después de una compilación nueva del demo.
- **Hipótesis sin ordenar (no se ha medido su probabilidad relativa; H1-H3 son etiquetas, no un ranking):**
  - **H1:** el `powershell.exe` hijo se bloquea al iniciar el host por el stdin/consola heredados (la herramienta del agente no da una consola real).
  - **H2:** análisis de Defender/AMSI tras copiar ~350-400 MB de binarios y un script de 3075 líneas.
  - **H3:** presión de memoria (15 GB, hubo una ejecución interrumpida por memoria: `152732`).
  - Riesgo adicional verificado: MSBuild con `/m` y sin `/nr:false` deja nodos vivos que pueden retener handles heredados.
- **Nada de esto está probado.** No se ejecutó ningún experimento.
- **Experimento falsable (E1.1):**
  1. Primera línea de V2: latido a `harness-phase.log` (`phase=v2_start pid=...`), y otro al entrar en cada caso. Distingue "no arrancó" de "arrancó y se bloqueó".
  2. Lanzar el hijo con `-NonInteractive -InputFormat None` y stdin cerrado; sustituir `-Wait` por `WaitForExit(<límite>)`.
  3. Al vencer el límite: volcar a `harness-hang-<sello>.txt` el estado del proceso (hilos, `WaitReason`, línea de comandos, hijos, memoria libre) y solo entonces matarlo.
  4. Reproducción (solo **después** de que el arreglo de staging de E1.1 haya aterrizado, ver presupuesto de disco en E1.1): 30 lanzamientos seguidos de `-HudOnly` en el mismo contexto (cadena de Git Bash con redirección), con y sin el arreglo. Predicción de H1: ≥ 1 cuelgue sin el arreglo y 0 con él. Si cuelga también con stdin cerrado, H1 queda refutada y el volcado apunta a H2/H3.

### 4.4 Objetivo (a): identidad de primitiva/draw en la pasada ORIGINAL del G-buffer

- **Restricción:** la pasada original no puede cambiar (formato del slot 0, alpha-to-coverage, `clip`, profundidad). Añadir un MRT la alteraría.
- **Hechos [V]:**
  - La pasada original es `GBufferFillPass` vía `RenderCompositeView` (`DemoMain:1480-1486`), con batching y sin observador.
  - Existe el patrón "profundidad EQUAL, escritura de color enmascarada" en `DiagnosticObjectIdPass` (`DemoMain:368-386`).
  - `IGeometryDrawObserver::BeforeDraw` desactiva el batching cuando hay observador.
  - Los ordinales de draw cambian entre procesos (`PROJECT_HANDOFF.md`).
  - RenderDoc 1.47 instalado: `renderdoccmd capture -w -c <plantilla> <exe> <args>` y `qrenderdoc --python <script.py>` existen (comprobado con `--help`). `renderdoc_app.h` está en la carpeta de instalación.
- **Diseño propuesto (dos fuentes independientes que deben coincidir):**
  1. **Identidad dentro del demo, sin tocar la pasada original.** Justo después de `GBufferFill`, una pasada con la profundidad original en solo lectura y comparación `EQUAL`, que replica el `clip` del material y escribe `(materialID, SV_PrimitiveID, id de draw normalizado)` en un destino propio. Una segunda pasada aditiva cuenta cuántos fragmentos pasan `EQUAL` por píxel; cuenta > 1 = píxel ambiguo, que se reporta, no se descarta.
  2. **Oráculo externo con RenderDoc sobre la pasada original real.** Capturar el frame 120 del demo **sin ReShade** (la identidad del G-buffer no depende del add-on, y así se evita la coexistencia ReShade + RenderDoc). Un script de Python usa el historial de píxel sobre el slot 0 del G-buffer para N píxeles y obtiene evento y primitiva del último fragmento que pasó.
  3. **Normalización del draw:** el id de draw se sustituye por un hash estable (rangos de índices y vértices + hash de la transformación + materialID), igual en ambas fuentes.
- **Riesgos [H]:** que NGX no arranque bajo RenderDoc (entonces capturar con `-aamode taa` y comprobar que el jitter de la escena es el mismo, o inyectar la captura con la API en proceso); que el historial de píxel de RenderDoc no dé `primitiveID` fiable con alpha-to-coverage.
- **Experimento falsable (E1.6 y E1.7):** muestra = los 70 del límite + los 89 cambiantes + 200 al azar con semilla fija. `IDENTITY_ORACLE compared=N mismatches=0 ambiguous=A`. Control de mutación: desplazar en 1 el id de primitiva del lado del demo debe dar `mismatches=N`. Si el oráculo no puede dar primitiva, el criterio (a) se cierra solo con la fuente 1 y se anota como `UNVERIFIABLE` de forma independiente.

---

## 5. Criterios de salida de la Etapa 1

Cada criterio debe poder fallar. "Evidencia" cita lo que ya existe; "Hueco" es lo que falta. **Ambas columnas son del momento del plan;** el estado vigente de D1-D8, C1-C6 y K1-K6 irá en la tabla de cierre de E1.13, en `MAPA`.

### 5.1 Lo que solo prueba el DEMO (ya hecho, o casi)

| # | Criterio | Evidencia | Hueco |
|---|---|---|---|
| D1 | Contrato de evaluación DLSS completo y coherente en todos los frames muestreados | `152543`: `DLSS_EVAL_CONTRACT frames=72` | A1 (no vacío), A12 (`inf`) |
| D2 | Readback de parámetros NGX sin desajustes y con control de clave ausente | `NGX_PARAM_READBACK mismatches=0`, `missing_key_control=not_found` | A9 |
| D3 | MV finitos, en rango y con convención comprobada (signo, unidades) | `MV_SANITY max_abs=0.001965`; controles de reproyección en la suite `153205` | 4.1 (frame 1 sin borrado) |
| D4 | Jitter coherente y razones correctas en cambios de tamaño y reset | `JITTER_DELTA first:1, ok:71` es de `152543`; `size_change:2` es de `152640` | A7 (exigir razones) |
| D5 | Capas alfa: 8 capas, empates clasificados, límite reportado sin descarte | `152543`: 9238 empates `same_primitive`, límite 70/132/46 | A3, A4, A5 |
| D6 | Identidad en la pasada original del G-buffer (objetivo a) | — | 4.4 completo |
| D7 | HUD-less + máscara válidos dentro del demo | `152722`: `HUD_RESOURCES samples=4 hud_pixels=16320 ... status=pass` | A13 |
| D8 | Ningún caso con DLSS puede pasar sin evaluaciones NGX | — | A1 |

### 5.2 Lo que debe capturar y validar el ADD-ON (hueco principal)

| # | Criterio | Evidencia | Hueco |
|---|---|---|---|
| C1 | El add-on observa por sí mismo la llamada de evaluación NGX y registra recursos, dimensiones, jitter, escala de MV y reset | — | Todo (E1.8a, E1.8b) |
| C2 | Lo observado por el add-on coincide con el contrato del demo en cada frame muestreado (misma dirección de recurso, mismos valores) | Hoy solo hay unión de punteros hecha por V2 con `bound_view` | E1.8b |
| C3 | El add-on valida contenido de al menos profundidad y MV (formato, tamaño, finitud, rango) con lectura propia y declarada | — | E1.8b |
| C4 | El add-on recibe HUD-less y máscara del demo y repite la comprobación `changed_in_hud` | Recursos solo dentro del demo (`MAPA`) | E1.9 |
| C5 | Logger del add-on limpio en todos los casos | `logger_shutdown` exigido por V2 | — |
| C6 | Ciclo de vida: cambio de tamaño, varios swapchains, recurso tardío, sin fugas ni eventos duplicados | Casos `resource-resize*`, `multi-swapchain`, `late-addon-resource` en `153205` | Repetir con C1-C4 activos |

### 5.3 "Luego conecta OptiScaler usando sus interfaces reales": conexión mínima segura

| # | Criterio | Evidencia | Hueco |
|---|---|---|---|
| K1 | El núcleo se inicializa en modo add-on **sin** instalar hooks ni reenvíos de proxy; un log lo demuestra (`core_init hooks_installed=0`) | Hoy no se inicializa (`dllmain.cpp:2868-2873`) | E1.10 |
| K2 | Se crea una feature DX11 y se evalúa con los recursos capturados en C1. **Ruta recomendada (D5):** llamadas en proceso a las funciones `NVSDK_NGX_D3D11_*` del propio módulo (`NVNGX_DLSS_Dx11.cpp`), tras el inventario de E1.10. **Alternativa explícita:** `FeatureProvider_Dx11::GetFeature` + `IFeature_Dx11::Init/Evaluate` directos | Interfaces leídas en ambos casos | E1.11a/b |
| K3 | La salida va a una textura **propia del add-on**, no se presenta, y tiene contenido no trivial (difiere de un escalado bilineal en una métrica acotada, tamaño de display, control negativo de entrada constante) | — | E1.11b |
| K4 | No interferencia: con la conexión activa, todas las aserciones de escena del demo siguen dando los mismos resultados | — | E1.11c |
| K5 | El estado del contexto D3D11 se guarda y se restaura; comprobado con el caso `all-target-bindings` | — | E1.11c |
| K6 | El build del proxy (`/p:OptiScalerFrontend=Proxy`) sigue compilando | Regla de `CLAUDE.md` | Comprobar en cada etapa que toque `dllmain.cpp` |

**Lo que NO se debe suponer** (verificado o declarado sin verificar):

- Que los exports `NVSDK_NGX_*` del `.addon64` sean una ABI utilizable **a través del cargador/tabla de exportación**: existen (53), pero el núcleo detrás no está inicializado. Esto no impide la ruta recomendada, que llama a las mismas funciones como código del propio módulo, en proceso, después de inicializar el núcleo (E1.10). [V]
- Que `Source.def` describa NGX: no contiene ninguna entrada `NVSDK_NGX_*`. [V]
- Que se puedan renombrar DLL entre proxy y add-on. (Regla de `CLAUDE.md`.)
- Que DLSS esté disponible: `CreateFeature` elige `Dx11Upscaler` de la configuración, si no DLSS si hay capacidad, si no FSR 2.2 (`NVNGX_DLSS_Dx11.cpp:504+`). [V]
- Que `NVSDK_NGX_D3D11_Init_Ext` sea inocuo: llama a `NVNGXProxy::InitNVNGX()` y a `UpdateInitPaths` cuando `DLSSEnabled` (`NVNGX_DLSS_Dx11.cpp:92-160`). Sus efectos completos **no se han inventariado**. [V parcial]
- Que `IFeature_Dx11` no dibuje: crea `Menu_Dx11` (ImGui) cuando `!OverlayMenu` (`IFeature_Dx11.cpp:81-82`). [V]
- Que el contador de presents sea un id de frame universal (`README.md` lo advierte). [V]

---

## 6. Hoja de ruta (Etapa 1)

Tamaños: S ≈ un worker corto; M ≈ un worker completo; L ≈ partir en dos si se atasca. Todas las etapas terminan con el ciclo obligatorio de `CLAUDE.md` y `double-check`. Orden recomendado: el de la tabla.

| Etapa | Objetivo | Tamaño | Depende de | Estado (commit demo / app) | Traspaso que la inicia o retoma |
|---|---|---|---|---|---|
| E1.1 | Harness que no se cuelga en silencio y staging ligero | M | — | cerrada | — |
| E1.2 | V2 sin PASS vacíos | M | E1.1 | cerrada | — |
| E1.3 | MV del frame 1: confirmar la causa | S | E1.1 (staging), E1.2 | cerrada | — |
| E1.4 | Controles de empate solo-draw y solo-primitiva; coordenadas completas | M | E1.2 | cerrada (`eacbca5` / `571e90c4`) | — |
| E1.5 | Cerrar "27 frente a 70" y variante con oclusión opaca | M | E1.4 | cerrada, parcial (ver `MAPA`) | — |
| E1.6 | Objetivo (a), fuente 1: identidad `EQUAL` dentro del demo | M | E1.4 | cerrada | — |
| E1.7a | Objetivo (a), fuente 2: captura RenderDoc sin ReShade y apertura del `.rdc` | S | E1.6 | cerrada (`d13b5ee` / `92e8c9db`) | — |
| E1.7b | Objetivo (a), fuente 2: script oráculo y comparación | M | E1.7a | cerrada (`6a93087` / `8df5a204`) | — |
| E1.8a | Add-on: punto de enganche y observación de punteros de la evaluación NGX | M | E1.2 | cerrada (`53da5d0` / `c90cad3b`) | T1 aplicado |
| E1.8b | Add-on: valores de parámetros y validación de contenido (profundidad y MV) | M | E1.8a | cerrada (`a89e2fc` / `153b412f`) | — |
| E1.9 | Add-on: recibir HUD-less y máscara | M | E1.8b | cerrada (`53c7094` / `5c465bdb`) | — |
| E1.10 | Inicialización mínima del núcleo en modo add-on | M | E1.8a | cerrada (`688b7db` / `9a3a9e08`) | — |
| E1.11a | Conexión: crear y liberar la feature FSR 2.2 sin evaluar | S | E1.10 | cerrada (`1e7ab32` / `4cae9378`) | — |
| E1.11b | Conexión: evaluar a textura propia con comprobación de calidad | M | E1.11a, E1.8b | cerrada (`814ddfc` / `f1918013`) | T2 aplicado |
| E1.11c | Conexión: no interferencia y restauración de estado | S | E1.11b | cerrada (`312c655` / `e4ec51f2`) | T3 aplicado |
| E1.12 | Refactor incremental de `TD.cpp` y V2 | M | Cualquiera tras E1.2 | cerrada, división parcial (`d13b5ee` / `92e8c9db`) | — |
| E1.13 | Cierre: suite completa, `MAPA` actualizado, lista de traspaso a la Etapa 2 | S | E1.1-E1.12 | cerrada (ver `git log`, mensaje "E1.13") | T3b aplicado |
| E1.14-prep | Respaldo de V3, lector de logs con menos RAM y "autor de cada píxel" | S | E1.13 | cerrada el 2026-12-23 | T4c aplicado |
| E1.14a | Todas las variantes con backend nativo DX11 | M | E1.14-prep | cerrada 2026-12-23 (XeSS y Ray Reconstruction no pueden en DX11 aquí; presets sin comprobar) | `MAPA`, "E1.14a" |
| E1.14b1 | **1_A.** Puente DX11→DX12: upscalers DX12 | L | E1.14a | cerrada 2026-12-23 (7 variantes funcionan; 4 no superan el criterio de imagen en un fotograma) | `MAPA`, "E1.14b1" |
| E1.14e1 | **1_A, la cierra.** Add-on utilizable: salida visible, panel en ReShade y elección de upscaler, sin frame generation | L (partir) | E1.14b1 | cerrada (2026-12-24), y con ella 1_A: harness, dos juegos reales y panel; commits app `041c517f` y demo `b1b7261` | `MAPA`, "E1.14e1" |
| E1.14b2 | **1_B.** Frame generation por DX12 | L | E1.14e1 | cerrada (2026-12-25) en el demo; apagada por defecto, sin juegos reales todavía | `MAPA`, "E1.14b2 - Cierre" |
| E1.14c | **1_B.** Puente DX11→Vulkan: upscalers y FG Vulkan. Partida en **c1** (upscalers) y **c2** (FG Vulkan) (partición de Opus 5.6, 2026-12-25) | L | E1.14a | c1 en pausa (2026-12-25: funciona en el demo, faltan los arreglos V1-V9 y el cierre; el usuario adelantó E1.14e1b); c2 pendiente | — |
| E1.14d | **1_B.** Cambio de variante en caliente | S | E1.14a-c | pendiente | — |
| E1.14e1b | **1_B.** Menú original de OptiScaler, abierto con un botón en la pestaña de ReShade o la tecla Insert (propuesta del usuario, 2026-12-24) | M | E1.14e1 | cerrada (2026-12-25), en el demo; límites en el mapa, "E1.14e1b - Cierre" | — |
| E1.14e2 | **1_B.** Frame generation en el add-on utilizable y en su panel | M | E1.14b2, e1, e1b, f1-f3 | pendiente | — |
| E1.14f | **1_B.** Juegos DX11 x64 SIN upscaler ni FG propios: upscaling (principal) y FG (secundaria) con datos propios (propuesta del usuario, 2026-12-25) | L (partir) | E1.14e1b | aprobada por el usuario (2026-12-25); f1 cerrada en el demo y aprobada por el usuario el 2026-12-25; banco de escenas, grupo 1, FG por encima de x2 (solo demo), comparativa del demo y ronda de diagnóstico, cerrados el 2026-12-26; f2 medida (el primer intento no superó a f1); f3 reabierta, segundo intento en marcha | — |
| E1.15 | **1_B.** Puentes x64 por API de juego (DX9, DX10, DX11, DX12, Vulkan) y DX9-DX12→Vulkan. **Última de la Etapa 1** | L (partir) | E1.14e2 | pendiente | — |
| E1.16 | **1_B, al final.** Acabado y facilidad de uso | M | E1.15 | **propuesta** (usuario, 2026-12-30) | — |
| 1_C | ReShade oficial 6.9.1 o posterior en lugar de la 6.8.0 corregida | S | 1_B cerrada | aprobada, sin ejecutar; recordar al usuario al cerrar 1_B | `STAGE1_PLAN_1C-RESHADE_6.9.1.md` |

### Orden vigente de la Etapa 1 (2026-12-30; pedido por el usuario, redactado por Opus 5.6)

Esta tabla manda sobre cualquier otro orden escrito en los documentos. La columna "Puesto" es la numeración actualizada; los códigos E1.x no cambian, porque los citan logs, mapa y commits.

| Puesto | Código | Qué es | Estado |
|---|---|---|---|
| 1-16 | E1.1 a E1.13 | Diagnóstico y conexión en DX11 (E1.7, E1.8 y E1.11 van partidas) | cerradas |
| 17 | E1.14-prep | Preparación y "autor de cada píxel" | cerrada |
| 18 | E1.14a | Upscalers nativos de DX11 | cerrada |
| 19 | E1.14b1 | Upscalers de DX12 por puente | cerrada |
| 20 | E1.14e1 | Add-on utilizable con panel; **cierra 1_A** | cerrada |
| 21 | E1.14b2 | Frame generation por DX12 | cerrada (demo) |
| 22 | E1.14e1b | Menú original de OptiScaler | cerrada (demo) |
| 23 | E1.14f1 | NativeSR espacial | cerrada (demo) |
| 24 | — | Banco de escenas (grupo 1), FG por encima de x2, comparativa y diagnóstico | cerrados (demo) |
| **25** | **E1.14f2 y f3** | **Datos propios y upscaling temporal; HUD y mira. En curso: ronda B5** | **en curso** |
| 26 | — | Latencia de NativeSR, ANR FG y grupo 2 del banco (punto 7 de P4j) | pendiente |
| 27 | E1.14e2 | Panel completo con frame generation; tema Aero Frutiger | pendiente |
| 28 | E1.14f4 | NativeFG | pendiente |
| 29 | E1.14c (c1 y c2) | Puente a Vulkan | c1 en pausa |
| 30 | E1.14d | Cambio de variante en caliente | pendiente |
| 31 | E1.14f5 | Solo la escena a menos resolución | pendiente |
| 32 | E1.15 | Puentes x64 por API de juego | pendiente |
| 33 | E1.16 | Acabado y facilidad de uso; **cerraría 1_B** | **propuesta** (usuario, 2026-12-30) |
| 34 | 1_C | ReShade 6.9.1 o posterior | aprobada, sin ejecutar |

**Estado (2026-12-23):** E1.1-E1.13 cerradas el 2026-12-22 (evidencia y límites en `MAPA`). E1.14-prep, E1.14a y E1.14b1 cerradas el 2026-12-23; E1.14e1 (cierra 1_A), el 2026-12-24; E1.14b2, E1.14e1b y E1.14f1, el 2026-12-25; banco de escenas del demo (grupo 1), el 2026-12-26; orden: E1.14f2 y f3 → latencia de NativeSR → E1.14e2 → E1.14f4 → E1.14c → E1.14d → E1.14f5 → E1.15 (cierra 1_B). Los commits de cada sub-etapa están en `git log` de cada repo.

### E1.1 — Harness que no se cuelga en silencio y staging ligero

- **Archivos:** `unified`, `V2` (solo cabecera y entrada de caso).
- **Semilla del brief:**
  - Añade latidos de fase a `harness-phase.log` (primera línea ejecutable de V2 y al entrar en cada caso).
  - Lanza el hijo con `-NonInteractive -InputFormat None`, stdin cerrado y `WaitForExit(<límite>)` en vez de `-Wait`.
  - Al vencer el límite, vuelca el estado del proceso a `harness-hang-<sello>.txt` antes de matar **solo** los procesos que lanzó el harness.
  - Añade `/nr:false` a MSBuild; acota la búsqueda del add-on a `x64\Release`; no copies `ngx_dlss_demo_diagnostics-*.exe` al staging.
  - No borres ninguna ejecución anterior ni ningún log.
- **Presupuesto de disco (condición previa de toda repetición de 30/20 ejecuciones):** hoy `harness-runs` ocupa ~29,3 GB; cada ejecución de un caso añade ~350-400 MB de staging y la de 17 casos ~2 GB. 30 lanzamientos sin el arreglo de staging serían ~11-12 GB más. Por eso el arreglo de staging de esta etapa debe aterrizar **antes** de cualquier repetición (E1.1 y E1.3): copiar solo los archivos necesarios, y para el contenido de `bin` de solo lectura usar enlaces duros o una unión (junction) en lugar de copias. El disco se gestiona **sin borrar evidencia**; si aun así faltara espacio, mover ejecuciones antiguas a otra unidad solo con consentimiento explícito del usuario (D2). Nunca se proponen borrados de logs.
- **Comprobación falsable:** 30 lanzamientos de `-HudOnly -FastExit` desde una cadena de Git Bash con redirección: 30 con `HARNESS_SUMMARY`, 0 archivos `harness-hang-*`. Control: forzar un límite de 1 s debe producir el volcado y código de salida distinto de 0.
- **Riesgo:** cambiar la forma de lanzar puede alterar la captura de stdout; comprobar que `harness-stdout.log` conserva las mismas líneas `PASS`.

### E1.2 — V2 sin PASS vacíos

- **Archivos:** `V2`, `TD.cpp` (evento `trace_end`, campo `diag_frame`), `DemoMain` (evento de caída a TAA).
- **Semilla del brief:**
  - Declara por caso `MinNgxEvaluations`; todo caso con `-aamode dlss` falla si hay menos.
  - Sustituye la lista de permitidos de `V2:933` por "cualquier `status=error` falla salvo excepciones nombradas".
  - Saca las aserciones nuevas del `if ($evalInputs.Count)`: sin entradas en un caso DLSS = fallo.
  - Exige razones de `jitter_delta` por caso (`size_change ≥ 1` en `resource-resize-dlss`, `reset` donde corresponda).
  - Acepta `inf` en la regex del contrato; exige `event=trace_end write_failed=0`.
  - Añade modo `-ReplayDir <carpeta results>` que aplica las aserciones a logs ya guardados, sin lanzar el demo.
- **Comprobación falsable:** prueba de mutación con `-ReplayDir` sobre una **copia** de los logs de `152722`: (1) quitar las líneas `ngx_dx11_evaluate_inputs` debe dar `FAIL`; (2) insertar una línea `event=mv_sanity ... status=error` debe dar `FAIL`; (3) sin mutar, `PASS`. Los logs originales no se tocan.
- **Riesgo:** el modo de repetición exige separar análisis de lanzamiento en V2; si resulta grande, entregarlo como E1.2b.

### E1.3 — MV del frame 1: confirmar la causa

> **Hecho (2026-12-21):** ver estado en 4.1 y en el `MAPA` (seccion E1.3).

- **Archivos:** `DemoMain`, `TD.cpp`, `V2`.
- **Semilla del brief:** aplica el experimento de 4.1. Inicializa `m_CameraPreviousMatrix`; cuando `!m_PreviousViewsValid` usa la matriz actual como previa. Conserva el borrado. Añade `mv_sanity stage=pre_clear` y el interruptor `-diagnostic-no-mv-clear`.
- **Condición previa:** el arreglo de staging de E1.1 ya aterrizó (presupuesto de disco de E1.1); sin él no se lanzan las 10 + 10 ejecuciones.
- **Objetivo real:** confirmar o refutar el vínculo causal entre la matriz sin inicializar y la basura observada (4.1).
- **Comprobación falsable:** selector nuevo `-Frame1MvOnly`: 10 ejecuciones con el interruptor; todas con `stage=pre_clear frame=1 nonfinite=0 max_abs=0`. Antes del arreglo, registrar cuántas de 10 fallan.
- **Riesgo:** bajo. No cambiar el comportamiento de frames posteriores (comparar `MV_SANITY max_abs` con `152543`).

### E1.4 — Controles de empate y coordenadas completas

- **Archivos:** `DemoMain:1664-1806`, `material_front_alpha_ps.hlsl`, `TD.cpp:3425-3540`, `V2:1267,1291`.
- **Semilla del brief:**
  - Control **solo-draw**: material y posición reales, textura de draw a cero. Como los ids de draw son ≥ 1, todo debe salir `distinct`.
  - Control **solo-primitiva**: material y draw reales, textura de primitiva borrada a −1 (el 0 es una primitiva legal). Todo debe salir `distinct`.
  - Control **positivo**: las tres reales → debe reproducir el resultado normal.
  - Registra un hash del orden de draws por pasada y exige que coincida.
  - Elimina el tope de 64 coordenadas (o emite un mapa de bits por fila).
- **Comprobación falsable:** `-SceneJitterOnly -SceneCoverageCapture`: en `SCENE_ALPHA_TIE_CONTROL`, para cada término mutado (`kind=draw`, `kind=primitive`, `kind=material`) `distinct` debe ser igual a la línea base de empates de la capa 1 (2820 en `run-20261219-152543`; se lee de la línea base de ese mismo run, no se fija en V2); `limit_pixel_rows == remaining_after_limit` (70). Mutación de código temporal: forzar `previousDraw.x == previousDraw.x` en el shader debe hacer fallar el control solo-draw.
- **Riesgo:** medio; el control solo-primitiva depende del formato de la textura de posición (canal `w`).

### E1.5 — "27 frente a 70" y oclusión opaca

- **Archivos:** `DemoMain` (pasada de profundidad opaca previa), `TD.cpp`, `V2`.
- **Semilla del brief:** añade una variante del conteo de límite con la profundidad opaca como techo. Publica las coordenadas de los 89 píxeles cambiantes en el mismo formato. V2 calcula la intersección.
- **Comprobación falsable:** `LIMIT_VS_CHANGED limit=<n> limit_visible=<m> changed=89 intersection=<k>` con `m ≤ n`; control: `m == n` cuando se desactiva la pasada opaca.
- **Riesgo:** los 89 dependen de dos valores de perfil NVIDIA; si el worker no puede cambiar el perfil, usar las coordenadas ya guardadas en logs anteriores y declararlo.

### E1.6 — Objetivo (a), identidad dentro del demo

- **Archivos:** `DemoMain` (pasada nueva tras `GBufferFill`), shader nuevo, `TD.cpp`, `V2`.
- **Semilla del brief:** implementa la fuente 1 de 4.4. No modifiques `GBufferFillPass` ni sus destinos. Reporta píxeles ambiguos.
- **Comprobación falsable:** `GBUFFER_IDENTITY pixels=57600 identified=<n> ambiguous=<a> background=<b>` con `n + a + b == 57600`; el hash del slot 0 del G-buffer debe ser idéntico con y sin la pasada nueva (prueba de que la original no cambió).
- **Riesgo:** medio; el batching se desactiva al usar observador, lo que cambia el orden de draws respecto a la pasada original. Por eso se normaliza por hash.

### E1.7a — Objetivo (a), captura RenderDoc sin ReShade

- **Archivos:** selector nuevo en V2 (solo captura), sin script de análisis aún.
- **Semilla del brief:** captura el frame 120 **sin ReShade** con `renderdoccmd capture`. Si NGX no arranca bajo RenderDoc, decláralo y usa TAA con la misma secuencia de jitter. Comprueba que el `.rdc` se abre y lista eventos.
- **Objetivo:** tener una captura utilizable (o declarar `UNVERIFIABLE`) antes de escribir el oráculo.
- **Comprobación falsable:** `RDC_CAPTURE frame=120 rdc_bytes>0 events>0 reshade_loaded=0` comprobado por script/grep; control: pedir el frame 999999 debe fallar con código distinto de 0.
- **Riesgo:** alto (incógnita de NGX bajo RenderDoc). Si no hay captura utilizable, parar y reportar `UNVERIFIABLE`.
- **Tamaño:** S.

### E1.7b — Objetivo (a), script oráculo y comparación

- **Archivos:** script nuevo `DEMO\tools\renderdoc_identity_oracle.py`, selector en V2, integración opcional de `renderdoc_app.h` tras un indicador.
- **Semilla del brief:** con `qrenderdoc --python` y la captura de E1.7a, consulta el historial de píxel de la muestra y compara con el volcado de E1.6.
- **Comprobación falsable:** `IDENTITY_ORACLE compared=N mismatches=0`; control de mutación con `mismatches=N`.
- **Riesgo:** alto; el historial de píxel puede no dar `primitiveID` fiable con alpha-to-coverage. Si el oráculo no da primitiva, cerrar (a) con la fuente 1 y anotar `UNVERIFIABLE` de forma independiente.
- **Tamaño:** M.

### E1.8a — Add-on: punto de enganche y punteros de la evaluación NGX

> **Traspaso:** T1 (`988636ed` → `8303abea`): generado, recibido y **aplicado**. (Detalle: sección 9.)

- **Archivos:** `OptiScaler\dllmain.cpp` (solo bajo `OPTISCALER_RESHADE_ADDON`) o, mejor, un archivo nuevo `OptiScaler\AddonNgxObserver.{h,cpp}`; `V2`.
- **Semilla del brief:**
  - Primero, solo lectura: lista de módulos cargados por el demo y símbolo NGX que llama realmente el SDK estático; parar si no hay un punto de enganche estable.
  - Intercepta `NVSDK_NGX_D3D11_EvaluateFeature` y registra `event=addon_ngx_evaluate` con los cuatro punteros (color, salida, profundidad, MV).
  - Usa la biblioteca de hooks que el núcleo ya enlaza (Detours: `OptiScaler.vcxproj:63,522`); no añadas MinHook.
  - Opt-in por variable de entorno; desactivado por defecto.
- **Comprobación falsable:** V2 exige, para cada `ngx_dx11_eval_contract` del demo, un `addon_ngx_evaluate` con los mismos cuatro punteros (conteo igual). Control: con la variable sin poner, 0 eventos y el caso que los exige falla.
- **Riesgo:** alto (enganche no verificado).
- **Tamaño:** M.

### E1.8b — Add-on: valores y validación de contenido

- **Archivos:** mismos que E1.8a; `V2`.
- **Semilla del brief:** lee los parámetros con un lector tolerante (idea de GITC, MIT, con atribución); registra tamaños, formatos, jitter, escala de MV y reset en `addon_ngx_evaluate`. Añade lectura propia y **declarada** de profundidad y MV en frames muestreados (`event=addon_mv_sanity`, `event=addon_depth_sanity`).
- **Comprobación falsable:** los valores numéricos del add-on coinciden con los del contrato del demo en cada frame muestreado; `addon_mv_sanity` igual a `mv_sanity` del demo; control de mutación: alterar un valor leído (p. ej. el jitter) en una copia de los logs con `-ReplayDir` debe dar `FAIL`.
- **Riesgo:** medio.
- **Tamaño:** M.

### E1.9 — Add-on: HUD-less y máscara

- **Archivos:** `TD.cpp` (HUD), add-on, `V2` (`hud-resources`).
- **Semilla del brief:** el demo etiqueta las dos texturas con `SetPrivateData` y un GUID fijo del proyecto. El add-on las localiza entre los recursos que ya rastrea, registra `event=addon_hud_resources` y repite la comprobación de cambio dentro de la máscara.
- **Comprobación falsable:** punteros del add-on == punteros del demo; `addon changed_in_hud ≥ 99 %`; control: quitar la etiqueta debe dar `status=missing` y `FAIL`.
- **Riesgo:** medio; decidir el mecanismo de traspaso es la decisión D6.

### E1.10 — Inicialización mínima del núcleo

- **Archivos:** `OptiScaler\dllmain.cpp` (ruta add-on), posible `OptiScaler\AddonCoreInit.{h,cpp}`.
- **Semilla del brief:** primero, inventario escrito de efectos secundarios de `CheckWorkingMode`, `PrepareLogger`, `NVSDK_NGX_D3D11_Init_Ext` y `IFeature_Dx11::Init`. Después, inicializa solo `Config`, `State` y el logger del núcleo. Ningún hook, ningún reenvío. Opt-in.
- **Ruta (D5):** este inventario decide si la ruta recomendada (llamadas en proceso a `NVSDK_NGX_D3D11_*` del propio módulo) es viable; si no lo es, se usa la alternativa `FeatureProvider_Dx11::GetFeature` directo y se anota en el inventario.
- **Comprobación falsable:** `event=core_init config=1 state=1 hooks_installed=0`; suite por defecto de 17 casos sin cambios; el build del proxy compila.
- **Riesgo:** alto; el núcleo asume el arranque del proxy. Si el inventario muestra dependencias de hooks, parar y devolver el inventario.

### E1.11a — Conexión: crear y liberar la feature

> **Traspaso:** al cerrarla se generó T2, para E1.11b. (Detalle: sección 9.)

- **Archivos:** add-on, `V2` (caso `addon-upscale-stage2`, ya reservado en `V2:229-231`).
- **Semilla del brief:** por la ruta recomendada de D5 (llamadas en proceso a `NVSDK_NGX_D3D11_*` del módulo; la alternativa es `FeatureProvider_Dx11::GetFeature` directo), crea una feature FSR 2.2 nativa DX11 con los tamaños de C1 y libérala. Menú ImGui desactivado. Sin evaluar.
- **Comprobación falsable:** `event=addon_upscale_create result=ok backend=fsr22 handles_after==handles_before` tras 100 ciclos crear/liberar; control negativo: tamaño de salida 0x0 debe dar `result=error`.
- **Tamaño:** S.

### E1.11b — Conexión: evaluar a textura propia

> **Traspaso:** T2 (`8303abea` → `ecac3fcf`): generado, recibido y **aplicado**. (Detalle: sección 9.)

- **Archivos:** add-on, `V2`.
- **Semilla del brief:** con los recursos de E1.8b, evalúa a una textura **propia** del add-on; no presentes la salida. La lectura de la salida para medir va en modo de prueba declarado.
- **Comprobación falsable (varias condiciones, todas deben cumplirse):**
  1. `event=addon_upscale result=ok backend=fsr22 feature_success=1` (la feature FSR informa éxito).
  2. Tamaño de salida igual al esperado (`output=640x360`).
  3. La salida difiere de un escalado bilineal de la misma entrada con una métrica acotada: diferencia media absoluta (en [0,1]) mayor que un mínimo (no es un simple escalado/copia) y menor que un máximo (no es basura). Los umbrales iniciales se calibran con una ejecución y se fijan en V2 antes de usarlos como criterio.
  4. Control negativo: con una entrada constante (color uniforme, MV a cero) la salida es casi constante (desviación típica por debajo de un umbral pequeño); si no, el caso falla.
  5. `nonblack=1` y `distinct_values` se conservan solo como comprobaciones auxiliares, no como criterio único.
- **Riesgo:** alto; los umbrales de 3 y 4 dependen de la escena y deben justificarse con la ejecución de calibración.
- **Tamaño:** M.

### E1.11c — Conexión: no interferencia y estado

> **Traspaso:** T3 (`ecac3fcf` → `d2da337b`), generado a mitad de la sub-etapa: recibido y **aplicado**. (Detalle: sección 9.)

- **Archivos:** add-on, `V2`.
- **Semilla del brief:** guarda y restaura el estado del contexto D3D11 alrededor de la evaluación.
- **Comprobación falsable:** aserciones de escena del demo idénticas con y sin conexión (comparación de las líneas `PASS` y de los contadores); `all-target-bindings` sin enlaces nuevos fuera de la ventana de evaluación; control: omitir la restauración en una copia de prueba debe hacer fallar `all-target-bindings`.
- **Tamaño:** S.

### E1.12 — Refactor incremental

- **Vale la pena, pero solo así:**
  - `TD.cpp`: extracción mecánica por tema a archivos nuevos (`TD_Alpha.cpp`, `TD_Hud.cpp`, `TD_Ngx.cpp`), un tema por etapa, sin cambiar lógica.
  - V2: apoyarse en `-ReplayDir` (E1.2) y mover aserciones a módulos cargados con dot-sourcing.
- **Comprobación falsable:** logs normalizados (sin fecha, `qpc`, `pid`, punteros) idénticos antes y después para el ciclo obligatorio; `-ReplayDir` sobre las ejecuciones `1525xx`/`153205` con los mismos `PASS`.
- **Riesgo:** medio; no mezclar con cambios funcionales.

### E1.13 — Cierre

> **Traspaso:** T3 (parte 1, aplicado) y T3b (parte 2, **aplicado**). T4: **listo**. (Detalle: sección 9.)

- Suite por defecto + todos los selectores; actualizar `MAPA`; rellenar la lista "lo que la Etapa 2 hereda".
- **Comprobación falsable (script/grep sobre la ejecución de cierre):**
  1. `HARNESS_SUMMARY passed=<todos> failed=0` con la suite completa (17 casos al escribir el plan; 18 en E1.11c: `passed` = 18 más los que se añadan).
  2. `ExitCode 0` del harness.
  3. Cada caso tiene `event=logger_shutdown dropped=0 file_write_failed=0 ... truncated=0` en su `OptiScaler-ReShade_*.log` (grep que cuente igual número de líneas que casos).
  4. `MAPA` contiene el id de ejecución de cierre y los ids de las ejecuciones que respaldan cada criterio D1-D8, C1-C6 y K1-K6 (grep de cada id).
  - Si cualquiera falla, la etapa no se cierra.
- **Añadido el 2026-12-21:**
  - Lectura de los logs de cierre con el script y a mano lo que destaca (regla del usuario, 2026-12-22). `shader-bindings` ENCENDIDO (log de ~733 MB).
  - Selectores: `ngx-observe`, `hud-observe`, `core-init`, `upscale-create`, `upscale-eval`, y la suite con `-AddonUpscaleActive`; C6 repetido con C1-C4 activos.
  - Endurecer: tope al tamaño de cada escalón de hilos del driver en el censo de handles; `first_failure` truncado en las herramientas de mutación.
  - Preguntar al usuario qué hacer con las corridas con FAIL leídas solo por plantillas de línea (lista en `MAPA`, E1.11c).
  - Antes de empezar: medir RAM libre y el tamaño real de los logs que hay que leer; si no caben en el contexto, decirlo con números y que decida el usuario.
  - Revisar la sección "Abiertos" de `MAPA`: varias líneas son anteriores a E1.4-E1.7b y ya están resueltas. Incluir en la lista de cierre lo que sigue abierto de verdad: división parcial de `TemporalDiagnostics.cpp` (E1.12), anisotropía fraccional (límite conocido, D10) y los límites de cada sub-etapa.
  - `late-addon-resource` muestra dos cierres de logger porque tiene dos logs del add-on (uno en `late-addon\`), con una línea limpia cada uno: aclarado en la reverificación de E1.11c.

### E1.14 — Prueba extra: todos los upscalers y frame generation (sesión nueva)

> **Traspaso:** T4 (`ef7e7b56` → sesión nueva): **aplicado en parte; continuó en T4b y T4c**. (Detalle: sección 9.)

Excepción autorizada por el usuario (2026-12-21) a "sin DX12, Vulkan ni FG en la Etapa 1", **solo para esta prueba**. No bloquea el cierre de E1.13.

- **E1.14-prep:** primero copiar V3 (entrada + `harness\` + `cases.psd1`) a `DEMO\archive\` y registrar su SHA256 en `ARCHIVE_HASHES.txt`; después, leer los logs grandes en flujo. **Comprobación:** mismos resultados con el lector viejo y el nuevo sobre las mismas corridas (`-ReplayDir`), con tiempo y RAM antes/después. **Aviso:** el hook `pre-guard.ps1` bloquea a propósito cualquier cambio en `ARCHIVE_HASHES.txt`; hay que pedir permiso al usuario para añadir la línea, o usar un archivo de hashes nuevo. **Hecho el 2026-12-23:** hashes en `V3-pre-E1.14\V3_HASHES.txt`; el lector usa `ReadAllLines` (menos RAM, carga el archivo entero, no es en flujo).
- **En E1.14-prep, hecho el 2026-12-23 (idea del usuario, aprobada el 2026-12-22; redactada por Opus 5.6): "autor de cada píxel" desde el add-on.** Repetir el método `DEPTH_OWNER` de `tools\HARNESS_EXTRACT_FOR_UNIQUE_TEST.ps1` (leer la profundidad tras cada draw; el último que cambia un píxel es su autor) en una corrida con DLSS real y sin RenderDoc. Opt-in y apagado por defecto. Solo draws, no triángulos; menos independiente que RenderDoc. **Comprobación:** 57 600 de 57 600 frente al mapa de identidad del demo, y un control negativo (desplazar 1 píxel) que falle. No bloquea nada. **Entregables pedidos por el usuario:** (1) el código de captura va en el add-on y el script que la lanza y compara, en `DEMO\tools\` junto a los demás; (2) apuntar en `CLAUDE.md` o en la memoria que está implementada; (3) en el `README.md` de la app, justo encima o debajo de los "HOW TO", una sección "Own test tool to check ..." con una buena descripción: qué hace, cómo se usa, en qué se parece y en qué se diferencia de RenderDoc, y límites. **Alcance:** 5 corridas con DLSS real. Cuatro mediciones: 320x180 directa e inversa (57 600 cada una) y render de 640x360 directa e inversa (230 400 cada una), 576 000 píxeles; y un control negativo (desplazar 1 píxel) que debe fallar. El usuario aprobó las tres primeras (345 600) el 2026-12-22 y dejó el número a elección del modelo; la cuarta y contar el control como quinta corrida son de Opus 5.6. Antes: comprobar que el demo renderiza a 640x360 con DLSS (ventana 1280x720).
- **E1.14a/b/c:** cada versión y subversión de XeSS, DLSS y FSR, y cada FG, incluidas las que la documentación da por imposibles aquí (registrar cómo se rechazan). DX12: puente propio de OptiScaler (`with_dx12`, `IFeature_Dx11wDx12`). Vulkan: puente propio pequeño (texturas D3D11 compartidas importadas en Vulkan). DXVK solo como prueba de compatibilidad aparte (reemplaza todo D3D11, así que ya no prueba el add-on sobre D3D11 real).
- **Si una variante falla (pedido por el usuario, 2026-12-23; redactado por Opus 5.6; vale para E1.14a, b, c y d, upscalers y FG):** no basta con registrar el rechazo. (1) Se prueban igualmente las demás variantes de su familia. (2) Se busca la causa y se intenta arreglar si está en OptiScaler, en el puente o en la configuración. (3) Solo se cierra como "no funciona" con la causa demostrada (log o código de error, y documentación del fabricante si es un límite suyo). La tabla lleva una columna "Causa / arreglo". Primer caso: `xess` nativo (`Unsupported Device`); `xess_12` ya crea su backend.
- **E1.14d:** cambio en caliente, una corrida por familia: FSR 2.2 → 3.1 → 4 (si funciona aquí), presets de DLSS dentro de una misma DLL, y calidad de XeSS. Comprueba que no hay cuelgue ni fuga, no calidad. Medir solo cuando el historial haya convergido y, si se puede, en los mismos frames.

Variantes que existen en el código para un juego DX11 (leído en `FeatureProvider_Dx11.cpp` y `OptiScaler.ini`; la columna de la derecha es una **expectativa sin probar**, salvo `fsr22`):

| Familia | Valor de `Dx11Upscaler` | Qué se espera en la RTX 5070 |
|---|---|---|
| XeSS | `xess` (nativo) | Rechazo: solo Intel Arc. Registrar cómo falla |
| XeSS | `xess_12` | Debería funcionar |
| FSR | `fsr22` | ✅✅ probado en E1.11b |
| FSR | `fsr31` (nativo) | Debería funcionar |
| FSR | `fsr21_12`, `fsr22_12`, `ffx_12` (2.3, 3.1, 4.x) | Deberían funcionar; 4.x en duda |
| DLSS | `dlss`, `dlss_12` | Deberían funcionar |
| DLSS | `dlssd` (Ray Reconstruction) | Dudoso: el demo no entrega todos los datos que pide |

Vulkan (E1.14c) tiene su propia lista: `fsr21`, `fsr22`, `ffx`, `xess`, `fsr21_12`, `ffx_12`, `dlss`.

- **Cuidado con la caída silenciosa:** si una variante no carga, OptiScaler pasa a FSR 2.2 y solo muestra un aviso en pantalla. La tabla debe registrar el backend que corrió de verdad, no el pedido; si no coinciden, la fila es "no funciona".
- **Umbrales:** los de E1.11b están calibrados para FSR 2.2. Calibrar cada familia antes de usarlos como criterio.
- **Frame generation:** entradas y salidas en `OptiScaler.ini` (`FGInput`, `FGOutput`: `fsrfg`, `xefg`, `dlssg`, `flipmeter`; reemplazos Nukems, Arturs y otros). No hay versión DX11: necesita el puente a DX12 o Vulkan. Además controla la presentación, y el add-on hoy no presenta a propósito; quizá solo se pueda probar con OptiScaler como proxy. En ese caso la tabla debe decir que **no** es una prueba del add-on. `flipmeter` es para AMD. Si falta una DLL: "no probado: falta la DLL".
- **Puente a Vulkan:** OptiScaler no trae DX11→Vulkan, pero sí Vulkan→DX12 (`IFeature_VkwDx12`), del que se pueden tomar partes. Compartir texturas entre dos APIs adelanta trabajo de la Etapa 2.
- **Comprobación falsable:** un proceso limpio por variante; cada fila de la tabla cita su corrida, el backend realmente activo y `logger_shutdown` limpio; lo que no funciona se registra con su motivo y su código de error.
- **Resultado:** tres tablas al final de `MAPA`: (1) FSR 2.2 frente a escalados triviales (ya existe, E1.11b); (2) cambios en frío, resultado oficial; (3) cambios en caliente. Las tablas 2 y 3 comparten las columnas de calidad (diferencia con DLSS, mejor escalado trivial, ventaja, backend real). La 3 añade: variante anterior, tiempo del cambio, diferencia con su propia fila en frío, handles y VRAM de más, y si se colgó. Lo que necesita otra DLL se marca "solo en frío".
- **Descargas:** autorizadas, solo de fuentes oficiales; una carpeta nueva por descarga fuera del repo; URL, versión, SHA256 y firma Authenticode; los binarios de terceros nunca se suben al repo. Si algo solo está en una fuente dudosa o pide crear una cuenta: no descargarlo y avisar al usuario.

### E1.14e — Add-on utilizable: salida visible, panel y elección de upscaler/FG (2026-12-23)

Pedida por el usuario; redactada por Opus 5.6. Posición aprobada el 2026-12-23: **E1.14e1** (partes 1 a 3) después de E1.14b1 y **E1.14e2** (parte 4, FG) después de E1.14d (desde el 2026-12-25: después de E1.14f1-f3). Código de e1 hecho y probado con el harness (2026-12-24); e2 sin código. Alcance de e1 aprobado; el de e2 se enseña al usuario antes de programar.

- **Antes de E1.14e1:** el add-on evaluaba FSR 2.2 en una textura propia que no se presenta, no registra overlay y desactiva el menú (`AddonUpscaler.cpp:217`).
- **Partes:** (1) escribir el resultado en la salida que usa el juego, con vuelta a la original si falla; (2) panel propio con `reshade::register_overlay`; (3) elegir upscaler desde ese panel; (4) FG.
- **Riesgo principal:** la FG del proxy sustituye el swapchain al crearlo (`Dx11wDx12SC`). No está comprobado que un add-on, que ReShade carga después, pueda hacer lo mismo. Hay que resolver esa duda antes de prometer la parte 4.
- **Cambio en E1.14e1 (propuesto por Opus 5.6, aprobado por el usuario, 2026-12-24; hecho):** FSR 3.1.2 (DX11) como upscaler por defecto del add-on, no del Proxy; FSR 2.2 queda como opción. Rectificación (2026-12-24): no es respaldo en el add-on; si el upscaler elegido no carga, se queda la imagen original del juego. Sus errores de formato en DX11 nacen en la librería precompilada de AMD (ver el traspaso); el usuario aprobó dejarlo documentado (2026-12-24). Orden de prioridad del usuario: compatibilidad y funcionamiento completos en la RTX 5070, luego más variantes, luego más APIs.
- **Tarea final de la Etapa 1 (opción de Opus 5.6, momento fijado por el usuario, 2026-12-24; propuesta, sin alcance cerrado):** intentar corregir FSR 2.2 en DX11 recompilando `ffx_fsr2_api_dx11_x64.lib` con `r_lock_status` / `rw_lock_status` sin `unorm`, después de E1.15. Falta el código fuente exacto de la librería. Afecta también al Proxy: compararlo antes y después.
- **E1.14e1b (idea del usuario, 2026-12-24; viabilidad redactada por Opus 5.6; aprobada por el usuario el 2026-12-25; va en 1_B, antes de terminar E1.14c por decisión del usuario del mismo día; encargo en `..\E1.14e1b-notes\BRIEF.md`; decidido con el usuario el 2026-12-25: plan A, menú original como instancia oculta dibujada sobre el juego, con un solo panel abierto a la vez (regla del usuario); plan B, solo si falla el A, el mismo menú pintado en una textura y mostrado como imagen en la pestaña de ReShade):** botón "Abrir GUI de OptiScaler" en la pestaña de ReShade, **o la tecla Insert** (pedido del usuario, mismo día), que abra el menú original de OptiScaler. A favor: `menu\menu_common.cpp` y `menu_dx11.cpp` ya se compilan en el add-on, con su propio ImGui (1.92.0 WIP) separado del de ReShade (19250). Por resolver: quién lo dibuja y cuándo (evento de ReShade, sin sus hooks de swapchain), reparto de ratón y teclado con ReShade, qué opciones tienen efecto en el add-on (las demás, ocultas o en gris) y no guardar ajustes que rompan el arranque. Posición sugerida: primera de 1_B, antes de E1.14b2, para que E1.14e2 (FG) use ya ese menú.
  - **Nombre y acceso (propuesta del usuario con Opus 5.6; aprobado por el usuario, 2026-12-25; hecho):** el add-on pasa a llamarse "OptiScaler as ReShade Add-on"; se mantiene la pestaña "OptiScaler" y se añade en "Add-ons" una línea de estado con el mismo botón. Home (la tecla de ReShade) forma parte de la regla de un solo panel.
  - **Regla de pruebas de frame generation (usuario, 2026-12-25):** secuencia x2 → x4 → x2 en caliente en cada generador que lo admita (DLSS-G, XeFG, FSR-FG y los que se añadan). El máximo se lee de la biblioteca en ejecución; si no llega a x4, se usa el mayor disponible y se anota. Hasta esta fecha solo se había probado x2 (E1.14b2).
  - **Entradas en gris de la tarjeta "Detected" (pedido del usuario, 2026-12-25; reparto por etapas propuesto por Opus 5.6).** Un punto verde tiene que ser cierto; lo que quede apagado muestra su motivo.
    - **E1.14e1b (hecho):** `nvngx.dll`, `nvngx_dlssd`, `nvngx replacement`, `libxess`, `FFX 3.1`, `FFX SR`, `FFX FG`, `DLSS capable GPU` (apagada en una RTX 5070: defecto) y los avisos de archivo ausente de la pestaña Frame Gen.
    - **E1.14c1:** `FFX Vk` y `FFX Vk SR`. **E1.14c2:** `FFX Vk FG`.
    - **E1.14d:** `FSR4 capable GPU`. Probar FSR 4 INT8 en la RTX 5070: una captura del usuario muestra FSR 4.0.2 activo en una RTX 3070 con OptiScaler v0.9.0 (proxy, DX12). Aquí no está probado; no forzar `Fsr4GpuSupport` antes de esa prueba. Las DLL INT8 de la carpeta del usuario son modificadas: registrar SHA256 y firma.
    - **E1.14e2:** las opciones de FG del menú que dependan de elegir FG en el add-on, incluidos `dlssg_to_fsr3` (Nukem) y DLSS Enabler si se admiten.
    - **Etapa 2 (forma sin ReShade):** `FSR hooks` y `OptiPatcher`: necesitan ganchos o parches en el juego, que el add-on no instala.
    - **No aplica:** `Linux`.
- **Alcance de E1.14e1 (propuesto por Opus 5.6 y **aprobado por el usuario**, 2026-12-23):**
  1. Imagen visible: tras el DLSS del juego, copiar el resultado del add-on en la salida del juego; si algo falla, se queda la imagen original. Modos: apagado, solo observar (como hoy) y visible.
  2. Uso sin harness: hoy la evaluación se activa solo con variables de entorno. Guardar los ajustes en la configuración de ReShade.
  3. Juegos reales: hoy se exige que los flags de creación estén en los parámetros de cada evaluación (`create_flags_missing`), como hace el demo. Tomarlos de la creación de DLSS del juego.
  4. Panel en ReShade: backend pedido y real, resoluciones, estado y último error; elegir upscaler, versión de FSR y preset de DLSS. `reshade_overlay.hpp` exige ImGui 19250 y OptiScaler trae 19196: cabecera aparte, solo para el panel.
  5. Cambio de upscaler: al reiniciar el juego. En caliente queda para E1.14d.
  - **Comprobación:** la salida presentada coincide con la del backend elegido; un control con la copia apagada debe fallar; con un fallo provocado queda la imagen original; suite sin regresión con el add-on en "observar"; y un juego real DX11 x64 con DLSS, sin conexión.
  - **Juego real:** Baldur's Gate 3 (`bg3_dx11.exe`), con gráficos mínimos o medios (usuario). El usuario autoriza configurar y modificar lo necesario en las carpetas de juegos de Steam. Reglas: copia previa de lo que se cambie, lista de cambios, restaurar al terminar, sin conexión y nunca juegos con anti-cheat.
  - **Fuera:** frame generation, HDR, juegos sin DLSS propio, x86 y el menú completo de OptiScaler.
- **Referencia:** prueba manual del 2026-12-23 con el **proxy** (no el add-on), ReShade cargado como `ReShade64.dll` y el demo DX11. Panel con `Insert`, cambio DLSS a XeSS (Dx12) en vivo, FSR-FG 2x y XeFG 2x activos. Fue una comprobación visual y de log, sin harness: no es evidencia de cierre.

### E1.14f — Juegos sin upscaler ni frame generation propios: entradas "Native" y "NativeFG" (APROBADA por el usuario, 2026-12-25)

Propuesta por el usuario; redactada por Opus 5.6. **Posición y alcance aprobados por el usuario (2026-12-25); sin código todavía.** Ya estaba en la "Meta final" de `STAGE2_HANDOFF-NEXT_STEPS.md` y en la etapa 3 de la sección 7.3 (flujo óptico); esto adelanta a 1_B la parte DX11 x64 con ReShade. El usuario autoriza en ella **motion vectors y jitter propios**, como excepción a la regla de la Etapa 1, y deja a criterio del hilo principal la ejecución y corrección de estas sub-etapas.

- **Idea:** cuando el juego no llama a DLSS, el add-on reúne o crea los datos que faltan y alimenta los generadores y upscalers que ya funcionan. En el menú sería otra fuente de "FG Input", junto a OptiFG (nombre de trabajo: `NativeFG`).
- **De dónde saldría cada dato:** color, el back buffer; profundidad, un buffer del juego localizado como hace el add-on Generic Depth de ReShade; motion vectors, primero los del propio juego si los dibuja (por ejemplo, para su TAA), después flujo óptico (NVIDIA Optical Flow por hardware, o la textura de `Uplift.fx` o Launchpad si el usuario los tiene instalados; Launchpad es propietario: solo leer su textura); HUD, la copia sin HUD y la máscara de E1.9, que en un juego real hay que localizar.
- **Prioridad del usuario (2026-12-25): el upscaling es lo principal; la frame generation, lo secundario.** Partes, en ese orden:
  - **f1. Dibujar a menos y mostrar a más:** el jugador baja la resolución en el juego y el add-on presenta a la del monitor, primero con un escalador espacial. Da FPS sin necesitar datos del juego y es la referencia que f3 tiene que superar. Dificultad: swapchain de salida mayor que la del juego, ratón, pantalla completa; el HUD se escala con la imagen.
    **Efectos futuros del demo (pedido del usuario, 2026-12-29; lista de Opus 5.6; PROPUESTA, sin aprobar; recordársela al cerrar la Etapa 1, no hacerla antes).** El grupo 2 ya aprobado (patrón repetido en movimiento, textura que se desplaza o agua, tiempos irregulares, desenfoque de movimiento y grano) no cambia.
    - **Primero, lo que más suele fallar en upscalers y frame generation:** agua con olas, reflejos y refracción; transparencias superpuestas (cristal, humo y partículas a la vez); espejos y reflejos en pantalla, que se mueven distinto que la superficie; vegetación con viento y recortes alfa; personaje con animación de huesos; pelo.
    - **Después:** niebla y rayos de luz volumétricos; lluvia, nieve y salpicaduras; pantallas y carteles dentro de la escena (texto y vídeo); objetos muy rápidos o que aparecen de golpe; explosiones y destellos; ondas de calor; calcomanías; cambio brusco de exposición.
    - **Imagen y cámara:** profundidad de campo, bloom, aberración cromática y viñeta; zoom y cambio de campo de visión; temblor de cámara; pantalla partida y minimapa; interfaz 3D pegada a personajes.
    - **Datos difíciles:** objetos sin vectores o con vectores erróneos; profundidad normal e invertida; resolución dinámica; dibujo en mosaico o alternado; HDR (cuando esté en alcance).
    - Cada efecto, solo y dentro de la escena completa, con versión fija y dinámica, y con vectores y regiones verdaderos.
    **Estado de f1 (2026-12-25): cerrada en el demo** (mapa, "E1.14f1 - NativeSR: Cierre") y aprobada por el usuario el mismo día. Banco de escenas, grupo 1: cerrado el 2026-12-26 (mapa, "Banco de escenas del demo, grupo 1: Cierre").
  - **f2. Localizar datos:** profundidad y posibles motion vectors del juego, con una medida de confianza y un aviso claro si no hay. Si no hay motion vectors: flujo óptico, comparado con los verdaderos del demo (error medido, no a ojo).
    **Estado de f2 (2026-12-26, en marcha):** ensayo fuera del add-on (`..\E1.14f-notes\f2\REPORT-A.md`). NVIDIA Optical Flow funciona directamente en D3D11 (0,87 ms a 1280x720, gráfica libre; hay que esperar con un fence de D3D11.4, no basta un event query) y acierta por debajo de 1 px el 84 % de la escena. Aun así, acumular fotogramas con esos vectores pierde casi toda la ganancia (28,6 dB con jitter, frente a 30,2 con los verdaderos y 28,7 de f1; cámara quieta), y sin jitter no se gana ni con vectores perfectos. Propuesta de Opus 5.6, en prueba: calcular con la profundidad un solo movimiento de cámara por fotograma, usarlo en la geometría fija y dejar el flujo para lo que se mueve solo. Si tampoco recupera la ganancia, f3 se queda en los juegos que dibujan sus propios motion vectors.
    **Resultado (2026-12-26, ensayos A2 y A3, sin código en el add-on):** no cumple. Con criterio fijado antes de medir y con DLSS (modelo del controlador, 310.9.16; no la DLL local de la comparativa) y FSR 3.1 reales, los vectores nuevos no superan a NativeSR: DLSS -0,67 dB en movimiento y -1,61 dB con la cámara quieta; FSR 3.1 con máscara, +0,03 y -0,47. Hacían falta +0,5 dB en ambos. En aplicación de la regla del usuario ("si f3 no supera a f1, dilo y para"), f3 queda **parada a la espera de su decisión**. Matices: el criterio tampoco lo cumplen del todo los vectores verdaderos; con los que daría un juego normal, DLSS sí supera a NativeSR en la configuración de color corregida (+0,80 y +1,67 dB), pero parpadea más con la cámara quieta y falla en partículas; el método nuevo no reconoce la cámara quieta, sin corregir. Una sola escena sintética. `..\E1.14f-notes\f2\REPORT-A2.md` y `REPORT-A3.md`.
  - **f3. Upscaling temporal (FSR, DLSS, XeSS) con esos datos:** necesita jitter. Idea por probar (Opus 5.6): desplazar el viewport menos de un píxel en las pasadas de escena, con el evento `bind_viewports` de ReShade, en vez de modificar la cámara del juego. Criterio: mejor que f1 frente a la referencia nativa, medido en el demo; si no lo supera, se dice y se para. Con resolución nativa sirve además de antialiasing (tipo DLAA), sin ganar FPS.
  - **Decisiones y propuestas del usuario al empezar P4j (2026-12-26, tercera tanda; redactadas por Opus 5.6):**
    - **Nivel de calidad de NativeSR (propuesta):** meta "casi perfecta" por defecto y, si se puede, niveles más baratos (idea del usuario: 99,99 % / 66 % / 50 %). Se decide con el coste medido en f3. Un porcentaje no se puede medir en un juego: los nombres serían Alta, Media y Baja. Mínimo que pide: acercarse al mejor de la tabla.
    - **Persistencia de lo aprendido sobre HUD y mira (aprobada):** en disco por defecto, en la carpeta `OptiScaler` del juego, por juego y resolución; subopción "Solo esta sesión", que aprende de nuevo cada vez. Nombre de trabajo del usuario: "NativeSR FG Create List". Activa por defecto solo si HUD y mira no se pueden separar.
    - **V-sync:** a criterio de Opus 5.6 en las pruebas de velocidad o latencia, junto con el tope de 240 FPS.
    - **"FrameWarp"** es el add-on de xPoiler (GPL-3.0), no Reflex 2. **NVIDIA Reflex 2 Frame Warp:** sin SDK oficial encontrado el 2026-12-26; no se implementa hasta que NVIDIA publique el código y el usuario lo apruebe. Mencionarlo al cerrar 1_B.
    - **xBR:** licencia MIT comprobada en las cabeceras de xBR-lv2, xBR-lv3, super-xBR y xBRZ-freescale (Hyllian) del repositorio `libretro/slang-shaders`; ScaleFX (Sp00kyFox), también MIT, queda como alternativa propuesta por Opus 5.6.
    - **FSR 4 no oficial en las pruebas (autorizado por el usuario, 2026-12-26):** se puede usar en f3 en la RTX 5070 aunque AMD no lo admita. Candidatas, en la carpeta de DLL del usuario: INT8 4.0.2d (SHA256 `0E60F2FF9130...`), INT8 4.0.2c con arreglo RDNA2 (`C7720BC16BED...`) y 4.1.1B (`0DD77D9C78D1...`), sin firma. Se copian, nunca se suben al repo; resultado aparte, con la etiqueta "DLL no oficial". Sin probar todavía. Es DX12: necesita el puente DX11 a DX12.
    - **Vídeos de YouTube:** el usuario acepta `kimtaeyoon83/mcp-server-youtube-transcript` (MIT). Código leído el 2026-12-26, sin instalar ni usar: la comprobación automática de permisos bloqueó su ejecución. El vídeo se ve en el navegador del usuario.
    **f3 reabierta (decisión del usuario, 2026-12-26; diseño de Opus 5.6; ronda de diagnóstico y comparativa cerradas el 2026-12-26, mapa "Ronda de diagnostico"; el resto, sin programar):** segundo intento con detector de cámara quieta, HUD y mira separados, color correcto por upscaler, cámara leída del juego, NativeSR + EASU en los píxeles no fiables y acumulación propia en los píxeles quietos; después, f3 con los vectores del propio juego. HUD y mira: detección Automático / Separados / En la imagen final; Automático / Respetar / Escalar para cada uno; filtro de definición que se suma; método propio o la lista aprendida de OptiScaler, mejorada. Selectores en E1.14e2; redibujado completo en f5 si hace falta. V-sync apagada contra encendida en el paso de latencia, en E1.14e2 y en f4. Al final de 1_B: "Motor de movimiento de NativeSR" con AeonSR, EDAA y FrameWarp como opciones (propuesta del usuario). Detalle: prompt P4j, sección 9.
  - **f4. NativeFG:** FSR-FG, XeFG y DLSS-G con los mismos datos; x2 → x4 → x2 en caliente donde se admita.
  - **f5. Solo la escena a menos resolución, HUD nítido:** cambiar el tamaño de los render targets de la escena. Depende de cada juego; investigación con resultado incierto.
- **Límites previstos:** el flujo óptico falla en bordes, transparencias y HUD (halos o deformación); la frame generation añade latencia; la profundidad puede no localizarse en todos los juegos.
- **Primer banco de pruebas:** el demo con su DLSS apagado (tiene datos verdaderos para comparar) y después How to Fish (Unity, D3D11 x64, sin upscaler propio).
- **Vigas en movimiento en las pruebas (propuesta del usuario, 2026-12-25; redactada por Opus 5.6):** de f1 a f4 se usan también los dos objetos móviles del demo (`-diagnostic-objects`): uno con vaivén regular y otro hacia destinos al azar con semilla fija, igual en todas las corridas. En f2, el error de los motion vectors se da por separado para fondo, cada objeto y sus bordes. Se comparan imágenes del mismo número de frame. También con el HUD de prueba del demo (`-diagnostic-hud`), opaco y translúcido, y los objetos pasando por detrás. **Ampliación pedida por el usuario el mismo día:** letras e iconos en el HUD (ya en f1), partículas y fuego con y sin luz alrededor; se construyen juntos como banco de escenas del demo, después de f1 y antes de f2. Escenas añadidas por Opus 5.6 (HUD móvil, giro y corte de cámara, cables, humo o cristal, luz sobre pared quieta y un segundo grupo), **aprobadas por el usuario el 2026-12-25**; lista final en el mismo `BRIEF.md`. Detalle: `..\E1.14f-notes\BRIEF.md`. **Luces (pedido del usuario, 2026-12-25):** cada luz del banco (lámpara, foco, fuego) en dos modos, fija y dinámica (se mueve, parpadea o cambia de color), y lo mismo con las sombras; el modo fijo es el control.
- **Contraste con el diagrama oficial de entradas y salidas (README de OptiScaler, leído el 2026-12-25 a petición del usuario):** todas las entradas oficiales son algo que el juego ya ofrece (DLSS, XeSS, FSR 2+, DLSS-FG, FSR-FG). Falta la fila "el juego no ofrece nada": esa es esta sub-etapa.
  - **Se divide en dos entradas**, como en el diagrama: una entrada "Native" en Super Resolution (f1, f3 y f5; la principal) y `NativeFG` en "FG Input" (f4). Los nombres son de trabajo.
  - **Las salidas no se tocan.** `NativeFG` entregaría lo mismo que entrega OptiFG en `inputs\FG\Upscaler_Inputs_Dx11wDx12.cpp` (`SetResource` de velocidad y profundidad, `SetMVScale`, `SetJitter`, `SetCameraValues`, `StartNewFrame`), con otra procedencia. Leído en el código; sin probar.
  - Sin DLSS del juego tampoco hay cámara (near, far, FoV) ni reset de escena: valores configurables y detección propia.
  - El README oficial limita OptiFG a DX12. En el add-on, FSR-FG, XeFG y DLSS-G ya generan en un programa DX11 (E1.14b2, solo en el demo).
  - Según el diagrama, el modo de más de x2 de XeFG es solo para tarjetas Arc, y FSR4-FG solo para RDNA4. La DLL oficial de Intel se queda en x2 fuera de Arc; hay proyectos que la desbloquean (ver "XeFG en NVIDIA").
- **DLSS5-AIO, código leído en parte (commit `09301f55`, Opus 5.6, 2026-12-25; sin ejecutarlo):** captura la imagen final, pasa a DLSS jitter 0 siempre, presenta por DirectComposition (en la ventana del juego o en una ventana propia encima) y corrige el ratón interceptando funciones de Windows. Licencia Apache 2.0.
- **Cómo evitar sus cuatro problemas (diseño de Opus 5.6; sin probar):** (1) ratón: no cambiar la ventana ni las coordenadas del juego; convertirlas solo si la pantalla completa exclusiva lo exige; (2) modo ventana: envolver la swapchain del juego en su misma ventana, como ya hace `AddonFrameGen` para FG, y tratar la pantalla completa como sin bordes; (3) imagen negra: volver a la imagen original del juego hasta que la salida nueva esté lista; (4) latencia: evaluar el mismo frame, sin cola; la del flujo óptico y la de FG no desaparecen. f5 evitaría los tres primeros de raíz, porque el juego seguiría a resolución nativa.
- **Selector "Upscaler Input" (idea del usuario, 2026-12-25; nombres `Auto`, `Game` y `NativeSR` aprobados por el usuario; etiquetas más descriptivas a petición suya, redactadas por Opus 5.6):** "Auto (recommended)", "Game upscaler (DLSS enabled in game)" y "NativeSR (generated by OptiScaler)", en paralelo a "FG Input" y `NativeFG`. `Game` muestra el aviso de elegir el upscaler en el juego (hoy, en `menu\menu_common.cpp`, "Please select %s as upscaler..."). `Auto` usa el del juego si existe y, si no, propone `NativeSR` sin activarlo solo. El add-on solo recibe hoy las llamadas DLSS del juego en DX11: el aviso no debe nombrar FSR ni XeSS hasta que se admitan.
- **Latencia (idea del usuario, 2026-12-25; redactada por Opus 5.6):** Reflex, Anti-Lag 2 o XeLL dentro de NativeSR y NativeFG. OptiScaler ya trae `low_latency\` con las tres, pero sus entradas esperan señales del juego (salvo la propia, ligada a la salida DLSSG): aquí las daría el add-on, con la espera justo después del Present.
  - **RTX 5070:** Reflex con NativeSR (al final de f3), con FSR-FG y con DLSS-G; XeLL con XeFG, que lo exige. Una sola tecnología activa a la vez. Precedente: Special K añade Reflex a juegos DX11 que no lo traen.
  - **Límites:** Reflex reduce la cola cuando la gráfica va al límite; no quita el fotograma que retiene la FG ni el coste del flujo óptico. Sin señales del motor puede rendir menos que uno integrado en el juego. Anti-Lag 2 queda sin probar (falta una gráfica AMD adecuada).
- **Comparativa de latencia e imagen con un juego pesado (propuesta del usuario, 2026-12-25; diseño de Opus 5.6; orden aprobado por el usuario el mismo día):** NativeSR contra el nativo y contra el DLSS, FSR o XeSS propio del juego, en Calidad (67 %) y Ultra rendimiento (33 %) (si un upscaler o juego no ofrece Ultra rendimiento, Rendimiento, 50 %, para todos los de esa comparación; usuario, 2026-12-25), con recortes lado a lado como `f1-comparacion.png`.
  - **Primero el demo**, al cerrar el banco de escenas: f1 contra DLSS, FSR 3.1 y XeSS en los dos modos; repetida con f3.
  - **Después Baldur's Gate 3** (`bg3_dx11.exe`, D3D11; trae DLSS y XeSS DX11), preset Ultra, al terminar f3 y antes de enseñar resultados. Los modos se prueban por separado, nunca dos escalados a la vez: nativo, upscaler del juego, y NativeSR con el juego a menos resolución y su upscaler apagado.
  - **Resident Evil Requiem** (`re9.exe`) es DX12: solo cuando exista el puente DX12 de E1.15.
  - **Medidas:** latencia y FPS con PresentMon, con la gráfica al límite y con un tope de FPS; Reflex igual en todas; misma partida guardada (el usuario autoriza usar las que ya existen, 2026-12-25; con copia previa y sin sobrescribirlas) y misma vista; varias vueltas en orden alterno. Añadir un caso del harness que pueda fallar (hoy la latencia es UNVERIFIABLE en f1).
  - **Paneos de cámara (pedido del usuario, 2026-12-25):** horizontal, vertical y las dos diagonales, no solo horizontal, en el banco de escenas, en f2-f4 y en las comparativas (demo y juego); error y recortes por dirección.
  - **Límites:** en el juego no hay verdad por píxel y la escena se mueve sola (hojas, luces): la imagen se juzga con recortes y métricas orientativas; las métricas firmes salen del demo.
- **XeFG en NVIDIA por encima de x2 (pedido del usuario, 2026-12-25; él lo probó de x2 a x6 en Resident Evil Requiem; investigado por Opus 5.6):** la guía de XeSS-FG 1.3 limita las tarjetas que no son Intel a un fotograma generado. Vías propuestas el 2026-12-25 (lo probado, abajo):
  - **`dlssg-to-xefg`** (FakeMichau, GPL-3.0, activo a 2026-12-25): hasta x6 y núcleos CUDA para RTX, según su README. Se usa como reemplazo con salida DLSSG, y necesita `libxess_fg.dll` 1.3.1 o 1.3.4 (tenemos la 1.3.1.78, firmada). Escollo de E1.14b2, resuelto el 2026-12-26 para `arturs` y `custom`: el add-on rechazaba los reemplazos (`replacement_needs_ngx_redirection`).
  - **Parche en memoria** (`XeFGUnlock.h` de Coldwood1026/OptiScalerDp4aUnlock, basado en OptiScaler): no toca el archivo en disco; depende de la versión exacta de la DLL. ShyVortex (PR 27 de su fork) avisa de que en NVIDIA hay que iniciar con 1 fotograma y subir después.
  - **Pedido del usuario (2026-12-26; investigado por Opus 5.6; hecho y cerrado en el demo el 2026-12-26: XeFG y FSR-FG a x4; mapa, "Frame generation por encima de x2"):** sustituir solo las variantes que se quedaron en x2 (`fg-live-xefg` y `fg-live-fsrfg`); DLSS-G no se toca. Referencias suyas: el repo `ENE4S/Optiscaler-ILION` y el vídeo `youtu.be/SpkIusMXueg` (mismo autor), que usa el mod de realdody. ILION 1.5.6 no incluye esas DLL: remite a sus autores.
    - **XeFG:** `realdody/dlssg-to-xefg-xmx` build-10 (el del vídeo), `FakeMichau/dlssg-to-xefg` build-29 y `dashdogy/MFG-Unlocker` 1.8.1. Los dos primeros entran como sustituto de `nvngx_dlssg`; el tercero, como plugin, también con la salida XeFG normal.
    - **FSR-FG:** la DLL oficial de AMD solo genera un fotograma. `dlss-enabler-headless.dll` (DLSS Enabler; OptiScaler declara 5 fotogramas generados) es el `version.dll` 4.8.11 del usuario con otro nombre: exporta las funciones `DLSSG_NVSDK_NGX_*` que OptiScaler carga.
    - Redirección de NGX resuelta en las tablas de importación de Streamline, sin ganchos en todo el proceso (`AddonNgxRedirect`). Se usan la de realdody (XeFG, sin errores de capas) y DLSS Enabler (FSR-FG, con errores internos suyos). Falta verlas en un juego real y elegirlas en el panel (E1.14e2). Los casos oficiales se conservan; los nuevos van aparte, con la etiqueta "DLL no oficial".
- **Ideas de latencia para medir por separado (Opus 5.6):** cola máxima de 1 fotograma; Reflex con la espera tras el Present; límite de FPS algo por debajo del máximo de la gráfica; flujo óptico a baja resolución. En NVIDIA, XeLL solo reduce la latencia con XeSS-FG generando, y exige apagar las demás (guía de XeLL). La reproyección con el ratón (tipo Reflex 2), que OptiScaler tiene en pruebas, queda para después.
- **Orden recomendado por Opus 5.6 (2026-12-25, tercera versión, con el upscaling primero; aprobado por el usuario el mismo día):** E1.14e1b → E1.14f1 a f3 → E1.14e2 (selector de FG Input / FG Output y x2-x4, DX11) → E1.14f4 → E1.14c → E1.14d → E1.14f5 → E1.15. Motivo: el selector de upscaler ya existe, así que f1 a f3 no esperan a e2; f4 sí. La parte Vulkan de e2 pasa a E1.14c2. Punto de control tras f1 y tras f3: enseñar resultados al usuario antes de seguir. En contra: retrasa Vulkan y el cierre de 1_B, y la calidad de f3 no está asegurada.

### E1.15 — Puentes x64 por API de juego (última sub-etapa de la Etapa 1)

> **Traspaso:** la cubre T4, salvo que haga falta uno intermedio. Al cerrarla se revisa con lo medido aquí el plan de la Etapa 2 que deje la sesión de Fable (T6 y T7). (Detalle: sección 9.)

Aprobada por el usuario (2026-12-21). **Solo x64**; x86 queda en la Etapa 2. Mide **compatibilidad**; la comparación formal de rendimiento es el paso 7 "Comparar" del grupo de etapas RESUMIDO.

| API del juego (x64) | Hacia el núcleo D3D11 | Hacia Vulkan | Ruta de comparación |
|---|---|---|---|
| DX9 | DX9Ex → textura compartida → D3D11 | vía el centro D3D11 + puente de E1.14c | dgVoodoo2, D3D9On12, DXVK |
| DX10 | textura compartida → D3D11 | vía el centro D3D11 + puente de E1.14c | DXVK |
| DX11 | directo | puente de E1.14c | DXVK |
| DX12 | reutiliza el trabajo `with_dx12` de E1.14b | importación directa DX12 → Vulkan | vkd3d-proton |
| Vulkan | no hace falta: se usan los backends Vulkan que ya trae OptiScaler | nativo | — |

- **Ruta principal: puentes propios.** Los envoltorios de terceros solo sirven para comparar. Todo es diseño: nada de esta tabla se ha ejecutado.
- **Partición propuesta (Claude, sin confirmar):** a) formato de log común y escenas mínimas DX9/DX10; b) DX9 y DX10 → D3D11; c) DX12 y Vulkan como API de juego; d) DX9-DX12 → Vulkan; e) un juego real por API.
- **Comprobación falsable por ruta:** el programa arranca, la textura se abre (HRESULT), el contenido coincide con el de origen, API efectiva registrada, sin cuelgues ni fugas de handles, cierre limpio. Los tiempos solo se anotan: no declaran un ganador.
- **Riesgos conocidos:** (1) la documentación de Microsoft sobre superficies compartidas habla de DX9**Ex**; un juego DX9 normal puede necesitar pasar a Ex o una copia más lenta. (2) DX9 y DX10 hacia Vulkan llevan doble copia: medir su coste. (3) En Vulkan, el add-on no se ha probado nunca (ReShade entra ahí como capa).
- **Fuentes:** [superficies compartidas entre APIs](https://learn.microsoft.com/en-us/windows/win32/direct3darticles/surface-sharing-between-windows-graphics-apis), [D3D9On12](https://github.com/microsoft/D3D9On12), [DXVK](https://github.com/doitsujin/dxvk), [C1-Launcher para Crysis](https://github.com/ccomrade/c1-launcher).
- **Mismo registro ligero en todas las rutas** (tiempo de frame, tiempo de copia, VRAM, formato, resolución, API efectiva), que hereda el paso 7.
- **Rapidez:** escenas propias deterministas que se cierran solas (DX9/DX10); el demo actual para `-dx11`, `-dx12` y `-vk`; prueba corta antes que la larga; compilar en paralelo, pero una sola prueba a la vez.
- **`shader-bindings`** puede apagarse solo en las corridas repetidas de E1.15. El resumen del harness debe **avisar** cuando esté apagado, para que esa corrida no pueda servir de cierre.
- **Juegos reales x64 ya instalados:** Baldur's Gate 3 (`bg3_dx11.exe`, y `bg3.exe` en Vulkan), Resident Evil Village y Requiem (DX12 en su `config.ini`). DX9/DX10 x64: candidato Crysis (2007), no instalado y sin confirmar que `crysis64.exe` acepte ambos modos; alternativas DX9 sin confirmar: Garry's Mod o Team Fortress 2 de 64 bits, solo sin conexión. No comprar nada hasta confirmarlo. Nunca juegos en línea o con anti-cheat. **Revisado el 2026-12-23 con la lista completa del usuario:** Garry's Mod (rama `x86-64`) para DX9; para DX10 no hay ninguno confirmado, se sugiere Crysis (2007). Detalle: `STAGE1_HANDOFF-NEXT_STEPS.md`.
- **Límite previsto:** no se esperan motion vectors de los juegos DX9/DX10; la calidad temporal ahí queda para la etapa de flujo óptico.

---

### E1.16 — Acabado y facilidad de uso (PROPUESTA del usuario, 2026-12-30; redactada por Opus 5.6)

- **Explicación al pasar el ratón** en todas las opciones y en cada valor de sus listas, como en el OptiScaler original.
- **Dos modalidades de resolución, elegibles:** el juego en la resolución máxima y el add-on hace el resto (predeterminada; necesita f5) y el juego a menos resolución (secundaria, la que se construye ahora en f3). Hasta que f5 funcione, la segunda es la única.
- **Modos de pantalla de cada juego:** averiguar cuáles admite antes de instalar, elegir uno, decir al usuario cuál se usó y cuál probar si falla, con los pasos y si hay que reiniciar. Avisar de la consulta a internet antes de instalar y en el README de la app. Fuente pedida: PCGamingWiki, después otras. **Comprobado el 2026-12-30:** su API responde a un programa normal con una comprobación de Cloudflare; no se salta. Diseño de Opus 5.6: primero mirar en el PC (motor del juego y sus archivos de configuración), después PCGamingWiki por una vía permitida, y si no hay datos, preguntar.
- **Líneas ✅✅ que no se pueden comprobar con logs (51 de 120):** 18 son títulos, 28 no citan ninguna prueba y 5 citan solo mutaciones, compilaciones o Application Verifier. Propuesta de Opus 5.6 para el cierre de 1_B: un `check_claims.py` con una prueba por línea según su tipo (log, imagen con FLIP o PSNR contra su referencia, captura de RenderDoc leída por script, mutación, compilación, detector); los títulos heredan de sus líneas; lo que solo se ve mirando queda como "revisado a ojo", con fecha y captura. Las 47 corridas de mutación se conservan.

### División de la Etapa 1 en 1_A y 1_B (**aprobada por el usuario**, 2026-12-23)

Idea del usuario; reparto y nombres redactados por Opus 5.6.

- **Frontera entre etapas:** la Etapa 1 es OptiScaler como add-on **con ReShade** en juegos x64; la Etapa 2, puentes **sin ReShade**. Usar un puente no convierte un trabajo en Etapa 2.

| Parte | Objetivo | Sub-etapas |
|---|---|---|
| 1_A | Mínimo entregable: add-on x64 utilizable en juegos DX11 | E1.1 a E1.14a, E1.14b1 y E1.14e1 (salida visible, panel, elegir upscaler) |
| 1_B | Extensión, también con ReShade: frame generation, Vulkan y juegos DX9, DX10, DX12 y Vulkan | E1.14b2, E1.14e1b, E1.14f1-f3, E1.14e2, f4, c, d, f5, E1.15 |
| 1_C | Pasar de la ReShade 6.8.0 corregida a la oficial 6.9.1 o posterior y repetir las pruebas. **Aprobada por el usuario (2026-12-24) para después de 1_B; sin ejecutar** | `STAGE1_PLAN_1C-RESHADE_6.9.1.md` |

- **Orden aprobado:** E1.14e1 se adelanta a E1.14b2. Sustituye al orden anterior del mismo día (E1.14e después de E1.14d).
- **Ramas:** 1_A se queda en `1_Add-on_nativo_x64`; 1_B abre `1B_Add-on_x64_DX9-DX12_Vulkan` en los dos repos al cerrar 1_A. Los números E1.x no cambian, porque los citan logs, mapa y commits.

---
## 7. Recomendaciones y DECISIONES DEL USUARIO

### 7.1 Herramientas y proceso

- **Modo de repetición de V2** (`-ReplayDir`): es la mejora de proceso con más retorno. Permite probar aserciones con mutaciones sobre logs guardados, sin GPU y sin memoria.
- **RenderDoc** solo como oráculo de E1.7 y sin ReShade.
- **Disco y memoria:** dejar de copiar ejecutables viejos al staging reduce cada ejecución de forma notable; con 15 GB de RAM, una ejecución de harness a la vez.
- **Un checkpoint en git antes de E1.12.**
- **Verificadores en frío** (double-check): pedirles siempre una prueba de mutación, no solo releer.

### 7.2 Decisiones (la opción recomendada va primero)

| # | Pregunta | Opciones |
|---|---|---|
| D1 | ¿Autorizas un commit de checkpoint (sin push) en ambos repos antes de seguir? | **Sí, en una rama de trabajo** / No, seguir sin commit |
| D2 | `harness-runs` ocupa 30 GB. ¿Qué hago con las carpetas `app` (binarios, no logs)? | **Dejar de copiar ejecutables viejos desde ahora y no borrar nada antiguo** / Además, permitir borrar solo `app\` de ejecuciones antiguas conservando `results\` (aviso: `harness-runs` es evidencia según `CLAUDE.md`; `app\` es staging, no logs, pero cualquier borrado exige consentimiento explícito del usuario y `results\` nunca se toca; la opción recomendada sigue siendo la que no borra) / No cambiar nada |
| D3 | ¿Aceptas cerrar el objetivo (a) con "identidad `EQUAL` posterior + oráculo RenderDoc"? | **Sí** / Solo con instrumentación dentro de la pasada original (más riesgo de alterarla) |
| D4 | Primer backend para la conexión mínima | **FSR 2.2 nativo DX11** (sin DLL externa) / DLSS / XeSS |
| D5 | Ruta de conexión al núcleo | **Llamadas en proceso a las entradas `NVSDK_NGX_D3D11_*` del propio módulo (no por el cargador), tras el inventario de E1.10** / `FeatureProvider_Dx11::GetFeature` directo (alternativa) |
| D6 | Cómo entrega el demo HUD-less y máscara al add-on | **Etiqueta `SetPrivateData` con GUID del proyecto** / Parámetros NGX tipo DLSS-G / Textura de efecto de ReShade |
| D7 | Biblioteca de hooks para E1.8 | **Detours, que el núcleo ya enlaza** / Adelantar MinHook (etapa 11 del grupo ampliado) |
| D8 | ¿Permites que el demo cargue `renderdoc.dll` de forma opcional (indicador de diagnóstico)? | **Sí, opt-in** / No, solo `renderdoccmd` externo |
| D9 | ¿Cuándo hacer el refactor (E1.12)? | **Después de E1.2 y por extracción mecánica** / Al final de la Etapa 1 / No hacerlo |
| D10 | Anisotropía fraccionaria (`status=issue` en el `MAPA`) | **Aceptarla como límite conocido fuera de la Etapa 1** / Investigarla ahora |
| D11 | Vehículo de prueba de la Etapa 2 | **Productor x86 propio + host x64, sin ReShade, y después add-on x86** / Directo con un juego real de 32 bits |

**Decisiones del usuario (2026-12-21):** D1 commits manuales por el usuario. D2 no borrar nada; ~100 GB de evidencia aceptados (870 GB libres); al final del proyecto proponer enlaces y preguntar por los exes viejos. D3, D5–D9 según recomendación. D4 FSR 2.2 nativo DX11 dentro de `OptiScaler.addon64`, salida privada. D10 aceptada como límite conocido del driver; en pruebas se puede activar/desactivar `PS_TEXFILTER_ANISO_OPTS2` en el perfil del driver para obtener datos (en juegos reales no se controla). D11 aceptada; la Etapa 2 no empieza hasta cerrar la Etapa 1 al 100 % (hasta donde sea posible).

**Caso en contra (disenso) de las decisiones señaladas:**

- **D1:** el commit de checkpoint mezcla ~700 líneas sin confirmar y el SHA del submódulo en un solo punto, de modo que revertir un cambio concreto después sería más difícil que con commits pequeños por tema; la alternativa de seguir sin commit conserva la historia limpia pero deja la evidencia sin respaldo en git.
- **D5:** llamar a las entradas `NVSDK_NGX_D3D11_*` del propio módulo arrastra comportamiento de proxy (`InitNVNGX`, `UpdateInitPaths`, menú) aún no inventariado; `FeatureProvider_Dx11::GetFeature` directo es una superficie más estrecha y evita ese arrastre, a costa de saltarse la validación de parámetros de la capa NGX y de acoplarse a clases internas.

### 7.3 Etapas posteriores (numeración del grupo AMPLIADO)

> **Propuesta del usuario (2026-12-22), por planificar:** la Etapa 2 pasa a tener dos implementaciones completas del puente, sin ReShade, y una comparativa final. Absorbe en parte las etapas 3 a 13; la sesión de Fable dirá cuáles. Detalle: `STAGE2_HANDOFF-NEXT_STEPS.md`, sección 2.

| Etapa | Título | Qué hereda de la Etapa 1 |
|---|---|---|
| 2 | Puente IPC x86→x64 (transporte D3D11 solo color) | Formato de logs, disciplina de harness. Ver el documento de contrato. Etapas de worker: **S2.0 = spike T0** (¿un proceso D3D11 de 32 bits abre una textura compartida por uno x64 en esta máquina?, primera etapa y condición de parada); luego S2.1 esqueleto y compilación (T9), S2.2 canal de control y LUID (T8), S2.3 compartir/abrir/anillo (T1), S2.4 verificación de contenido (T2, T3), S2.5 cambio de tamaño (T4), S2.6 fallos de pares y formato (T5, T6, T7). Detalle en la sección 9b del documento de contrato. |
| 3 | Flujo óptico y proveedores (NVOFA / fuente de MV tipo SVP) | Convención de MV validada (unidades, signo) y `mv_sanity`. **Aquí entran los MV que no vienen del motor.** Idea acordada (2026-12-19): antes de escribir un flujo óptico propio, interoperar con lo que el usuario tenga instalado: `Uplift.fx` (MIT, reutilizable con atribución) y Launchpad (propietario: solo leer su textura `MotionVectorsTex`, nunca copiar código). Los efectos FX también corren en juegos x86; el puente x86→x64 solo hace falta para el upscaler. |
| 4 | ReShade como "plugin de OptiScaler" (integración inversa) | K1-K6. |
| 5 | Experimentos con el puente de dxvk-remix | Contrato de la Etapa 2. |
| 6 | Reusar NVOF/profundidad ya presentes en DLSS5 AIO ReShade | Lector tolerante, contrato de profundidad. |
| 7 | Implementación del puente x86→x64, DX9→DX11 (idea en Rust) | Etapa 2 ampliada a profundidad, MV, HUD-less y máscara. |
| 8 | Referencia: add-on HSF DLSS FG | C4 (HUD-less + máscara). |
| 9 | Referencia: RTX Encore | — |
| 10 | "Opción definitiva": GITC-Uplift (helper64, `Uplift.fx`, Launchpad) | **Aquí va la interoperabilidad con `Uplift.fx` y `MartysMods_LAUNCHPAD`.** Solo con la copia instalada por el usuario. |
| 11 | MinHook | Sustituye o complementa Detours si D7 lo pide. |
| 12 | 3DGameBridgeProjects | — |
| 13 | Listas de inicialización de ReShade 6.9 | Notas de iMMERSE: sin evidencia de que Launchpad las requiera. |
| 14 | BFI (experimento lateral) | — |

---

## 8. Lo que NO haría

- No conectaría el núcleo a través de los símbolos exportados `NVSDK_NGX_*` del `.addon64` (resolución por cargador o `GetProcAddress`) con el núcleo sin inicializar, que es el estado actual. La ruta recomendada (D5) sí llama a las entradas `NVSDK_NGX_D3D11_*` del propio módulo, en proceso, pero solo tras E1.10; la alternativa es `FeatureProvider_Dx11::GetFeature` directo.
- No presentaría la salida del upscaler en la Etapa 1, **salvo en E1.14e**, que existe para eso (orden del usuario, 2026-12-23).
- No reescribiría `TD.cpp` ni V2 de una vez.
- No quitaría el borrado de MV del frame 1 al arreglar la matriz: se queda como defensa.
- No daría por cerrado (a) con una sola fuente sin decirlo.
- No metería RenderDoc y ReShade en el mismo proceso para E1.7.
- No copiaría código, constantes ni shaders de iMMERSE (propietario); solo interoperar con la copia instalada.
- No empezaría IPC, x86, HDR ni MV propios dentro de la Etapa 1. DX9, DX10, DX12, Vulkan y FG solo dentro de E1.14 y E1.15 (excepciones autorizadas por el usuario el 2026-12-21).
- No borraría logs ni ejecuciones, ni tocaría `DEMO\archive\dx11-diagnostic-harness-V1.ps1`, ni revertiría `external\FidelityFX-SDK-v2`.
- No usaría Haiku ni aceptaría un `PASS` que no pueda fallar.

---

## 9. Trazabilidad entre sesiones y sincronización de documentos

Pedido por el usuario el 2026-12-21; estructura propuesta por Opus 5.6. Esta sección **solo crece**: no se borran filas ni prompts. `STAGE<n>_HANDOFF-*.md` se reescribe en cada traspaso, así que aquí queda la copia permanente.

| Sesión | Modelo del hilo principal | Alcance | Prompt recibido | Traspaso que dejó |
|---|---|---|---|---|
| `988636ed` | Opus 5.5 (y Fable 5.2 una vez, para este plan) | inicio → E1.8a a medias | — | `git show 571e90c4:STAGE1_HANDOFF-NEXT_STEPS.md` + P1 |
| `8303abea` | Opus 5.5 | E1.8a → E1.11a | P1 | `git show 4cae9378:STAGE1_HANDOFF-NEXT_STEPS.md` + P2 |
| `ecac3fcf` | Opus 5.5, luego Opus 5.6 | E1.11b y E1.11c a medias | P2 | `git show e4ec51f2:STAGE1_HANDOFF-NEXT_STEPS.md` y `git show b9750690:STAGE1_E1.11c_WIP.md` (se subieron ya en la sesión siguiente) + P3 |
| `d2da337b` | Opus 5.6 | cierre de E1.11c, documentación, E1.13 parte 1 (sin commit) | P3 | `STAGE1_HANDOFF-NEXT_STEPS.md` (versión de esa pausa, no conservada en git), "Pausa del 2026-12-22", y `git show b9750690:STAGE1_E1.13_C6-WIP.md` + P3b |
| `ef7e7b56` | Opus 5.6 | D6 ampliado con RenderDoc, C6, cierre de E1.13 | P3b | `STAGE1_HANDOFF-NEXT_STEPS.md` (T4) + P4; `git show b9750690:STAGE2_HANDOFF-NEXT_STEPS.md` (T5, borrador) + P5; `STAGE2_HANDOFF-NEXT_STEPS.md` (T6) + P6 y P6b |
| `3519c0b0` | Opus 5.6 | pruebas con el proxy, arreglo de XeFG, E1.14-prep a medias (sin commit) | sin prompt de traspaso; preguntas directas del usuario | `STAGE1_HANDOFF-NEXT_STEPS.md`, "Pausa del 2026-12-23" + P4b |
| `d8bbd1dc` | Opus 5.6 | E1.14-prep: "autor de cada píxel", XeFG a pantalla completa, regresión (sin commit) | P4b | `STAGE1_HANDOFF-NEXT_STEPS.md`, "Estado en vivo" + P4c |
| `d7d88c35` | Opus 5.6 | cierre de E1.14-prep (commit y push) | P4c | `STAGE1_HANDOFF-NEXT_STEPS.md`, "Estado en vivo" + P4d |
| `42aee7cd` a `2fdea951` | Opus 5.6 | E1.14a a E1.14f1 y banco de escenas | P4d a P4g | ver "Estado de los traspasos" (T4d a T4h) |
| `869a904b` | Opus 5.6 | cierre del banco de escenas, FG por encima de x2, comparativa y ensayos de f2 | P4h | `STAGE1_HANDOFF-NEXT_STEPS.md`, T4i y T4j + P4i y P4j |
| `b1aaf39f` | Opus 5.6 | cierre de la comparativa y del diagnóstico, investigación, f3 rondas B1 a B3 (B3 a medias), sonda para juegos | P4j | `STAGE1_HANDOFF-NEXT_STEPS.md`, T4k + P4k |
| `6b3df0b1` | Opus 5.6 | final de f3 ronda B3, ronda B4 (cámara, GPU, tamaños) y sonda en juegos reales | P4k | `STAGE1_HANDOFF-NEXT_STEPS.md`, T4l + P4l |
| `46298c1f` | Opus 5.6 | sonda en Baldur's Gate 3 y How to Fish, ronda B4, HUD y mira, almacenamiento | P4l | `STAGE1_HANDOFF-NEXT_STEPS.md`, "Estado de la sesión `46298c1f`" |
| `2b1fe5c7` | Opus 5.6 | ronda B5 | P4o y P4n | cerrada (2026-12-30) |
| `6e6d2a1f` | Opus 5.6 | ronda B5: revisar y verificar la unión y la cámara, juegos | P4p y P4n | en curso |

Las conversaciones completas se exportan a la carpeta de Handover, fuera del repo.

### Estado de los traspasos

Idea del usuario (2026-12-21); redactado por Opus 5.6. Estados, en orden:

- **Por generar:** previsto, todavía no escrito.
- **Generado:** escrito, con su prompt guardado abajo.
- **Listo:** generado y revisado; espera a que se llegue a su sub-etapa.
- **Recibido:** la sesión nueva pegó el prompt y leyó el traspaso.
- **Aplicado:** el trabajo que pedía está cerrado.

| Id | De → a | Para | Prompt | Estado |
|---|---|---|---|---|
| T1 | `988636ed` → `8303abea` | retomar E1.8a y seguir | P1 | aplicado hasta E1.11a; el resto pasó a T2 |
| T2 | `8303abea` → `ecac3fcf` | E1.11b y seguir | P2 | aplicado en E1.11b; el resto pasó a T3 |
| T3 | `ecac3fcf` → `d2da337b` | terminar E1.11c y hacer E1.13 | P3 | aplicado en E1.11c; el resto de E1.13 pasó a T3b |
| T3b | `d2da337b` → `ef7e7b56` | terminar E1.13 (C6, double-check, cierre) | P3b | aplicado |
| T4 | `ef7e7b56` → sesión nueva | E1.14 y E1.15 | P4 | aplicado en parte; continuó en T4b y T4c |
| T4b | `3519c0b0` → `d8bbd1dc` | terminar E1.14-prep y seguir hasta E1.15 | P4b | aplicado en parte (E1.14-prep, falta el cierre); el resto pasó a T4c |
| T4c | `d8bbd1dc` → `d7d88c35` | cerrar E1.14-prep y seguir hasta E1.15 | P4c | aplicado: E1.14-prep cerrada; sigue E1.14a |
| T4d | `d7d88c35` → `42aee7cd` | E1.14a y seguir hasta E1.15 | P4d | recibido; pausa para desactivar herramientas MCP, se retoma con P4e |
| T4f | `1b19b2e7` → sesión nueva | cerrar E1.14e1b y seguir con E1.14f y E1.14e2 | P4f | aplicado en E1.14e1b; el resto pasó a T4g (sus reglas siguen vigentes) |
| T4g | `4027c7a9` → sesión nueva | cerrar E1.14f1 y seguir con el banco de escenas, f2, f3, E1.14e2 y f4 | P4g | aplicado en f1 (cerrada); el resto pasó a T4h |
| T4h | `2fdea951` → sesión nueva | cerrar el banco de escenas (grupo 1) y seguir con la comparativa del demo, f2, f3 y Baldur's Gate 3 | P4h | recibido; banco de escenas (grupo 1) y FG por encima de x2 cerrados; el resto, en marcha |
| T4i | `869a904b` → sesión nueva | cerrar la comparativa, segundo intento de f3, f3 con los vectores del juego, HUD y mira | P4i | sustituido por T4j el mismo día, sin llegar a usarse |
| T4j | `869a904b` → sesión nueva | lo de T4i más las decisiones del usuario al revisarlo | P4j | recibido (2026-12-26); puntos 0 a 2 cerrados, el resto pasó a T4k |
| T4k | `b1aaf39f` → sesión nueva | terminar B3, vectores del juego en Baldur's Gate 3 y How to Fish, HUD y mira | P4k | recibido (2026-12-27, sesión `6b3df0b1`) |
| T4l | `6b3df0b1` → sesión nueva | terminar Baldur's Gate 3 y How to Fish, ronda B4, HUD y mira | P4l (literal en `STAGE1_HANDOFF-NEXT_STEPS.md`, T4l) | recibido y aplicado (2026-12-29) |
| P4m | `46298c1f` → misma sesión o una nueva | ronda B5, HUD y mira dinámica, NativeSR en juegos | P4m (`..\E1.14f-notes\PROMPT-P4m.md`) | dado (2026-12-29) |
| P4n | `46298c1f` → misma sesión o una nueva | ronda B5 después de la investigación de Fable | P4n (`..\E1.14f-notes\PROMPT-P4n.md`) | dado (2026-12-30); manda sobre P4m |
| P4o | `46298c1f` → sesión nueva | ronda B5: investigación leída (Claude Duet, Opus 5.6), B5 sin empezar | P4o (`..\E1.14f-notes\PROMPT-P4o.md`) | recibido (2026-12-30, sesión `2b1fe5c7`); actualiza el estado, el orden sigue siendo P4n. Aprobado por el usuario: script de afirmaciones al cierre de 1_B |
| P4p | `2b1fe5c7` → `6e6d2a1f` | ronda B5 en marcha: unión y cámara terminadas sin verificar, juegos sin empezar | P4p (`..\E1.14f-notes\PROMPT-P4p.md`) | dado y recibido (2026-12-30, redactado por Opus 5.6); actualiza el estado, el orden sigue siendo P4n. Texto literal: "Lee ..\E1.14f-notes\PROMPT-P4p.md (estado) y ..\E1.14f-notes\PROMPT-P4n.md (orden de trabajo) y continúa con la ronda B5." |
| T5 | `ef7e7b56` → sesión de la Etapa 2 | Etapa 2 (S2.0 en adelante) | P5 | sustituido por T6 el 2026-12-22, sin llegar a usarse |
| T6 | `ef7e7b56` → sesión de planificación con Fable | viabilidad de las formas A a E, y plan y contrato de la Etapa 2, sin código | P6b (sustituye a P6) | listo |
| T7 | sesión de Fable → sesión que implemente | Etapa 2 (S2.0 en adelante) | P7 | por generar |

El estado se cambia aquí, en la línea "Traspaso" de la sub-etapa y en el `STAGE<n>_HANDOFF`, en el mismo momento.

### Prompts de traspaso (texto literal)

**P1** — escrito en `988636ed`, para `8303abea`. Comprobado: es el mismo texto que recibió esa sesión.

```text
Sesión "Etapa 1 (continuación)". Lee CLAUDE.md, tu memoria y STAGE1_HANDOFF-NEXT_STEPS.md. Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku) y la skill del proyecto .claude\skills\stage-harness. Retoma E1.8a desde el WIP descrito en el traspaso, ciérrala (double-check + commit/push con el comando III, mostrándome el comando), envíame la notificación de Windows para que escriba /context y dame la comparativa E1.7b vs E1.8a. Luego continúa E1.8b → E1.13 hasta cerrar la Etapa 1. Modo de lectura de la Etapa 1: (A) muestreado, ya acordado.
```

**P2** — escrito en `8303abea`, para `ecac3fcf`. Comprobado: es el mismo texto que recibió esa sesión.

```text
Sesión "Etapa 1 (continuación 2)". Lee CLAUDE.md, tu memoria y STAGE1_HANDOFF-NEXT_STEPS.md. Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku) y la skill del proyecto .claude\skills\stage-harness. Continúa E1.11b → E1.11c → E1.13 hasta cerrar la Etapa 1, cada sub-etapa con double-check y commit/push con el comando III (muéstrame el comando). E1.13 con lectura manual completa. Modo de lectura de la Etapa 1: (A) muestreado, ya acordado. Al cerrar la Etapa 1, escribe el traspaso a la Etapa 2 y exporta la conversación a la carpeta de Handover.
```

**P3** — escrito en `ecac3fcf`, para `d2da337b`. Comprobado: es el mismo texto que recibió esa sesión.

```text
Sesión "Etapa 1 (continuación 3)". Lee CLAUDE.md, tu memoria, STAGE1_HANDOFF-NEXT_STEPS.md y STAGE1_E1.11c_WIP.md. Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku) y la skill del proyecto .claude\skills\stage-harness. Hay cambios de E1.11c sin commit en los dos repos: no los descartes. Termina E1.11c (origen del salto de handles y ciclo RGBA8), con double-check, chequeo de shells colgados y commit/push con el comando III (muéstrame el comando). Luego E1.13 con lectura manual completa. Modo de lectura de la Etapa 1: (A) muestreado, ya acordado. Al cerrar, escribe el traspaso para E1.14 y para la Etapa 2, y exporta a la carpeta de Handover esta conversación y la de la sesión ecac3fcf.
```

**P3b** — escrito en `d2da337b` (Opus 5.6), para `ef7e7b56`. Es el texto que recibió esa sesión.

```text
Sesión "Etapa 1 (continuación 4)". Lee CLAUDE.md, tu memoria, STAGE1_HANDOFF-NEXT_STEPS.md (empieza por "Pausa del 2026-12-22") y STAGE1_E1.13_C6-WIP.md. Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku) y la skill del proyecto .claude\skills\stage-harness. Hay cambios de E1.13 sin commit en los dos repos: no los descartes. Termina E1.13: parte 2 (C6 con C1-C4 activos), lectura de sus logs con el método aprobado, double-check, mapa, chequeo de shells colgados y commit/push con el comando III (muéstrame el comando). Al cerrar, escribe el traspaso para E1.14 y E1.15 y el borrador para la Etapa 2, y exporta esta conversación a la carpeta de Handover. Modo de lectura de la Etapa 1: (A) muestreado, ya acordado.
```

**P4** — escrito en `ef7e7b56` (Opus 5.6), para la sesión de E1.14 y E1.15.

```text
Sesión "Etapa 1 (E1.14 y E1.15)". Lee CLAUDE.md, tu memoria, STAGE1_HANDOFF-NEXT_STEPS.md y las secciones 6 (E1.14 y E1.15) y 9 de ARCHITECTURE_PLAN.md. Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku) y la skill del proyecto .claude\skills\stage-harness. Los logs los lee el script read_all_logs.py con referencia, y a mano lo que destaque. Empieza por E1.14-prep en el orden del traspaso (pídeme permiso para el arreglo de pre-guard.ps1; incluye la herramienta "autor de cada píxel" con sus 5 corridas) y sigue con E1.14a, b, c, d y E1.15. Cada sub-etapa: double-check, mapa, chequeo de shells colgados y commit/push con el comando III, mostrándome el comando. Descargas solo de fuentes oficiales y fuera del repo. Al cerrar E1.15: revisa el borrador STAGE2_HANDOFF-NEXT_STEPS.md, pásalo a listo y exporta la conversación a la carpeta de Handover.
```

**P5 (borrador)** — escrito en `ef7e7b56` (Opus 5.6), para la sesión de la Etapa 2. Sustituido por P6 el 2026-12-22; no se usó.

```text
Sesión "Etapa 2 (S2.0)". Lee CLAUDE.md, tu memoria, STAGE2_HANDOFF-NEXT_STEPS.md, STAGE2_CONTRACT_OUTLINE-IPC_BRIDGE_X86_TO_X64.md y la sección 9 de ARCHITECTURE_PLAN.md. Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku) y la skill del proyecto .claude\skills\stage-harness. Antes de programar, recuérdame lo pendiente sobre los recursos HUD y sobre Uplift/Launchpad, y actualiza conmigo el alcance en CLAUDE.md. Empieza por S2.0 (prueba T0 de textura compartida entre x86 y x64). Cada sub-etapa: double-check, mapa, chequeo de shells colgados y commit/push con el comando III, mostrándome el comando.
```

**P6** — pedido por el usuario y escrito en `ef7e7b56` (Opus 5.6), para la sesión de planificación con Fable 5.2. Antes de pegarlo: `/model claude-fable-5-2`.

```text
Sesión "Etapa 2 (planificación con Fable)". Eres el arquitecto del proyecto en esta sesión, y te autorizo a usar Fable solo en ella. Tu trabajo es renovar la planificación de la Etapa 2 (puente de proceso x86 a x64) con todo lo que la Etapa 1 ya consiguió. Es una sesión de planificación: no escribas código, no compiles y no empieces S2.0.

Lee CLAUDE.md, tu memoria y STAGE2_HANDOFF-NEXT_STEPS.md, y sigue su orden de lectura (sección 3). El export de 69 MB se lee solo por los rangos de líneas indicados.

Objetivo de la Etapa 2: una prueba mínima y medible de transporte GPU x86→x64, primero en D3D11 y con una sola textura de color. Debe cubrir el paso del handle entre procesos (DuplicateHandle cuando corresponda), la apertura en el host x64, la sincronización y el cierre, con logs de PID, API, dimensiones, formato, HRESULT, esperas y tiempo por frame. Sin esperas ilimitadas y sin lectura por CPU escondida como alternativa. Si algo no se puede compartir, la prueba falla con su causa y no se afirma Zero-Copy. OptiScaler, profundidad, MV, HUD-less y máscara ya funcionan en x64: no entran en la prueba base, pero el plan debe decir cuándo y cómo pasa cada uno por el puente. DX9, DXVK, D3D9On12 y el overlay final siguen fuera por ahora. Cada sub-etapa de implementación compilará x86 y x64 y me dejará instrucciones para validar el resultado.

Cómo trabajar:
1. Audita el contrato actual como si lo hubiera escrito otra persona: busca lo que fallaría en la práctica y también lo que conviene conservar.
2. Responde las preguntas de la sección 5 con evidencia del repo o de documentación oficial. Marca aparte lo que solo se sabrá midiendo, y qué prueba lo medirá.
3. Recuérdame lo pendiente de los recursos HUD y de Uplift/Launchpad, y pregúntame en una sola tanda lo que solo yo puedo decidir (cinco decisiones como máximo, con tu recomendación primero y el mejor argumento en contra). Una de ellas es si S2.0 se adelanta a E1.14 y E1.15; hoy va después porque así lo decidí.
4. Escribe los entregables de la sección 7: auditoría, contrato renovado, plan de sub-etapas, encargo de S2.0 listo para un worker Sonnet, traspaso T7 y prompt P7.

Usa fable-mode v6.6 y la skill .claude\skills\stage-harness. Los verificadores son Sonnet, nunca Haiku ni otro Fable. Al terminar: double-check, documentos sincronizados (ARCHITECTURE_PLAN.md, sección 9), commit y push con el comando III mostrándome el comando, y exporta la conversación a la carpeta de Handover.
```

**P6b** — escrito en `ef7e7b56` (Opus 5.6) con el objetivo nuevo del usuario; sustituye a P6, que no se usó.

```text
Sesión "Etapa 2 (viabilidad y planificación con Fable)". Eres el arquitecto del proyecto en esta sesión, y te autorizo a usar Fable solo en ella. Es una sesión de planificación: no escribas código, no compiles y no empieces S2.0.

Lee CLAUDE.md, tu memoria y STAGE2_HANDOFF-NEXT_STEPS.md, y sigue su orden de lectura (sección 3).

Paso 1, ramas. Comprueba que la app y el demo están limpios y subidos en la rama 1_Add-on_nativo_x64. Crea, activa y sube en ambos la rama "2_Puente_IPC_x86-x64" (README, HOW TO IV) y confírmamelo. Desde ahora cada etapa usa una rama con el mismo nombre en los dos repos.

Paso 2, mis documentos. Analiza tú mismo, enteros, los documentos que te doy en "G:\Otros ordenadores\Mi PC\Migracion PCSX2 - Archivos de Documentos - y Juegos - Otros - Backup\Documentos de proyecto Optiscaler wrapper reshade" y en sus subcarpetas "Para Claude y-o la IA - Handover" y "Lo de carpeta secundaria Descargas":
- "1- Flujo de trabajo con GitHub Copilot.md", con todas sus secciones "MENCIONADO 🅿️" y los enlaces que citan.
- Todos los PDF de "Lo de carpeta secundaria Descargas". Son mi diseño original: puente x64 nativo, puente x86 por IPC, flujo óptico universal, OptiScaler como addon64 y "Reshade como Optiscaler plugin - lo contrario" (Primera parte y, si la encuentras, Segunda parte). Algunos no tienen texto: ábrelos como imagen.
- El export de 69 MB, solo por los rangos de líneas que indica el traspaso.
Dime qué aprovechas de cada uno, qué está superado y cuáles no pudiste leer.

Objetivo de la Etapa 2. Quiero 2 implementaciones completas del puente en esta misma etapa: terminamos una al 100 %, seguimos con la otra y al final comparamos la A con la B. Si vamos bien de tokens y somos efectivos, intentamos las demás. Esta vez quiero un enfoque que NO use ReShade: ReShade aplica sus efectos después de la presentación y, en teoría, eso cuesta más ms por frame que un wrapper, puente o IPC que actúe antes, durante o justo después del renderizado, donde están color, profundidad, jitter y motion vectors. Comprueba esa idea en vez de darla por hecha. Si el juego no ofrece esos recursos, hay que generarlos. La meta es que juegos DX9 a DX12, x86 o x64, con o sin upscaling y frame generation propios, puedan usar upscaling, frame generation, Reflex y Reflex 2.

Paso 3, viabilidad. Antes de planear, dime la viabilidad y el rendimiento estimado (excelente, intermedio o bajo) de cada forma, con el contenido que pide la sección 2 del traspaso:
- Forma A: nuestro propio puente IPC o wrapper, con lo investigado y probado aquí. Otros proyectos solo como inspiración.
- Forma B: investigar a fondo las alternativas de otros proyectos e implementar inspirándonos en ellas: DLSS5-AIO-Reshade, GITC-Uplift, DLSS5-Feeder y los "MENCIONADO 🅿️" 3, 5, 6, 8, 9, 10, 11, 12 y 13.
- Forma C: puente x86→x64 y DX9→DX11 en Rust (🅿️ 7).
- Forma D: al revés, ReShade como plugin de OptiScaler (sección 4 de ese archivo y su PDF).
- Forma E: reutilizar tal cual los proyectos 🅿️ de la forma B, con los cambios justos para integrarlos.
Di en qué se basa cada estimación: medido, medido por otros, calculado o supuesto. Recomiéndame qué dos hacer y en qué orden, con el mejor argumento en contra. Recuérdame lo pendiente de los recursos HUD y de Uplift/Launchpad. Pregúntame en una sola tanda lo que solo yo puedo decidir (cinco decisiones como máximo); una es qué hacemos con E1.14 y E1.15, que siguen pendientes. Espera mi respuesta.

Paso 4, plan. Con mi respuesta:
1. Audita el contrato actual como si lo hubiera escrito otra persona, y conserva lo que valga.
2. Responde las preguntas de la sección 5 con evidencia del repo o de documentación oficial. Marca aparte lo que solo se sabrá midiendo, y qué prueba lo medirá.
3. Escribe los entregables de la sección 7. La prueba mínima de transporte x86→x64 (D3D11, una textura de color, con las reglas de la sección 2) sigue siendo el primer escalón. Define antes de implementar qué significa "al 100 %" y cómo se comparará A con B.

Usa fable-mode v6.6 y la skill .claude\skills\stage-harness. Los verificadores son Sonnet, nunca Haiku ni otro Fable. Al terminar: double-check, documentos sincronizados (ARCHITECTURE_PLAN.md, sección 9), commit y push con el comando III en la rama nueva de los dos repos, mostrándome el comando, y exporta la conversación a la carpeta de Handover.
```

**P4b** — escrito en `3519c0b0` (Opus 5.6), para la sesión que termine E1.14-prep.

```text
Sesión "Etapa 1 (E1.14-prep, continuación)". Lee CLAUDE.md, tu memoria y STAGE1_HANDOFF-NEXT_STEPS.md (empieza por "Pausa del 2026-12-23"). Hay cambios sin commit en los dos repos: no los descartes. Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku) y la skill .claude\skills\stage-harness. Termina E1.14-prep en el orden de esa sección, con double-check, mapa, chequeo de procesos colgados y commit/push con el comando III (muéstrame el comando). Después sigue con E1.14a, b, c, d, E1.14e y E1.15, en la rama 1_Add-on_nativo_x64 de los dos repos.
```

**P4c** — escrito en `d8bbd1dc` (Opus 5.6), para la sesión que cierre E1.14-prep.

```text
Sesión "Etapa 1 (cierre de E1.14-prep y E1.14a en adelante)". Lee CLAUDE.md, tu memoria (incluida where-to-read-session-3519c0b0) y STAGE1_HANDOFF-NEXT_STEPS.md, empezando por "Estado en vivo". Hay cambios sin commit en los dos repos: no los descartes, y no toques C++ ni harness antes de cerrar E1.14-prep. Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku) y la skill .claude\skills\stage-harness. Primero comprueba que no queden procesos colgados y el resultado de la suite con -AddonUpscaleActive. Cierra E1.14-prep con los pasos que faltan (logs, proxy, higiene, double-check, mapa) y haz commit/push con el comando III, mostrándomelo. Después sigue con E1.14a, b, c, d, E1.14e y E1.15 en la rama 1_Add-on_nativo_x64 de los dos repos. En E1.14 prueba todas las variantes de upscalers y frame generation, e intenta arreglar las que fallen antes de darlas por imposibles. Antes de programar E1.14e, enséñame el alcance.
```

**P4d** — escrito en `d7d88c35` (Opus 5.6), para la sesión que haga E1.14a.

```text
Sesión "Etapa 1 (E1.14a en adelante)". Lee CLAUDE.md, tu memoria (incluida where-to-read-session-3519c0b0) y STAGE1_HANDOFF-NEXT_STEPS.md, empezando por "Estado en vivo", y la E1.14 en la sección 6 de ARCHITECTURE_PLAN.md. E1.14-prep está cerrada y subida: no la repitas. Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku) y la skill .claude\skills\stage-harness. Primero comprueba que los dos repos estén limpios y sincronizados en la rama 1_Add-on_nativo_x64 y que no queden procesos colgados. Después haz E1.14a: que el add-on pueda elegir cualquier backend nativo de DX11, con una corrida limpia por variante, comprobando siempre el backend que corrió de verdad e intentando arreglar las que fallen (incluido el XeSS nativo) antes de darlas por imposibles. Cierra la sub-etapa con logs por script, higiene, double-check, mapa y commit/push con el comando III, mostrándomelo. Luego sigue con b, c, d, E1.14e y E1.15; antes de programar E1.14e, enséñame el alcance. Ahorra contexto: salidas largas a un archivo y muestra solo recuentos y lo que destaque; si el contexto pasa del 75 %, prepara el traspaso.
```

**P4e** — escrito en `42aee7cd` (Opus 5.6), para volver tras desactivar las herramientas MCP.

```text
Continúa la sesión `42aee7cd` de la Etapa 1. Lee CLAUDE.md, tu memoria y STAGE1_HANDOFF-NEXT_STEPS.md, empezando por "Al volver". Ya he desactivado claude-artifacts, Claude Docs y context7. Primero descarga y comprueba los ejemplos DX9/DX10 en E1.15-downloads y después haz E1.14a, con las reglas del prompt P4d y los cambios de docs sin commit que se indican ahí.
```

**P4f** — escrito en `1b19b2e7` (Opus 5.6) a petición del usuario, para empezar E1.14f. Sirve en la misma sesión o en una nueva.

```text
Sub-etapa E1.14f y E1.14e2 (juegos DX11 x64 sin DLSS, FSR ni XeSS propios). Lee CLAUDE.md, tu memoria, STAGE1_HANDOFF-NEXT_STEPS.md, empezando por "Traspaso T4f", la sección "E1.14f" de ARCHITECTURE_PLAN.md y ..\E1.14f-notes\BRIEF.md. Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku), la skill stage-harness y el ciclo madurado (matta-prove-it-loop). Trabaja solo en la rama 1B_Add-on_x64_DX9-DX12_Vulkan. E1.14e1b (menú original) no está cerrada: ciérrala primero siguiendo "Traspaso T4f" y ..\E1.14e1b-notes\breaker\REPORT.md, y sigue. Te dejo la pantalla.

Objetivo: que OptiScaler as ReShade Add-on dé upscaling (lo principal) y frame generation (lo secundario) en juegos que no traen ninguno, con menos molestias que DLSS5-AIO: sin ratón desplazado, sin obligar al modo ventana, sin imagen negra al cambiar de resolución y con la menor latencia añadida posible.

Haz estas partes en orden, una cada vez:
1. f1, escalado básico: el juego dibuja a menos resolución y el add-on presenta a la del monitor en la misma ventana del juego, con un escalador espacial. Prueba pantalla completa, sin bordes y ventana.
2. f2, datos propios: localiza la profundidad y los motion vectors del juego; si no hay motion vectors, créalos con NVIDIA Optical Flow. Mide el error contra los verdaderos del demo.
3. f3, NativeSR: FSR 3.1, DLSS y XeSS con esos datos y jitter propio por viewport. Si el jitter no se puede aplicar bien, dilo y mide sin él.
4. Latencia de NativeSR: investiga primero y desarrolla lo que se demuestre útil. Empieza por una cola máxima de 1 fotograma; después NVIDIA Reflex activado por el add-on, con la espera justo después del Present, reutilizando low_latency\ de OptiScaler; y un límite de FPS automático algo por debajo del máximo de la gráfica. Una sola tecnología activa a la vez; si el juego ya usa Reflex, no lo dupliques. Mide cada idea por separado, con la gráfica al límite y sin estarlo. Anti-Lag 2 queda preparado y marcado como no probado.
5. E1.14e2, selector en el menú: FG Input, FG Output y multiplicador, primero en juegos DX11 con DLSS. Enséñame el alcance antes de programar.
6. f4, NativeFG: FSR-FG, DLSS-G y XeFG con los datos de f2, y secuencia x2 -> x4 -> x2 en caliente. Con XeFG usa XeLL (lo exige) y con DLSS-G usa Reflex.
   XeFG por encima de x2 en NVIDIA: yo ya lo probé de x2 a x6 en Resident Evil Requiem. Prueba dlssg-to-xefg (FakeMichau, GPL-3.0) y, como alternativa, el parche en memoria de OptiScalerDp4aUnlock (Coldwood1026). Quédate con el que funcione mejor y prueba x2, x3, x4, x5 y x6. No modifiques la DLL de Intel en disco ni la subas al repo.

Menú: lista "Upscaler Input" con "Auto (recommended)", "Game upscaler (DLSS enabled in game)" y "NativeSR (generated by OptiScaler)"; en el .ini, Auto, Game y NativeSR. El aviso de "selecciona DLSS en el juego" sale solo con Game.

Reglas de cierre:
- Compara siempre con el escalado que ya hace el juego o Windows, con el escalador espacial de f1 y con la resolución nativa. Si f3 no supera a f1, dilo y para.
- Mide FPS, tiempo de GPU, latencia, memoria e imagen. En FG, cuenta fotogramas realmente distintos, no solo los FPS mostrados. V-sync desactivada. Ningún arreglo se cierra sin provocar antes su fallo.
- Los cuatro problemas de DLSS5-AIO son casos de prueba con PASS, FAIL o UNVERIFIABLE.
- Con la entrada en Game, el comportamiento actual no cambia.
- Prueba primero en el demo, con su DLSS apagado, y después en How to Fish; Baldur's Gate 3 para el punto 5. Copia de seguridad antes y restaurar al terminar. Mi prueba con mando queda para la última sub-etapa.
- Código de terceros: respeta su licencia, con atribución y anotando qué se tomó. Descargas solo del repositorio oficial de cada proyecto, con versión, SHA256 y firma. Nada de Launchpad (propietario).

Enséñame capturas y números al terminar f1, f3 y f4, y espera mi visto bueno antes de seguir. Al cerrar cada parte: double-check, documentos sincronizados, commit y push en los dos repos.
```

**P4g** — escrito en `4027c7a9` (Opus 5.6) a petición del usuario, para cerrar E1.14f1 y seguir.

```text
Continúa E1.14f (juegos DX11 x64 sin upscaler propio). Lee CLAUDE.md, tu memoria, STAGE1_HANDOFF-NEXT_STEPS.md, empezando por "Traspaso T4g", y la sección "E1.14f" de ARCHITECTURE_PLAN.md. Siguen vigentes el objetivo, las partes y las reglas de cierre del prompt P4f (plan, sección 9). Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku), la skill stage-harness y matta-prove-it-loop. Trabaja solo en la rama 1B_Add-on_x64_DX9-DX12_Vulkan.

E1.14f1 está programada y congelada, sin commit. Ciérrala con los 6 pasos de T4g, sin tocar el código antes: suite de mutaciones, lectura de logs, mapa y documentos, double-check, commit y push en los dos repos. Después enséñame capturas y números y espera mi visto bueno.

Con mi visto bueno sigue con el banco de escenas del demo (lista final en ..\E1.14f-notes\BRIEF.md, con luces fijas y dinámicas), y luego f2, f3, latencia, E1.14e2 y f4. Vuelve a esperar mi visto bueno tras f3 y f4, y enséñame el alcance de E1.14e2 antes de programarla. Avísame cuando necesites la pantalla.
```

**P4h** — escrito en `2fdea951` (Opus 5.6) a petición del usuario, para cerrar el banco de escenas y seguir.

```text
Continúa E1.14f (juegos DX11 x64 sin upscaler propio). Lee CLAUDE.md, tu memoria, STAGE1_HANDOFF-NEXT_STEPS.md, empezando por "Traspaso T4h", y la sección "E1.14f" de ARCHITECTURE_PLAN.md. Siguen vigentes el objetivo, las partes y las reglas de cierre del prompt P4f (plan, sección 9). Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku), la skill stage-harness y matta-prove-it-loop. Trabaja solo en la rama 1B_Add-on_x64_DX9-DX12_Vulkan.

E1.14f1 está cerrada, subida y con mi visto bueno. El banco de escenas (grupo 1) está programado y congelado, sin commit: ciérralo con los pasos de T4h, sin tocar el código antes (mutaciones generales, lectura de logs, mapa y documentos, double-check, commit y push en los dos repos).

Después, en este orden: comparativa del demo de NativeSR contra nativo, estirado de Windows, DLSS, FSR 3.1 y XeSS, en Calidad y Ultra rendimiento (si no hay Ultra rendimiento, usa Rendimiento), con recortes rotulados; f2; f3; y Baldur's Gate 3 en Ultra con mis partidas guardadas. Prueba los paneos de cámara horizontales, verticales y diagonales. Enséñame capturas y números y espera mi visto bueno. Luego latencia, E1.14e2 (enséñame el alcance antes de programarla), grupo 2 del banco y f4, y vuelve a esperar mi visto bueno. Puedes usar y controlar el PC; avísame cuando necesites la pantalla y antes de abrir Baldur's Gate 3.
```

**P4i** — escrito en `869a904b` (Opus 5.6) a petición del usuario, para el segundo intento de f3.

```text
Continúa E1.14f en la rama 1B_Add-on_x64_DX9-DX12_Vulkan (app y demo). Lee CLAUDE.md, la memoria, STAGE1_HANDOFF-NEXT_STEPS.md empezando por "Traspaso T4i", la sección "E1.14f" de ARCHITECTURE_PLAN.md y los informes E1.14f-notes\compare-demo\REPORT.md y E1.14f-notes\f2\REPORT-A.md, REPORT-A2.md y REPORT-A3.md. Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku), stage-harness y matta-prove-it-loop.

OBJETIVO: volver a intentar f3 y corregir lo que falló en vez de pasar de ello. Tienes luz verde para investigar, descargar de fuentes oficiales, corregir e implementar. Si algo parece imposible o fuera de alcance, NO lo descartes tú: explícame el problema, qué probaste y con qué números, y pregúntame si lo dejamos o lo intentamos de nuevo.

0. DOCUMENTOS. Completa en todos los documentos de la sección 9 del plan las propuestas mías que recoge T4i. En tablas, escribe "NativeSR + EASU", "NativeSR + DLSS", etc.: NativeSR es el puente, no un algoritmo.

1. RONDA DE DIAGNÓSTICO DIRIGIDA Y CIERRE DE LA COMPARATIVA
- Casos nuevos con el banco de escenas: qué escriben partículas, cristal, fuego, luces, sombras, cables y HUD en profundidad, motion vectors, color y máscaras. Prueba también hud-observe y Test-AddonDepthOwner con ellos.
- Captura la salida de NativeSR dentro del add-on, no de la pantalla, para medir las filas 0-47 y el parpadeo en movimiento.
- Comprueba qué modelo de DLSS se cargó de verdad en la comparativa (A3 usó el del controlador, no la DLL local) y corrige los documentos si hace falta.
- Una sola pasada de cierre junto con el código pendiente de la comparativa, double-check, commit y push en los dos repos.

2. INVESTIGACIÓN (código, no solo README). Resume qué sirve, qué no y su licencia.
- github.com/BarbatosAWLS/AeonSR (MIT): flujo óptico, ajuste de cámara con profundidad, jitter, restauración del HUD.
- github.com/Siegfried-Origin/EDAA (MIT): cámara desde constant buffers, jitter por viewport, resolución antes del HUD.
- github.com/xPoiler/Reshade-Asynchronous-Reprojection (FrameWarp, GPL-3.0): cámara, vectores, HUD y miras.
- github.com/apex-compute/ANR y apexcompute.com/neural-rendering, youtube.com/watch?v=tZvo8WuRQ9Q, github.com/ENE4S/Optiscaler-ILION (rama ilion-1.4.1.2-beta), github.com/versodv/noexcuse-fg, github.com/optiscaler/OptiScaler.
- Optical flow de NVIDIA, AMD (FidelityFX) e Intel, en sus repositorios y documentación públicos.
- Reutiliza código solo si la licencia lo permite y con atribución. ANR no declara licencia y noexcuse-fg reserva todos los derechos: solo leer o usar sus binarios.
- Si es posible, mide AeonSR en el demo como referencia externa.

3. F3, SEGUNDO INTENTO. Primero fuera del add-on; intégralo solo si los números lo justifican. Mide cada mejora por separado:
a) Detector de movimiento: cámara quieta, cámara en movimiento, objeto en movimiento y corte de escena. Usa la cámara del juego si se encuentra; si no, compara "movimiento cero" con el movimiento ajustado, con histéresis. Provoca sus fallos.
b) HUD y mira fuera de la imagen que recibe el upscaler, compuestos después (punto 5).
c) Color y exposición correctos para cada upscaler.
d) Cámara real leída de los constant buffers y verificada contra el flujo óptico; el ajuste con profundidad queda como alternativa.
e) Partículas, cristal y fuego: máscara reactiva automática y NativeSR + EASU en los píxeles no fiables, también con DLSS, que ignoró la máscara.
f) Líneas finas y objetos en movimiento: vector del píxel más cercano en profundidad y movimiento por objeto.
g) Tiempo real: pasa el ajuste a la GPU (hoy, 92 ms de CPU) y mide su coste.
Prueba DLSS, FSR 3.1 y XeSS, en Calidad, Rendimiento y Ultra rendimiento, con cámara quieta, paneos y giros en horizontal, vertical y las dos diagonales. Ajusta con unos fotogramas y puntúa con otros.
Mantén las 4 condiciones de BRIEF-A3.md sin cambiarlas. Añade una segunda vara: la distancia al DLSS propio del juego. Si solo se cumple la segunda, enséñamelo y decido yo. Máximo 5 intentos por problema; después, pregunta.

4. F3 CON LOS VECTORES DEL JUEGO
- El add-on busca profundidad, motion vectors, jitter y capa de HUD, comprueba que son correctos y da una medida de confianza. Si no los encuentra, usa el método del punto 3; si tampoco es fiable, NativeSR + EASU.
- Compruébalo en Baldur's Gate 3 (bg3_dx11.exe) antes de programar esa parte y después en How to Fish. Resident Evil Requiem es DX12: déjalo para E1.15.
- Usa mis partidas guardadas, con copia previa y sin sobrescribirlas; mueve personaje y cámara; V-sync desactivada; sin conexión; restaura mis ajustes al terminar. Avísame antes de abrir cada juego.

5. HUD Y MIRA
- Opciones: "HUD" = Automático | Respetar el original | Escalar también. "Mira" = las mismas tres. Si no se pueden separar con fiabilidad, una sola opción "HUD y mira".
- Automático: en Rendimiento y Ultra rendimiento, HUD y mira se quedan tal cual, sin pasar por el upscaler ni por la acumulación de fotogramas; en los demás modos, lo que dé mejor resultado medido.
- "Tal cual" según el caso:
  a) Si el juego ya dibuja el HUD a la resolución de salida: dejar sus píxeles intactos.
  b) Si lo dibuja a la resolución baja: intentar redibujarlo a la resolución de salida, con el mismo tamaño y posición que en nativo.
  c) Si no se puede redibujar: ampliarlo con píxeles exactos cuando la escala sea entera (x2 en Rendimiento y x3 en Ultra rendimiento, si coinciden los tamaños reales) y con un filtro sencillo si no lo es. Dime en qué caso está cada juego.
- Comprueba HUD opaco, translúcido y móvil, texto pequeño, líneas de 1 píxel y mira, con cámara quieta y en movimiento: sin estelas, sin bordes de la escena vieja, sin cambio de tamaño ni posición, y con el ratón bien alineado. Las miras dibujadas dentro de la escena (punto rojo) van aparte.
- Dónde: separación, modo Automático y prueba de viabilidad de b) en f3; selector en el panel, en E1.14e2, también para frame generation; si b) resulta difícil, su versión completa en f5. Compara las opciones con recortes en Rendimiento y Ultra rendimiento.

6. PARADA. Enséñame capturas y números del demo y de los juegos, con lo que cumple y lo que no, y espera mi visto bueno.

7. DESPUÉS DE MI VISTO BUENO
- Latencia de NativeSR, con V-sync apagada, encendida y encendida con tope por debajo de 120 FPS. Repítelo con frame generation en E1.14e2 y f4.
- Alcance de E1.14e2: enséñamelo antes de programar.
- ANR FG como variante nueva y aparte, por la vía dlssg+custom, con x2 -> x4 -> x2. DLSS-G y las variantes cerradas no se tocan.
- Grupo 2 del banco, f4 y el resto del orden aprobado.

REGLAS: las de CLAUDE.md. Avísame cuando necesites la pantalla y cuando quede libre. Usa Mem Reduct entre pruebas si falta RAM. No borres nada de harness-runs. Cada arreglo se cierra solo si una prueba provocó antes su fallo. Al cerrar cada parte: double-check, documentos sincronizados, commit y push con el mismo mensaje en los dos repos.
```

**P4j** — escrito en `869a904b` (Opus 5.6) a petición del usuario; sustituye a P4i.

```text
Continúa E1.14f en la rama 1B_Add-on_x64_DX9-DX12_Vulkan (app y demo). Lee CLAUDE.md, la memoria, STAGE1_HANDOFF-NEXT_STEPS.md empezando por "Traspaso T4j", la sección "E1.14f" de ARCHITECTURE_PLAN.md y los informes E1.14f-notes\compare-demo\REPORT.md y E1.14f-notes\f2\REPORT-A.md, REPORT-A2.md y REPORT-A3.md. Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku), stage-harness y matta-prove-it-loop.

OBJETIVO: volver a intentar f3 y corregir lo que falló en vez de pasar de ello. Tienes luz verde para investigar, descargar de fuentes oficiales, corregir e implementar. Si algo parece imposible o fuera de alcance, NO lo descartes tú: explícame el problema, qué probaste y con qué números, y pregúntame si lo dejamos o lo intentamos de nuevo.

ESTADO
- Cerrado y subido: banco de escenas grupo 1 (app b07096ab, demo 26f5bda) y FG por encima de x2 (app c1110754, demo 2ae7b565).
- SIN COMMIT: el código de la comparativa (solo en el demo) y documentos de los dos repos. No uses git checkout, restore, clean ni stash hasta cerrarlo.
- f3 no superó a NativeSR + EASU (28,08 dB en movimiento / 27,94 con cámara quieta): DLSS 27,41 / 26,33; FSR 3.1 con máscara 28,11 / 27,47. XeSS no se probó en esos ensayos.
- Pistas con DLSS: vectores cero con la cámara quieta dan 28,83; el HUD en la entrada cuesta 0,75 dB; el color sin HDR ni autoexposición, 0,81 dB. DLSS ignoró la máscara.

MIS DECISIONES
1. HUD "tal cual" en Rendimiento y Ultra rendimiento: aprobado como lo propusiste (punto 5), a tu criterio.
2. Tope de 240 FPS del demo: quítalo (opción `tearing`) solo en las pruebas que midan velocidad o latencia. En las demás, consérvalo para no forzar el PC.
3. Pruebas con y sin V-sync: sí. Ronda de Probe diagnostics con las escenas nuevas: sí.
4. NativeSR es un puente con un escalador sencillo opcional, no un algoritmo. En tablas: "NativeSR + EASU", "NativeSR + DLSS", etc.
5. Parpadeo con cámara quieta y partículas: intenta arreglarlos del todo. Si DLSS no lo consigue, mira cómo lo resuelven AMD e Intel.
6. AeonSR, EDAA y FrameWarp como opciones elegibles: me gustan, pero primero nuestra solución propia, que será la predeterminada. Las opciones, al final (punto 7).
7. Volcados de E1.14f-notes\f2 (65 GB): no los borres; recuérdamelo al cerrar 1_B.
8. Juegos reales y arreglos de bordes: confío en tu criterio.

TRABAJO, EN ESTE ORDEN
0. DOCUMENTOS. Marca T4j como recibido y comprueba que las propuestas de T4j están en todos los documentos de la sección 9 del plan.

1. RONDA DE DIAGNÓSTICO DIRIGIDA Y CIERRE DE LA COMPARATIVA
- Casos nuevos con el banco de escenas: qué escriben partículas, cristal, fuego, luces, sombras, cables y HUD en profundidad, motion vectors, color y máscaras. Prueba también hud-observe y Test-AddonDepthOwner con ellos.
- Captura la salida de NativeSR dentro del add-on, no de la pantalla, para medir las filas 0-47 y el parpadeo en movimiento.
- Comprueba qué modelo de DLSS se cargó de verdad en la comparativa (A3 usó el del controlador, no la DLL local) y corrige los documentos si hace falta.
- Una sola pasada de cierre junto con el código pendiente de la comparativa, double-check, commit y push en los dos repos.

2. INVESTIGACIÓN (código, no solo README). Resume qué sirve, qué no y su licencia.
- github.com/BarbatosAWLS/AeonSR (MIT): flujo óptico, ajuste de cámara con profundidad, jitter, restauración del HUD.
- github.com/Siegfried-Origin/EDAA (MIT): cámara desde constant buffers, jitter por viewport, resolución antes del HUD.
- github.com/xPoiler/Reshade-Asynchronous-Reprojection (FrameWarp, GPL-3.0, como OptiScaler): cámara, vectores, HUD y miras.
- github.com/apex-compute/ANR, apexcompute.com/neural-rendering, github.com/ENE4S/Optiscaler-ILION (rama ilion-1.4.1.2-beta), github.com/versodv/noexcuse-fg, github.com/optiscaler/OptiScaler.
- Vídeo youtube.com/watch?v=tZvo8WuRQ9Q: ábrelo en mi navegador, lee la transcripción y mira capturas de los momentos clave. Avísame antes. No instales plugins de YouTube.
- Optical flow de NVIDIA, AMD (FidelityFX) e Intel, y sus máscaras para partículas y transparencias (reactiva y de composición en FSR, responsiva en XeSS), en sus repositorios y guías públicos.
- Reutiliza código solo si la licencia lo permite y con atribución. ANR no declara licencia y noexcuse-fg reserva todos los derechos: solo leer o usar sus binarios.
- Si es posible, mide AeonSR en el demo como referencia externa.

3. F3, SEGUNDO INTENTO. Primero fuera del add-on; intégralo solo si los números lo justifican. Mide cada mejora por separado:
a) Detector de movimiento: cámara quieta, cámara en movimiento, objeto en movimiento y corte de escena. Usa la cámara del juego si se encuentra; si no, compara "movimiento cero" con el movimiento ajustado, con histéresis. Provoca sus fallos.
b) HUD y mira fuera de la imagen que recibe el upscaler, compuestos después (punto 5).
c) Color y exposición correctos para cada upscaler.
d) Cámara real leída de los constant buffers y verificada contra el flujo óptico; el ajuste con profundidad queda como alternativa.
e) Partículas, cristal y fuego: máscara automática y NativeSR + EASU en los píxeles no fiables, también con DLSS.
f) Parpadeo con cámara quieta: acumulación propia después del upscaler, solo en píxeles quietos, que se reinicia en cuanto algo cambia.
g) Líneas finas y objetos en movimiento: vector del píxel más cercano en profundidad y movimiento por objeto.
h) Tiempo real: pasa el ajuste a la GPU (hoy, 92 ms de CPU) y mide su coste.
Prueba DLSS, FSR 3.1 y XeSS (y FSR 4 si funciona en la RTX 5070), en Calidad, Rendimiento y Ultra rendimiento, con cámara quieta, paneos y giros en horizontal, vertical y las dos diagonales. Ajusta con unos fotogramas y puntúa con otros.
Mantén las 4 condiciones de BRIEF-A3.md sin cambiarlas. Añade una segunda vara: la distancia al DLSS propio del juego. Si solo se cumple la segunda, enséñamelo y decido yo. Máximo 5 intentos por problema; después, pregunta.
Deja una sola entrada interna para vectores, profundidad, jitter, máscara de HUD y confianza, para poder conectar después otros motores (punto 7).

4. F3 CON LOS VECTORES DEL JUEGO
- El add-on busca profundidad, motion vectors, jitter y capa de HUD, comprueba que son correctos y da una medida de confianza. Si no los encuentra, usa el método del punto 3; si tampoco es fiable, NativeSR + EASU.
- Compruébalo en Baldur's Gate 3 (bg3_dx11.exe) antes de programar esa parte y después en How to Fish. Resident Evil Requiem es DX12: déjalo para E1.15.
- Usa mis partidas guardadas, con copia previa y sin sobrescribirlas; mueve personaje y cámara; V-sync desactivada; sin conexión; restaura mis ajustes al terminar. Avísame antes de abrir cada juego.

5. HUD Y MIRA (CROSSHAIR)
Opciones del panel:
- "HUD y mira del juego": Automático [predeterminado: detecta si se pueden separar] | Separados | En la imagen final.
- "HUD": Automático [predeterminado] | Respetar el original | Escalar también. "Mira": las mismas tres. Si no se distinguen entre sí, una sola opción "HUD y mira".
- "Definición de HUD y mira" (se suma a cualquiera de las anteriores; por separado si se puede): Apagada [predeterminado] | RCAS (FSR 1) | CAS | NIS | Anime4K | xBR. Se aplica solo en los píxeles de HUD y mira. FSR 1, CAS, NIS y Anime4K son MIT; confirma la licencia de xBR. LS1 y LSFG, de Lossless Scaling, son propietarios: no se usan.
- "Método si está en la imagen final": NativeSR HUD & Crosshair fixes [predeterminado] | Lista aprendida de OptiScaler, mejorada.
Automático de "HUD" y "Mira": en Rendimiento y Ultra rendimiento se quedan tal cual, sin upscaler ni acumulación; en los demás modos, lo que dé mejor resultado medido. "Tal cual" es:
  a) Si ya están a la resolución de salida: píxeles intactos.
  b) Si están a la resolución baja: redibujarlos a la de salida, con el mismo tamaño y posición que en nativo.
  c) Si no se puede: ampliarlos con píxeles exactos si la escala es entera (x2 en Rendimiento, x3 en Ultra rendimiento) y con un filtro sencillo si no lo es.
Orden de detección: 1) capa propia del juego; 2) copia de la imagen justo antes de que el juego dibuje el HUD; 3) si nada de eso sirve, máscara de píxeles aprendida mientras se juega. Dime en qué caso está cada juego.
Lista aprendida de OptiScaler ("FG Create List" / "FG Use List"): recuerda qué texturas son la imagen sin HUD, no los píxeles del HUD, y olvida las que el juego recrea. Mejórala: aprender sola, reconocer cada textura por sus características y no por su identificador, guardar lo aprendido por juego y resolución, y volver a aprender cuando falle. Comprueba primero que su versión DX11 funciona en el add-on.
Comprueba HUD opaco, translúcido, móvil y que aparece y desaparece, texto pequeño, líneas de 1 píxel y mira, con cámara quieta y en movimiento: sin estelas, sin bordes de la escena vieja, sin cambio de tamaño ni posición y con el ratón bien alineado. Las miras dibujadas dentro de la escena (punto rojo) van aparte.
Dónde: separación, detección, Automático, prueba de viabilidad de b) y filtros en f3; selectores en el panel, en E1.14e2, también para frame generation; si b) resulta difícil, su versión completa en f5. Compara las opciones con recortes en Rendimiento y Ultra rendimiento.

6. PARADA. Enséñame capturas y números del demo y de los juegos, con lo que cumple y lo que no, y espera mi visto bueno.

7. DESPUÉS DE MI VISTO BUENO
- Latencia de NativeSR en el demo y en un juego, con V-sync apagada, encendida y encendida con tope por debajo de 120 FPS. Repítelo con frame generation en E1.14e2 y f4.
- Alcance de E1.14e2: enséñamelo antes de programar.
- ANR FG como variante nueva y aparte, por la vía dlssg+custom, con x2 -> x4 -> x2. DLSS-G y las variantes cerradas no se tocan.
- Grupo 2 del banco, f4 y el resto del orden aprobado.
- Al final de 1_B: lista desplegable "Motor de movimiento de NativeSR": Propio [predeterminado] | AeonSR | EDAA | FrameWarp, cada uno con una explicación corta de lo que soluciona al pasar el ratón. Antes dime cuáles se pueden conectar de verdad.
- Al cerrar 1_B recuérdame: esas opciones, los 65 GB de f2 y ReShade 6.9.1 (1_C).

REGLAS: las de CLAUDE.md. Avísame cuando necesites la pantalla y cuando quede libre. Usa Mem Reduct entre pruebas si falta RAM. No borres nada de harness-runs. Cada arreglo se cierra solo si una prueba provocó antes su fallo. Al cerrar cada parte: double-check, documentos sincronizados, commit y push con el mismo mensaje en los dos repos. Salidas de comandos cortas y recortes pequeños en las capturas, para gastar menos contexto.
```

**P4k** — escrito en `b1aaf39f` (Opus 5.6) a petición del usuario; continúa P4j, que sigue vigente en lo no hecho.

```text
Continúa E1.14f en la rama 1B_Add-on_x64_DX9-DX12_Vulkan (app y demo). Lee CLAUDE.md, la memoria, STAGE1_HANDOFF-NEXT_STEPS.md empezando por "Traspaso T4k", la sección "E1.14f" de ARCHITECTURE_PLAN.md y E1.14f-notes\PROMPT-P4j.txt, que sigue vigente entero salvo lo que ya está hecho. Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku), stage-harness y matta-prove-it-loop.

HECHO DE P4j: puntos 0, 1 y 2, cerrados y subidos (app cf7a1cf2, demo bca6b5d). Punto 3: rondas B1 y B2 verificadas aparte; B3, a medias y sin verificar.

TRABAJO, EN ESTE ORDEN
1. Termina la puntuación de B3 (comandos en E1.14f-notes\f3\b3\REPORT-B3.md, "Continue"; unos 30 minutos, sin pantalla). Después, un verificador Sonnet en frío para B3.
2. Punto 4 de P4j: Baldur's Gate 3 (bg3_dx11.exe) con la sonda de E1.14f-notes\f3\gamevec (README-USE.md). Avísame antes de abrirlo. Después, How to Fish.
3. Lo que falta del punto 3 de P4j: d) cámara desde constant buffers; h) paso a la GPU y coste; Rendimiento y Ultra rendimiento con los métodos de B2 y B3; una sola entrada interna para vectores, profundidad, jitter, máscara de HUD y confianza; y decidir con los números si se integra en el add-on.
4. Punto 5 de P4j (HUD y mira).
5. PARADA del punto 6 de P4j: capturas y números del demo y de los juegos, con lo que cumple y lo que no, y las preguntas pendientes de T4k. Espera mi visto bueno antes del punto 7.

REGLAS: las de CLAUDE.md y las de P4j.
```

### Ramas por etapa (regla del usuario, 2026-12-22)

Cada etapa trabaja en una rama con el **mismo nombre** en la app y en el demo.

| Etapa | Rama en los dos repos | Estado |
|---|---|---|
| 1 | `1_Add-on_nativo_x64` | 1_A cerrada el 2026-12-24; en el demo se creó desde `main` el 2026-12-22 |
| 1_B | `1B_Add-on_x64_DX9-DX12_Vulkan` | creada el 2026-12-24 desde el cierre de 1_A; se cierra con la ReShade 6.8.0 corregida |
| 1_C | `1C_ReShade_6.9.1` (nombre propuesto por Opus 5.6) | por crear desde 1_B, tras su último push |
| 2 | `2_Puente_IPC_x86-x64` | la crea la sesión de Fable |

El `main` del demo queda en `31f9cf0`. Al abrir una etapa se cambia el nombre de la rama en los README (I a III), `.gitmodules` y `CLAUDE.md`.

### Al añadir o cambiar una etapa o sub-etapa

Se hace en cuanto el usuario la menciona, como subtarea aparte y en paralelo a lo que esté en marcha; no se espera a cerrar la sub-etapa actual. Se escribe con estado **propuesta** y pasa a **pendiente** cuando el usuario la aprueba. Al final de cada Etapa se rectifican todas las sub-etapas (estado, orden, contenido) y se completa el traspaso. Si un worker está escribiendo en un documento, solo se hacen cambios pequeños en secciones que él no toca, y se avisa al integrar su trabajo.

Documentos que se actualizan:

1. Este plan: fila en la hoja de ruta (con estado), sección propia y línea en "Registro de cambios posteriores".
2. `MAPA`: sección "Previsto", y sección propia al ejecutarla.
3. `STAGE<n>_HANDOFF-*.md`: tabla de estado y próximos pasos.
4. `README.md` (tabla de estado) y `references\log-reading-modes.md` de la skill (posición y modo de lectura).
5. `CLAUDE.md`, solo si cambia el alcance o hay una excepción autorizada.
6. Contrato de la Etapa 2, solo si le afecta.
7. Memoria del proyecto.

Cada cambio dice **quién lo propuso** (usuario o modelo con versión) y **quién lo redactó**. Si un documento es histórico (inventarios, WIP), no se reescribe: se le pone al principio una nota con su estado y dónde está lo vigente.

### Al hacer un traspaso

1. Copiar aquí el prompt literal, añadir la fila de la sesión y actualizar el estado del traspaso (**generado**, y **listo** tras revisarlo). La sesión que lo recibe lo marca como **recibido** al empezar y **aplicado** al cerrar.
2. Poner en el traspaso el prompt recibido, el prompt para la siguiente sesión y un enlace a esta sección.
3. Conservar en el traspaso la tabla de casos por selector con sus corridas de referencia, las variables opcionales y las métricas.
4. Comparar las versiones anteriores de los documentos (git) y los mensajes del usuario con los documentos nuevos, para ver qué se perdió.

---

## Anexo: afirmaciones NO verificadas en esta revisión

- Causa exacta del cuelgue de V2 (solo hipótesis H1-H3).
- Que la matriz sin inicializar sea la única fuente de MV basura, y la frecuencia "~2 de 7".
- Solapamiento entre los 70 píxeles del límite y los 89 cambiantes.
- Que NGX arranque bajo RenderDoc y que el historial de píxel dé primitiva fiable con alpha-to-coverage.
- Qué módulo y símbolo NGX llama realmente el demo (punto de enganche de E1.8a).
- Que el núcleo pueda inicializarse sin sus hooks; efectos completos de `Init_Ext` y de `IFeature_Dx11::Init`.
- Efecto real de la liberación tardía de `hudState`.
- Equivalencia de la emulación D24 en otras GPU.
- De las ejecuciones `152640`, `152722` y `153205` solo se leyeron las líneas de resumen de `harness-stdout.log`, no los logs completos de `results\` (etiqueta [V-resumen] en 2.3).
- Los archivos fuente de GITC en el scratchpad solo se inspeccionaron por búsqueda; las notas de iMMERSE sí se leyeron.

---

## Registro de revisión (double-check 2026-12-21)

- M1: MV del frame 1 reformulados como defecto confirmado en el código + vínculo causal como hipótesis a confirmar por E1.3 (resumen ejecutivo 3, sección 4.1, E1.3).
- M2: "27 frente a 70" reformulado como métricas distintas; se añade el uso de "27" en `PROJECT_HANDOFF.md:80` y el solapamiento queda como punto abierto (resumen 4, sección 4.2).
- M3: E1.7, E1.8 y E1.11 divididas en E1.7a/b, E1.8a/b y E1.11a/b/c con objetivo, comprobación y tamaño; la fila de la Etapa 2 declara S2.0 (spike T0) como primera etapa y trocea el resto (sección 6 y 7.3).
- M4: E1.13 con comprobación por script/grep; E1.11b con comprobación multicondición (bilineal acotado, tamaño, éxito de FSR, control de entrada constante).
- M5: presupuesto de disco y condición previa del arreglo de staging antes de repeticiones de 30/20 ejecuciones (E1.1, E1.3, 4.3), sin borrar evidencia.
- M6: `distinct=2820` fijo sustituido por la línea base de empates de la capa 1 por término mutado (E1.4).
- M7: ruta de conexión unificada en K2, D5, E1.10, E1.11a y sección 8 (recomendada: llamadas en proceso a las entradas del propio módulo; alternativa: `FeatureProvider_Dx11::GetFeature`).
- m1: evidencia de iteración 4 etiquetada [V-resumen] (leyenda, 2.3, anexo).
- m2: línea 3 corregida (no se compiló ni se ejecutó el harness; solo herramientas de lectura).
- m3: hipótesis de cuelgue marcadas como sin ordenar (4.3).
- m4: D2 con aviso de evidencia, consentimiento y `results\` intocable.
- m5 y m6: aplicados en el documento de contrato de la Etapa 2 (no en este archivo).
- m7: casos en contra añadidos para D1 y D5 (sección 7.2).
- c1/c2: ejecutables de `bin` (10 en total, 9 de diagnóstico) y tamaños de staging/ejecución corregidos (sección 2.5, A6, 4.3).
- c3: `Min(64, ...)` en `V2:1267` y `V2:1291` (A4, E1.4).
- c4: lógica PASS del HUD en `TD.cpp:6296-6356`, `changedInHud > 0` en `:6339` (A13).
- c5: `log_ngx_param_readback` comprueba 13 claves + 1 de control (A9).
- c6: add-on exporta 971 símbolos, incluidos 53 `NVSDK_NGX_*` (2.1).
- c7: `JITTER_DELTA first:1, ok:71` de `152543` y `size_change:2` de `152640` (D4).
- c8: ruta `external\nvngx_dlss_sdk\nvsdk_ngx_defs.h` (2.5).
- c9: aplicado en el documento de contrato de la Etapa 2.

## Registro de cambios posteriores

- 2026-12-21: añadidas E1.14 y E1.15; ampliada E1.13; estado de la hoja de ruta. Las tablas de criterios de la sección 5 conservan los huecos tal como estaban al escribir el plan; el estado real de cada criterio está en `MAPA`.
- 2026-12-21 (segunda pasada): recuperados de las conversaciones de las sesiones 988636ed, 8303abea y ecac3fcf la lista de variantes, los avisos de frame generation, las columnas de las tablas y la idea de interoperar con Uplift/Launchpad. Fuente: mensajes del usuario leídos completos y las respuestas de Claude sobre planes; no se releyeron enteras las conversaciones.
- Al final de todo el proyecto (no antes): proponer enlaces para ahorrar disco en `harness-runs` y preguntar al usuario por los exes viejos.
- 2026-12-21 (tercera pasada; pedido por el usuario, redactado por Opus 5.6): columna de estado en la hoja de ruta, nota de vigencia en las secciones 1 y 5, y sección 9 (sesiones, prompts literales y reglas de sincronización).
- Autoría de las dos entradas de 2026-12-21 anteriores: E1.14 y E1.15 las propuso el usuario; el detalle técnico y la partición de E1.15 los redactó Opus 5.6.
- 2026-12-21 (cuarta pasada; idea del usuario, redactado por Opus 5.6): estado de cada traspaso en la hoja de ruta, en sus sub-etapas y en la sección 9.
- 2026-12-22 (idea del usuario, redactado por Opus 5.6): propuesta opcional en E1.14-prep, "autor de cada píxel" desde el add-on.
- 2026-12-22 (pedido por el usuario, hecho por Opus 5.6): D6 ampliado con una prueba única de RenderDoc y cerrado; evidencia en `MAPA`, "D6 ampliado con RenderDoc".
- 2026-12-22 (usuario): aprobada la herramienta "autor de cada píxel" para E1.14-prep, con sus entregables (script en `tools\`, nota en `CLAUDE.md` o memoria, sección en el README).
- 2026-12-22 (regla del usuario, redactada por Opus 5.6): los logs los recorre enteros un script (`read_all_logs.py --brief --baseline`) y a mano se lee lo que destaca; sustituye a la lectura manual íntegra y a la pregunta A/B por Etapa.
- 2026-12-22 (Opus 5.6): E1.13 cerrada; T3 y T3b aplicados, T4 listo, T5 en borrador. El double-check encontró un segundo caso del defecto de liberación de la feature (otro dispositivo); corregido y probado.
- 2026-12-22 (aprobado por el usuario): borrados `STAGE1_E1.11c_WIP.md`, `STAGE1_E1.13_C6-WIP.md` y `STAGE1_E1.13_C6-PROGRESS.md`, ya cerrados. Se recuperan con `git show b9750690:<archivo>`.
- 2026-12-22 (pedido por el usuario, redactado por Opus 5.6): la próxima sesión renueva la planificación de la Etapa 2 con Fable 5.2 como hilo principal, sin código. T5 y P5 quedan sustituidos por T6 y P6; los dos párrafos antiguos del prompt de la Etapa 2 están puestos al día en `STAGE2_HANDOFF-NEXT_STEPS.md`, sección 2. El orden E1.14 → E1.15 → Etapa 2 no cambia mientras el usuario no lo decida.
- 2026-12-22 (idea del usuario): carpeta `app-archive\` en el repo de la app para notas históricas; contiene `RECOVERABLE_WORK_NOTES.txt`. La carpeta `archive\` del demo conserva su nombre.
- 2026-12-22 (usuario; redactado por Opus 5.6): objetivo nuevo de la Etapa 2 (dos implementaciones, enfoque sin ReShade, formas A a E) y regla de una rama por etapa con el mismo nombre en los dos repos. P6b sustituye a P6.
- 2026-12-23 (pedido por el usuario, redactado por Opus 5.6): añadida E1.14e como **propuesta** (salida visible, panel y elección de upscaler/FG en el propio add-on). Falta que el usuario apruebe el alcance y la posición.
- 2026-12-23 (decidido por el usuario): E1.14e va después de E1.14d. Pausa a mitad de E1.14-prep: traspaso T4b.
- 2026-12-23 (pedido por el usuario, redactado por Opus 5.6): en E1.14a-d, probar todas las variantes de upscalers y FG e intentar arreglar las que fallen antes de darlas por imposibles.
- 2026-12-23 (Opus 5.6): E1.14b se divide en b1 (upscalers por DX12, en marcha) y b2 (frame generation). Perfil de NVIDIA solo para las pruebas, aprobado por el usuario.
- 2026-12-23 (Opus 5.6): E1.14a cerrada. Funcionan FSR 2.2.1, FSR 3.1.2 y DLSS 310.9.16. XeSS DX11 exige hardware Intel. Ray Reconstruction en DX11 se cae en la DLL de NVIDIA, también sin el add-on: queda bloqueada, con interruptor para volver a probarla. Ambas se prueban por DX12 en E1.14b. Los presets de DLSS se piden, pero no cambian la imagen; causa probable, sin comprobar: el perfil global del driver.
- 2026-12-23 (usuario; redactado por Opus 5.6): E1.14a empieza en una sesión nueva (T4d). Lista de Steam revisada para E1.15.
- 2026-12-23 (usuario; redactado por Opus 5.6): tabla "Dónde leer" en todos los traspasos; ejemplos DX9/DX10 de `marselas` y NVIDIA SDK 10.5 aprobados para descargar en `E1.15-downloads`.
- 2026-12-23 (Opus 5.6): descargas hechas y comprobadas. Un ejemplo DX9 y tres DX10 de `marselas` funcionan en x64; los exes de NVIDIA son x86. Detalle: `STAGE1_HANDOFF-NEXT_STEPS.md`, "Al volver".
- 2026-12-23 (usuario; redactado por Opus 5.6): **propuesta** de dividir la Etapa 1 en 1_A (mínimo entregable DX11 x64) y 1_B (extensión con ReShade). Sección 6, "División de la Etapa 1".
- 2026-12-23 (aprobado por el usuario; redactado por Opus 5.6): división 1_A / 1_B y orden nuevo. E1.14e se parte en e1 (sin FG, cierra 1_A) y e2 (FG, 1_B).
- 2026-12-23 (Opus 5.6): E1.14b1 cerrada. **Aprobado por el usuario el mismo día:** medir la calidad contra una referencia con supermuestreo, en un paso aparte y enseñando los resultados con los dos criterios, porque compararla con el DLSS del demo no es justo para otros algoritmos.
- 2026-12-23 (aprobado por el usuario; redactado por Opus 5.6): orden de cierre nuevo (revisar antes de congelar, una sola pasada de cierre, script que compara mapa y logs) y sesión nueva al cerrar 1_A.
- 2026-12-24 (pedido del usuario; diseño de Opus 5.6): si el juego pausa el escalado al abrir un menú o inventario, el add-on lo trata como normal: imagen original, línea INFO al pausar y al volver, y la pausa no cierra nada. Límite: una violación de acceso dentro de una librería del fabricante aún puede cerrar el juego, y una pantalla de carga también cuenta como pausa. Aplica también a los puentes de 1_B y de la Etapa 2.
- 2026-12-23 (propuesto por Opus 5.6, aprobado por el usuario con un cambio suyo): provocar el fallo de cada arreglo; revisor en frío que intenta romper el código antes de congelar, en cada sub-etapa con código; detectores de DirectX y Windows, cortos por sub-etapa y completos al cerrar 1_A y 1_B; `/code-review ultra` en esos dos cierres. Cambio del usuario: juegos reales solo a mitad y al final de cada etapa o parte. Sustituye a la prueba de Baldur's Gate 3 por sub-etapa.
- 2026-12-24 (pedido del usuario; redactado por Opus 5.6): **plan B hecho**, ReShade 6.8.0 corregido y en uso en el demo (`app-archive\Opcion B - correccion Reshade`; resultados: mapa, "ReShade 6.8.0 corregido"). **Plan A** = parte nueva 1_C, después de 1_B y antes de recompilar FSR 2.2: `STAGE1_PLAN_1C-RESHADE_6.9.1.md`. Sin ejecutar; hay que recordárselo al usuario.
- 2026-12-24 (decisión del usuario; redactado por Opus 5.6): la `dxgi.dll` corregida se sube al repo del demo y 1_B se cierra con ella y un último push. Después, rama propia para 1_C en los dos repos, con la ReShade oficial 6.9.1, pruebas, cierre y push en esa rama.
- 2026-12-24 (decisión del usuario; redactado por Opus 5.6): **1_A cerrada.** Se prescinde de `/code-review ultra` (rechazado dos veces por tamaño; el usuario confía en las pruebas propias), también en los cierres siguientes. Skill personal `matta-prove-it-loop` creada. Regla reafirmada: cada parte se trabaja solo en su rama, se termina al 100% y se sube a GitHub: 1_A, 1_B y 1_C.
- 2026-12-25 (propuesta del usuario; redactada por Opus 5.6): **E1.14f**, juegos DX11 x64 sin upscaler ni FG propios ("NativeFG"). Estado: propuesta; falta aprobar posición y alcance.
- 2026-12-25 (decisión del usuario; redactado por Opus 5.6): **E1.14f aprobada** dentro de 1_B, con motion vectors y jitter propios. Orden: E1.14e1b → f1 a f3 → e2 → f4 → c → d → f5 → E1.15. Las pruebas del usuario en juegos, con mando, pasan a la última sub-etapa; hasta entonces prueba Claude con el demo y, si hace falta, con Baldur's Gate 3 y How to Fish.
- 2026-12-25 (idea del usuario; redactada por Opus 5.6): selector "Upscaler Input" para E1.14f y prompt P4f (sección 9).
- 2026-12-25 (usuario; redactado por Opus 5.6): nombres de "Upscaler Input" aprobados; baja latencia (Reflex, XeLL, Anti-Lag 2) añadida a E1.14f; P4f actualizado.
- 2026-12-25 (usuario; redactado por Opus 5.6): P4f ampliado con E1.14e2 y f4, XeFG de x2 a x6 en NVIDIA e investigación de latencia.
- 2026-12-25 (propuesta del usuario; redactada por Opus 5.6): pruebas de E1.14f con los objetos móviles del demo, el regular y el aleatorio (sección "E1.14f").
- 2026-12-25 (decisión del usuario; redactada por Opus 5.6): banco de escenas del demo entre f1 y f2 (vigas, HUD con texto, partículas, fuego y luz, sombras y las escenas de Opus 5.6), sección "E1.14f".
- 2026-12-25 (usuario; redactado por Opus 5.6): luces y sombras del banco de escenas en modo fijo y dinámico; traspaso T4g y prompt P4g, con E1.14f1 congelada y sin cerrar.
- 2026-12-25 (Opus 5.6): E1.14f1 (NativeSR) cerrada en el demo; a la espera del visto bueno del usuario antes del banco de escenas.
- 2026-12-25 (usuario): visto bueno a f1 y luz verde para lo que haga falta. Se mantienen las paradas para enseñar resultados tras f3 y f4 y el alcance de E1.14e2 (interpretación de Opus 5.6).
- 2026-12-25 (propuesta del usuario; diseño de Opus 5.6): comparativa de latencia e imagen de NativeSR contra los upscalers propios de un juego pesado en Ultra, en Calidad y Ultra rendimiento (sección "E1.14f").
- 2026-12-25 (pedido del usuario): paneos de cámara verticales y diagonales además de los horizontales, en el banco de escenas y en todas las medidas de movimiento (sección "E1.14f").
- 2026-12-26 (pedido del usuario; redactado por Opus 5.6): pausa y traspaso T4h con el prompt P4h; banco de escenas (grupo 1) congelado, con la pasada de cierre sin fallos salvo la suite de mutaciones general, que quedó sin hacer.
- 2026-12-26 (Opus 5.6): banco de escenas del demo, grupo 1, cerrado.
- 2026-12-26 (pedido del usuario; investigado por Opus 5.6): DLL de la comunidad para llevar XeFG y FSR-FG por encima de x2; DLSS-G sin cambios (sección "E1.14f", "XeFG en NVIDIA").
- 2026-12-26 (Opus 5.6 + Sonnet 5.6): XeFG y FSR-FG a x4 en el demo con DLL de la comunidad, cerrado; DLSS-G sin cambios.
- 2026-12-26 (pedido del usuario; redactado por Opus 5.6): f3 reabierta (segundo intento, y con los vectores del juego), detector de cámara quieta, ronda de diagnóstico con las escenas nuevas, pruebas con y sin V-sync, opciones de HUD y mira (sin escalar en Rendimiento y Ultra rendimiento) y ANR FG como variante aparte; traspaso T4i y prompt P4i.
- 2026-12-26 (decisiones del usuario; redactado por Opus 5.6): traspaso T4j y prompt P4j (sustituyen a T4i / P4i): detección, definición y método para HUD y mira; AeonSR, EDAA y FrameWarp como motores elegibles al final de 1_B; tope de 240 FPS del demo solo se quita al medir velocidad o latencia; los volcados de f2 se conservan.
- 2026-12-26 (decisiones y propuestas del usuario; redactado por Opus 5.6): T4j recibido; niveles de calidad de NativeSR (propuesta), persistencia en disco de lo aprendido sobre HUD y mira, Reflex 2 a la espera de código oficial y licencia MIT de xBR confirmada (sección "E1.14f").
- 2026-12-26 (Opus 5.6 + Sonnet 5.6): ronda de diagnóstico con el banco de escenas y comparativa del demo, cerradas; investigación de código para f3 en `..\E1.14f-notes\f3\research\REPORT.md`.
- 2026-12-26 (sugerencia del usuario: mirar cómo lo resuelven otros; idea de Opus 5.6; en prueba en la ronda B1): **f3, mejora i)**, copiar la imagen antes del primer dibujo transparente, antes del HUD y al final, y sacar de sus diferencias la máscara de partículas, fuego y cristal y la capa de HUD (método de FSR y de TSR de Unreal). Detalle: `..\E1.14f-notes\f3\research\REPORT.md`, sección 8.
- 2026-12-26 (decisión del usuario; redactada por Opus 5.6; sin ejecutar): **FG por encima de x2 también en juegos reales**, igual que en el demo: x2 → x4 → x2 en caliente, con las DLL de comunidad de XeFG y FSR-FG, cuando toquen las pruebas de FG con juegos. Siguen las reglas de juegos: sin conexión, sin anti-cheat, copia previa y restaurar al terminar.
- 2026-12-26 (pedido del usuario: ideas para los límites previstos de E1.14f, crearlas e investigarlas; Opus 5.6): dos prototipos fuera del add-on. **Bordes:** elegir entre los vectores vecinos el que cuadra en los dos fotogramas reales sube la escena de 22,19 a 23,17 dB y baja los píxeles malos de los bordes del 30,0 al 17,4 % (6 movimientos reservados). **Profundidad:** selector automático sin fallos, pero se abstiene demasiado fuera de los datos de ajuste (22 de 36). **Latencia:** ideas sin programar; van con la latencia de NativeSR y f4. Propuesta para f4, sin integrar. Detalle: `..\E1.14f-notes\f3\limits\REPORT.md`.
- 2026-12-26 (Opus 5.6 + Sonnet 5.6): **f3, ronda B1**, fuera del add-on, confirmada por un verificador independiente. DLSS (preset M) con detector de cámara quieta, máscara y HUD aparte: +1,25 dB en movimiento y +1,83 con cámara quieta frente a NativeSR + EASU (media de 8 movimientos; en el paneo horizontal, solo +0,38). Sin imágenes extra del juego: +1,05 / +1,72, pero falla en fuego y partículas. Ninguno cumple la condición de parpadeo con cámara quieta (1,84 contra 0,92); causas halladas: vectores que no son cero y píxeles pegados con jitter. **Ronda B2** en marcha para arreglarlo. Informes: `..\E1.14f-notes\f3\b1\REPORT-B1.md`, `..\E1.14f-notes\f3\BRIEF-B2.md`.
- 2026-12-26 (Opus 5.6 + Sonnet 5.6): **f3, ronda B2**, verificada aparte con fotogramas nuevos. Versión para cualquier juego (sin imágenes extra; DLSS preset M): +1,39 dB en movimiento y +1,88 con cámara quieta frente a NativeSR + EASU, mejora en los 9 movimientos y cumple 3 de las 4 condiciones; falla el parpadeo con cámara quieta (1,36 contra 0,88; con los vectores del juego, 1,13) y deja una sombra tenue de unos 8 fotogramas en el HUD que cambia. Un arreglo del parpadeo no llegaba a actuar: **ronda B3**. En paralelo, sonda para juegos reales (`f3\gamevec\BRIEF-V1.md`), primero en el demo. Informe: `..\E1.14f-notes\f3\b2\REPORT-B2.md`.
- 2026-12-26 (pausa pedida por el usuario; Opus 5.6 + Sonnet 5.6): traspaso **T4k** y prompt **P4k**. **Corrección de B2:** en una tercera posición de cámara (ronda B3, a medias y sin verificar) la versión para cualquier juego da +0,81 / +2,05 dB y falla también d (fuego -2,2); con la imagen real sin HUD, +1,25 / +2,21 y cumple a, b y d. El parpadeo con cámara quieta viene sobre todo del propio DLSS. Sonda para juegos probada solo en el demo; ningún juego abierto. Detalle: `STAGE1_HANDOFF-NEXT_STEPS.md`, T4k.
- 2026-12-29 (pedidos del usuario; redactado por Opus 5.6): traspaso **T4l** y prompt **P4l**; propuesta de almacenamiento (`STAGE1_STORAGE_PROPOSAL-HARNESS_RUNS.md`, sin aprobar); propuesta de efectos futuros del demo, para el cierre de la Etapa 1.
- 2026-12-29 (sesión `46298c1f`, P4l recibido; decisiones del usuario, redactadas por Opus 5.6): almacenamiento, **fases 1, 2 y 3 aprobadas** sin borrar nada; **un solo demo con `-diag`, `-diag-group` y `-diag-seq`, aprobado para el cierre de 1_B** (recordárselo); se conservan todas las corridas hasta el final de la etapa; las instrucciones de instalación de NativeSR **no** van en ningún README por ahora; los efectos futuros del demo le gustan y se recuerdan al cerrar la Etapa 1. **Juegos reales con la sonda:** Baldur's Gate 3 (DLSS y TAA) y How to Fish, terminados y restaurados. HUD: capa propia en el primero, imagen justo antes del HUD en el segundo. Cámara desde constant buffers contra los vectores del propio juego: 0,008-0,020 y 0,004-0,005 píxeles de error medio, donde responde. Detalle: `..\E1.14f-notes\f3\gamevec\REPORT-V2.md`. **Ronda B4 y HUD, terminados y verificados aparte (solo demo):** en Rendimiento, +0,78 / +2,03 dB frente a NativeSR + EASU; Ultra rendimiento no merece la pena (+0,19 / -0,08); ningún método cumple las cuatro condiciones; 24-29 ms por fotograma. Propuesta de Opus 5.6: no integrar todavía. How to Fish ignora la resolución baja, así que NativeSR no llega a escalar (`f3\nsr-htf\REPORT.md`). Parada del punto 6 a la espera del usuario.
- 2026-12-29 (respuestas del usuario a la parada del punto 6, sesión `46298c1f`; redactado por Opus 5.6): **no se integra todavía**; ronda **B5** con los intentos que hagan falta (velocidad, caída a EASU sin parpadeo, paneles, cortes falsos, fuego y zonas quietas, `lf=24`). Más detalle con algo de parpadeo: opción, no predeterminada. Ultra rendimiento: EASU por defecto, con comparativas. HUD: Automático propuesto, aprobado, con desplegable y recomendación por modo; filtros apagados pero elegibles. **Mira dinámica** (idea del usuario). NativeSR dirá al juego que la pantalla es más pequeña; meta a la larga, que el usuario elija la resolución máxima (f5). Cubrir ventana, sin bordes y exclusiva, con aviso en el panel si hace falta. Tener en cuenta tipos de cámara y motores. Base de la 1.0.0: demo, Baldur's Gate 3 DX11 y How to Fish; Vulkan y DX12, después. **Tema Aero Frutiger** inspirado en ILION: propuesta, para E1.14e2. Autorizado instalar Python y herramientas de evaluación. Quiere el repositorio privado al acabar la Etapa 1: recordárselo. Prompt: **P4m** (`..\E1.14f-notes\PROMPT-P4m.md`).
- 2026-12-30 (decisiones del usuario, sesión `46298c1f`; redactado por Opus 5.6): **harness-runs:** crear y modificar, permitido a criterio de Claude; borrar, solo si el usuario lo ordena o lo autoriza (el hook ahora pregunta). Mira: Automático | Seguimiento por imagen limpia | Píxel testigo. HUD: nuestra mejora, encendida por defecto; filtros de definición, apagados y elegibles. Cubrir juegos con y sin upscaler, FG y TAA; jitter propio pendiente. Propuesta **E1.16**. Orden vigente reescrito en la sección 6. Antes de B5 se espera una investigación de Fable, que el usuario ejecuta fuera de Claude Code. Prompts literales: `..\E1.14f-notes\PROMPT-FABLE-INVESTIGACION-v2.md` y **P4n**, `..\E1.14f-notes\PROMPT-P4n.md`.
- 2026-12-30 (sesión `6e6d2a1f`, P4p recibido; redactado por Opus 5.6): cámara del juego, selector de tres opciones excluyentes: **Prudente [predeterminado]** (`rawv=0.05`) | Preciso (`rawv=0.2`) | Solo la imagen, sin cámara del juego; decidido por el usuario el 2026-12-30 (Prudente como base, a propuesta de Opus 5.6; las otras dos como opciones, a propuesta del usuario). El selector va al panel en E1.14e2. Cifras del worker, aún sin verificar: con Prudente, ninguna pareja peor que solo el flujo en lo probado; How to Fish pasa de 0,005 a 0,163 píxeles de mediana. El usuario pidió además, por esta vez, un commit intermedio en la app y en el demo antes de seguir, con la sub-etapa sin cerrar.
- 2026-12-30 (sesión `2b1fe5c7`, P4o recibido; redactado por Opus 5.6): **ronda B5 empezada** (`..\E1.14f-notes\f3\b5\BRIEF-B5.md`: velocidad, comportamiento y cámara). El usuario pide tener en cuenta en los planes la investigación técnica de Claude Duet (Opus 5.6): original en `G:\Otros ordenadores\Mi PC\Migracion PCSX2 - Archivos de Documentos - y Juegos - Otros - Backup\Documentos de proyecto Optiscaler wrapper reshade\Para Claude y-o la IA - Handover\investigacion-tecnica-reescalado.md`; copia idéntica (SHA256 `53024877e962...f5b915`) en `..\E1.14f-notes\f3\b5\investigacion-duet.md`. Es una propuesta: lo que se use se comprueba. Aprobado por el usuario: script de afirmaciones (una prueba por línea que un log no puede comprobar) al cierre de 1_B; repositorio privado al final de la Etapa 1. Carpeta `.claude` del demo: el usuario pidió copiarla a `app-archive`; no existe en el demo, no hay nada que copiar. PCGamingWiki (E1.16): vía propuesta, cuenta propia con contraseña de bot, después de mirar el motor y los archivos locales. **Corrección de Opus 5.6 a la tabla de P4o:** `refine` (5,1 ms) es un ajuste global de cámara, no una corrección por píxel, así que las baldosas 8x8 no se aplican ahí; los vectores 0 y la media de 18 fotogramas en píxeles quietos ya estaban en NEs.
