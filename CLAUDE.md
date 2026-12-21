# Reglas del Proyecto: OptiScaler como ReShade Add-on (Etapa 1 - DX11 x64)

## Estructura del Repositorio
- **Repo principal (Add-on):** `.` (`OptiScaler-as-ReShade-Addon-32-64bits`)
- **Submódulo del Demo:** `external\Probe-Diagnostics-ngx_dlss_demo`
- **Harness Unificado:** `.\unified-dx11-harness.ps1` (compila addon + demo y ejecuta `external\Probe-Diagnostics-ngx_dlss_demo\dx11-diagnostic-harness-V2.ps1` con `-ShaderPath`; reenvía `-ContinueOnError` y `-FastExit`).
- **Harness V1 (archivado):** `external\Probe-Diagnostics-ngx_dlss_demo\archive\dx11-diagnostic-harness-V1.ps1` — solo referencia histórica; NO modificar ni borrar (SHA256 `d3dfa8bd...58cd`). Todo uso nuevo va por V2.
- **Evidencia inmutable:** `.\harness-runs\run-*\results\`

## Orquestación (`mrtooher/fable-mode` `skills-v6.6`)
- Usa exclusivamente las skills `fable-mode`, `fable-opus`, `fable-sonnet`, `double-check` y `execution-guardrails`.
- **NUNCA** delegues tareas ni verificaciones a Haiku. Todos los trabajadores y verificadores deben ejecutarse bajo **Sonnet** o **Opus**.
- Antes de concluir cualquier iteración, ejecuta `double-check` con veredictos ternarios (`PASS` / `FAIL` / `UNVERIFIABLE`).

## Alcance y Reglas Técnicas (Etapa 1 Activa)
1. **Alcance estricto:** Estamos en la **Etapa 1** (*Add-on nativo x64 de diagnóstico y baseline en DX11* sobre RTX 5070 / ReShade 6.8). NO implementar IPC x86→x64, DX9, DX12, Vulkan, Frame Generation, HDR ni generación propia de motion vectors todavía.
2. **Integridad de código y ABI:**
   - Inspecciona primero el código real (`OptiScaler\dllmain.cpp`, `AddonResourceSnapshot.h`, `AddonSwapchainEpochs.h` y los fuentes bajo `external\Probe-Diagnostics-ngx_dlss_demo\`).
   - No supongas que los exports de proxy (`Source.def`) coinciden con `NVSDK_NGX_*` ni renombres DLLs entre el proxy y `.addon64`.
   - Mantén intacto el build separado del proxy (`/p:OptiScalerFrontend=Proxy`).
3. **Preservación de archivos, submódulos y evidencia:**
   - NO revertir cambios preexistentes en `external\FidelityFX-SDK-v2`.
   - `ReShade.ini` e `imgui.ini` (en `bin\ngx_dlss_demo` o en el staging) se pueden modificar si una prueba lo necesita (autorizado por el usuario el 2026-12-19); documenta el cambio.
   - **NUNCA borres logs ni truncues su lectura** (prohibido usar `-Tail` para analizar fallos; lee íntegramente todos los logs dentro de `harness-runs\run-*\results\`).
   - Si modificas archivos dentro del submódulo `external\Probe-Diagnostics-ngx_dlss_demo`, recuerda que es un repositorio Git independiente; no hagas `git commit` ni `git push` en ninguno de los dos repos sin autorización explícita.
4. **Rigor en el diagnóstico:**
   - Verifica siempre `event=logger_shutdown dropped=0 file_write_failed=0 ... truncated=0` en `OptiScaler-ReShade_*.log`.
   - Diferencia explícitamente entre hecho verificado (`✅✅`), elemento en investigación (`⚙️`) y limitación de evidencia.