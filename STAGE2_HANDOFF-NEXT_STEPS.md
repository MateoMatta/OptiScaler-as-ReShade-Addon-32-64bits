# Etapa 2 - Traspaso T6: renovar la planificación con Fable (2026-12-22, sesión ef7e7b56)

Pedido por el usuario; escrito por Opus 5.6. Sustituye al borrador T5 (`git show b9750690:STAGE2_HANDOFF-NEXT_STEPS.md`).
Es para una sesión de **planificación**. El hilo principal es Fable (`claude-fable-5-2`), autorizado por el usuario solo para esa sesión.

## 1. Encargo

Renovar el plan y el contrato de la Etapa 2 con lo que la Etapa 1 consiguió. El contrato actual (`STAGE2_CONTRACT_OUTLINE-IPC_BRIDGE_X86_TO_X64.md`) es del 2026-12-21, anterior a casi todo ese trabajo, y nada de él se ha compilado ni ejecutado.

| Dentro de la sesión | Fuera |
|---|---|
| Leer, auditar, decidir y escribir documentos | Código, proyectos nuevos, compilar, correr el harness |
| Buscar en documentación oficial | Descargar binarios |
| Preguntar al usuario lo que solo él puede decidir | Empezar S2.0, aunque parezca corta |

La sesión termina cuando existe todo lo de la sección 7 y una sesión de Opus/Sonnet podría empezar S2.0 sin preguntar nada.

## 2. Qué debe ser la Etapa 2 (prompt original del usuario, puesto al día)

> Objetivo: una prueba mínima y medible de transporte GPU de un proceso x86 a uno x64, primero en D3D11 y solo con una textura de color.

**Qué se construye.** Dos ejecutables propios: un productor x86 y un host x64, sin ReShade y sin juego. El productor crea la textura compartida o abre la del host (sección 5, pregunta 1). El handle pasa entre procesos con `DuplicateHandle` cuando corresponda. El host abre el recurso, sincroniza, lo usa y lo suelta. Requisitos:

- Los dos procesos comprueban que usan el mismo adaptador (LUID) antes de crear nada. Este PC tiene además la gráfica integrada de AMD.
- Varios búferes si el patrón lo permite. Toda espera tiene límite, y un frame descartado se cuenta con su motivo.
- Ninguna ruta alternativa por CPU. La lectura por CPU solo existe como verificación de contenido, declarada en su propio evento.
- Logs `clave=valor` con PID, API, dimensiones, formato, HRESULT de cada paso, tiempos de espera y tiempo por frame. Cierran con `logger_shutdown dropped=0 file_write_failed=0 truncated=0` y con los handles contados.
- Cada prueba tiene un control negativo que debe fallar por su propio motivo, como en la Etapa 1.
- Las corridas pasan por la misma disciplina: evidencia en `harness-runs`, esquema de eventos, mutaciones, `read_all_logs.py` con una corrida de referencia y double-check.

**Qué queda fuera de la prueba base (S2.0 a S2.6).** El transporte se prueba aislado: sin OptiScaler, profundidad, MV, HUD-less, máscara, overlay final, DX9, DXVK ni D3D9On12. Esto separa un fallo de transporte de un fallo de escalado.

**Qué cambia respecto al prompt antiguo.** Varios de esos recursos ya funcionan en x64 (sección 4), así que el plan nuevo debe decir **cuándo y cómo entra cada uno** por el puente, sin mezclarlos con la prueba base. Los que no se han probado en ningún proceso (DX9, DXVK, D3D9On12) siguen fuera hasta E1.15 o una etapa posterior.

**Regla de fallo.** Si una API o un recurso no se puede compartir o no está disponible, se registra la causa y la prueba falla. No se afirma "Zero-Copy" (sección 5, pregunta 4).

**Al cerrar cada sub-etapa de implementación:** compilan x86 y x64, no cambian el build del `.addon64` ni el del proxy, y se entregan las instrucciones para que el usuario valide el resultado.

## 3. Qué leer, en este orden

1. `CLAUDE.md` y la memoria: reglas del proyecto.
2. Este archivo.
3. `STAGE2_CONTRACT_OUTLINE-IPC_BRIDGE_X86_TO_X64.md`, entero: es lo que se audita.
4. `STAGE1_RESOURCE_MAP-NATIVE_ADD-ON_X64.md`: "Lo que hereda la Etapa 2", "E1.13 - Cierre", "Recursos y parametros DLSS", "Herramientas `stage-harness`" y "Previsto: E1.14 y E1.15". El resto, solo si hace falta para una decisión.
5. `ARCHITECTURE_PLAN.md`: secciones 2, 6 (E1.14 y E1.15), 7 (D1-D11 y 7.3), 8 y 9. Las secciones 1 y 3 son la foto anterior a E1.1.
6. Código, para no diseñar de memoria: `OptiScaler\dllmain.cpp` (ciclo de vida de dispositivo y swapchain), `OptiScaler\AddonUpscaleEval.cpp`, `AddonHudResources.cpp`, `AddonResourceSnapshot.h`, `AddonSwapchainEpochs.h`, y `external\reshade\include\reshade_api_device.hpp` (recursos y fences compartidos).
7. `.claude\skills\stage-harness\SKILL.md` y `references\`: qué se puede reutilizar.
8. Carpeta de Handover (es un directorio adicional de la sesión; ruta completa en el README, HOW TO):
   - `1- Flujo de trabajo con GitHub Copilot.md`: los dos grupos de etapas, RESUMIDO (7 pasos) y AMPLIADO (14).
   - `project-export for AI - VS Code - ... .md`: 69 MB, **nunca entero**. Solo las líneas de la sección 6.
   - Los demás documentos iniciales no contienen un diseño de IPC; no hace falta releerlos. Comprobado con búsqueda de palabras en `PROJECT_HANDOFF.md`, `Instrucciones repetidas...txt`, el chat en `.json` (solo repite el orden de etapas), la guía de DLSS y el informe de segunda opinión. Este último resume la idea original: captura en x86, transporte de recursos GPU y host x64, inspirado en DLSS5-Reshade-AIO. El detalle técnico está en el export. `autoproceso de IA juego compilado.pdf` tampoco trata IPC, pero trae un juego mínimo DX9 de 32 bits de un solo archivo, útil como escena de prueba cuando entre DX9.

## 4. Qué consiguió la Etapa 1 y sirve aquí

Evidencia, corridas y límites están en el mapa. Todo se probó en el demo, con RTX 5070, ReShade 6.8 y DX11 x64.

| Logro | Para qué sirve en la Etapa 2 |
|---|---|
| Color, profundidad, MV, jitter y demás parámetros DLSS identificados. Contenido comprobado en profundidad y MV; en el resto, punteros, valores y formatos | Formatos y convenciones de las futuras ranuras: color `R16G16B16A16_FLOAT`, profundidad R24G8, MV `R16G16_FLOAT`, sub-rectángulo 320x180 dentro de 640x360 |
| HUD-less y máscara entregados al add-on, con texturas **etiquetadas** por el demo | Falta el puente, y localizarlos en juegos que no etiquetan nada |
| FSR 2.2 DX11 creado, evaluado y liberado desde el add-on hacia una textura propia | Consumidor real para el host cuando el transporte funcione |
| Estado D3D11 aislado con `SwapDeviceContextState` | Copiar en el contexto del juego sin alterarlo. Probado con un hilo y contexto inmediato |
| La feature pertenece a su dispositivo: solo se libera con él o con su último swapchain | Regla de dueño para los recursos compartidos. Una segunda variante del defecto (otro dispositivo) se escapó de la revisión propia y la encontró el double-check |
| `SetPrivateData` marca recursos y dispositivos dentro de un proceso | Entre procesos no se ha probado |
| Harness V3 modular, 214 mutaciones, repetición sin GPU, esquema de eventos, métricas de referencia, lector de logs, hooks | Decidir qué se reutiliza y qué necesita un equivalente para dos procesos |
| Herramienta de RenderDoc para una prueba única | Oráculo independiente si hace falta |

Límites que el plan no debe olvidar: una escena sintética, un equipo, un dispositivo que presenta; cada liberación de la feature bloquea unos 0,5 s el hilo de render; no hay juegos reales, x86, IPC, DX9, DX10, DX12 ni Vulkan probados.

## 5. Preguntas que el plan nuevo debe responder

Las observaciones son de Opus 5.6 al leer el contrato. Son para comprobar, no conclusiones.

1. **Quién crea la textura, quién duplica el handle y quién lanza el host.** El contrato supone productor, productor y productor. DLSS5-Feeder (sección 6) tiene en D3D11 al juego como creador, pero es el host quien duplica.
2. **Dispositivo del host: D3D11 o D3D12.** El contrato usa D3D11. Feeder usa D3D12, y E1.14b hará un puente a DX12.
3. **Keyed mutex o fences compartidos como base.** Observación sobre el anillo del contrato: el productor suelta con clave 1 y vuelve a pedir con clave 0. Si el host descarta un frame sin tomar y soltar el mutex, ese búfer se queda en clave 1 y el productor no lo recupera. Definir qué pasa con cada frame descartado y qué prueba lo detecta.
4. **Qué significa `zero_copy=1`.** El contrato lo permite si todos los HRESULT son `S_OK`, pero eso no demuestra que no haya lectura por CPU, y el propio diseño hace una copia en GPU (`CopyResource`). Proponer campos que digan lo que se mide, por ejemplo copias en GPU y lecturas por CPU por separado.
5. **Qué recursos ya funcionales entran, en qué orden y en qué etapa.** El grupo RESUMIDO pone la vuelta del resultado y la composición en el paso 3, y profundidad y vectores en el 4. El AMPLIADO lo deja para la etapa 7. Reconciliarlos.
6. **Orden frente a E1.14 y E1.15.** Hoy la Etapa 2 va después **por decisión del usuario** (2026-12-21: no empieza hasta cerrar la Etapa 1). Preguntarlo es reabrir esa decisión, y hay que decírselo así. Decir si S2.0, que es corta y puede invalidar toda la etapa, conviene antes, y qué partes del plan habría que revisar tras E1.15. Lo decide el usuario.
7. **Harness.** Ampliar V3 o crear uno pequeño para dos procesos. Con 16 GB de RAM, las pruebas van una a una.
8. **Pruebas T0 a T9.** Revisar que cada una pueda fallar. T7 pide un formato no compartible: elegir uno y justificarlo. Añadir lo que falte, por ejemplo reinicio del host o dos productores.
9. **Decisión D11** (ejecutables propios primero, después add-on x86): confirmarla o cambiarla.

## 6. Datos ya comprobados (2026-12-22)

**Documentación de Microsoft** (repositorios `MicrosoftDocs/sdk-api` y `MicrosoftDocs/win32`):

- `SHARED` y `SHARED_KEYEDMUTEX` se excluyen entre sí. Microsoft recomienda `SHARED_NTHANDLE` junto con `SHARED_KEYEDMUTEX` (`D3D11_RESOURCE_MISC_FLAG`). La opción A del contrato usa esa combinación.
- Con `SHARED_NTHANDLE` el runtime valida formato, banderas y uso; sin ella, el comportamiento puede variar según el driver.
- `AcquireSync` puede devolver `WAIT_TIMEOUT` o `WAIT_ABANDONED`, y la macro `SUCCEEDED` **no los detecta**: hay que compararlos de forma explícita. Tras `WAIT_ABANDONED` hay que recrear el mutex y la superficie.
- **Discrepancia por resolver:** `CreateSharedHandle` dice que solo devuelve el handle si la textura tiene `SHARED_NTHANDLE` y `SHARED_KEYEDMUTEX`. Feeder usa `SHARED_NTHANDLE | SHARED` con fences y afirma que funciona. Afecta a la pregunta 3; S2.0 puede medir las dos combinaciones.
- Al crearla, la superficie solo se toma con la clave 0.
- Los handles entre 32 y 64 bits solo usan los 32 bits bajos: se truncan hacia 32 y se extiende el signo hacia 64. Los ejemplos de Microsoft son handles de ventana y GDI; aplicarlo a handles NT es una inferencia, que Feeder también usa.

**Herramientas en este PC:** hay compilador x86 (`Hostx64\x86\cl.exe`, MSVC 14.29, 14.44 y 14.52) y `d3d11.lib` x86 del SDK 10.0.26100.0. No se ha compilado nada x86. El repo no contiene ReShade de 32 bits.

**Precedente en el export: DLSS5-Feeder** (licencia MIT, línea 44508; reutilizable con atribución). Su README afirma que la ruta de 32 bits funciona de extremo a extremo; **aquí no se ha ejecutado**.

| Líneas | Contenido |
|---|---|
| 44539-44708 | `PLAN-32BIT.md`: arquitectura, transporte, modelos de sincronización, fases y riesgos. Su texto dice que el host crea las texturas; en D3D11 quedó sustituido: las crea el juego (`feed_ipc.h`) |
| 47528-47683 y 48295-48459 | Spike: cliente x86 con D3D11 y host x64 con D3D12 (textura 64x64, `SHARED_NTHANDLE \| SHARED`, fence) |
| 56688-56804 | `feed_ipc.h`: protocolo versión 3 y qué lado crea según la API |
| 42790 y 53361 | Host completo y add-on de 32 bits |

No confundirlo con Deep Fried Chicken, que está en la misma carpeta con otra licencia.

**Rutas que pueden desaparecer:** la sección 11 del contrato cita archivos de iMMERSE y GITC en el scratchpad de la sesión `675211740409`. La carpeta existe hoy, pero es temporal. Citar la fuente original. iMMERSE es propietario: no copiar nada al repo.

## 7. Entregables de la sesión

1. **Auditoría del contrato:** tabla con sección, problema, escenario de fallo y cambio propuesto. Incluye lo que está bien y se conserva.
2. **Contrato renovado**, en el mismo archivo. Mantiene la leyenda (✅✅, ⚙️, ⛔) y la lista de lo que no se afirma.
3. **Plan de sub-etapas** en `ARCHITECTURE_PLAN.md`: cada una cabe en una sesión nueva, con objetivo, archivos, prueba que puede fallar, control negativo y condición de parada. S2.0 sigue siendo la primera y puede detener la etapa.
4. **Encargo de S2.0** listo para un worker Sonnet: autosuficiente, con criterios de aceptación y forma de validar.
5. **Decisiones para el usuario:** cinco como máximo, juntas, con la opción recomendada primero y el mejor argumento en contra. Lo que se pueda resolver leyendo no se pregunta.
6. **Traspaso T7 y prompt P7** para la sesión que implemente, y documentos sincronizados según la sección 9 del plan.

Cierre: double-check con verificadores Sonnet, higiene del repo y commit/push con el comando III, mostrándolo.

## 8. Reglas propias de esta sesión

- Fable es solo el hilo principal. Los agentes son Sonnet, u Opus para un desacuerdo; nunca Haiku ni otro Fable.
- Separar siempre lo leído, lo medido y lo supuesto. Las banderas, los formatos y el comportamiento de las APIs se citan de documentación oficial, no de memoria.
- Los documentos cambian donde haya un motivo. No reescribir lo que sigue valiendo.
- **Recordar al usuario, porque lo pidió:**
  1. HUD-less y máscara ya llegan al add-on en x64. Falta llevarlos por el puente y localizarlos en juegos reales.
  2. Uplift.fx (MIT) y Launchpad (propietario): interoperar con lo que el usuario tenga instalado en vez de reinventarlo. Contrato, sección 11; etapa 10 del grupo AMPLIADO.
- T4 y P4 (E1.14 y E1.15) siguen vigentes. Planificar la Etapa 2 no los cancela ni cambia el orden por sí solo.

## 9. Prompt para la sesión (P6)

Antes de pegarlo: `/model claude-fable-5-2`.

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
