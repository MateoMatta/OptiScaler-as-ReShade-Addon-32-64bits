# Etapa 1 — Traspaso a la sesión "Etapa 1 (continuación)" (2026-12-21)

Lee primero: `CLAUDE.md`, la memoria (MEMORY.md, carga automática), este archivo, `ARCHITECTURE_PLAN.md` (secciones E1.8a–E1.13 y §7.2 decisiones D1–D11) y `STAGE1_RESOURCE_MAP-NATIVE_ADD-ON_X64.md` (evidencia por sub-etapa). Herramientas: skill del proyecto `.claude\skills\stage-harness\` (SKILL.md).

## Estado

| Sub-etapa | Estado | Commit (demo / app) |
|---|---|---|
| E1.1–E1.6 | ✅✅ cerradas (ver mapa) | anteriores |
| E1.4 | ✅✅ + cierre de controles de replay (ver más abajo) | este commit |
| E1.7a + E1.7a-fix | ✅✅ captura RenderDoc TAA con sesgo LOD de DLSS = G-buffer DLSS 282/282 | `d13b5ee` / `92e8c9db` |
| E1.12 | ✅✅ refactor: harness V3 (entrada + 20 partes en `DEMO\harness\`), V2 y TD pre-E1.12 archivados; TD dividido parcialmente | `d13b5ee` / `92e8c9db` |
| E1.7b | ✅✅ oráculo RenderDoc 300/300 (draw y primitiva, solo muestra) | `6a93087` / `8df5a204` |
| Herramientas de eficiencia | ✅✅ esquema de eventos, golden metrics, suite de mutaciones, bisect, casos en `cases.psd1`, `-AutoSkipBuild`, `-FailFast` | `cfd9739` / `e77b7bab` |
| **E1.8a** | ⚙️ **a medias (pausada por el usuario)** — ver abajo | WIP incluido en el commit de cierre de E1.4 |
| E1.8b, E1.9, E1.10, E1.11a/b/c, E1.13 | pendientes | — |

Modo de lectura de logs de la Etapa 1: (A) muestreado; lectura completa en E1.1, E1.7b (hecha como lectura mecánica completa + manual parcial) y **E1.13**.

## E1.8a — lo que quedó hecho (sin double-check todavía)

- Archivos nuevos/cambiados: `OptiScaler\AddonNgxObserver.{h,cpp}` (194 líneas), `OptiScaler\dllmain.cpp` (+9), `OptiScaler\OptiScaler.vcxproj` (+2), `.claude\skills\stage-harness\scripts\Invoke-MutationSuite.ps1` (línea `traceGlob`), y en el demo: V3 (+5), `Harness.Assert.NgxHud.ps1` (+40), `Harness.Case.Env.ps1`, `Harness.Cases.ps1`, `Harness.Prelude.ps1`, `cases.psd1` (caso `ngx-observe`).
- Run `run-20261221-090617` (caso `ngx-observe`, `HARNESS_SUMMARY`-fase `passed=1`): `addon_ngx_hook status=installed module=_nvngx.dll symbol=NVSDK_NGX_D3D11_EvaluateFeature`, `addon_ngx_observe_summary evaluates=2599 missing=0 hook_installed=1`, eventos `addon_ngx_evaluate frame=N color=0x.. output=0x.. depth=0x.. mv=0x.. status=ok`.
  - `Get-RunSummary` → `NEEDS_FULL_READ unknown_events` porque los 4 eventos nuevos (`addon_ngx_evaluate/_hook/_observe/_observe_summary`) aún no están en `events-schema.json` / `known-events.txt` → ejecutar `Update-EventsSchema.ps1` + `Update-KnownEvents.ps1`.
- Run `run-20261221-090643`: interrumpido por la pausa (sin casos; `BUILD_SKIPPED_BY_HASH` en ambos builds). No es evidencia.
- Falta: verificar igualdad de punteros evento a evento con `ngx_dx11_eval_contract` del demo (y conteo), control con la variable `OPTISCALER_ADDON_NGX_OBSERVE` sin poner (0 eventos → el caso falla), mutación de un puntero en `mutations.json`, build del proxy (`/p:OptiScalerFrontend=Proxy`) intacto, regresión final, mapa, double-check, commit+push.

## Comparativa de eficiencia (pendiente de cerrar)

- Línea base E1.7b (sin herramientas nuevas): `harness-runs\metrics-E1.7b.txt` — ~27 min, 335.074 tokens de subagentes, 91 llamadas, 2 agentes, 13 runs, 0 builds, ~4,4 GB, 0 FAIL.
- E1.8a (con herramientas nuevas): `harness-runs\metrics-E1.8a.txt` — empezó 09:00, pausada; **la medición quedó interrumpida** (anotarlo en la comparativa). Contexto del hilo principal en la sesión vieja: 214,3k y luego 229,1k (incluye ~96k de una captura de pantalla).
- Al cerrar E1.8a: enviar una notificación de Windows (windows-mcp `Notification`, título "Claude Code - escribe /context") para que el usuario escriba `/context`; luego dar la comparativa normalizada (por run, por comprobación, por llamada) indicando qué mejoró y qué empeoró.

## Cierre de E1.4 (esta sesión)

- Los procesos colgados del worker de E1.4 (replay `limitrow` con V2 colgado >6 h y un bucle de espera infinito) se detuvieron por PID.
- Causa del cuelgue: el V2 archivado usa la variable automática `$input` (líneas ~1261/1263/1271); con `powershell -File` y stdin abierto, el proceso espera EOF de stdin al terminar. V3 no la usa en el script principal (solo `Harness.Assert.Resize.ps1:223-233`).
- `Invoke-ReplayMutation` / `Invoke-MutationSuite` ahora tienen timeout por replay (HUNG = FAIL). Suite: `killed=18/18 controls_pass=2/2 hung=0`.
- Regla permanente (memoria + `worker-common.md`): todo hijo PowerShell `-NonInteractive -InputFormat None` con stdin vacío y timeout; nunca bucles de espera.

## Reglas operativas vigentes (resumen; detalle en memoria/CLAUDE.md)

- Workers Sonnet, verificadores Sonnet, nunca Haiku; double-check por sub-etapa.
- Al cerrar cada sub-etapa: comando "HOW TO III" del README con el mismo mensaje en demo y app; mostrar el comando completo al usuario. Si algo falla: bisect (`Invoke-BisectSearch.ps1`), hasta 5 intentos, y preguntar antes de revertir.
- Pausa al ~95 % de uso con el bloque verde. Ralph loop inactivo (decisión del usuario).
- Una sesión por Etapa; traspaso en archivo al final (no `/compact`); traspaso intermedio si el contexto pasa ~75 %.
- No borrar logs; no tocar `DEMO\archive\`; no revertir `external\FidelityFX-SDK-v2`.
- Etapa 2 no empieza hasta que la Etapa 1 esté al 100 % ✅✅. Al empezar la Etapa 2: preguntar el modo de lectura (A/B) y recordar la nota de recursos HUD (Launchpad/Uplift).
- Al final del proyecto: proponer enlaces para ahorrar espacio y preguntar "¿Quieres borrar los exes viejos?".

## Próximos pasos (en orden)

1. E1.8a: revisar `git diff` del WIP y el run 090617; completar lo que falta (lista arriba); double-check; commit+push; notificación `/context`; comparativa E1.7b vs E1.8a.
2. E1.8b → E1.9 → E1.10 → E1.11a/b/c → E1.13 (lectura completa), cada una con worker Sonnet, double-check, mapa y commit+push.
3. Al cerrar la Etapa 1: `STAGE2_HANDOFF-…` y conversación exportada a la carpeta de Handover.
