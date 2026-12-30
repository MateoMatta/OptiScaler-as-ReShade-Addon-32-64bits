# Etapa 1 - Traspaso T4: E1.14 y E1.15 (2026-12-22, sesión ef7e7b56)

Escrito por Opus 5.6. Lee primero `CLAUDE.md`, la memoria (`MEMORY.md`), este archivo y `ARCHITECTURE_PLAN.md`, secciones 6 (E1.14 y E1.15) y 9.
Evidencia y límites de lo cerrado: `STAGE1_RESOURCE_MAP-NATIVE_ADD-ON_X64.md`, sección "E1.13 - Cierre". El traspaso anterior está en git:
`git log -- STAGE1_HANDOFF-NEXT_STEPS.md`.

## Estado de la sesión `46298c1f` (2026-12-29, Opus 5.6): lo vigente, leer antes que T4l

- **Hecho:** punto 1 de P4l. Baldur's Gate 3 y How to Fish grabados, analizados y restaurados; Steam, en línea. Copias: `f3\gamevec\bg3-user-20261227`, `bg3-backup-20261226`, `htf-backup-20261229`. Resultados y fallos corregidos: `f3\gamevec\REPORT-V2.md`.
> **Traspaso vigente: `..\E1.14f-notes\PROMPT-P4p.md`** (sustituye a P4o). Texto literal para la sesión nueva: "Lee ..\E1.14f-notes\PROMPT-P4p.md (estado) y ..\E1.14f-notes\PROMPT-P4n.md (orden de trabajo) y continúa con la ronda B5."
>
> P4p recibido el 2026-12-30 (sesión `6e6d2a1f`). Decisión: cámara del juego, selector de tres opciones excluyentes: **Prudente [predeterminado]** (`rawv=0.05`) | Preciso (`rawv=0.2`) | Solo la imagen, sin cámara del juego; decidido por el usuario el 2026-12-30 (Prudente como base, a propuesta de Opus 5.6; las otras dos como opciones, a propuesta del usuario).
>
> **Round B5, live state (2026-12-30, session `2b1fe5c7`, then `6e6d2a1f`):** read `..\E1.14f-notes\f3\b5\STATE.md` first: parts, checks, decisions, what is running, how to resume.

- **Parada del punto 6: respondida por el usuario el 2026-12-29. No se integra todavía; antes, ronda B5.** **Estado actual: `..\E1.14f-notes\PROMPT-P4p.md` (leer primero)**; orden de trabajo en `PROMPT-P4n.md` y detalle en `PROMPT-P4m.md`. **La investigación ya llegó y está leída; B5 empezó el 2026-12-30 en la sesión `2b1fe5c7`: briefs e informes en `..\E1.14f-notes\f3\b5` (`BRIEF-B5.md`; `speed`, `behave`, `camera`).** Investigación original (tenerla en cuenta en los planes, pedido del usuario): `G:\Otros ordenadores\Mi PC\Migracion PCSX2 - Archivos de Documentos - y Juegos - Otros - Backup\Documentos de proyecto Optiscaler wrapper reshade\Para Claude y-o la IA - Handover\investigacion-tecnica-reescalado.md`, igual que `f3\b5\investigacion-duet.md`. El PC está libre. Orden de sub-etapas: `ARCHITECTURE_PLAN.md`, "Orden vigente de la Etapa 1". Entorno de Python con numpy, scikit-image y FLIP: `..\E1.14f-notes\pyenv`.
- (Texto de la parada) Material: `f3\stop`. Nada en marcha. Sin commit (la sub-etapa no está cerrada).
- **Ronda B4 y punto 5, verificados aparte:** `f3\b4\gpu`, `f3\b4\sizes`, `f3\hud`, cada uno con su `-check`; las correcciones van al principio de cada informe y mandan sobre el resto.
- **Decisión propuesta: no integrar todavía en el add-on.** Falta: fuego y parpadeo con cámara quieta; 24-29 ms por fotograma; al fallar, vuelve a EASU con jitter y parpadea; un panel que aparece de golpe deja ver la escena vieja 8 fotogramas; `f3_input.h` a medias; cortes falsos que reinician el historial.
- **Almacenamiento:** fases 1 a 3 hechas (`..\E1.14f-notes\storage\REPORT.md`); los archivos enlazados no se editan en su sitio.
- **Punto 5 (HUD y mira), prototipo hecho y verificado:** `f3\hud\REPORT-HUD.md`, recortes en `f3\hud\crops`.
- **Dato nuevo sobre How to Fish:** en las sesiones del usuario del 27 y el 29, NativeSR cargó bien, pero el juego estaba a 1920x1080 o en una ventana de su mismo tamaño: nunca llegó a escalar. Probado a 1280x720 el 2026-12-29: **el juego ignora esa resolución** (sin bordes y a pantalla completa pide 1920x1080; en ventana, la ventana mide lo mismo), así que NativeSR no tiene nada que escalar. Además, al cambiar en caliente a pantalla completa, NativeSR se salta la segunda swapchain (`already_wrapped`). Detalle y dos vías: `f3\nsr-htf\REPORT.md`.
- **Decisiones del usuario:** `ARCHITECTURE_PLAN.md`, sección 9, entrada del 2026-12-29 (sesión `46298c1f`).

## Traspaso T4l (2026-12-29, sesión `6b3df0b1`, Opus 5.6; sustituye a T4k): lo vigente, leer primero

**Dónde estamos:** parte 1_B, E1.14f, segundo intento de f3. Ningún worker, prueba ni juego en marcha. El código no cambió en esta sesión; hay documentos sin commit en la app. Todo lo de f3 está en `..\E1.14f-notes\f3`.

| Punto de P4k | Estado |
|---|---|
| 1. Terminar B3 | Hecho y verificado aparte. El verificador halló dos fallos en el informe, ya corregidos (`f3\b3\REPORT-B3-END.md`, `f3\b3-check\VERDICT-B3.md`) |
| 2. Baldur's Gate 3 | A medias: 6 grabaciones con DLSS Calidad, 1 analizada. Faltan la tanda con DLSS apagado y TAA, y restaurar. How to Fish, sin empezar |
| 3. Ronda B4 (`f3\BRIEF-B4.md`) | Cámara: hecha, sin verificador aparte. GPU: a medias. Tamaños: sin empezar |
| 4. HUD y mira; 5. parada | Sin empezar |

**Resultados** (dB frente a NativeSR + EASU, en movimiento / quieta; tercera posición de cámara, que es la que decide; DLSS preset M):
- `Es` (con la imagen real sin HUD): +1,25 / +2,26; cumple a, b y d. `NEs` (cualquier juego): +0,81 / +2,10; cumple a y b, no d (fuego quieto -2,2).
- c con cámara quieta no la cumple nada: 1,45 y 1,50 contra 0,87 de NativeSR. No probado: pegar, mezclar o acumular en todos los píxeles quietos (candidato al quinto intento).
- Cámara desde constant buffers, solo en el demo: 30 de 30 pares, error medio 0,0016-0,033 píxeles. Punto débil: si el jitter se quita con el signo equivocado, lo acepta en 30 de 35.
- Sonda en Baldur's Gate 3, grabación `005500`: vectores y jitter encontrados y correctos según la llamada de DLSS del propio juego; el HUD va en **capa propia**; la profundidad elige la textura correcta, pero se abstiene ("camera did not move enough").

**Lo que hay que deshacer en Baldur's Gate 3** (el proceso estaba cerrado el 2026-12-29):
- En `bin`, añadido por la sonda o por ReShade: `dxgi.dll`, `vecprobe.addon64`, `vecprobe.ini`, `vecprobe.log`, `ReShade.ini`, `ReShade.log`, `steam_appid.txt` y quizá `vecprobe.trigger` y `ReShadePreset.ini`. Comparar con `f3\gamevec\recs-bg3\bin-before.txt` y copiar antes los logs.
- Ajustes originales: ventana sin bordes, 1920x1080, 120 Hz, buffering triple, escalado No, antialiasing DLAA, preset Medio. Ahora: V-sync desactivada y DLSS Calidad. Puede que el usuario haya jugado después: mirar los ajustes y partidas actuales y no restaurar a ciegas.
- Steam quedó en modo desconectado; se reinició el 29. Comprobarlo.

**Avisos:** `f3\HOLD` existe: borrarlo sin juego abierto antes de seguir con la GPU. El worker de GPU era `a1a392038b6c03a5d`; en otra sesión, uno nuevo que lea `f3\b4\gpu\PLAN.md`. `f3\b2-check\data` tiene accesos directos a `b2\data`: nunca un borrado recursivo ahí. El hook de proyecto también frena scripts de solo lectura que nombren harness-runs y usen una variable `rd`, `ri` o `del` a principio de línea.

**Pedidos nuevos del usuario (2026-12-29):**
- 32 GB de RAM; Mem Reduct solo cuando quede cerca del 10 % libre.
- Propuesta de almacenamiento en `STAGE1_STORAGE_PROPOSAL-HARNESS_RUNS.md`: **sin aprobar, no ejecutar.** Unos 307 GB recuperables con enlaces, sin borrar nada; los harness-runs ocupan solo 30 GB.
- Efectos nuevos para el demo: propuesta en `ARCHITECTURE_PLAN.md`, "Efectos futuros del demo". **Recordársela al cerrar la Etapa 1; no hacerla antes.**
- Pidió cómo instalar `OptiScaler.addon64` con NativeSR en un juego; se le respondió. Binario: `x64\Release\a\OptiScaler.addon64` (SHA256 `4818ff6d...480d`). La copia de `bin\ngx_dlss_demo` del demo es del 18 de diciembre: no usarla.

**Preguntas para la parada:** si acepta el parpadeo con cámara quieta a cambio del detalle; si se gasta el quinto intento; si se adopta `lf=24`.

**Por hacer al cerrar:** anotar en los dos README las herramientas nuevas (`score3p.py`, `samecheck.py`, `nesh.py`, `bg3cam.py`, sonda v2) y el commit de la sub-etapa.

| Dónde leer | Datos |
|---|---|
| `..\E1.14f-notes\PROMPT-P4l.md`, `PROMPT-P4k.txt`, `PROMPT-P4j.txt` | prompt vigente y los que amplía |
| `..\E1.14f-notes\f3\b4\cam\REPORT.md` | cámara desde constant buffers |
| `..\E1.14f-notes\f3\gamevec\README-USE.md` | uso de la sonda; la versión corregida está en `v2\` |
| "Traspaso T4k", aquí abajo | métodos y resultados anteriores |

**Prompt P4l (literal):**

> Continúa E1.14f en la rama 1B_Add-on_x64_DX9-DX12_Vulkan (app y demo). Lee CLAUDE.md, la memoria, STAGE1_HANDOFF-NEXT_STEPS.md empezando por "Traspaso T4l", la sección "E1.14f" de ARCHITECTURE_PLAN.md y E1.14f-notes\PROMPT-P4j.txt y PROMPT-P4k.txt, que siguen vigentes salvo lo que ya está hecho. Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku), stage-harness y matta-prove-it-loop.
>
> En este orden:
> 1. Baldur's Gate 3: analiza las 5 grabaciones que faltan y averigua por qué la profundidad se abstiene. Avísame antes de abrirlo, graba con DLSS apagado y TAA, devuelve mis ajustes, quita del juego solo lo que añadió la sonda y vuelve a poner Steam en línea. Después, How to Fish.
> 2. Ronda B4: borra f3\HOLD cuando no haya ningún juego abierto, termina la parte de GPU y la de tamaños (Rendimiento y Ultra rendimiento), y pasa un verificador en frío por B4 y por la sonda. Decide con números si se integra en el add-on.
> 3. Punto 5 de P4j (HUD y mira).
> 4. PARADA del punto 6 de P4j: capturas y números del demo y de los juegos, lo que cumple y lo que no, y las preguntas pendientes. Espera mi visto bueno antes del punto 7.
>
> Almacenamiento: no ejecutes STAGE1_STORAGE_PROPOSAL-HARNESS_RUNS.md hasta que yo lo apruebe. No borres ninguna corrida.

## Traspaso T4k (2026-12-26, sesión `b1aaf39f`, Opus 5.6; sustituye a T4j): historia; lo vigente es T4l

**Dónde estamos:** parte 1_B, E1.14f, segundo intento de f3. Pausa pedida por el usuario. Ningún worker, prueba ni juego en marcha. No hay código sin commit; todo lo de f3 está fuera de los repos, en `..\E1.14f-notes\f3`. El add-on no cambió desde `c1110754`.

**Actualización (2026-12-27, sesión `6b3df0b1`, Opus 5.6):** T4k recibido. B3 terminada de puntuar (`f3\b3\REPORT-B3-END.md`), en verificación aparte. Ronda B4 en marcha (`f3\BRIEF-B4.md`: cámara desde constant buffers, paso a la GPU con entrada interna única, y Rendimiento y Ultra rendimiento). Lo de abajo es el estado al recibirlo.

| Punto de P4j | Estado |
|---|---|
| 0, 1 y 2 (documentos, diagnóstico y cierre de la comparativa, investigación) | Hechos; app `cf7a1cf2`, demo `bca6b5d` |
| 3 (f3 fuera del add-on) | B1 y B2 hechas y verificadas aparte; **B3 a medias y sin verificar**. Sin hacer: d) cámara desde constant buffers, h) GPU y coste, entrada interna única, decisión de integrar, y Rendimiento y Ultra rendimiento con los métodos de B2 y B3 (en B1 se midieron solo con `allE`: DLSS M y FSR 4.1.1b) |
| 4 (vectores del juego) | Sonda hecha y probada solo en el demo, sin verificador aparte; **ningún juego abierto** |
| 5 (HUD y mira), 6 (parada), 7 | Sin empezar |

**Resultados de f3** (dB de la escena frente a NativeSR + EASU, en movimiento / quieta; DLSS preset M; condiciones de `f2\BRIEF-A3.md`):

| Método | Fotogramas 349-366 (B2) | Fotogramas 501-518, otra posición de cámara (B3) |
|---|---|---|
| `allNE`: cualquier juego (color con HUD, profundidad, flujo, jitter) | +1,39 / +1,88; cumple a, b y d | **+0,81 / +2,05; d NO se cumple (fuego -2,2)** |
| `allE2`: además, imagen real sin HUD | +1,90 / +2,12; cumple a, b y d | +1,25 / +2,21; cumple a, b y d |

- **Corrección:** "la versión para cualquier juego cumple 3 de las 4 condiciones" solo vale para los fotogramas de B2. En la tercera posición falla también d. `allE2` sí mantiene a, b y d en las dos.
- **c (parpadeo con cámara quieta):** no la cumple nada. En los fotogramas de B2: NativeSR 0,88, `allNE` 1,36, `allE2` 1,24, vectores verdaderos del juego 1,13. En B3 (ajuste): DLSS sin composición 1,38 y con ella 1,52, contra 0,93 de NativeSR: el suelo es el propio DLSS, y arreglar la composición no basta. Van 4 intentos de 5.
- **De B3 se conserva** `sm=1 smT=10` (`Es`): parpadeo 1,49 → 1,45 y nada empeora; se eligió después de puntuar. **Se rechaza** la mezcla con historial (`tb`): `Ex` y `Efin` rompen d (fuego -2,9, cristal -2,3). `NEfin` también falla d, pero `allNE` ya la fallaba sin ella.
- **Sombra del HUD que cambia** (`allNE`): error 9-11 → 6,1-6,6 con `hr=6 hrg=96 hra=30` (5,58 antes del cambio); empeora algo el parpadeo quieto (1,55 → 1,60). Medido solo con `allNE` + `hr`.
- **Otros upscalers:** ninguno cumple a en movimiento con `allNE`, salvo FSR 4.1.1b (DLL no oficial), que falla b y d. FSR 3.1 falla b y d.
- **Error corregido por el verificador de B2:** el "paso 2" de B2 no cambiaba ningún píxel, así que no se probó allí. El "8,5 % de píxeles que se repiten" no se reproduce.
- El preset M solo se activa con la `nvngx_dlss.dll` local 310.9.16 y el nombre de exe del perfil de prueba; falta saber si un juego normal puede usarlo.
- Límite: escena sintética, 18 fotogramas por conjunto, sin tiempos y sin juegos.

**Sonda para juegos (`f3\gamevec`):** add-on pasivo aparte (`vecprobe.addon64`) y analizador. En el demo: 0 respuestas equivocadas en 9 grabaciones y 8 fallos provocados; se abstiene con la cámara quieta. Los umbrales se ajustaron con esas mismas grabaciones. El caso "HUD en capa propia" nunca apareció. Cargada sin grabar, coste dentro del ruido.

**Baldur's Gate 3, listo para empezar:**
- Copia de partidas y ajustes hecha y comprobada (116 archivos, SHA256): `f3\gamevec\bg3-backup-20261226`. Nada copiado todavía a la carpeta del juego; `bin` no contiene `dxgi.dll`, `ReShade.ini` ni la sonda.
- Pasos en `f3\gamevec\README-USE.md`: copiar los 4 archivos de `bg3-kit` a `bin`, sin OptiScaler; grabar con la cámara en movimiento, una tanda con DLSS Calidad (referencia) y otra con DLSS apagado y TAA; después borrar esos archivos y los que crean, y devolver los ajustes.
- Ajustes del usuario que hay que devolver: Medio, 1920x1080, 120 Hz, AntiAliasing=3, modo ventana. Partida: "Continuar" o "Sótano de los Zhentarim - 14 h 02 m".
- El juego mata su proceso al salir y no escribe `logger_shutdown`: esperar a `record_written` antes de cerrarlo. Había 5,5 GB de RAM libres con otra ronda en marcha.

**Lo que dijo el usuario en esta sesión:**
- Pantalla: usarla cuando haga falta sin esperar, aunque esté navegando; decir cuándo empieza y cuándo queda libre. P4j pide además avisar antes de abrir cada juego.
- FG por encima de x2 también en juegos reales, como en el demo.
- FSR 4 no oficial en la RTX 5070, autorizado en estas pruebas. Microsoft Edge si se abre un navegador.
- `..\E1.14f-notes\free-ram.ps1` pasa Mem Reduct y cierra solo su ventana de aviso.
- Ideas para los límites de E1.14f: dos prototipos hechos, sin verificar aparte ni integrar (`f3\limits\REPORT.md`): bordes del fotograma generado 22,19 → 23,17 dB (Opus 5.6 lo propone para f4), y elección de profundidad.

**Preguntas para el usuario, en la parada del punto 6:** si acepta el parpadeo con cámara quieta a cambio del detalle, ya que los vectores del juego tampoco cumplen c; si se gasta el quinto intento; si se adopta el ajuste de brillo `lf=24` (hasta +0,4 dB con el modelo de DLSS del controlador).

| Dónde leer | Datos |
|---|---|
| `..\E1.14f-notes\PROMPT-P4k.txt` y `PROMPT-P4j.txt` | prompt vigente y el que amplía |
| `f3\b3\REPORT-B3.md`, "Continue" | comandos para terminar B3 |
| `f3\b2\REPORT-B2.md`, `f3\b1\REPORT-B1.md` y `f3\BRIEF-B1.md` a `-B3.md` | métodos, tablas y encargos |
| `f3\gamevec\REPORT-V1.md` y `README-USE.md` | sonda y uso en un juego |
| `f3\b2-check\VERDICT-B2.md` | veredicto de la verificación de B2 |
| `f3\research\REPORT.md` | AeonSR, EDAA, FrameWarp, ANR, NVIDIA, AMD, Intel y licencias |
| `..\E1.14f-notes\comparativas\demo\` | imágenes `f3_b1`, `f3_b2` y `f3-limites` |
| Mapa, "E1.14f - Ronda de diagnostico..." | cierre de la comparativa y límites |

Rutas `f3\...` relativas a `..\E1.14f-notes`. Datos grandes: `f3\b1` unos 110 GB en disco (`b1\vec`, 86), `b2` unos 13, `b3` 21 (`b3\vec`, 12 GB, se puede regenerar), `gamevec\recs` unos 8, `f2` 65 (el usuario pidió conservar los de f2). `f3\b2-check\data` contiene enlaces de carpeta hacia `b2\data`: un borrado recursivo ahí podría llevarse los datos de B2.

## Traspaso T4j (2026-12-26, sesión `869a904b`, Opus 5.6; recibido y aplicado en parte): historia; lo vigente es T4k

**Dónde estamos:** parte 1_B. Cerrado y subido: banco de escenas grupo 1 (app `b07096ab`, demo `26f5bda`) y FG por encima de x2 (app `c1110754`, demo `2ae7b565`). Ninguna prueba, worker ni proceso nuestro en marcha, salvo una segunda copia de Mem Reduct que el usuario puede cerrar.

**Actualización (2026-12-26, sesión siguiente):** pasos 0, 1 y 2 de P4j hechos; la comparativa y la ronda de diagnóstico están cerradas (mapa, "Ronda de diagnostico"). Sigue el paso 3, con `..\E1.14f-notes\f3\BRIEF-B1.md`. Ronda B1 hecha y verificada (supera a NativeSR + EASU; falla el parpadeo con cámara quieta), ronda B2 hecha y verificada (versión para cualquier juego: 3 de 4 condiciones), ronda B3 (`f3\BRIEF-B3.md`) y sonda para juegos (`f3\gamevec`) en marcha. En B1 se probó también la mejora i) (copias de la imagen antes y después de lo transparente; `research\REPORT.md`, sección 8). FG por encima de x2 autorizada también en juegos reales (usuario, 2026-12-26). Prototipos para los límites de E1.14f (bordes y elección de profundidad), sin integrar: `..\E1.14f-notes\f3\limits\REPORT.md`. El párrafo siguiente es historia.

**Sin commit, no perder (nada de `git checkout`, `restore`, `clean` ni `stash pop`):** código de la comparativa, solo en el demo: `donut/src/app/dx11/DeviceManager_DX11.cpp` (`tearing`), `ngx_dlss_demo/DemoMain.cpp` (`quality=`, `sr_render`), `ngx_dlss_demo/SceneBench.cpp` (`layers=`), `dx11-diagnostic-harness-V3.ps1`, `harness/Harness.Cases.ps1`, nuevos `harness/Harness.Compare.ps1` y `Harness.CompareLib.ps1`. Probado: caso `compare` PASS (`run-20261226-053621`), 7/7 fallos provocados, banco 41/41 (`run-20261226-054241`). Falta: congelar, pasada de cierre, mutaciones generales, golden, esquema, lectura de logs y double-check. También hay documentos sin commit en los dos repos. El add-on no cambió desde `c1110754`.

**f3 parada y reabierta por el usuario.** Con vectores propios no superó a NativeSR + EASU (28,08 dB en movimiento / 27,94 quieta): DLSS (modelo del controlador, no la DLL local) 27,41 / 26,33 y FSR 3.1 con máscara 28,11 / 27,47. Pistas medidas con DLSS: vectores cero con la cámara quieta dan 28,83 (el método no reconoce la cámara quieta); el HUD dentro de la entrada cuesta 0,75 dB, y el color LDR en vez de lineal + HDR + autoexposición, 0,81 (ambas medidas con cámara quieta y vectores verdaderos). Con ese color, en movimiento sigue 0,17 dB por debajo. Techo con los vectores de un juego y ese color: +0,80 / +1,67. DLSS ignoró la máscara. Las condiciones c (parpadeo con cámara quieta) y d (partículas, fuego) tampoco las cumple DLSS con vectores verdaderos.

**Hallazgos de la investigación (leídos, sin ejecutar):** AeonSR (MIT) usa flujo óptico propio, ajuste de cámara con profundidad y jitter, y no aumenta los FPS; EDAA (MIT) lee la cámara de los constant buffers y resuelve antes del HUD; FrameWarp (GPL-3.0) dice que en Baldur's Gate 3 toma profundidad y vectores del DLSS del juego y el HUD de una capa propia. ANR solo ofrece FG hoy y se instala en `OptiScaler/custom/`, la vía `dlssg+custom`.

**Propuestas y decisiones del usuario (2026-12-26):** corregir y reintentar antes de descartar, y preguntarle si algo parece imposible; detector de cámara quieta; ronda de diagnóstico con las escenas nuevas; pruebas con y sin V-sync; f3 con los vectores del juego (opción 1, aprobada); opciones de HUD y mira, con HUD y mira sin escalar en Rendimiento y Ultra rendimiento; investigar ANR, ILION, noexcuse-fg, OptiScaler y los optical flow públicos; probar en juegos reales cuando haga falta. Ampliación exacta x2 / x3 y redibujado del HUD: idea de Opus 5.6.

**Decisiones del usuario al revisar P4i (2026-12-26, segunda tanda):**
- HUD "tal cual" en Rendimiento y Ultra rendimiento: aprobado (intacto; si no, redibujado a la resolución final; si no, píxeles exactos x2 / x3).
- Tope de 240 FPS del demo: se quita (`tearing`) solo al medir velocidad o latencia; en lo demás se conserva.
- V-sync apagada contra encendida, y ronda de Probe diagnostics con las escenas nuevas: aprobadas.
- Parpadeo con cámara quieta y partículas: intentar arreglarlos, mirando también a AMD e Intel. Con los vectores del demo, en Calidad (PSNR de partículas en movimiento / quieta; parpadeo de la escena con cámara quieta, medida aproximada): NativeSR + EASU 30,9 / 31,1; 0,93. DLSS 31,4 / 31,1; 1,28. XeSS 24,0 / 32,3; 1,45. FSR 3.1 24,1 / 20,8; 1,72. Ninguno lo resuelve entero.
- AeonSR, EDAA y FrameWarp como motores elegibles: después de la solución propia, al final de 1_B.
- HUD y mira: selector Automático / Separados / En la imagen final; filtro de definición que se suma (RCAS, CAS, NIS, Anime4K, xBR); método propio o la lista aprendida de OptiScaler, mejorada.
- Volcados de f2 (65 GB): se conservan; recordárselo al cerrar 1_B.

- **Decisiones y propuestas del usuario al empezar P4j (2026-12-26, tercera tanda; redactadas por Opus 5.6):**
  - **Nivel de calidad de NativeSR (propuesta):** meta "casi perfecta" por defecto y, si se puede, niveles más baratos (idea del usuario: 99,99 % / 66 % / 50 %). Se decide con el coste medido en f3. Un porcentaje no se puede medir en un juego: los nombres serían Alta, Media y Baja. Mínimo que pide: acercarse al mejor de la tabla.
  - **Persistencia de lo aprendido sobre HUD y mira (aprobada):** en disco por defecto, en la carpeta `OptiScaler` del juego, por juego y resolución; subopción "Solo esta sesión", que aprende de nuevo cada vez. Nombre de trabajo del usuario: "NativeSR FG Create List". Activa por defecto solo si HUD y mira no se pueden separar.
  - **V-sync:** a criterio de Opus 5.6 en las pruebas de velocidad o latencia, junto con el tope de 240 FPS.
  - **"FrameWarp"** es el add-on de xPoiler (GPL-3.0), no Reflex 2. **NVIDIA Reflex 2 Frame Warp:** sin SDK oficial encontrado el 2026-12-26; no se implementa hasta que NVIDIA publique el código y el usuario lo apruebe. Mencionarlo al cerrar 1_B.
  - **xBR:** licencia MIT comprobada en las cabeceras de xBR-lv2, xBR-lv3, super-xBR y xBRZ-freescale (Hyllian) del repositorio `libretro/slang-shaders`; ScaleFX (Sp00kyFox), también MIT, queda como alternativa propuesta por Opus 5.6.
  - **FSR 4 no oficial en las pruebas (autorizado por el usuario, 2026-12-26):** se puede usar en f3 en la RTX 5070 aunque AMD no lo admita. Candidatas, en la carpeta de DLL del usuario: INT8 4.0.2d (SHA256 `0E60F2FF9130...`), INT8 4.0.2c con arreglo RDNA2 (`C7720BC16BED...`) y 4.1.1B (`0DD77D9C78D1...`), sin firma. Se copian, nunca se suben al repo; resultado aparte, con la etiqueta "DLL no oficial". Sin probar todavía. Es DX12: necesita el puente DX11 a DX12.
  - **Vídeos de YouTube:** el usuario acepta `kimtaeyoon83/mcp-server-youtube-transcript` (MIT). Código leído el 2026-12-26, sin instalar ni usar: la comprobación automática de permisos bloqueó su ejecución. El vídeo se ve en el navegador del usuario.

**Comprobado en el código para esas opciones:** la lista de OptiScaler (`FG Create List` / `FG Use List`; `_captureList` en `OptiScaler/hudfix/Hudfix_Dx11.*` y `Hudfix_Dx12.*`) guarda identificadores de texturas aceptadas como imagen sin HUD, no píxeles; se quitan cuando la textura se recrea y no se guardan en el `.ini`. Falta comprobar que la versión DX11 funciona en el add-on. OptiScaler es GPL-3.0, compatible con FrameWarp (GPL-3.0) y con AeonSR y EDAA (MIT); EDAA está hecho para Elite Dangerous.

| Dónde leer | Datos |
|---|---|
| Mapa, "Comparativa del demo" y "Frame generation por encima de x2" | resultados y límites |
| Plan, "E1.14f", f2, "Resultado" | ensayos A, A2 y A3 |
| `..\E1.14f-notes\f2\REPORT-A.md`, `-A2.md`, `-A3.md`, `BRIEF-A3.md` | método, trampas (fence D3D11.4) y las 4 condiciones |
| `..\E1.14f-notes\compare-demo\REPORT.md`, `table.csv`, `compare.ps1` | comparativa y cómo repetirla |
| `..\E1.14f-notes\close-mfg\step.sh`, `post-part.sh` | pasada de cierre por tramos |
| `..\E1.14f-notes\PROMPT-P4j.txt` y plan, sección 9 | prompt P4j literal |

Los volcados de `..\E1.14f-notes\f2` ocupan 65 GB: el usuario decidió conservarlos (2026-12-26).

## Traspaso T4h (2026-12-26, sesión `2fdea951`, Opus 5.6): historia; lo vigente es T4j

**Actualización (2026-12-26, sesión siguiente a `2fdea951`, Opus 5.6): banco de escenas, grupo 1, cerrado.** Mutaciones generales: 179/179 mueren, controles 19/19, mismos motivos de fallo que en el cierre de f1. Resultados en el mapa, "Banco de escenas del demo, grupo 1: Cierre". Los pasos 1 a 5 de abajo son historia. Siguiente: DLL de la comunidad para XeFG y FSR-FG por encima de x2 (pedido del usuario del 2026-12-26; plan, "XeFG en NVIDIA"; archivos en `..\E1.14f-downloads\`) y la comparativa del demo.

**Actualización 2 (2026-12-26, sesión `869a904b`, Opus 5.6): FG por encima de x2, cerrada en el demo.** XeFG (realdody) y FSR-FG (DLSS Enabler) a x4 real, 226 → 903 y 225 → 901 FPS; DLSS-G igual. Detalle y límites en el mapa, "Frame generation por encima de x2"; scripts en `..\E1.14f-notes\fg-mfg\phase2.ps1` y `close-mfg\step.sh` (pasada de cierre por tramos, con Mem Reduct entre pruebas si falta RAM). Comparativa del demo: medida (mapa, "Comparativa del demo"); su codigo, solo del demo y sin commit, sin cerrar. f2: ensayos A, A2 y A3 hechos fuera del repo; el upscaling temporal con vectores propios no supera a NativeSR (plan, "f2", Resultado). **f3 parada: decide el usuario.**

**Dónde estamos (al escribir T4h):** parte 1_B, rama `1B_Add-on_x64_DX9-DX12_Vulkan` en los dos repos. E1.14f1 (NativeSR) cerrada, subida (app `e4519886`, demo `5c62f95`) y con el visto bueno del usuario. **Banco de escenas, grupo 1: programado, revisado y congelado, pero SIN cerrar y con el código SIN commit** en los dos árboles. No usar `git checkout`, `restore`, `clean` ni `stash pop`. Pausa pedida por el usuario tras compactarse la conversación. No queda ningún proceso nuestro de pruebas abierto.

**Congelado (10 archivos, `..\E1.14f-notes\close-bench\freeze.sha256`; comprobado intacto tras parar).** App: `link_images.py` (nuevo), `optimize_runs.py`, `unified-dx11-harness.ps1`. Demo: `dx11-diagnostic-harness-V3.ps1`, `harness/Harness.Cases.ps1`, `harness/Harness.SceneBench.ps1` (nuevo), `ngx_dlss_demo/CMakeLists.txt`, `DemoMain.cpp`, `SceneBench.cpp` y `SceneBench.h` (nuevos). El C++ del add-on no cambió desde f1. También hay cambios sin commit en `CLAUDE.md`, `SKILL.md`, el mapa y los dos README: van en el commit de cierre.

**Pasada de cierre del banco (única, sobre el congelado; `close-bench\results.txt`):**

| Paso | Resultado | Corrida |
|---|---|---|
| Banco de escenas, con capas de depuración | 41/41 | `run-20261225-233155` |
| NativeSR, con capas | 40/40 | `run-20261225-233606` |
| Menú, con capas | 22/22 | `run-20261225-235507` |
| FG con PresentMon | 7 PASS + 2 ONLY_X2 | `run-20261226-000435` |
| Visible (2), eval, observadores (2), core-init, lifecycle (3/3), census | todo PASS | `run-20261226-001308` a `-002000` |
| Regresión, 10 pasos | OK, suite 18/18 | `regression-20261226-002207.md` |
| Suite con upscaler activo | 18/18 | `run-20261226-003019` |
| Fallos provocados del banco | 61/61 detectados | `bench-mutations.log` |
| Suite de mutaciones general | **SIN HACER** (parada nada más empezar, por la pausa) | `mutations.log` vacío |

Sin hacer todavía: golden, esquema, lectura de logs, sección del mapa y double-check. Por eso no se puede dar por cerrado.

**Para cerrar el banco, en este orden:**
1. `bash ../E1.14f-notes/close-bench/close-rest.sh`, en segundo plano. Salta lo que ya está bien y hace solo las mutaciones generales (CPU, sin pantalla; en f1 tardaron unos 8 minutos: 179/179 y 19/19 controles). Comprueba el congelado antes y después. No editar código antes: cualquier cambio obliga a repetir la pasada. Script nuevo: sintaxis comprobada, nunca ejecutado.
2. `bash ../E1.14f-notes/close-bench/post.sh`: golden del ciclo, esquema y lectura de logs contra los mismos pasos del cierre de f1. También con la sintaxis comprobada y **nunca ejecutado**. El banco no tiene referencia anterior (sale `base=NONE`). Explicar lo que destaque.
3. Mapa: sección nueva del banco con resultados y los límites de abajo; después `check_map_table.py`.
4. Sincronizar plan, este archivo, los dos README, `CLAUDE.md` (orden) y `SKILL.md` (selector `-SceneBenchOnly`, con `-SceneBenchCase` y `-SceneBenchReference`).
5. Double-check (2 Sonnet y como máximo una ronda de repaso), commit y push en los dos repos (HOW TO III), memoria.

**Números del banco para el mapa** (desplazamiento medio en px x/y; error de imagen sin vectores → con los vectores verdaderos; medidos por el worker antes del congelado: confirmarlos con la corrida de cierre):

| Cámara | Horizontal | Vertical | Diagonal 1 | Diagonal 2 |
|---|---|---|---|---|
| Paneo | 3,18/0 (5,67 → 1,42) | 0/2,99 (5,66 → 1,56) | 3,10/3,10 (6,59 → 1,75) | 3,27/3,27 (6,87 → 1,81) |
| Giro | 30,9/0 (14,51 → 1,98) | 0/25,8 (11,86 → 1,70) | 26,9/25,8 (14,46 → 1,93) | 26,8/25,7 (21,60 → 2,00) |

**Límites del banco:** las luces, cables y pared del banco no proyectan sombras; las "vigas" parecen columnas; las llamas son discos con dibujo; la letra del HUD es propia y tosca; la zona `light_changed` es aproximada y solo vale si render = pantalla; la referencia de B1 es el demo anterior más una sonda de captura; sin banco, un píxel de una escena quieta puede variar entre corridas (orden de dibujo). B4 está justo en la viga aleatoria (0,845 con máximo 0,85; las corridas son idénticas byte a byte): si cambia esa escena, reajustarlo. B4 se salta algunas escalas en cristal y HUD móvil en el fotograma 45. El arreglo 11 de la revisión en frío (píxeles que destapa la barra de vida) detecta su fallo provocado, pero su recuento nuevo no se ejecutó contra el programa viejo. Unos 770 MB por corrida completa.

**Después, en el orden aprobado por el usuario:** comparativa del demo (`compare-PLAN.md`) → f2 → f3 (debe mejorar a f1; si no, decirlo y parar) → Baldur's Gate 3 → **enseñar capturas y números y esperar su visto bueno** → latencia de NativeSR → alcance de E1.14e2 (enseñarlo antes de programar) → grupo 2 del banco → f4 (visto bueno) → c → d → f5 → E1.15 (Resident Evil Requiem solo ahí, DX12) → recordar 1_C.

**Decisiones del usuario de esta sesión:**
- Visto bueno a f1 y luz verde para lo que haga falta; puede usarse y controlarse el PC. Se le avisa cuando haga falta la pantalla y cuando quede libre.
- Comparar NativeSR con el DLSS, FSR o XeSS propio del juego en latencia e imagen, en Calidad (67 %) y Ultra rendimiento (33 %). Si no hay Ultra rendimiento, usar Rendimiento (50 %); aplicarlo entonces a todos en esa comparación es interpretación de Opus 5.6. Comprobar el tamaño real de render leyéndolo, no por el nombre del modo.
- Se pueden usar sus partidas guardadas. Por las reglas del proyecto: copia previa, sin guardar encima ni borrar, y restaurar.
- Cámara: paneos horizontales, verticales y diagonales en todas las medidas de movimiento, con error por dirección.
- Álbum de imágenes `harness-runs\_imagenes\`: enlaces duros con nombre `run-<fecha>-<hora>-<descripción>.png`. Las comparativas se guardan en `..\E1.14f-notes\comparativas\demo\` y `\baldurs-gate-3\` como `run-<fecha>-<hora>-comparacion-<qué>.png` y entran con `link_images.py --comparisons`. Son la propia evidencia: no editarlas ni borrarlas.

**Baldur's Gate 3:** `bin\bg3_dx11.exe`; trae `nvngx_dlss.dll`, `libxess.dll` y `libxess_dx11.dll`; no hay DLL de FSR aparte (mirar el menú). Ajustes del usuario que hay que devolver: Medio, 1920x1080, 120 Hz, AntiAliasing=3. Partida candidata: "Sótano de los Zhentarim - 14 h 02 m". Datos en `%LOCALAPPDATA%\Larian Studios\Baldur's Gate 3`.

**Sonda de flujo óptico para f2 (RTX 5070, API 5.0):** la sesión y la inicialización funcionan directamente desde D3D11, también a 1920x1080 con rejilla 1, ida, vuelta y coste. Sin probar: ejecución, tiempo, precisión y sincronización.

**Avisos:** las pruebas del demo usan la pantalla y el ratón. Una sola prueba de GPU a la vez y unos 2,5 GB de RAM libres. No juntar en un comando de consola una orden de borrado (ni un `del` de Python) con el texto `harness-runs`: el hook lo bloquea. `PresentMon_x64.exe` (servicio), Steam, NVIDIA Overlay y VS Code son del usuario: no cerrarlos.

| Dónde leer | Datos |
|---|---|
| `..\E1.14f-notes\close-bench\` | Pasada: `results.txt`, `freeze.sha256`, `close-rest.sh`, `post.sh` |
| `..\E1.14f-notes\BRIEF-bench.md`, `bench-REPORT.md`, `bench-cold-review.md` | Encargo, lo hecho y las 12 correcciones |
| `..\E1.14f-notes\BRIEF.md`, "Scene bench: FINAL LIST" | Grupos 1 y 2 del banco |
| `..\E1.14f-notes\bench-pictures\` | Imágenes de cada efecto y de los vectores por dirección |
| `..\E1.14f-notes\compare-PLAN.md` | Plan de las comparativas (demo y Baldur's Gate 3) |
| `..\E1.14f-notes\f2-RESEARCH.md`, `nvof-probe\` | Investigación y sonda para f2 |
| Mapa, "E1.14f1 - NativeSR: Cierre" | Resultados y límites de f1 |
| Plan, "E1.14f" y sección 9 | Partes, comparativa, paneos; prompt vigente P4h |
| `~\.claude\projects\C--Users-USER-Documents-Optiscaler-as-ReShade-Addon-OptiScaler-as-ReShade-Addon-32-64bits\2fdea951-c18b-4579-a16e-b4da34e73c85.jsonl` | Conversación completa de esta sesión |

**Prompt para la sesión nueva (P4h, vigente):**

```text
Continúa E1.14f (juegos DX11 x64 sin upscaler propio). Lee CLAUDE.md, tu memoria, STAGE1_HANDOFF-NEXT_STEPS.md, empezando por "Traspaso T4h", y la sección "E1.14f" de ARCHITECTURE_PLAN.md. Siguen vigentes el objetivo, las partes y las reglas de cierre del prompt P4f (plan, sección 9). Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku), la skill stage-harness y matta-prove-it-loop. Trabaja solo en la rama 1B_Add-on_x64_DX9-DX12_Vulkan.

E1.14f1 está cerrada, subida y con mi visto bueno. El banco de escenas (grupo 1) está programado y congelado, sin commit: ciérralo con los pasos de T4h, sin tocar el código antes (mutaciones generales, lectura de logs, mapa y documentos, double-check, commit y push en los dos repos).

Después, en este orden: comparativa del demo de NativeSR contra nativo, estirado de Windows, DLSS, FSR 3.1 y XeSS, en Calidad y Ultra rendimiento (si no hay Ultra rendimiento, usa Rendimiento), con recortes rotulados; f2; f3; y Baldur's Gate 3 en Ultra con mis partidas guardadas. Prueba los paneos de cámara horizontales, verticales y diagonales. Enséñame capturas y números y espera mi visto bueno. Luego latencia, E1.14e2 (enséñame el alcance antes de programarla), grupo 2 del banco y f4, y vuelve a esperar mi visto bueno. Puedes usar y controlar el PC; avísame cuando necesites la pantalla y antes de abrir Baldur's Gate 3.
```

## Traspaso T4g (2026-12-25, sesión `4027c7a9`, Opus 5.6): historia; lo vigente es T4h

**Actualización (2026-12-25, sesión siguiente a `4027c7a9`, Opus 5.6): E1.14f1 cerrada en el demo.** Suite general de mutaciones 179/179 con 19/19 controles, congelado intacto, logs leídos por script contra su referencia. El commit de cierre es el que contiene esta línea. Resultados y límites: mapa, "E1.14f1 - NativeSR: Cierre". **Visto bueno del usuario recibido el mismo día** (paso 6). En marcha: banco de escenas del demo, grupo 1 (encargo en `..\E1.14f-notes\BRIEF-bench.md`, solo en el árbol del demo, sin commit hasta cerrarlo). Propuesta del usuario del mismo día: comparar latencia e imagen de NativeSR con los upscalers propios del juego (plan, "E1.14f", "Comparativa de latencia e imagen"). Lo que sigue sobre cerrar f1 queda como historia.

**Dónde estamos:** parte 1_B, rama `1B_Add-on_x64_DX9-DX12_Vulkan` en los dos repos. E1.14e1b cerrada y subida (app `d2305710`, demo `821dd33`). **E1.14f1 (NativeSR, escalado espacial) terminada de programar y congelada, pero SIN cerrar y con el código SIN commit** en los dos árboles. No usar `git checkout`, `restore`, `clean` ni `stash pop`. Pausa pedida por el usuario tras compactarse la conversación. No queda ningún proceso nuestro abierto.

**Pasada de cierre de f1 (única, sobre el congelado; `..\E1.14f-notes\close\results.txt`):**

| Paso | Resultado | Corrida |
|---|---|---|
| NativeSR, con capas de depuración | 40/40 | `run-20261225-193136` |
| Menú, con capas | 22/22 | `run-20261225-195036` |
| FG con PresentMon | 7 PASS + 2 ONLY_X2 | `run-20261225-200004` |
| FG solo log | 1 PASS + 8 PASS_LOG_ONLY (lo esperado sin PresentMon) | `run-20261225-200836` |
| FG con capas | 7 PASS + 2 ONLY_X2 | `run-20261225-201551` |
| Visible (12 variantes), eval (4), observadores (2), core-init, lifecycle (3/3), census | todo PASS | `run-20261225-202424` a `-204123` |
| Regresión, 10 pasos | OK, suite 18/18 | `regression-20261225-204330.md` |
| Suite con upscaler activo | 18/18 | `run-20261225-205144` |
| 4 corridas de fallos provocados de E1.14b2 (`CL-*`) y 12 de N6 | cierre limpio, código 0 | `..\E1.14e1b-notes\runs`, `..\E1.14f-notes\runs` |
| Mutaciones de NativeSR | 33/34 en la pasada; `bgra` sobrevivió por un error de la propia mutación (no cambiaba nada). Corregida y repetida: detectada, y también la nueva `bgra-colour` | `close\bgra-rerun.txt` |
| Suite de mutaciones general | **SIN TERMINAR** (parada por la pausa) | `close\mutations.log` vacío |

Corridas anteriores conservadas: `run-20261225-190610` (39/40; una barra de micrófono de otro programa tapaba el demo) y `run-20261225-192644` (incompleta; se movió el ratón).

**Números de N6 de la pasada** (1280x720 a 1920x1080, V-sync off, monitor a 120 Hz; tabla completa en `close\n6-table.txt`):

| Modo | FPS libre | Latencia de pantalla libre (ms) | FPS con carga | Latencia con carga (ms) |
|---|---|---|---|---|
| Nativo 1920x1080, sin add-on | 240 | 8,18 | 92 | 16,87 |
| Add-on en Off, flip | 240 | 8,16 | 180 | 9,84 |
| Add-on en Off, blt | 610 | 9,79 | 185 | 18,15 |
| NativeSR EASU | 625 | 0,75 | 189 | 7,24 |
| NativeSR bilineal | 606 | 0,67 | 191 | 7,12 |
| NativeSR 1:1 | 622 | 1,18 | 92 | 12,50 |

El escalado EASU cuesta unos 0,10 ms de GPU. Avisos: con V-sync apagada NativeSR presenta con tearing y parte de la mejora viene de ahí; la métrica va del Present a la pantalla, no es latencia de entrada. Imagen contra el nativo: solo +0,1 a +0,3 dB sobre el estirado normal en movimiento, y el HUD no mejora. f1 es la base; la calidad debe venir de f3.

**Para cerrar f1, en este orden:**
1. `bash ..\E1.14f-notes\close\close-rest.sh` (suite de mutaciones, solo CPU, no usa la pantalla; comprueba antes y después que el congelado no cambió). No editar código antes: el congelado sigue intacto (22 archivos, `close\freeze.sha256`) y cualquier cambio obliga a repetir la pasada.
2. Adaptar `..\E1.14e1b-notes\close\post.sh` a f1 y ejecutarlo: golden del ciclo (`run-20261225-204330`), esquema y lectura de logs con referencia (las corridas buenas del cierre de E1.14e1b). Explicar lo que destaque.
3. Mapa, sección "E1.14f1 - NativeSR": sustituir los números viejos por los de arriba, añadir los límites y F1-F15 (`f1-FIX-B-REPORT.md`), quitar "antes del congelado; sin double-check". Después `check_map_table.py`.
4. Sincronizar plan, este archivo, los dos README, `CLAUDE.md` (orden) y `SKILL.md` (selector `-AddonNativeSROnly`). La nota de luces estáticas y dinámicas del banco de escenas ya está en el plan.
5. Double-check, commit y push en los dos repos (HOW TO III).
6. Enseñar al usuario capturas y números (recortes en `run-20261225-193136\results\nsr-hud\`) y **esperar su visto bueno**.

**Después:** banco de escenas en el demo (grupo 1 antes de f2; grupo 2 antes de f4) → f2 → f3 (visto bueno) → latencia de NativeSR → E1.14e2 (enseñar el alcance antes de programar) → f4 (visto bueno) → c → d → f5 → E1.15 → recordar 1_C.

**Límites conocidos de f1:** Alt+Enter no hace nada con NativeSR; sin probar o sin soporte: DPI distinto de 100 %, HDR/FP16, segundo monitor, cambio de monitor, MSAA, raw input, WM_POINTER, juego que recrea su dispositivo y juegos reales. NativeSR se niega si hay frame generation pedida (hasta f4).

**Avisos para la sesión nueva:** las pruebas de f1 y de FG usan la pantalla y el ratón de verdad: pedir al usuario que no toque nada, ni el dictado por voz. Hace falta RAM libre (unos 2,5 GB); compilar aparte de la pasada. Al parar una tarea, comprobar que no queden procesos propios. `PresentMon_x64.exe` (servicio), Steam y NVIDIA Overlay son del usuario: no cerrarlos. Bash vuelve solo a la carpeta del proyecto: usar rutas absolutas.

| Dónde leer | Datos |
|---|---|
| `..\E1.14f-notes\BRIEF.md`, "Scene bench: FINAL LIST" | Banco de escenas aprobado, con luces fijas y dinámicas |
| `..\E1.14f-notes\BRIEF-f1.md` | Encargo de f1, N1 a N10 y A1 a A14 |
| `..\E1.14f-notes\f1-REPORT.md`, `f1-FIX-A-REPORT.md`, `f1-FIX-B-REPORT.md`, `f1-COLD-REVIEW.md` | Lo hecho, lo provocado, lo que quedó como límite |
| `..\E1.14f-notes\close\` | Pasada: `results.txt`, `n6-table.txt`, `nsr-mutations.log`, `bgra-rerun.txt`, `close-rest.sh`, `freeze.sha256` |
| Mapa, "E1.14f1 - NativeSR: Cierre" | Resultados y límites del cierre |
| Plan, "E1.14f" y sección 9 | Partes f1 a f5, latencia, XeFG; prompt vigente P4g |
| `~\.claude\projects\C--Users-USER-Documents-Optiscaler-as-ReShade-Addon-OptiScaler-as-ReShade-Addon-32-64bits\4027c7a9-7bac-48a3-af53-fbbc52237200.jsonl` | Conversación completa de esta sesión |

## Traspaso T4f (2026-12-25, sesión `1b19b2e7`, Opus 5.6): historia; lo vigente es T4h

**Actualización (2026-12-25, sesión `4027c7a9`, Opus 5.6): E1.14e1b cerrada** en el demo, con F1-F7 y lo hallado después provocado y corregido; pasada de cierre única sin fallos (menú 22/22). El commit de cierre es el que contiene esta línea. Resultados y límites: mapa, "E1.14e1b - Cierre". Sigue E1.14f1 (encargo en `..\E1.14f-notes\BRIEF-f1.md`). Lo que sigue sobre cerrar E1.14e1b queda como historia.

**Dónde estábamos:** parte 1_B, rama `1B_Add-on_x64_DX9-DX12_Vulkan` en los dos repos. E1.14b2 cerrada (app `747b80b4`, demo `956fe05`). E1.14e1b (menú original) construida y en revisión, **sin commit de código**. No usar `git checkout`, `restore`, `clean` ni `stash pop`: el código solo está en los árboles de trabajo.

**Orden aprobado por el usuario:** cerrar E1.14e1b → E1.14f1 a f3 (upscaling en juegos sin DLSS, lo principal) → E1.14e2 → E1.14f4 (NativeFG) → E1.14c1 y c2 → E1.14d → E1.14f5 → E1.15 → último push de 1_B con la `dxgi.dll` corregida → recordar 1_C.

**Para cerrar E1.14e1b:**
1. Leer el informe del revisor en frío, `..\E1.14e1b-notes\breaker\REPORT.md`. Si está a medias, terminar lo que falte (T1 a T11, en ese archivo o en el encargo resumido abajo).
2. Ronda de arreglos (worker Sonnet), cada fallo provocado antes. **Lo primero: modo de prueba para cambiar x2 → x4 → x2 en caliente** (`BRIEF.md`, G1 a G5), con el menú abierto y cerrado y un cambio de tamaño en medio. Con la DLL oficial, XeFG llega solo a x2 en NVIDIA; FSR-FG, se espera x2.
3. Comprobación de imagen más estricta: el umbral 0,03 dejaría pasar un menú dibujado a medias.
4. Revisión del diff por el hilo principal, congelar, pasada de cierre (FG, visible, eval, regresión, suite activa, mutaciones, golden, esquema, higiene, lectura de logs), double-check, sección del mapa, commit y push en los dos repos.

**Resultado del revisor en frío (terminado, 2026-12-25): FAIL.** Informe completo en `..\E1.14e1b-notes\breaker\REPORT.md`. Por arreglar, provocando antes cada fallo:
- **F1 (crítico, 2 de 2):** abrir el menú antes de que DLSS haya funcionado cierra el juego (0xC0000005). Según el revisor, `KernelBaseProxy` no está iniciado cuando el menú consulta la gráfica. Afecta de lleno a E1.14f (juegos sin DLSS). Añadir un caso del harness sin DLSS.
- **F2 (alto):** cambiar de pestaña con "Press any key..." pendiente deja Insert sin cerrar y una tecla posterior pasa a ser la del menú.
- **F3 (medio):** Save Settings escribe en el `.ini` valores que el usuario no eligió (`Dx11Upscaler` auto -> fsr31, entre otros).
- **F4 a F7 (bajos):** sin aviso si el `.ini` es de solo lectura; tabla de `nvngx_dlssd` incorrecta; dos textos cortados en Status; rueda del ratón antes de comprobar el foco (F7, sin provocar).
- **T10 confirmado:** medio menú pasa la prueba de imagen; umbrales nuevos por zonas en el informe.
- **PASS:** T1, T2, T3, T4 (DLSS-G y FSR-FG; XeFG solo por una corrida anterior), T6, T7, T9, T11 (no lo causa esta sub-etapa). **UNVERIFIABLE:** T5, descarga en caliente. Sin probar: Proxy, Application Verifier, HDR/MSAA, juegos reales y FG x4.
- **Corrección:** el "14/14" del menú suma dos corridas: `run-20261225-052605` dio 12 PASS y 2 FAIL, y `-053200` repitió los fallidos. La pasada de cierre debe dar todo PASS en una sola corrida.

**Encargo del revisor (resumen):** T1 pérdida de foco y Alt+Tab; T2 Alt+Enter; T3 redimensionar arrastrando; T4 FG de DLSS y FSR con el menú; T5 descarga y recarga; T6 3 minutos abriendo y cerrando; T7 cursor; T8 Save Settings; T9 capturas de las ocho pestañas; T10 umbral del harness; T11 cuelgue tras `recreate_msaa` y fallo de "second".

**Binarios en revisión:** add-on b27 `64623790552e4228213e3f7ffe011177064ccbf329589b34ce40448fd0cedede`; demo `345c8a66d406de33e13eaa51e18a6119495aee253afff18a3d08622d147eb5dd`; `dxgi.dll` corregida `550d9cfb...`.

**Decisiones del usuario de esta sesión:** un solo panel a la vez (Insert, Home y botón); nombre "OptiScaler as ReShade Add-on" y botón en la pestaña y en Add-ons; un punto verde tiene que ser cierto; FG siempre x2 → x4 → x2 en caliente; su prueba en juegos, con mando, queda para la última sub-etapa; mientras, Claude prueba con el demo, Baldur's Gate 3 y How to Fish; motion vectors y jitter propios solo en E1.14f.

**E1.14c1 (Vulkan) en pausa:** copia en `..\E1.14c-notes\parked-2026-12-25` y `git stash` en los dos repos; quedan los puntos V1 a V9 de `..\E1.14c-notes\BRIEF.md`. Al recuperarlo hay que fusionar `dllmain.cpp`, `AddonPanel.cpp` y la lista de upscalers, que ahora está en `AddonSettings.h`.

| Dónde leer | Datos |
|---|---|
| `..\E1.14e1b-notes\BRIEF.md` | Encargo del menú y todos los añadidos (un panel, Detected, Home, nombre, G1-G5, P1-P6, M1-M4) |
| `..\E1.14e1b-notes\stages.md` y `options.md` | Corridas hechas y prueba de cada opción del menú |
| `..\E1.14e1b-notes\breaker\REPORT.md` | Informe del revisor en frío |
| Mapa, "E1.14e1b" y "E1.14b2 - Cierre" | Resultados y límites del menú y de la FG DX12 |
| Plan, "E1.14f" | Partes f1 a f5, latencia, XeFG por encima de x2, nombres del menú |
| `..\E1.14f-notes\BRIEF.md` | Borrador del encargo, lo leído de DLSS5-AIO y de los proyectos de XeFG |
| Plan, sección 9 | Traspasos y prompts; el vigente es P4f |

## Al volver (sesión `42aee7cd`, 2026-12-23, Opus 5.6): decisiones del usuario; 1_A y E1.14b2 cerradas; siguiente: E1.14c

- **Estado:** E1.14a y E1.14b1 cerradas; el commit de cierre de E1.14b1 es el que contiene esta línea. Al empezar la sesión, los dos repos estaban limpios y sincronizados y sin procesos del harness.
- **Aprobado, paso 1, descargas:** en `C:\Users\USER\Documents\Optiscaler_as_ReShade_Addon\E1.15-downloads\`, una carpeta por descarga, con URL, versión, SHA256 y firma; nunca al repo.
  - `marselas/Zombie-Direct3D-Samples` (GitHub, original, 2018, unos 230 MB, sin licencia indicada). Sustituye a `cnsuhao`, que es una copia de 2016. 28 proyectos DX9, 32 DX10 y 26 DX11; 87 de 88 revisados y los 87 tienen configuración x64. Trae librerías D3DX x64 en `lib\x64`: quizá no haga falta el DirectX SDK de 2010. Sin compilar.
  - NVIDIA SDK 10.5 (`https://developer.nvidia.com/w/SDK/10.5/direct3d/samples.html`, 29 zip DX10): los más pertinentes, a elección del modelo (`ScreenSpaceAO`, entre otros). x64 sin confirmar.
  - Comprobar versión de DX y x64 en los binarios, y compilar un ejemplo DX9 y otro DX10 en x64.
- **Paso 1, resultado (2026-12-23):** cada carpeta tiene su `DOWNLOAD_RECORD.txt`.
  - `Zombie` (commit `5f53dc2d`): los 88 proyectos tienen `Release|x64`; no hace falta el DirectX SDK de 2010. Se compila con `/p:PlatformToolset=v145 /p:WindowsTargetPlatformVersion=10.0.26100.0`; hubo que copiar `directx.ico` a `DXUT\Optional`.
  - Arrancan en x64, responden y cierran con código 0: `ShadowMap` (carga `d3d9.dll`), `BasicHLSL10`, `CubeMapGS` y `ShadowVolume10` (cargan `d3d10.dll`). `SoftParticles` (DX10) se cae con 0xC0000005 en su propio exe; causa sin investigar. Probados sin ReShade ni add-on.
  - NVIDIA SDK 10.5: `SoftParticles`, `HDRRendering` y `SolidWireframe` traen exes x86. Los proyectos (VS2005) de `SoftParticles` y `SolidWireframe` tienen x64, sin compilar; `HDRRendering`, solo Win32. `ScreenSpaceAO` no se puede descargar: el servidor redirige sobre sí mismo.
- **Paso 2, resultado (2026-12-23):** funcionan FSR 2.2.1, FSR 3.1.2 y DLSS 310.9.16. XeSS nativo exige hardware Intel. `dlssd` se cae en la DLL de NVIDIA, también sin el add-on: bloqueado. Detalle, corridas y límites: mapa, "E1.14a".
- **Perfil de NVIDIA para pruebas (aprobado por el usuario, 2026-12-23; se conserva):** solo para `ngx_dlss_demo.exe` y `optiscaler_rr_test.exe`, con las sustituciones de DLSS y Ray Reconstruction desactivadas; el perfil global no se toca. Herramienta y uso: `app-archive\nvidia-test-profile`. Copia previa de los ajustes, fuera del repo: `..\nvidia-settings-backup-2026-12-23.nvdrs`. Las corridas de E1.14a son anteriores al perfil. Con él, los presets de DLSS ya cambian la imagen (mapa, "E1.14b1").
- **DLL de repuesto del usuario:** memoria `borrowed-vendor-dlls` (copiar, no mover; las no firmadas de esa carpeta, autorizadas por el usuario el 2026-12-23: anotar SHA256 y no mezclar su resultado con el de las DLL oficiales).
- **Aprobado por el usuario (2026-12-23):** la Etapa 1 se divide en 1_A (mínimo entregable DX11) y 1_B (extensión con ReShade). Orden de esa fecha (1_B reordenada el 2026-12-25, ver T4f): E1.14b1 → E1.14e1 (alcance y prueba en Baldur's Gate 3 aprobados; ver el plan, E1.14e) → cierre de 1_A y rama `1B_Add-on_x64_DX9-DX12_Vulkan` → E1.14b2, E1.14e1b, c, d, E1.14e2, E1.15. Detalle: `ARCHITECTURE_PLAN.md`, "División de la Etapa 1".
- **Eficiencia, aprobado por el usuario (2026-12-23):** (1) revisar el código antes de congelar; (2) solo las mutaciones afectadas al desarrollar, la suite completa una vez al cierre; (3) `check_map_table.py` compara el mapa con los logs; (4) sesión nueva al cerrar 1_A, con traspaso. Orden: skill `stage-harness`, "Order of a closing". Plugins `superpowers` y `ralph-loop` apagados en todos los proyectos (usuario, 2026-12-23). Al cerrar 1_A: crear la skill personal `matta-prove-it-loop` (nombre y creación aprobados por el usuario, 2026-12-23).
- **Estado de E1.14e1 (2026-12-23, noche):** código S0-S5 y puntos R1-R9 de la revisión corregidos, revisados por el hilo principal, SIN congelar. El usuario aprobó las 5 ideas de prueba (2026-12-23) y la instalación de "Herramientas de gráficos" de Windows. Siguiente paso, en este orden: (1) revisor Sonnet en frío que intenta romper el código; (2) preparar y correr los detectores (capa de depuración de DirectX, Application Verifier; completos, porque cierra 1_A); (3) corregir provocando cada fallo; (4) congelar y una pasada de cierre; (5) referencia con supersampling; (6) mapa, `check_map_table.py`, double-check; (7) juegos reales del final de 1_A: Baldur's Gate 3 y uno o dos DX11 más; (8) commit/push; (9) `/code-review ultra` (lo lanza el usuario), skill `matta-prove-it-loop`, traspaso y sesión nueva. Juegos reales: solo a mitad y al final de cada etapa o parte (decisión del usuario). **Avance (23:40):** (1) hecho: revisor en frío, 274.000 tokens y 4,3 min, 5 fallos confirmados en el código (B1 recreación continua con resolución dinámica, B2 cierre del proceso con objetos vivos, B3 `SkipFirstFrames`, B4 parada definitiva, B5 falta de un cerrojo entre hilos); (2) Herramientas de gráficos instaladas, detectores en curso; después el worker corrige B1-B5 y para antes de congelar. Sin probar: descarga real de `_nvngx.dll`, recarga con NGX adoptado, carrera entre hilos (R2) y píxeles presentados. Notas: `..\E1.14e1-notes\` (encargo, etapas y corridas).
- **Avance E1.14e1 (2026-12-24, 00:42):** detectores corridos (notas en `..\E1.14e1-notes\stages.md`, "Detector results"). Capas de DirectX: todas las rutas PASS; por revisar, `fsr22` en DX11 da D3D11 ERROR #361 y #2097372 (x6201, run 234955). Application Verifier (120 s): base, `fsr31` y `dlss` limpios; `ffx_12`, `dlss_12` y `wait_idle` terminan en c0000005 dentro de `dxgi.dll` de ReShade (+0x1595df). Pila de la run 001449: `CreateFeature` -> `QueryVersionsDx12` -> `IdentifyGpu::updateD3d12Capabilities` -> `amdxc64` (consulta FSR4 a la iGPU AMD) -> ReShade. Un dispositivo D3D12 creado por el demo sin add-on no falla (001209). Causa de fondo y arreglo: pendientes. El worker está provocando los 5 fallos del revisor (B1-B5) antes de arreglarlos.
- **Estado E1.14e1 (2026-12-24, madrugada; superado por los puntos siguientes: binario `455e370f` y causa de la caída en ReShade):** worker terminado y revisión del hilo principal hecha, sin nada que bloquee; congelado, sin commit. Tabla completa: `..\E1.14e1-notes\stages.md`.
  - B1, B3, B4 (cierre de NGX y reintento de creación), B5 (contexto diferido) y la escala de exposición: fallo provocado, arreglado y repetido con PASS. B5 (dos hilos): se vio el solape, sin caída; ahora hay bloqueo. **Sin probar:** B2 (cierre del proceso; no se pudo provocar) y B4 al destruir dispositivo o swapchain.
  - D1 hecho: sin configurar nada arranca `fsr31` (010956). `fsr22` NO es respaldo en el add-on: si el elegido no carga se rechaza y queda la imagen original.
  - D2 sin arreglar: la librería precompilada `ffx_fsr2_api_dx11_x64.lib` crea `FSR2_LockStatus1/2` en `R16G16_FLOAT` y su HLSL las declara `unorm` (el GLSL oficial usa `rg16f`). No pasar la textura a UNORM: el valor llega a 2.0 y se recortaría. **Decisión del usuario (2026-12-24):** se deja como opción con el defecto documentado; recompilar la librería se intentará al final de la Etapa 1.
  - D3: el cierre con Application Verifier ocurre también sin que el add-on haga nada (010721): ReShade con la consulta del driver AMD. Omitir esa consulta no lo cura; propuesta no aplicada. El puente queda sin cubrir por Verifier.
  - Mutaciones afectadas 132/132, controles 26/26, Proxy rc=0.
  - **Congelado y pasada de cierre hecha (2026-12-24, 04:20-06:21):** 48 archivos sin cambios al final (`FREEZE_INTACT`); add-on `523c65de...57dd`, Proxy `713e6bbb...4f07`. Regresión `regression-20261224-052227.md` sin fallos (suite `052447`, 18/18), suite con `-AddonUpscaleActive` `053024` 18/18, golden `strict_diff=0` en ciclo y suite, mutaciones 289/289 con controles 42/42, higiene OK, esquema OK salvo `render_vary` (`043336`, `044417`, esperado). Todos los logs de las 75 corridas leídos por script contra referencia y a mano lo destacado; `logger_shutdown` limpio en todas menos las cuatro `exit_process` y las dos que abandonan el puente a propósito (`044802`, `044840`): ahí el add-on queda fijado en memoria y el dato sale de `addon_upscale_abandon_summary` (`dropped=0 file_write_failed=0 truncated=0` hasta ese momento; lo posterior no tiene recuento).
  - **Corridas con rc=1, todas explicadas:** `envwins` (`043023`), `no_copy` (`043857`) y `create_fail_once` (`044224`): el fallo se provoca y el harness no lo sabe; en el log el add-on hace lo esperado. `exit_process` (`043825`, `044917`, `044950`, `045022`): salida 0 y sin caída registrada en Windows, pero el log se corta sin `logger_shutdown`, igual que antes, así que su cierre limpio NO está verificado. `ev-xess` y `ev-dlssd`: límites de E1.14a. `ev-fsr21_12`, `ev-fsr22_12`, `ev-xess_12`, `ev-ffx1`: solo el fotograma 1920.
  - **Referencia supersampled hecha (paso 5; worker Sonnet, código revisado y tabla recalculada por el hilo principal):** con 64 muestras por píxel, las 10 variantes y el DLSS del demo superan a todos los escalados triviales en 120, 240, 480 y 960 y fallan en 1920, donde la cámara ya salió de Sponza y solo se ve cielo. Veredicto literal FAIL, sin ajustar nada. El control de la cámara del fotograma anterior no se rechaza y pasó a solo informativo después de verlo. Sin explicar: el error de 0.0002 a 0.0023 de los upscalers temporales sobre el cielo. Evidencia: `..\E1.14e1-notes\Q-table.md` y `tests-2026-12-24\Q\`.
  - **Repetición tras cambiar demo y harness (08:52-09:50):** `regression-20261224-085220.md` sin fallos, suites `085439` y `090015` 18/18, mutaciones 301/301, controles 45/45, `FREEZE_INTACT`. Evidencia: `..\E1.14e1-notes\close2-2026-12-24\`.
  - **Mapa:** sección "E1.14e1" insertada (2026-12-24). Doble verificación hecha (dos Sonnet): cifras correctas, siete frases corregidas; **el panel no se había ejercitado en el binario congelado**. Los juegos reales se hicieron después (siguiente punto).
  - **1_A cerrada (2026-12-24).** E1.14e1: app `041c517f`, demo `b1b7261`; ReShade corregida: app `25ae6506`, demo `b7e7f41`. El usuario descartó `/code-review ultra` (rechazado por tamaño dos veces) y confía en las pruebas propias. Skill personal `matta-prove-it-loop` creada en `~/.claude/skills/`. Sigue 1_B en la rama `1B_Add-on_x64_DX9-DX12_Vulkan` de los dos repos, empezando por E1.14b2. E1.14e1b: aprobada el 2026-12-25.
- **E1.14b2 cerrada (2026-12-25), en la rama 1_B; el commit de cierre es el que contiene esta línea.** Resultados y límites: mapa, "E1.14b2 - Cierre". (Orden vigente: T4f; E1.14e1b ya cerrada.) Seguía E1.14e1b (menú original; adelantada por el usuario el 2026-12-25) y después E1.14c (puente DX11→Vulkan), partida en c1 (upscalers, en pausa desde el 2026-12-25 con el código guardado fuera del repo; encargo en `..\E1.14c-notes\BRIEF.md`) y c2 (FG Vulkan). Encargo de E1.14e1b: `..\E1.14e1b-notes\BRIEF.md`. Notas de trabajo: `..\E1.14b2-notes\` (`BRIEF.md`, `stages.md`, `close\`). Cómo funciona: el add-on engancha la fábrica DXGI original por debajo de ReShade y devuelve `Dx11wDx12SC`. Apagado por defecto; se prueba con `OPTISCALER_ADDON_FG`.
- **Decisión del usuario (2026-12-24; propuesta de Opus 5.6), hecha:** FSR 3.1.2 (DX11) es el upscaler por defecto del add-on. FSR 2.2 sigue en el panel como opción, no como respaldo, y su defecto de formato queda documentado (D2, arriba). Prioridad fijada por el usuario: primero compatibilidad y funcionamiento completos en la RTX 5070; después, más variantes de upscaler; después, más APIs (1_B, Etapa 2).
- **E1.14f (idea del usuario; aprobada el 2026-12-25, con motion vectors y jitter propios):** que el add-on funcione en juegos SIN upscaler ni FG propios, localizando o creando profundidad y motion vectors ("NativeFG"). Orden aprobado: E1.14e1b → f1-f3 (upscaling, lo principal para el usuario) → e2 → f4 (FG) → c → d → f5 → E1.15. Detalle: `ARCHITECTURE_PLAN.md`, sección "E1.14f".
  - **Banco de escenas del demo (aprobado por el usuario, 2026-12-25; entre f1 y f2):** vigas regular y al azar, HUD con texto, partículas, fuego con y sin luz, sombras, cámara rápida y otras. Lista final: `..\E1.14f-notes\BRIEF.md`, "Scene bench".
- **E1.14e1b (idea del usuario, 2026-12-24; aprobada por el usuario el 2026-12-25; va en 1_B, antes de E1.14c por decisión del usuario):** botón en la pestaña de ReShade, o tecla Insert, que abra el menú original de OptiScaler. Viable (el menú ya se compila en el add-on); detalle en el plan, "E1.14e".
  - **Regla de pruebas de frame generation (usuario, 2026-12-25):** secuencia x2 → x4 → x2 en caliente en cada generador que lo admita (DLSS-G, XeFG, FSR-FG y los que se añadan). El máximo se lee de la biblioteca en ejecución; si no llega a x4, se usa el mayor disponible y se anota. Hasta esta fecha solo se había probado x2 (E1.14b2).
  - **Estado del árbol (2026-12-25):** E1.14e1b cerrada y subida en los dos repos.
  - **Pruebas en juegos (decisión del usuario, 2026-12-25):** la prueba del propio usuario, con mando, queda para la última sub-etapa. Hasta entonces prueba Claude con el demo y, cuando haga falta, con Baldur's Gate 3 (`bg3_dx11.exe`) y How to Fish (D3D11, sin DLSS propio), con copia de lo que se sustituya. Detalle: `..\E1.14e1b-notes\BRIEF.md`, P1-P5.
  - **Pendientes de la tarjeta "Detected" del menú (usuario, 2026-12-25):** repartidos entre E1.14c1, c2, d, e2 y Etapa 2; lista en `ARCHITECTURE_PLAN.md`, sección "E1.14e", punto E1.14e1b.
- **Fallo G1 hallado en Sons Of The Forest y corregido en el add-on (2026-12-24; provocado con modos nuevos del demo):** el tamaño de salida y la calidad se leían del bloque de evaluate, que la consulta de ajustes óptimos sobrescribe con el tamaño de render. Ahora manda la creación. Modos de demo `optimal_query` y `optimal_query_other`. Detalle y resultados de juegos: `..\E1.14e1-notes\games\RESULTS.md`. El add-on ya no es `523c65de`: es `455e370f` (incluye el segundo arreglo, del revisor en frío: consulta sin creación vista). **Pedido del usuario (2026-12-24):** la pausa del escalado al abrir un menú o inventario se trata como normal, solo INFO en los logs, sin cerrar nada (evento `addon_upscale_pause`; mapa, "Pausa del escalado"). Hecho y probado en el demo y en Sons Of The Forest; límites: un fallo grave (violación de acceso) dentro de una librería del fabricante aún puede cerrar el juego, y una pantalla de carga también cuenta como pausa. **Pasada de cierre definitiva hecha con `455e370f`:** `regression-20261224-120019.md`; resto en el mapa, "Pasada de cierre definitiva". Los dos juegos están terminados y restaurados; queda una partida de prueba en Sons Of The Forest (SinglePlayer/0186373143).
- **Reglas del usuario para juegos (2026-12-24):** sincronía vertical desactivada; usar siempre una partida guardada (si no hay, crearla, guardar y luego cargarla).
- **Caída del puente DX12 bajo Application Verifier (2026-12-24): causa demostrada, defecto de ReShade 6.8.** Al soltar un descriptor heap D3D12 lee su propio objeto ya borrado (`D3D12DescriptorHeap::Release`). No es la consulta a la GPU AMD, como decía la nota de las 00:42. Con una copia de prueba, los seis upscalers del puente evalúan bajo el Verifier hasta el fotograma 360 (o 603 en DLSS y Ray Reconstruction) y caen ahí; lo posterior queda sin cubrir. **Corregido (plan B, pedido del usuario):** el demo usa ReShade 6.8.0 modificado por nosotros (`550d9cfb`, clon en `..\reshade-fork`) y los seis pasan; la oficial está guardada en `..\reshade-official-6.8.0`. **Recordar al usuario al cerrar 1_B:** parte 1_C, pasar a ReShade 6.9.1 (`STAGE1_PLAN_1C-RESHADE_6.9.1.md`, con su prompt), en una rama propia; 1_B se cierra con la DLL corregida, que está subida en el demo (decisión del usuario, 2026-12-24). Avisar al autor de ReShade: solo si el usuario lo decide. Detalle: mapa, "Pasada de cierre definitiva".
- **Límites del puente y de NGX (mapa, "E1.14b1"):** tratados en E1.14e1; lo que sigue sin probar está en el mapa, "E1.14e1", Límites.
- **Aprobado y hecho:** criterio de imagen con referencia de supermuestreo, dando los resultados con los dos criterios (cuatro variantes fallan solo en el fotograma 1920).
- **Baldur's Gate 3:** el usuario dejó una partida lista; se reanuda con "Continuar". Está en modo ventana y se puede cambiar.
- **Ray Reconstruction:** `dlssd` nativo bloqueado, `dlssd_12` funciona. El SDK de NGX 310.9.16 y el programa mínimo están en `..\E1.14-downloads\ngx-dx11-minimal-test`.
- **Aprobado, paso 2:** E1.14a, con P4d. Fable-mode v6.6: workers y verificadores Sonnet, Opus donde lo dicte la skill, nunca Haiku.
- **Herramientas MCP:** el usuario desactiva `claude-artifacts`, `Claude Docs` y `context7` en `/mcp` (0 usos en 107 historiales).

**Dónde leer** (archivos vivos: por título; archivos que no cambian: por línea)

| Dónde | Datos |
|---|---|
| Este archivo, "Estado en vivo" | cierre de E1.14-prep, juegos x64 |
| `STAGE1_RESOURCE_MAP-NATIVE_ADD-ON_X64.md`, "E1.14a" | tabla en frío, causas, límites y lo que hereda E1.14b |
| Este archivo, "Casos por selector" y "Avisos" | selectores, controles, RAM |
| `ARCHITECTURE_PLAN.md`, "E1.14 — Prueba extra" | alcance, tabla de variantes, reglas de descarga y de fallo |
| Memoria `where-to-read-session-3519c0b0` | líneas de la conversación exportada del proxy y XeFG |

**Prompt para volver (P4e; ya usado):**

```text
Continúa la sesión `42aee7cd` de la Etapa 1. Lee CLAUDE.md, tu memoria y STAGE1_HANDOFF-NEXT_STEPS.md, empezando por "Al volver". Ya he desactivado claude-artifacts, Claude Docs y context7. Primero descarga y comprueba los ejemplos DX9/DX10 en E1.15-downloads y después haz E1.14a, con las reglas del prompt P4d y los cambios de docs sin commit que se indican ahí.
```

## Estado en vivo (sesión `d8bbd1dc`, 2026-12-23, Opus 5.6): lo vigente; la "Pausa" de abajo es historia

Corridas `run-20261223-*`. Binarios congelados: add-on `e9e95f05...`, demo `dbb650cc...`. Son los del cierre de E1.14-prep: a partir de E1.14a el C++ puede cambiar y necesitará corridas nuevas.

**Hecho:** mutaciones 212/212 y 16/16; demo compilado; XeFG en ventana 222,9/445,8 y a pantalla completa con `ForceBorderless=true` 222,7/445,3; ventana opcional del harness; "autor de cada píxel" 576 000/576 000 (`094330`, `094357`, `094426`, `094519`) con controles que fallan; esquema de eventos; sección del README; mapa, plan, `CLAUDE.md` y memoria al día.

**Regresión:** `harness-runs\regression-20261223-094645.md`, 10/10 OK; ciclo `094645` (golden `strict_diff=0`), suite `094904` 18/18 (golden `strict_diff=8`, explicado: las 8 son una muestra menos en `all-target-bindings`, 28 frente a 29; se muestrea cada 120 cuadros y la corrida llegó al 2849, sin alcanzar el 2880; `20261221-233325` también dio 28). Golden sin refrescar.

**Hechas:** `ngx-observe` `095447` y `upscale-eval` `095507`, exit 0. Suite con `-AddonUpscaleActive` `095538`: exit 0, 18/18, `RUN_OK`. No queda nada en marcha.

**Cierre (sesión `d7d88c35`, 2026-12-23):** los siete pasos están hechos: esquema, logs, proxy, higiene, double-check, mapa y procesos; el commit de cierre es el que contiene esta línea. Detalle y límites: mapa, "E1.14-prep - Cierre". **Siguiente: E1.14a.**

**Juegos x64 para DX9 y DX10 (E1.15), revisado el 2026-12-23 con la lista completa de Steam del usuario** (fuentes en la web y conocimiento general; nada instalado ni ejecutado):
- **DX9 x64:** Garry's Mod (el usuario ya lo tiene, sin instalar), rama beta `x86-64` de Steam, `bin\win64\gmod.exe`. Solo un jugador y con `-insecure`. Confirmar al instalarlo que carga `d3d9.dll`.
- **DX10 x64:** ninguno confirmado en la lista. Sugerido para comprar: Crysis (2007), con ejecutable de 64 bits en GOG y, según usuarios, también en Steam desde enero de 2023; DX10 y, con `-dx9`, DX9. Cubriría los dos casos. Alternativa: Crysis Warhead.
- **Gratis, para DX9 y DX10:** escenas propias (base de E1.15) y `marselas/Zombie-Direct3D-Samples` (detalle en "Al volver"). NVIDIA SDK 10.5 (`ScreenSpaceAO.zip`): DX10, x64 sin confirmar.
- La compra la decide el usuario. No bloquea E1.14 ni el inicio de E1.15.

**Para E1.14a (histórico, ya hecho):** el add-on fuerza `Dx11Upscaler=FSR22` y su comprobación de éxito exige FSR22: hay que abrir la elección de backend; umbrales por familia; comprobar siempre el backend real. Regla del usuario: lo que falle se intenta arreglar. Antes de programar E1.14e, enseñar el alcance al usuario.
**Historial:** `where-to-read-session-3519c0b0` (memoria) y `DONDE_LEER.md` en la carpeta de Handover de esa sesión.

**Prompt para la sesión siguiente (P4d, traspaso T4d; ya usado):**

```text
Sesión "Etapa 1 (E1.14a en adelante)". Lee CLAUDE.md, tu memoria (incluida where-to-read-session-3519c0b0) y STAGE1_HANDOFF-NEXT_STEPS.md, empezando por "Estado en vivo", y la E1.14 en la sección 6 de ARCHITECTURE_PLAN.md. E1.14-prep está cerrada y subida: no la repitas. Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku) y la skill .claude\skills\stage-harness. Primero comprueba que los dos repos estén limpios y sincronizados en la rama 1_Add-on_nativo_x64 y que no queden procesos colgados. Después haz E1.14a: que el add-on pueda elegir cualquier backend nativo de DX11, con una corrida limpia por variante, comprobando siempre el backend que corrió de verdad e intentando arreglar las que fallen (incluido el XeSS nativo) antes de darlas por imposibles. Cierra la sub-etapa con logs por script, higiene, double-check, mapa y commit/push con el comando III, mostrándomelo. Luego sigue con b, c, d, E1.14e y E1.15; antes de programar E1.14e, enséñame el alcance. Ahorra contexto: salidas largas a un archivo y muestra solo recuentos y lo que destaque; si el contexto pasa del 75 %, prepara el traspaso.
```

Prompt P4c (traspaso T4c), ya usado por la sesión `d7d88c35`:

```text
Sesión "Etapa 1 (cierre de E1.14-prep y E1.14a en adelante)". Lee CLAUDE.md, tu memoria (incluida where-to-read-session-3519c0b0) y STAGE1_HANDOFF-NEXT_STEPS.md, empezando por "Estado en vivo". Hay cambios sin commit en los dos repos: no los descartes, y no toques C++ ni harness antes de cerrar E1.14-prep. Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku) y la skill .claude\skills\stage-harness. Primero comprueba que no queden procesos colgados y el resultado de la suite con -AddonUpscaleActive. Cierra E1.14-prep con los pasos que faltan (logs, proxy, higiene, double-check, mapa) y haz commit/push con el comando III, mostrándomelo. Después sigue con E1.14a, b, c, d, E1.14e y E1.15 en la rama 1_Add-on_nativo_x64 de los dos repos. En E1.14 prueba todas las variantes de upscalers y frame generation, e intenta arreglar las que fallen antes de darlas por imposibles. Antes de programar E1.14e, enséñame el alcance.
```

## Pausa del 2026-12-23 (sesión `3519c0b0`, Opus 5.6): E1.14-prep a medias, SIN commit

**Orden decidido por el usuario (2026-12-23):** investigar, luego E1.14-prep, a, b, c, d, E1.14e y E1.15. Rama `1_Add-on_nativo_x64` en app y demo. Autorizó PresentMon como administrador (UAC) y "usar lo que necesites".

**Hecho y medido** (cifras: mapa, "E1.14 - Trabajo previo con el proxy")
- XeFG atado al refresco y fallo de `ResizeBuffers` con `OverrideVsync`: corregidos en `with_dx12\dx11_with_dx12_sc.cpp` y `hooks\DxgiFactory_{Hooks.cpp,Hooks.h,WrappedCalls.cpp}`. Un verificador Sonnet recalculó las cifras: PASS.
- Todos los `Dx11Upscaler` crean el backend pedido, salvo `xess` nativo (rechazado, cae a FSR 2.2.1). Calidad de imagen sin medir.
- V3 archivado en `DEMO\archive\V3-pre-E1.14\`. Lector `ReadAllLines` en `DEMO\harness\Harness.Case.Load.ps1`: `-ReplayDir` idéntico en `022542` y `023551`, con la mitad de RAM o menos.

**Escrito, sin probar**
- Tras el PASS se limitó el tearing de XeFG a modo ventana (aviso del verificador). Esa versión no se ha ejecutado.
- "Autor de cada píxel" (worker Sonnet; código revisado por Opus): `OptiScaler\AddonDepthOwner.{h,cpp}`, `dllmain.cpp`, `OptiScaler.vcxproj`, `DEMO\ngx_dlss_demo\TemporalDiagnostics.cpp` (evento `gbuffer_identity_draw`) y `DEMO\tools\Test-AddonDepthOwner.ps1`. Solo probado con logs sintéticos (acierto, 1 píxel mal, fila ausente y desplazado: PASS y tres FAIL).

**En marcha al pausar, resultado desconocido**
- Mutaciones (214, `-Throttle 2`), lanzadas con el lector nuevo. Salida: `%LOCALAPPDATA%\Temp\claude\s\677936437662\scratchpad\mut.txt` (se escribe al terminar; si no está, repetirlas).
- **El demo NO se recompiló** (`demo=127`: `cmake` no encontrado en la ruta usada; está en otro sitio, buscar como hace `unified-dx11-harness.ps1:40`). Su exe es el anterior y no tiene `gbuffer_identity_draw`. Add-on compilado: SHA256 `8d5d9f7c9f5148d7...`, sin ejecutar. Para add-on y proxy ver `b1.log` y `%TEMP%\opti-panel\build.log`; recompilar los tres antes de medir.

**Siguiente, en orden**
1. Comprobar que no quedan procesos colgados; resultado de las mutaciones (esperado `killed=N/N`, controles PASS) y de las compilaciones.
2. XeFG en ventana (esperado unos 222/444) y con `-fullscreen`: `%TEMP%\opti-panel\medir.ps1 -Nombre <nuevo> -FGIn upscaler -FGOut xefg -Seg 11 -LogLevel 1 [-Extra -fullscreen]`, y `python -I fps.py <nombre>`. `proxy.sh` compila y copia la DLL. La etiqueta `cierre=limpio` solo dice que el proceso terminó: mirar también `exit`.
3. Ventana opcional en `Harness.Case.Env.ps1:147` (solo cuando no corran mutaciones): leer `OPTISCALER_HARNESS_WINDOW=<ancho>x<alto>`; sin la variable, 640x360 como hoy.
4. Las 5 corridas de `Test-AddonDepthOwner.ps1`: 320x180 directa e inversa, 640x360 directa e inversa, y control `-ShiftPixels 1`, que debe fallar.
5. Eventos nuevos al esquema (`Update-EventsSchema.ps1`, `Update-KnownEvents.ps1`); regresión y suite completa con los binarios finales; `read_all_logs.py --brief --baseline`; higiene.
6. README de la app, sección "Own test tool to check ..." junto a los HOW TO; memoria `addon-depth-owner-tool`; mapa.
7. Double-check, y commit y push con HOW TO III.

**Pendiente sin investigar:** XeFG avisa al cerrar `Swap Chain reference counter is not 0`; ya salía antes de los cambios.
**Fuera del repo:** `%TEMP%\opti-panel` (proxy de prueba y medidas; temporal) y `..\E1.14-downloads\presentmon` (v2.6.1, `DOWNLOAD_RECORD.txt`).
**Exportar la conversación** a la carpeta de Handover: no hecho.

Prompt para la sesión siguiente (P4b):

```text
Sesión "Etapa 1 (E1.14-prep, continuación)". Lee CLAUDE.md, tu memoria y STAGE1_HANDOFF-NEXT_STEPS.md (empieza por "Pausa del 2026-12-23"). Hay cambios sin commit en los dos repos: no los descartes. Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku) y la skill .claude\skills\stage-harness. Termina E1.14-prep en el orden de esa sección, con double-check, mapa, chequeo de procesos colgados y commit/push con el comando III (muéstrame el comando). Después sigue con E1.14a, b, c, d, E1.14e y E1.15, en la rama 1_Add-on_nativo_x64 de los dos repos.
```

## Estado

E1.1 a E1.13 cerradas, con commit y push en los dos repos. Los ids de corrida sin fecha son `run-20261222-*`.
Binarios finales de E1.14-prep: `OptiScaler.addon64` SHA256 `e9e95f0543f568d2...`, demo `dbb650cc...`. Los de E1.13 (corridas `20261222-*`): `53e10f5343f6ac24...` y `0a7525b1ba029727...`.

| Sub-etapa | Estado |
|---|---|
| E1.14-prep | cerrada el 2026-12-23 |
| E1.14a, b, c, d (todos los upscalers y FG) | E1.14a, b1 y b2 (2026-12-25) cerradas; siguen c y d |
| E1.14e (add-on utilizable: salida visible, panel, elección de upscaler/FG; pedida por el usuario el 2026-12-23) | partida: e1 (sin FG) después de E1.14b1, e2 (FG) después de E1.14d; falta detallar el alcance |
| E1.15 (puentes x64 DX9/DX10/DX11/DX12/Vulkan; última de la Etapa 1) | después de E1.14e2 |
| Etapa 2 (x86) | la planificación se renueva antes, en una sesión con Fable (`STAGE2_HANDOFF-NEXT_STEPS.md`, T6); el código no empieza antes de cerrar E1.15, salvo que el usuario decida otra cosa en esa sesión; ahí se decide también qué pasa con E1.14 y E1.15 |

## Orden de E1.14-prep (historia: cerrada el 2026-12-23)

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

- (Del historial de `3519c0b0`, para E1.14d) 1847 avisos `Frame count jumped too much` al cambiar de upscaler en vivo con XeFG activa. En los arranques normales salen unos pocos y paran.
- (Idem) `xefg-base` midió 64/128 fps y PresentMon 120/240 con el mismo binario sin arreglar: las dos cifras están atadas al refresco, pero la diferencia no está explicada.
- (Idem, E1.14b) `xess_12` registra un `[E] ReactiveMask` no fatal y luego se crea bien.
- Juego x64 para DX9 y DX10: ver "Estado en vivo".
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

**Prompt para empezar E1.14f (P4f, vigente):**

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
