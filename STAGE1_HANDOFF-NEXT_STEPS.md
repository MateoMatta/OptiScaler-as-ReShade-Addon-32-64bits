# Etapa 1 - Traspaso intermedio a la sesion "Etapa 1 (continuacion 3)" (2026-12-21, sesion ecac3fcf)

Lee primero: `CLAUDE.md`, la memoria (`MEMORY.md`), este archivo, `STAGE1_E1.11c_WIP.md` (estado detallado del worker), y las
secciones E1.11b y E1.11c de `STAGE1_RESOURCE_MAP-NATIVE_ADD-ON_X64.md`. Plan: `ARCHITECTURE_PLAN.md` (E1.11c, E1.13). El traspaso
anterior (casos por selector, metricas, avisos) esta en git: `git show 4cae9378:STAGE1_HANDOFF-NEXT_STEPS.md`.
Motivo: aviso de auto-compact. fable-mode v6.6, workers y verificadores Sonnet, nunca Haiku. Lectura de la Etapa 1: (A) muestreado,
con E1.13 en lectura manual completa.

## Estado

| Sub-etapa | Estado | Commit (demo / app) |
|---|---|---|
| E1.1-E1.11a, E1.12 | cerradas | hasta `1e7ab32` / `4cae9378` |
| E1.11b FSR 2.2 a textura propia | cerrada, double-check PASS | `814ddfc` / `f1918013` |
| E1.11c estado D3D11 + no interferencia | cerrada, double-check + reverificacion PASS | ver `git log` (mensaje "E1.11c") |
| E1.13 cierre | pendiente | - |
| E1.14 (prep, a, b, c, d) prueba extra | pendiente, sesion nueva tras E1.13 | - |
| E1.15 puentes x64 DX9/DX10/DX11/DX12/Vulkan (ultima de la Etapa 1) | pendiente, tras E1.14d | - |

Lo que sigue: E1.13 (punto 4 de los proximos pasos). Los puntos 1 a 3 estan hechos.

## E1.11c: cerrada

Detalle, evidencia y limites: seccion E1.11c del mapa (la ronda 4 es la vigente; binario `fe89b59c31e392a5...`). Historia del trabajo:
`STAGE1_E1.11c_WIP.md` (borrarlo solo si el usuario acepta).

Pendientes menores que pasan a E1.13:
- `Harness.Assert.Hud.ps1`: tope al TAMANO de cada escalon de hilos del driver (hoy +100 hilos en un escalon es PASS) y su mutacion.
- Lanzar dos switches juntos por `-HarnessArgs '-X -XOff'` exige la forma `-Command` (con `-File` se pierde el segundo).
- `harness-runs` media 154,4 GB antes de E1.11b; no borrar nada (acordado). Al final del proyecto: proponer enlaces y preguntar por los exes viejos.
- Autochequeo de 50 snapshots del censo: un handle abierto por otro hilo mientras corre daria un falso FAIL.

## Proximos pasos (en orden)

1. Comprobar el arbol: `git status` en ambos repos, compilar, leer `STAGE1_E1.11c_WIP.md`; lanzar un worker Sonnet nuevo que lo continue.
2. Dos verificadores Sonnet en frio (evidencia; codigo y logica: fugas de referencias, rutas de error, ventana marcada en `bind_targets`).
3. Mapa, chequeo de shells colgados, comando III (mostrarlo al usuario). Borrar `STAGE1_E1.11c_WIP.md` al cerrar, si el usuario acepta.
4. E1.13: suite + todos los casos por selector (ngx-observe, hud-observe, core-init, upscale-create, upscale-eval, suite activa); lectura completa;
   C6 con C1-C4 activos; `MAPA` con ids de D1-D8, C1-C6, K1-K6; arreglar el `first_failure` truncado de las herramientas de mutacion;
   lista de lo que hereda la Etapa 2.
5. Traspaso a E1.14 (memoria `stage1-extra-all-upscalers-fg.md`: orden, puentes, tres tablas, descargas autorizadas) y `STAGE2_HANDOFF-...`
   (revisarlo tras E1.15). Exportar las conversaciones a la carpeta de Handover: la de esta sesion (ecac3fcf) ya esta exportada; falta la d2da337b.

## Avisos

- Limite de evidencia: los logs de las corridas con FAIL esperado (`153830`, `153858`, `161652`, `172320`, `172843`, `172903`, `173147`, `173246`,
  `175000`, `181947`) se revisaron por plantilla o con busquedas, NO linea a linea como pide CLAUDE.md. Decidirlo con el usuario en E1.13.
- RAM justa (16 GB): medir antes de cada suite; una suite activa pesa ~950 MB de logs (`shader-bindings` 733 MB).
- Correr siempre un harness a la vez; las corridas de `upscale-create` necesitan `-SecondsPerCase 120`.
- Modelos: hilo principal Opus 5.6, agentes `claude-sonnet-5-6` (confirmado).
