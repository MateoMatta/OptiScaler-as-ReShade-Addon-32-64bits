# Etapa 2 - Traspaso T6: viabilidad y planificación con Fable (2026-12-22, sesión ef7e7b56)

Pedido por el usuario; escrito por Opus 5.6 y ampliado el mismo día con el objetivo nuevo del usuario. Sustituye al borrador T5 (`git show b9750690:STAGE2_HANDOFF-NEXT_STEPS.md`) y a la primera versión de T6 (`git show 9b54681c:STAGE2_HANDOFF-NEXT_STEPS.md`).
Es para una sesión de **planificación**. El hilo principal es Fable (`claude-fable-5-2`), autorizado por el usuario solo para esa sesión.

## 1. Encargo, en este orden

1. **Ramas.** En los dos repos, crear y activar `2_Puente_IPC_x86-x64` a partir de `1_Add-on_nativo_x64` (README, HOW TO IV). Comprobar antes que los dos están limpios y subidos.
2. **Lectura** de los documentos del usuario (sección 3).
3. **Viabilidad y rendimiento** de las formas A a E (sección 2), antes de planear nada. Se entrega al usuario junto con las preguntas que solo él puede decidir, y se espera su respuesta.
4. **Plan y contrato** de la Etapa 2 según lo decidido.

| Dentro de la sesión | Fuera |
|---|---|
| Leer, investigar, auditar, estimar y escribir documentos | Código, proyectos nuevos, compilar, correr el harness |
| Buscar en documentación oficial y en los repos de otros proyectos | Descargar binarios |
| Crear la rama de la etapa en los dos repos | Empezar S2.0, aunque parezca corta |

La sesión termina cuando existe todo lo de la sección 7 y una sesión de Opus/Sonnet podría empezar la primera implementación sin preguntar nada.

## 2. Objetivo de la Etapa 2 (usuario, 2026-12-22)

**Dos implementaciones completas del puente, en la misma etapa.** Se termina una al 100 %, después la otra, y al final se comparan. Las principales son la A y la B. Si los tokens alcanzan y el ritmo es bueno, se intentan las demás.

**Enfoque nuevo: sin ReShade.** El usuario quiere actuar antes, durante o justo después del renderizado, donde están color, profundidad, jitter y MV, y no después de la presentación. Espera menos milisegundos por frame.

**Frontera con la Etapa 1 (decidida por el usuario, 2026-12-23):** todo lo que usa ReShade en x64, puentes incluidos, es Etapa 1 (1_A y 1_B); la Etapa 2 empieza donde ReShade ya no hace falta. Detalle: `ARCHITECTURE_PLAN.md`, "División de la Etapa 1".

**Meta final:** que juegos DX9 a DX12, x86 o x64, con o sin upscaling y frame generation propios, puedan usar upscaling, frame generation, Reflex, Reflex 2 y similares. Lo que el juego no ofrezca (MV, jitter, etc.) hay que generarlo con lo aprendido y lo que se investigue.

### Formas a evaluar

Los "MENCIONADO 🅿️" son secciones de `1- Flujo de trabajo con GitHub Copilot.md` (carpeta de Handover). Ahí están el texto completo y los enlaces.

| Forma | Qué es, según el usuario | Fuentes |
|---|---|---|
| **A** (principal) | Puente IPC o wrapper **propio**, hecho con nuestra investigación y pruebas. Otros proyectos solo dan ideas | Contrato actual, Etapa 1, sección 6 de este archivo |
| **B** (principal) | Investigar bien las alternativas de otros proyectos e implementar inspirándose en ellas | DLSS5-AIO-Reshade, GITC-Uplift, DLSS5-Feeder y los 🅿️ 3 (flujo óptico: NVOFA, FidelityFX, SVP 4), 5 (dxvk-remix y RTX Remix), 6 (NVOF y profundidad ya hechos en DLSS5-AIO; buscar su `.ini`), 8 (HSF DLSS FG), 9 (RTX Encore), 10 (GITC-Uplift con `gitc-uplift-helper64.exe`, Uplift.fx y Launchpad), 11 (MinHook), 12 (3DGameBridgeProjects) y 13 (listas de inicialización de ReShade FX 6.9) |
| **C** | 🅿️ 7: puente x86→x64 y DX9→DX11 en **Rust**, buscando más rendimiento | PDF del usuario (sección 6) |
| **D** | 🧪 4: al revés, modificar ReShade para que sea un plugin de OptiScaler | `Reshade como Optiscaler plugin - lo contrario - Primera parte.pdf` |
| **E** | Reutilizar **tal cual** los proyectos 🅿️ de la forma B, con los cambios justos para integrarlos | Los mismos que B |

Preguntas del usuario dentro del 🅿️ 10: cómo cubre GITC-Uplift x86 y x64, cómo funciona su `helper64.exe`, cómo genera los MV y los demás recursos, si todos salen de NGX y flujo óptico, y si pasarlo a Rust lo mejoraría. Parte de la respuesta está en el mapa, "Referencia externa revisada: GITC-Uplift". El 🟥 14 (BFI) queda fuera por ahora.

### Qué debe contener la respuesta de viabilidad

- **Por forma:** viabilidad, rendimiento estimado (excelente, intermedio o bajo), riesgo principal, licencia, trabajo aproximado y qué prueba corta lo confirmaría.
- **Por caso:** API (DX9, DX10, DX11, DX12) y proceso (x86, x64). Distinguir juegos que ya traen upscaler de los que no.
- **Por técnica:** upscaling, frame generation, Reflex y Reflex 2, con lo que cada una exige del juego y lo que habría que generar.
- **Base de cada estimación:** medida aquí, medida por otros, calculada o supuesta.
- **Recomendación:** qué dos formas implementar y en qué orden, con el mejor argumento en contra.

### Observaciones de Opus 5.6, para comprobar

1. **Lo que cuesta es el punto del pipeline, no solo ReShade.** Los efectos `.fx` se aplican normalmente cerca del Present, pero un add-on también recibe eventos anteriores. El nuestro ya evalúa FSR 2.2 dentro de la llamada NGX del juego, antes del Present. El ahorro por quitar ReShade hay que medirlo con el mismo demo con y sin él.
2. **Ya hay una ruta sin ReShade en el repo:** el build proxy (`/p:OptiScalerFrontend=Proxy`), separado del add-on. Es x64. Estudiar si sirve de base para la forma A.
3. **El upscaling solo da FPS si el juego renderiza a menos resolución.** En un juego sin upscaler hay que cambiar su resolución interna y añadir jitter a su cámara. Es probablemente lo más difícil del objetivo, y escalar la imagen final no lo resuelve.
4. **Un juego x64 no necesita puente entre procesos.** El IPC hace falta para x86, porque OptiScaler y NGX son x64. Conviene separar "interceptar el juego" de "cruzar de proceso", para que la pieza de interceptar sirva a los dos.
5. **Rust es un lenguaje, no una arquitectura.** El trabajo de la GPU (HLSL, NGX) no cambia. Podría ser una variante de la forma A.
6. **Reflex y Reflex 2** dependen de datos y puntos de sincronización del juego. Comprobar en documentación oficial qué está disponible y para qué APIs.
7. **B y E se rigen por las licencias.** Vistas aquí: DLSS5-Feeder y GITC-Uplift son MIT, DLSS5-AIO es Apache 2.0, iMMERSE/Launchpad es propietario. Las demás están sin comprobar, igual que si HSF y RTX Encore publican su código.
8. **Las etapas 3 a 13 del grupo AMPLIADO** quedan en parte dentro de estas formas. El plan debe decir cuáles se absorben y cuáles siguen aparte.

### Primer escalón común: la prueba mínima de transporte

Sigue vigente el prompt original: una prueba mínima y medible de transporte GPU de un proceso x86 a uno x64, primero en D3D11 y solo con una textura de color. Es el primer escalón de toda forma que cruce de proceso.

**Qué se construye.** Dos ejecutables propios: un productor x86 y un host x64, sin ReShade y sin juego. El productor crea la textura compartida o abre la del host (sección 5, pregunta 1). El handle pasa entre procesos con `DuplicateHandle` cuando corresponda. El host abre el recurso, sincroniza, lo usa y lo suelta. Requisitos:

- Los dos procesos comprueban que usan el mismo adaptador (LUID) antes de crear nada. Este PC tiene además la gráfica integrada de AMD.
- Varios búferes si el patrón lo permite. Toda espera tiene límite, y un frame descartado se cuenta con su motivo.
- Ninguna ruta alternativa por CPU. La lectura por CPU solo existe como verificación de contenido, declarada en su propio evento.
- Logs `clave=valor` con PID, API, dimensiones, formato, HRESULT de cada paso, tiempos de espera y tiempo por frame. Cierran con `logger_shutdown dropped=0 file_write_failed=0 truncated=0` y con los handles contados.
- Cada prueba tiene un control negativo que debe fallar por su propio motivo, como en la Etapa 1.
- Las corridas pasan por la misma disciplina: evidencia en `harness-runs`, esquema de eventos, mutaciones, `read_all_logs.py` con una corrida de referencia y double-check.

**Qué queda fuera de esta prueba (S2.0 a S2.6), no de la etapa:** OptiScaler, profundidad, MV, HUD-less, máscara, overlay final, DX9, DXVK y D3D9On12. Así un fallo de transporte no se confunde con uno de escalado. El plan dice cuándo y cómo entra después cada recurso y cada API en las dos implementaciones.

**Regla de fallo.** Si una API o un recurso no se puede compartir o no está disponible, se registra la causa y la prueba falla. No se afirma "Zero-Copy" (sección 5, pregunta 4).

**Al cerrar cada sub-etapa de implementación:** compilan x86 y x64, no cambian el build del `.addon64` ni el del proxy, y se entregan las instrucciones para que el usuario valide el resultado.

### Comparativa final A contra B

Definirla **antes** de implementar, para que las dos registren lo mismo: mismas escenas, resolución y duración, un formato de log común, y tiempo por frame (media y p99), latencia, copias en GPU, esperas, CPU, VRAM, frames perdidos, calidad y APIs cubiertas. Incluir una referencia sin puente y otra con ReShade. El plan también define qué significa "al 100 %" con criterios que se puedan comprobar.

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
   - `PROJECT_HANDOFF.md`, `Instrucciones repetidas...txt`, el chat en `.json`, la guía de DLSS y el informe de segunda opinión no contienen un diseño de IPC (búsqueda de palabras). Consultarlos solo si hace falta.
9. **Carpeta `Lo de carpeta secundaria Descargas`, junto a la de Handover: todos los PDF, enteros.** El usuario quiere que los analice Fable. Lista en la sección 6.
10. Para las formas B, C, D y E: las secciones 🅿️, sus enlaces y los repos oficiales, y el mapa, "Referencia externa revisada: GITC-Uplift".

## 4. Qué consiguió la Etapa 1 y sirve aquí

Evidencia, corridas y límites están en el mapa. Todo se probó en el demo, con RTX 5070, ReShade 6.8 y DX11 x64.

| Logro | Para qué sirve en la Etapa 2 |
|---|---|
| Color, profundidad, MV, jitter y demás parámetros DLSS identificados. Contenido comprobado en profundidad y MV; en el resto, punteros, valores y formatos | Formatos y convenciones de las futuras ranuras: color `R16G16B16A16_FLOAT`, profundidad R24G8, MV `R16G16_FLOAT`, sub-rectángulo 320x180 dentro de 640x360 |
| HUD-less y máscara entregados al add-on, con texturas **etiquetadas** por el demo | Falta el puente, y localizarlos en juegos que no etiquetan nada |
| Build proxy de OptiScaler, sin ReShade, separado del add-on | Posible base para interceptar juegos x64 |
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
6. **Qué hacer con E1.14 y E1.15.** El usuario decidió el 2026-12-21 cerrar la Etapa 1 antes de empezar la 2, y el 2026-12-22 pidió que la sesión siguiente abra la rama de la Etapa 2. Las dos siguen pendientes y se solapan con las formas A y B: E1.14 prueba todos los upscalers y FG, y E1.15 hace puentes entre APIs. Opciones: hacerlas antes, absorberlas en la Etapa 2 o aplazarlas. Si se trabajan en la rama 1 con la 2 ya creada, habrá que fusionar. Lo decide el usuario.
7. **Harness.** Ampliar V3 o crear uno pequeño para dos procesos. Con 16 GB de RAM, las pruebas van una a una.
8. **Pruebas T0 a T9.** Revisar que cada una pueda fallar. T7 pide un formato no compartible: elegir uno y justificarlo. Añadir lo que falte, por ejemplo reinicio del host o dos productores.
9. **Decisión D11** (ejecutables propios primero, después add-on x86): el segundo paso usaba ReShade de 32 bits, así que el enfoque nuevo obliga a revisarla.
10. **Cómo entra el puente en el juego sin ReShade:** DLL proxy (`d3d9.dll`, `dxgi.dll`...), hooks (Detours o MinHook) o inyección. Qué cambia según la API y qué se pierde al dejar los eventos y el overlay de ReShade.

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

**DLSS5-Reshade-AIO en el export** (Apache 2.0, línea 62207):

| Líneas | Contenido |
|---|---|
| 64508-64551 | Diseño de su host de 32 bits. Captura el **frame final** y lo presenta desde el proceso x64; admite D3D9 y D3D11 de 32 bits |
| 64621 y 65888 | Host x64 y wrapper x86 completos |
| 70501-70569 | `dlss5-feed.cfg` y `ReShade.ini` de plantilla, candidatos al `.ini` que pide el 🅿️ 6 |
| 63937-64114 | Prueba mínima de NVIDIA Optical Flow (`nvof-smoke.cpp`) |
| 64187-64272 | Mediciones de su autor en Batman Arkham Knight, de 2560x1440 a 3840x2160: escalado 1,4-2,3 ms, frame generation 1,9-2,2 ms, total 11,6-12,8 ms, del que 8,0-8,8 ms son Neural Rendering |

Son datos de otro equipo y no separan el coste del puente: sirven para orientar, no como resultado nuestro.

**PDF del usuario** (`Lo de carpeta secundaria Descargas`), para que los analice Fable:

| Archivo | Tema |
|---|---|
| `2-2 guia_optiscaler_bridge_x86_ipc - Addon Reshade 2` | **Diseño original del puente x86→x64**, 17 páginas con código. Empezar por este |
| `2-1 guia_optiscaler_bridge_x64_nativo - Addon Reshade 1` | Puente x64 nativo |
| `3 - Optiscaler_flujo_optico_universal_addon` y `3-2 ... Conversacion de la idea` | Flujo óptico propio |
| `Reshade como Optiscaler plugin - lo contrario - Primera parte` | Forma D. Sin texto extraíble: abrirlo como imagen |
| `Conversion de Optiscaler como Addon64 de Reshade` | Sin texto extraíble: abrirlo como imagen |
| `1 conversacion_reshade_fsr1_optiscaler`, `146002449-...` y `pequena investigacion para IA.txt` | Contexto inicial |

Opus 5.6 solo los localizó y hojeó el 2-2; no los evaluó. La "Segunda parte" que cita el 🅿️ 5 no apareció con ese nombre: buscarla y, si no está, pedírsela al usuario.

No confundir DLSS5-Feeder con Deep Fried Chicken, que está en la misma carpeta con otra licencia.

**Rutas que pueden desaparecer:** la sección 11 del contrato cita archivos de iMMERSE y GITC en el scratchpad de la sesión `675211740409`. La carpeta existe hoy, pero es temporal. Citar la fuente original. iMMERSE es propietario: no copiar nada al repo.

## 7. Entregables de la sesión

1. **Ramas** `2_Puente_IPC_x86-x64` creadas, subidas y activas en los dos repos.
2. **Resumen de los documentos del usuario:** qué propone cada uno, qué se aprovecha, qué está superado y qué contradice lo medido. Con los que no se pudieron leer y por qué.
3. **Informe de viabilidad y rendimiento** de las formas A a E, con las decisiones para el usuario: cinco como máximo, juntas, con la opción recomendada primero y el mejor argumento en contra. Lo que se pueda resolver leyendo no se pregunta. **Aquí se espera su respuesta.**
4. **Auditoría del contrato:** tabla con sección, problema, escenario de fallo y cambio propuesto. Incluye lo que está bien y se conserva.
5. **Contrato renovado**, en el mismo archivo. Mantiene la leyenda (✅✅, ⚙️, ⛔) y la lista de lo que no se afirma.
6. **Plan de sub-etapas** en `ARCHITECTURE_PLAN.md`: base común, primera implementación, segunda implementación, comparativa y, aparte, las formas opcionales. Cada sub-etapa cabe en una sesión nueva, con objetivo, archivos, prueba que puede fallar, control negativo y condición de parada.
7. **Encargo de la primera sub-etapa** listo para un worker Sonnet: autosuficiente, con criterios de aceptación y forma de validar.
8. **Traspaso T7 y prompt P7** para la sesión que implemente, y documentos sincronizados según la sección 9 del plan.

Cierre: double-check con verificadores Sonnet, higiene del repo y commit/push con el comando III en la rama nueva, mostrándolo.

## 8. Reglas propias de esta sesión

- **Ramas (usuario, 2026-12-22):** cada etapa trabaja en una rama con el mismo nombre en la app y en el demo. El `main` del demo queda donde estaba.
- Fable es solo el hilo principal. Los agentes son Sonnet, u Opus para un desacuerdo; nunca Haiku ni otro Fable.
- Separar siempre lo leído, lo medido y lo supuesto. Las banderas, los formatos y el comportamiento de las APIs se citan de documentación oficial, no de memoria.
- Los documentos cambian donde haya un motivo. No reescribir lo que sigue valiendo.
- Nada de juegos en línea ni con anti-cheat, tampoco para estimar.
- **Recordar al usuario, porque lo pidió:**
  1. HUD-less y máscara ya llegan al add-on en x64. Falta llevarlos por el puente y localizarlos en juegos reales.
  2. Uplift.fx (MIT) y Launchpad (propietario): interoperar con lo que el usuario tenga instalado en vez de reinventarlo. Son efectos de ReShade, así que chocan con el enfoque nuevo sin ReShade: explicarle qué implica.
- T4 y P4 (E1.14 y E1.15) siguen pendientes. Planificar la Etapa 2 no los cancela.

## 9. Prompt para la sesión (P6b)

Antes de pegarlo: `/model claude-fable-5-2`.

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

- **Recordatorio pedido por el usuario (2026-12-25): ReShade como plugin de OptiScaler.** OptiScaler puede cargar ReShade él mismo (`LoadReShade=true` en `[Plugins]`, DLL renombrada a `ReShade64.dll`), y cada uno conserva su menú: https://github-wiki-see.page/m/TheRazerMD/OptiScaler/wiki/Compatibility-with-other-mods-(Reshade,-SpecialK). Recordárselo cuando una etapa trate esa forma de uso. Sin probar en este proyecto.
- **Pendiente desde E1.14e1b (usuario, 2026-12-25; reparto de Opus 5.6):** las entradas `FSR hooks` y `OptiPatcher` del menú original quedan apagadas en el add-on porque necesitan ganchos o parches en el juego. Decidir en la forma sin ReShade si se admiten.
- **Posible adelanto (usuario, 2026-12-25; propuesta):** la parte DX11 x64 de "juegos sin upscaling ni frame generation propios" se hace en 1_B como E1.14f (aprobada el 2026-12-25). La Etapa 2 la reutiliza en vez de repetirla; x86 y la forma sin ReShade siguen aquí.
