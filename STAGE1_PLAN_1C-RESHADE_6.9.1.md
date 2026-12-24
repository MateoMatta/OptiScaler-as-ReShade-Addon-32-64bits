# Etapa 1_C: pasar a ReShade 6.9.1 (plan A)

- **Estado:** aprobada por el usuario el 2026-12-24 para hacerse **después de cerrar 1_B**. SIN EJECUTAR. Redactado por Opus 5.6.
- **Recordatorio:** al cerrar 1_B hay que recordárselo al usuario antes de empezar la recompilación de FSR 2.2 y la Etapa 2.
- **Rama (decisión del usuario, 2026-12-24):** 1_B se cierra con la `dxgi.dll` corregida y un último push. Después se crea la rama de 1_C en los dos repos desde 1_B (`1C_ReShade_6.9.1`, nombre propuesto) y todo lo de este plan, push incluido, va en ella.
- **Mientras tanto** se usa el plan B: ReShade 6.8.0 corregido por nosotros (`app-archive\Opcion B - correccion Reshade`).

## Por qué

ReShade 6.8.0 lee un objeto ya borrado al soltar un descriptor heap de D3D12. El autor rehízo esa parte en la 6.9.x. Volver a la versión oficial evita mantener una DLL propia.

## Qué se sabe (código leído el 2026-12-24, etiqueta `v6.9.1`, commit `564c6c1b0c5fe5861ce3adc3ce8573ef9ecd492a`; nada ejecutado)

| Dato | Dónde |
|---|---|
| El destructor de `D3D12DescriptorHeap` da de baja el heap antes de liberar el original: ya no se ve la lectura del objeto borrado | `source/d3d12/d3d12_descriptor_heap.cpp` |
| Sigue incluida la tabla de ImGui 19250, la que usa nuestro panel | `source/imgui_function_table_19250.cpp` |
| La API pasa de 20 a 21, y se aceptan add-ons con un número menor | `include/reshade.hpp`; `source/addon_manager.cpp`, línea 451 |

Por eso es probable que el add-on funcione sin cambios. No está probado. Actualizar nuestras cabeceras a la API 21 e ImGui 19310 es opcional.

## Pasos

0. Comprobar que 1_B está cerrada y subida, y crear la rama de 1_C en los dos repos (`git checkout -b 1C_ReShade_6.9.1`).
1. Buscar si hay una versión más nueva que la 6.9.1 y leer sus cambios desde la 6.8.0.
2. Descargar de `https://reshade.me` el instalador **con soporte completo de add-ons**, en `..\1_C-downloads\reshade-<versión>\`. Anotar URL, versión, SHA256 y firma. El instalador no se sube al repo; la `dxgi.dll` del demo sí está en él y se sustituye en el paso 6.
3. Extraer `ReShade64.dll` y probarlo con `-StageOverlay` (carpeta con esa DLL llamada `dxgi.dll`), sin tocar aún `bin\ngx_dlss_demo`.
4. Prueba corta con el add-on tal cual: carga, panel visible, `event=addon_panel ... available=1`.
5. Los 6 upscalers del puente bajo Application Verifier. Deben pasar de los fotogramas 360 y 603, donde caía la 6.8.0 oficial.
6. Si todo pasa: guardar la DLL en uso fuera del repo, sustituir `bin\ngx_dlss_demo\dxgi.dll` y hacer la pasada de cierre completa (regresión, suite, selectores, detectores).
7. Lo añadido en 1_B (frame generation, Vulkan, DX9 a DX12) y un juego real, con las reglas de juegos de `CLAUDE.md`.
8. Comparar tiempos y resultados con los de la 6.8.0 corregida. Actualizar mapa, plan, traspaso y los dos README; double-check; commit y push.

**Criterio de cierre:** ninguna prueba que pasaba con la 6.8.0 corregida falla con la oficial. Si alguna falla, se intenta arreglar (hasta 5 intentos); si no, se sigue con el plan B y se pregunta al usuario.

**Vuelta atrás:** restaurar la `dxgi.dll` guardada en el paso 6.

## Prompt para la sesión que lo ejecute

```text
Sesión "Etapa 1_C: ReShade 6.9.1". Lee CLAUDE.md, tu memoria, el STAGE1_HANDOFF-NEXT_STEPS.md y STAGE1_PLAN_1C-RESHADE_6.9.1.md. Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku) y la skill del proyecto .claude\skills\stage-harness. 1_B ya está cerrada y subida con la ReShade 6.8.0 corregida. Crea la rama 1C_ReShade_6.9.1 en los dos repos y trabaja solo en ella. Ejecuta los pasos del plan 1_C en orden: primero comprueba si hay una versión de ReShade más nueva que la 6.9.1, descárgala de la fuente oficial fuera del repo y pruébala con -StageOverlay sin cambiar el proyecto. Solo si pasan la prueba corta y los 6 upscalers del puente bajo Application Verifier, sustituye la DLL y repite la pasada de cierre completa. Si algo falla, vuelve a la 6.8.0 corregida y dímelo. Cierra con double-check, mapa y commit/push con el comando III en los dos repos, en la rama 1C_ReShade_6.9.1.
```
