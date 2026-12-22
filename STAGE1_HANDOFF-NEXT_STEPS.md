# Etapa 1 - Traspaso T4: E1.14 y E1.15 (2026-12-22, sesión ef7e7b56)

Escrito por Opus 5.6. Lee primero `CLAUDE.md`, la memoria (`MEMORY.md`), este archivo y `ARCHITECTURE_PLAN.md`, secciones 6 (E1.14 y E1.15) y 9.
Evidencia y límites de lo cerrado: `STAGE1_RESOURCE_MAP-NATIVE_ADD-ON_X64.md`, sección "E1.13 - Cierre". El traspaso anterior está en git:
`git log -- STAGE1_HANDOFF-NEXT_STEPS.md`.

## Estado

E1.1 a E1.13 cerradas, con commit y push en los dos repos. Los ids de corrida sin fecha son `run-20261222-*`.
Binarios finales: `OptiScaler.addon64` SHA256 `53e10f5343f6ac24...`, demo `0a7525b1ba029727...`.

| Sub-etapa | Estado |
|---|---|
| E1.14-prep, a, b, c, d (todos los upscalers y FG) | siguiente |
| E1.15 (puentes x64 DX9/DX10/DX11/DX12/Vulkan; última de la Etapa 1) | después de E1.14d |
| Etapa 2 (x86) | la planificación se renueva antes, en una sesión con Fable (`STAGE2_HANDOFF-NEXT_STEPS.md`, T6); el código no empieza antes de cerrar E1.15, salvo que el usuario decida otra cosa en esa sesión; ahí se decide también qué pasa con E1.14 y E1.15 |

## Orden de E1.14-prep

1. Pedir permiso al usuario para tocar `.claude\hooks\pre-guard.ps1`. Falsos positivos vistos: nombrar el archivo de hashes de `archive\`, y un `del` de Python o una función llamada `rd` en un comando que mencione `harness-runs`. Sin permiso: usar un archivo de hashes nuevo.
2. Copiar V3 (entrada, `harness\` y `cases.psd1`) a `DEMO\archive\` con su SHA256.
3. Lectura de logs grandes en flujo dentro del harness; comprobar con `-ReplayDir` que da los mismos resultados, con tiempo y RAM antes y después. `read_all_logs.py` ya lee en flujo y sirve de base.
4. Herramienta "autor de cada píxel" (aprobada por el usuario el 2026-12-22): con DLSS real y sin RenderDoc.
   - **5 corridas, 576 000 píxeles:** 320x180 directa e inversa, 640x360 directa e inversa, y 1 control negativo. Antes, comprobar que el demo puede renderizar a 640x360 con DLSS (ventana 1280x720).
   - **Entregables:** script en `DEMO\tools\`; nota en `CLAUDE.md` o en la memoria; sección "Own test tool to check ..." en el README de la app junto a los HOW TO (cómo se usa, qué hace, en qué se parece a RenderDoc, otras consideraciones).
5. Confirmar un juego x64 para DX9 y DX10 (hace falta en E1.15).

Después: E1.14a (backends nativos DX11), b (puente a DX12), c (puente a Vulkan), d (cambio en caliente). Alcance, variantes esperadas, tablas y reglas de descarga: plan, sección 6.

## Casos por selector (no están en la suite por defecto de 18)

`Invoke-StageRegression.ps1` no los lanza; van uno a uno.

| Caso | Selector / control negativo | Referencia (binario final) / control |
|---|---|---|
| `ngx-observe` | `-AddonNgxObserveOnly` / `-AddonNgxObserveOff` | `022112` / `022340` |
| `hud-observe` | `-AddonHudObserveOnly` / `-AddonHudNoTag` | `022132` / `022400` |
| `core-init` | `-AddonCoreInitOnly` / `-AddonCoreInitOff` | `022152` / `022419` |
| `upscale-create` | `-AddonUpscaleCreateOnly` / `-AddonUpscaleCreateOff`, `-AddonUpscaleCreateLeak` (los tres con `-SecondsPerCase 120`) | `022919` / `023331`, `023125` |
| `upscale-eval` | `-AddonUpscaleEvalOnly` / `-AddonUpscaleEvalOff` | `022212` / `022439` |
| ciclo de vida (3 casos) | `-AddonLifecycleOnly` / con `-AddonHudNoTag`, `-AddonHudNoTagAfterResize` o `-AddonNgxObserveOff` | `020920`, `021653` / `021836`, `021942`, `022244` |
| `all-target-bindings` con centinelas | `-GBufferOnly -AddonUpscaleActive -AddonUpscaleStateSentinel` / además `-AddonUpscaleStateNoRestore` | `022542` / `022736` |
| suite activa | suite completa con `-AddonUpscaleActive` | `024206` |
| suite normal | sin selector | `023551` |

## Datos útiles

- Variables opcionales del add-on (apagadas por defecto; las pone `Harness.Case.Env.ps1`): `OPTISCALER_ADDON_CORE_INIT`, `OPTISCALER_ADDON_HUD_OBSERVE`, `OPTISCALER_ADDON_NGX_OBSERVE`, `OPTISCALER_ADDON_NGX_READBACK`, `OPTISCALER_ADDON_UPSCALE_CREATE`, `OPTISCALER_ADDON_UPSCALE_CREATE_MODE`, `OPTISCALER_ADDON_UPSCALE_EVAL`, `OPTISCALER_ADDON_UPSCALE_EVAL_INJECT`, `OPTISCALER_ADDON_UPSCALE_STATE_NO_RESTORE`, `OPTISCALER_ADDON_UPSCALE_STATE_SENTINEL`. Desde E1.13 también `OPTISCALER_ADDON_HUD_EXTRA_FRAMES` y, en el demo, `OPTISCALER_DEMO_HUD_EXTRA_FRAMES`, `OPTISCALER_DEMO_HUD_NO_TAG=2` y `OPTISCALER_DEMO_SECOND_DEVICE_TEST`.
- Métricas por sub-etapa: `harness-runs\metrics-E1.*.txt`. `Compare-RunMetrics -Golden`: el golden no se refrescó.
- Mutaciones: 214 en `references\mutations.json`; pasada completa con `-Throttle 2`.
- Causa del cuelgue histórico de V2 con `$input`: `git show 571e90c4:STAGE1_HANDOFF-NEXT_STEPS.md`.

## Avisos

- Un solo harness a la vez y RAM libre medida antes de cada suite (16 GB en total): `shader-bindings` escribe unos 733 MB de logs. No solapar suites con mutaciones.
- `-AddonUpscaleStateNoRestore` sin `-AddonUpscaleStateSentinel` pasa sin comprobar nada (`014104`).
- Con dos switches dentro de `-HarnessArgs`, usar la forma `-Command`, o pasarlos entre comillas en un solo argumento.
- En Git Bash, `sed -i` convierte CRLF en LF: editar los archivos CRLF con Python en modo binario.
- Si el C++ o el harness cambian, las corridas de cierre anteriores dejan de servir como evidencia.
- `harness-runs` no se borra. Al final del proyecto: proponer enlaces y preguntar por los exes viejos.

## Pendientes sin investigar

- 4 empates `distinct_primitive=1` a 640x360 (`run-20261222-003648`).
- Aviso `IDXGIAdapter0 ... inconsistent (2)` de ReShade al cerrar, en todas las corridas.
- Un handle abierto por otro hilo mientras corre el censo daría un falso FAIL.
- Límites de C6: ver el mapa, "C6 cerrado".

## Traspasos (detalle y prompts literales: `ARCHITECTURE_PLAN.md`, sección 9)

T3b, recibido por esta sesión: aplicado. T4, este archivo: listo. T5: sustituido por T6 (`STAGE2_HANDOFF-NEXT_STEPS.md`, planificación con Fable): listo.
**Ramas:** desde el 2026-12-22 el demo también trabaja en `1_Add-on_nativo_x64`, no en `main`.
**Aviso sobre P4:** su última frase habla del borrador T5, que ya no existe. En su lugar: al cerrar E1.15, revisar con lo medido el plan de la Etapa 2 que haya dejado la sesión de Fable (T7).

Prompt para la sesión siguiente (P4):

```text
Sesión "Etapa 1 (E1.14 y E1.15)". Lee CLAUDE.md, tu memoria, STAGE1_HANDOFF-NEXT_STEPS.md y las secciones 6 (E1.14 y E1.15) y 9 de ARCHITECTURE_PLAN.md. Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku) y la skill del proyecto .claude\skills\stage-harness. Los logs los lee el script read_all_logs.py con referencia, y a mano lo que destaque. Empieza por E1.14-prep en el orden del traspaso (pídeme permiso para el arreglo de pre-guard.ps1; incluye la herramienta "autor de cada píxel" con sus 5 corridas) y sigue con E1.14a, b, c, d y E1.15. Cada sub-etapa: double-check, mapa, chequeo de shells colgados y commit/push con el comando III, mostrándome el comando. Descargas solo de fuentes oficiales y fuera del repo. Al cerrar E1.15: revisa el borrador STAGE2_HANDOFF-NEXT_STEPS.md, pásalo a listo y exporta la conversación a la carpeta de Handover.
```
