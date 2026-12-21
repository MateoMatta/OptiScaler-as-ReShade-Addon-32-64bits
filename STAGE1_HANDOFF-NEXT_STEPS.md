# Etapa 1 - Traspaso intermedio a la sesion "Etapa 1 (continuacion 2)" (2026-12-21, sesion 8303abea)

Lee primero: `CLAUDE.md`, la memoria (MEMORY.md; ojo: ahora esta copiada tambien bajo la clave de proyecto de la carpeta
`-32-64bits`, la original sigue bajo la carpeta padre), este archivo, `ARCHITECTURE_PLAN.md` (E1.11b, E1.11c, E1.13 y 7.2),
`STAGE1_RESOURCE_MAP-NATIVE_ADD-ON_X64.md` (secciones E1.8a-E1.11a) y `STAGE1_E1.10_CORE_INIT_INVENTORY.md`.
Herramientas: skill del proyecto `.claude\skills\stage-harness\` (SKILL.md). Motivo del traspaso: contexto del hilo principal
227k/400k (57 %) tras E1.10; E1.11b es la sub-etapa mas pesada y habria pasado el umbral del ~75 %.

## Estado

| Sub-etapa | Estado | Commit (demo / app) |
|---|---|---|
| E1.1-E1.7b, E1.12, herramientas | ✅✅ (ver mapa y traspaso anterior) | hasta `eacbca5` / `8a8dc398` |
| E1.8a observador NGX (punteros) | ✅✅ | `53da5d0` / `c90cad3b` |
| E1.8b valores NGX + lectura declarada depth/MV | ✅✅ | `a89e2fc` / `153b412f` |
| E1.9 HUD-less y mascara (SetPrivateData, D6) | ✅✅ | `53c7094` / `5c465bdb` |
| E1.10 init minima del nucleo (hooks_installed=0 medido) | ✅✅ | `688b7db` / `9a3a9e08` |
| E1.11a crear/liberar FSR 2.2 DX11 x100 (ruta D5 recomendada) | ✅✅ | este commit |
| E1.11b, E1.11c, E1.13 | pendientes | - |

Modo de lectura de la Etapa 1: (A) muestreado. Lectura manual completa obligatoria en **E1.13** (ultima sub-etapa).
Cada sub-etapa de esta sesion: worker Sonnet -> 2 verificadores Sonnet en frio (mecanico + codigo/logica) -> correcciones en
el hilo principal -> comando III. Ninguna tuvo FAIL material; todas tuvieron correcciones de redaccion o limites nuevos en el mapa.

## Casos nuevos (todos solo por selector; NO estan en la suite por defecto de 18 ni en Invoke-StageRegression)

| Caso | Selector / negativo | Run positivo (baseline de mutaciones) |
|---|---|---|
| `ngx-observe` | `-AddonNgxObserveOnly` / `-AddonNgxObserveOff` | `run-20261221-113042` (`ngxobs`) |
| `hud-observe` | `-AddonHudObserveOnly` / `-AddonHudNoTag` | `run-20261221-115141` (`hudobs`) |
| `core-init` | `-AddonCoreInitOnly` / `-AddonCoreInitOff` | `run-20261221-121420` (`coreinit`) |
| `upscale-create` | `-AddonUpscaleCreateOnly` / `-AddonUpscaleCreateOff`, requiere `-SecondsPerCase 120` | `run-20261221-125321` (`upscale`) |

Variables opt-in (off por defecto): `OPTISCALER_ADDON_NGX_OBSERVE`, `OPTISCALER_ADDON_NGX_READBACK`, `OPTISCALER_ADDON_HUD_OBSERVE`,
`OPTISCALER_DEMO_HUD_NO_TAG`, `OPTISCALER_ADDON_CORE_INIT`, `OPTISCALER_ADDON_UPSCALE_CREATE`.
Suite de mutaciones actual: `MUTATION_SUITE killed=72/72 controls_pass=6/6 hung=0`. Esquema: 247 eventos.

## Pendientes y avisos para E1.11b / E1.11c / E1.13

1. **E1.11b** (evaluar a textura propia, 5 condiciones del plan): reusar `AddonUpscaler` (ruta `ngx_in_process`) + recursos de
   E1.8b (observador NGX: color/depth/MV/jitter/escala). Ojo: hoy `upscale-create` NO activa el observador NGX a la vez (para no
   anadir el Detours); E1.11b tendra que combinarlos -> probar coexistencia core init + observador (limite 4 de E1.10).
   Endurecer la V3 de `upscale-create` a `reason=zero_output_size` (limite 8 de E1.11a). Umbrales de calidad calibrados con un run
   y fijados en V3 antes de usarlos.
2. **E1.11c**: guardar/restaurar estado del contexto D3D11 (hoy no se hace; `CreateFeature`/FSR2 pueden tocar estado). Aprovechar
   para endurecer `AddonHudResources::OnPresent` (uso tras liberar posible: lectura fuera del lock, limite 8 de E1.9).
3. **E1.13**: la ejecucion de cierre debe ser suite por defecto (18) **+ los 4 casos por selector** (ngx-observe, hud-observe,
   core-init, upscale-create y los de E1.11b/c) para cumplir "passed = 17+N". Lectura manual completa. `MAPA` con ids de cada
   criterio D1-D8, C1-C6, K1-K6. Arreglar la herramienta: `first_failure` de `Invoke-MutationSuite`/`Invoke-ReplayMutation` sale
   truncado (los verificadores tuvieron que relanzar V3 `-ReplayDir` para leer el fallo completo).
4. Lanzar el negativo con dos switches por `-HarnessArgs '-X -XOff'` en forma `-Command` (con `-File` se pierde el 2.o token).
5. `late-addon-resource` muestra "2/2" shutdowns en la tabla de regresion pero su log tiene 1 linea (no investigado; 26 archivos =
   26 lineas limpias en la regresion de E1.11a).
6. Disco: `harness-runs` suma 154,4 GB (la cifra de 86,3 GB de las 09:00 parece medida de otra forma; no investigado; no borrar).

## Metricas y comparativa de eficiencia

- `harness-runs\metrics-E1.7b.txt` (linea base sin herramientas), `metrics-E1.8a.txt` ... `metrics-E1.11a.txt`.
- Comparativa E1.7b vs E1.8a entregada al usuario: worker -53 % tokens y -48 % tiempo; verificacion +85 % (2 verificadores);
  tokens/run -4 %; llamadas/run -10 %; disco/run +47 % (suite completa en la regresion). Medicion de E1.8a parcial (pausa).
- Contexto del hilo principal: 178,2k (45 %) tras E1.8b; 227k (57 %) tras E1.10.
- Incidencias de procesos: los workers dejaban temporizadores `sleep 580..1700` y un bash inactivo (worker de E1.9 "vivo" ~86 min).
  Se detuvieron por PID; regla nueva en `references\briefs\worker-common.md`. Revisar procesos al cerrar cada worker.
- Limite de 5 h alcanzado una vez (13:5x); los verificadores se reanudaron con SendMessage sin perder trabajo.

## Reglas operativas vigentes (resumen)

- Workers y verificadores Sonnet, nunca Haiku; double-check por sub-etapa; comando III al cerrar cada sub-etapa (mismo mensaje en
  demo y app, mostrar el comando al usuario); bisect + 5 intentos y preguntar antes de revertir.
- Notificacion de Windows (titulo "Claude Code - escribe /context") cuando haga falta medir contexto; sin capturas de pantalla.
- Pausa al ~95 % de uso; traspaso intermedio al ~75 % de contexto; una sesion por Etapa.
- No borrar logs ni runs; no tocar `DEMO\archive\`; no revertir `external\FidelityFX-SDK-v2`.
- Etapa 2 no empieza hasta Etapa 1 al 100 % ✅✅; al empezar Etapa 2 preguntar modo de lectura (A/B) y recordar la nota HUD
  (Launchpad/Uplift). Al final del proyecto: enlaces para ahorrar espacio y preguntar por borrar exes viejos.

## Proximos pasos (en orden)

1. E1.11b -> E1.11c -> E1.13 (lectura completa), cada una con worker Sonnet, double-check, mapa y comando III.
2. Al cerrar la Etapa 1: `STAGE2_HANDOFF-...`, conversacion exportada a la carpeta de Handover, prompt de arranque de la Etapa 2.
