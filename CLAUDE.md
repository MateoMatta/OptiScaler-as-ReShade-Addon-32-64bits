# Reglas del Proyecto: OptiScaler como ReShade Add-on (Etapa 1 - DX11 x64)

## Estructura del Repositorio
- **Repo principal (Add-on):** `.` (`OptiScaler-as-ReShade-Addon-32-64bits`)
- **Submódulo del Demo:** `external\Probe-Diagnostics-ngx_dlss_demo`
- **Harness Unificado:** `.\unified-dx11-harness.ps1` (compila addon + demo y ejecuta `external\Probe-Diagnostics-ngx_dlss_demo\dx11-diagnostic-harness-V3.ps1` con `-ShaderPath`; reenvía `-ContinueOnError` y `-FastExit`).
- **Harness V1 (archivado):** `external\Probe-Diagnostics-ngx_dlss_demo\archive\dx11-diagnostic-harness-V1.ps1` — solo referencia histórica; NO modificar ni borrar (SHA256 `d3dfa8bd...58cd`). V2 (archivado en `archive\`, SHA256 en `archive\ARCHIVE_HASHES.txt`) y `archive\TemporalDiagnostics-pre-E1.12.*` tampoco se modifican. Todo uso nuevo va por V3 (script de entrada + modulos en `harness\`).
- **Evidencia inmutable:** `.\harness-runs\run-*\results\`
- **Sincronización de documentos (pedido del usuario, 2026-12-21):** en cuanto el usuario mencione una etapa o sub-etapa nueva o un cambio, anótalo en ese momento como **propuesta**, en una subtarea paralela y sin esperar a cerrar la sub-etapa en curso, en todos los documentos de la lista de `ARCHITECTURE_PLAN.md`, sección 9. Al final de cada Etapa se rectifican todas. Cada cambio indica quién lo propuso (usuario, o modelo con versión: Fable x.y, Opus x.y, Sonnet x.y). Los prompts de traspaso, dado y recibido, se guardan literales en esa sección y en el `STAGE*_HANDOFF`.
- **Traspaso entre sesiones:** al empezar una sesión lee el `STAGE*_HANDOFF-NEXT_STEPS.md` más reciente (una sesión por Etapa; traspaso en archivo al final, no `/compact`).

## Orquestación (`mrtooher/fable-mode` `skills-v6.6`)
- Usa exclusivamente las skills `fable-mode`, `fable-opus`, `fable-sonnet`, `double-check` y `execution-guardrails`.
- **NUNCA** delegues tareas ni verificaciones a Haiku. Todos los trabajadores y verificadores deben ejecutarse bajo **Sonnet** o **Opus**.
- **Vigilancia de modelos nuevos (pedido del usuario, 2026-12-21):** usa siempre la última versión de Opus/Sonnet. Al empezar cada sesión (y antes de lanzar workers/checkers) compara los IDs de "most recent Claude models" del bloque Environment del system prompt (y, si es posible, la página de modelos de la documentación de Claude) con la lista "last-known" de la memoria `latest-model-watch.md`. Si hay una versión más nueva: abre la respuesta con un aviso visible (**Nuevo modelo disponible: ...**), indica en qué modelo corre el hilo principal y, si es anterior, sugiere `/model <id-nuevo>`; luego actualiza la memoria. Los agentes se lanzan con los alias `sonnet` / `opus`. Esto no modifica los archivos de las skills de fable-mode. Última referencia conocida: Opus 5.6 (`claude-opus-5-6`) / Sonnet 5.6 (`claude-sonnet-5-6`).
- Antes de concluir cualquier iteración, ejecuta `double-check` con veredictos ternarios (`PASS` / `FAIL` / `UNVERIFIABLE`).

## Alcance y Reglas Técnicas (Etapa 1 Activa)
1. **Alcance estricto:** Estamos en la **Etapa 1** (*Add-on nativo x64 de diagnóstico y baseline en DX11* sobre RTX 5070 / ReShade 6.8). NO implementar IPC x86→x64, DX9, DX12, Vulkan, Frame Generation, HDR ni generación propia de motion vectors todavía.
   - **Excepciones autorizadas por el usuario (2026-12-21), solo dentro de esas sub-etapas:** **E1.14** (todas las variantes de XeSS/DLSS/FSR y FG, con puentes DX11→DX12 y DX11→Vulkan) y **E1.15** (última de la Etapa 1: puentes x64 para juegos DX9, DX10, DX11, DX12 y Vulkan, y DX9-DX12→Vulkan; puentes propios primero, terceros solo para comparar). x86 sigue siendo Etapa 2.
   - Orden: E1.13 (cerrada el 2026-12-22) → sesión nueva: E1.14-prep, a, b, c, d → E1.15 → Etapa 2. Detalle: `ARCHITECTURE_PLAN.md`, sección 6.
   - Descargas de E1.14/E1.15: solo fuentes oficiales, carpeta nueva fuera del repo, registrar URL + versión + SHA256 + firma; los binarios de terceros nunca se suben al repo. Nunca probar en juegos en línea o con anti-cheat.
   - `shader-bindings` queda ENCENDIDO en toda suite de cierre; solo puede apagarse en las corridas repetidas de E1.15.
2. **Integridad de código y ABI:**
   - Inspecciona primero el código real (`OptiScaler\dllmain.cpp`, `AddonResourceSnapshot.h`, `AddonSwapchainEpochs.h` y los fuentes bajo `external\Probe-Diagnostics-ngx_dlss_demo\`).
   - No supongas que los exports de proxy (`Source.def`) coinciden con `NVSDK_NGX_*` ni renombres DLLs entre el proxy y `.addon64`.
   - Mantén intacto el build separado del proxy (`/p:OptiScalerFrontend=Proxy`).
3. **Preservación de archivos, submódulos y evidencia:**
   - NO revertir cambios preexistentes en `external\FidelityFX-SDK-V2`.
   - `ReShade.ini` e `imgui.ini` (en `bin\ngx_dlss_demo` o en el staging) se pueden modificar si una prueba lo necesita (autorizado por el usuario el 2026-12-19); documenta el cambio.
   - **NUNCA borres logs.** Se procesan siempre **todas** las líneas de todos los logs de `harness-runs\run-*\results\` (prohibido `-Tail` o leer solo una parte para analizar fallos), pero las recorre el script, no el modelo a mano (regla siguiente).
   - **Lectura de logs (regla del usuario, 2026-12-22; sustituye a la lectura manual íntegra y a los modos A/B por Etapa):** `python -I -X utf8 ..\.claude\skills\stage-harness\scripts\read_all_logs.py --brief --baseline <run bueno del mismo caso> <run>` (desde `harness-runs`) lee todas las líneas y muestra solo lo que destaca: líneas sospechosas con contexto, tipos raros, huecos de tiempo, finales de archivo, y tipos nuevos, ausentes o con valores fuera de la referencia. A mano se lee todo lo que muestre y, línea a línea, lo que sostiene cada criterio de cierre o explica un FAIL. `Get-RunSummary.ps1` y su `NEEDS_FULL_READ` se siguen usando: obligan a pasar el script con referencia y a explicar cada hallazgo. Se registra como "lectura mecánica completa + manual de lo destacado", nunca como lectura manual íntegra. Detalle: `.claude\skills\stage-harness\references\log-reading-modes.md`.
   - Hooks del proyecto (`.claude\settings.json`): `pre-guard.ps1` bloquea borrar dentro de `harness-runs` y modificar el V1 archivado; `post-hygiene.ps1` revisa parseo/ASCII/CRLF tras editar código propio.
   - Si modificas archivos dentro del submódulo `external\Probe-Diagnostics-ngx_dlss_demo`, recuerda que es un repositorio Git independiente; los workers nunca hacen `git commit` ni `git push`. **Autorización del usuario (2026-12-21):** al cerrar cada sub-etapa (worker terminado + double-check PASS + mapa actualizado) el hilo principal ejecuta el comando "HOW TO III" del README (demo `main` + app `1_Add-on_nativo_x64`) con el mismo mensaje de commit para ambos; nunca a mitad de una sub-etapa. Si algo falla: `git bisect` en un worktree aparte, hasta 5 intentos de arreglo, y si no, parar y preguntar al usuario antes de revertir.
4. **Rigor en el diagnóstico:**
   - Verifica siempre `event=logger_shutdown dropped=0 file_write_failed=0 ... truncated=0` en `OptiScaler-ReShade_*.log`.
   - Diferencia explícitamente entre hecho verificado (`✅✅`), elemento en investigación (`⚙️`) y limitación de evidencia.