# Etapa 2 - Traspaso T5: BORRADOR (2026-12-22, sesión ef7e7b56)

> **Borrador, no usar todavía.** Escrito por Opus 5.6 al cerrar E1.13. Lo vigente es `STAGE1_HANDOFF-NEXT_STEPS.md` (E1.14 y E1.15). Pasa a **listo** cuando se revise al cerrar E1.15: varias decisiones de abajo dependen de lo que salga allí.

## Recordar al usuario antes de planificar (lo pidió él)

1. **Recursos HUD:** la copia sin HUD y la máscara de opacidad ya llegan al add-on en x64 (E1.9, criterio C4), porque el demo etiqueta sus texturas. Falta llevarlas por el puente x86→x64 y localizarlas en juegos reales, que no etiquetan nada.
2. **Uplift.fx y Launchpad:** interoperar con lo que el usuario tenga instalado en vez de reinventarlo. Launchpad es propietario (no copiar ni redistribuir nada); GITC-Uplift es MIT. Detalle: contrato, sección 11. Pertenece a la etapa 10 del grupo ampliado; aquí solo se dejan las costuras.

## Qué es la Etapa 2

Puente IPC x86→x64 con transporte D3D11, primero solo color. Diseño, contrato de logs, modos de fallo y pruebas T0 a T9: `STAGE2_CONTRACT_OUTLINE-IPC_BRIDGE_X86_TO_X64.md`. Nada de ese documento se ha ejecutado.

Orden obligatorio: S2.0 (prueba T0) → S2.1 esqueleto → S2.2 canal de control → S2.3 textura compartida → S2.4 contenido → S2.5 cambio de tamaño → S2.6 fallos. **S2.0 es condición de parada:** si un proceso x86 y uno x64 no pueden abrir la misma textura en esta máquina, se detiene la etapa y se registra la causa.

## Qué hereda de la Etapa 1

Mapa, sección "Lo que hereda la Etapa 2". Lo que más pesa aquí:
- La feature de escalado pertenece a un dispositivo: solo se libera con ese dispositivo o con su último swapchain (defecto corregido en E1.13).
- La evaluación aísla el estado D3D11 con `SwapDeviceContextState`; se probó con un hilo y contexto inmediato.
- `SetPrivateData` funciona para marcar recursos y dispositivos dentro de un proceso. Entre procesos no se ha probado.

## Decidir o revisar al cerrar E1.15

- Alcance en `CLAUDE.md`: hoy prohíbe IPC x86→x64.
- Si el puente DX9 x64 de E1.15 se reutiliza en el lado x86.
- Formato de log común de E1.15: el contrato de logs de la Etapa 2 debe usar el mismo.
- Juego x86 de prueba, sin conexión y sin anti-cheat.
- Binarios y corridas de referencia de ese momento.

Prompt para la sesión de la Etapa 2 (P5, borrador):

```text
Sesión "Etapa 2 (S2.0)". Lee CLAUDE.md, tu memoria, STAGE2_HANDOFF-NEXT_STEPS.md, STAGE2_CONTRACT_OUTLINE-IPC_BRIDGE_X86_TO_X64.md y la sección 9 de ARCHITECTURE_PLAN.md. Usa fable-mode v6.6 (workers y verificadores Sonnet, nunca Haiku) y la skill del proyecto .claude\skills\stage-harness. Antes de programar, recuérdame lo pendiente sobre los recursos HUD y sobre Uplift/Launchpad, y actualiza conmigo el alcance en CLAUDE.md. Empieza por S2.0 (prueba T0 de textura compartida entre x86 y x64). Cada sub-etapa: double-check, mapa, chequeo de shells colgados y commit/push con el comando III, mostrándome el comando.
```
