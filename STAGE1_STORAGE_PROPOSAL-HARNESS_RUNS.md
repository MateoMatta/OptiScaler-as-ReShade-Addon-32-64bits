# Etapa 1 - Propuesta para ahorrar almacenamiento (2026-12-29)

Pedida por el usuario; medida y redactada por Opus 5.6. **Fases 1, 2 y 3 aprobadas por el usuario el 2026-12-29, sin borrar nada; fase 4 (un solo demo), aprobada para el cierre de 1_B; fase 5, sin aprobar.**

## 1. Resumen

- Se pueden recuperar **unos 307 GB sin borrar ningún archivo**, enlazando copias idénticas. C: pasaría de 289 a unos 596 GB libres.
- **Los harness-runs no son el problema.** Parecen 810 GB, pero ocupan 30 GB, porque ya están enlazados y comprimidos.
- El espacio está en las carpetas de notas: `E1.14f-notes` (407 GB) y `E1.14b2-notes` (89 GB). Cada prueba guardó su propia copia de las mismas DLL.
- Borrar 1.465 de las 1.781 corridas liberaría solo **10,8 GB**. **No lo recomiendo.**
- Los exes con parámetros ya están casi unificados: el código actual del demo contiene todos los parámetros de los 9 exes de diagnóstico antiguos. Falta una forma cómoda de pedir uno, un grupo o una secuencia.

## 2. Dónde está el espacio

| Lugar | Ocupa | Copias idénticas |
|---|---|---|
| `harness-runs` (1.781 corridas) | 30 GB | ya enlazadas |
| `E1.14f-notes\runs` (388 carpetas) | 140 GB | 132,6 GB |
| `E1.14b2-notes\runs` (262 carpetas) | 89 GB | 87,6 GB |
| `E1.14f-notes`, volcados de f2, f3 y otros | 267 GB | 87,2 GB |
| `E1.14e1-notes` (casi todo, Baldur's Gate 3) | 8 GB | sin medir |

"Copias idénticas" = mismo SHA256 del archivo completo, en archivos de 64 KB o más. Ejemplo: `libxess.dll` está 312 veces en `E1.14f-notes\runs` y ocupa 22,6 GB.

Dentro de `harness-runs`: capturas de RenderDoc 6,4 GB (15 archivos), logs 6,1, imágenes 5,7, volcados `.gz` 3,8, versiones del add-on 3,2.

## 3. Qué corridas contienen a otras

Leí entero cada log de las 1.781 corridas y anoté qué demuestra cada una: 793 elementos (325 eventos, 164 comprobaciones, 151 resultados de caso y 153 carpetas de caso).

| Opción | Se conservan | Saldrían | Libera |
|---|---|---|---|
| A: conjunto mínimo + las citadas en documentos | 316 | 1.465 | 10,8 GB |
| B: las 3 más nuevas de cada elemento + las citadas | 432 | 1.349 | 7,1 GB |

- 82 corridas bastan para cubrir los 793 elementos. Tu idea (W cubre A, B y C) es cierta.
- 45 elementos aparecen en **una sola** corrida: esas no se deben borrar nunca.
- **Límite:** que dos corridas tengan los mismos eventos no demuestra que sean equivalentes. Cambian los valores, el binario y el fallo que se investigaba. 148 corridas tienen algún FAIL y 287 no tienen resumen final; parte de ellas son la prueba de un fallo provocado.

Por eso, 10,8 GB no compensan perder historia.

**Corrección (2026-12-29, comprobación aparte de Sonnet 5.6; `..\E1.14f-notes\coverage\REPORT.md`):**
- El número real es **739 elementos (271 eventos)**, no 793: 54 "eventos" eran nombres cortados por un fallo de mi script. Las 82 corridas contienen los 739.
- **Pero las 82 no cubren todo lo marcado con ✅✅ en el mapa.** De 120 líneas: 35 cubiertas, 28 no, 6 con algún valor que no aparece en ningún log, y 51 que no se pueden comprobar solo con harness-runs.
- Un conjunto de **91 corridas** cubre los 739 elementos y todos los valores comprobables del mapa. Las corridas que usan las pruebas de mutación son otras 47 y tampoco se pueden quitar.
- Decisión del usuario: se conservan todas; al final de la etapa se decide si sobra alguna.

## 4. Propuesta

### Fase 1: enlazar copias idénticas (unos 307 GB; recomendada)

1. Ampliar `optimize_runs.py`, que ya hace esto en `harness-runs`, para las carpetas de notas.
2. Guardar un inventario con ruta, tamaño, fecha y SHA256 de cada archivo.
3. Probar primero con 5 carpetas y comprobar que todo se lee igual.
4. Enlazar el resto y volver a comprobar todos los SHA256.

Todas las rutas siguen existiendo. **Riesgo:** los archivos enlazados comparten contenido, así que editar uno cambia todos. Medidas: solo se enlazan binarios y volcados terminados, nunca `.ini`, código ni la ronda en curso; NTFS admite 1.024 enlaces por archivo, y la herramienta abrirá otra copia antes de llegar.

### Fase 2: comprimir los volcados que queden (unos 80 GB, estimación)

Compresión LZX de Windows, la misma de `harness-runs`: los archivos se abren igual. En `f3\b1\data` ya redujo 44,2 GB a 15,9. Se incluye `f2` sin borrarlo, como pediste. Leer será algo más lento, así que no se aplica a lo que se use para medir velocidad.

### Fase 3: que no vuelva a pasar

- Cada prueba nueva enlaza sus DLL desde un almacén único en vez de copiarlas.
- Aviso al terminar una prueba si ha añadido más de 2 GB, o si C: baja de 200 GB.

### Fase 4: un solo demo con parámetros por prueba, por grupo y en secuencia

Partir de `ngx_dlss_demo.exe` actual, sin quitar los parámetros de hoy:

| Parámetro propuesto | Qué hace |
|---|---|
| `-diag-list` | muestra todas las pruebas y sus grupos |
| `-diag depth,jitter` | hace una o varias pruebas concretas |
| `-diag-group gbuffer` | hace un grupo entero |
| `-diag-seq all` | hace las pruebas una tras otra y da un resultado por cada una |

Grupos: `inputs` (color, profundidad, vectores, exposición), `jitter`, `gbuffer`, `identity`, `hud`, `history`, `lifecycle` (tamaño, varias ventanas, carga tardía), `output`, `upscalers`, `framegen`, `nativesr`, `scene` (fuego, luces, sombras, partículas, HUD) y `sync`.

- **No todo cabe en un mismo proceso.** La carga tardía, la creación del dispositivo y el cambio de upscaler necesitan arrancar de cero. `-diag-seq` abrirá un proceso nuevo en esos casos: un solo exe, varios arranques.
- **Prueba de que no se pierde nada:** una tabla de los 793 elementos, con el parámetro que reproduce cada uno. Los que no se puedan reproducir se marcan y su corrida se conserva. Cada prueba unificada se compara con su corrida de referencia y debe fallar al provocar su fallo.
- Esta fase ahorra poco disco. Su valor es reutilizar los diagnósticos en la Etapa 2. Propongo hacerla al cerrar 1_B, para no mezclarla con f3.

### Fase 5: borrar (opcional, solo con otro permiso)

- **Vectores de `f3\b1\vec` (85,5 GB; unos 47 después de la fase 1):** probablemente se pueden volver a generar. Antes regeneraría una muestra y compararía el SHA256; si no coincide, no se propone borrar.
- **Los 9 exes antiguos:** apenas ocupan y están en el historial de git. Preguntar al final del proyecto, como acordamos.
- **Corridas:** ninguna.

**Cuidado:** `f3\b2-check\data` contiene accesos directos de carpeta a `b2\data`. Un borrado recursivo ahí podría destruir los datos originales. Ninguna fase borra recursivamente.

## 5. Recomendación

Fases 1, 2 y 3 ahora; fase 4 al cerrar 1_B; fase 5 solo si más adelante falta espacio.

**Argumento en contra:** enlazar hace que muchas rutas dependan de un único contenido, y un sector dañado afectaría a todas. Si estos datos son "oro", conviene además una copia en otro disco; después de las fases 1 y 2 cabría en mucho menos espacio.

## 6. Prompt que me gustaría recibir

"Apruebo STAGE1_STORAGE_PROPOSAL-HARNESS_RUNS.md, fases 1, 2 y 3. Amplía optimize_runs.py para enlazar los archivos idénticos (SHA256) de E1.14f-notes y E1.14b2-notes y comprimir con LZX los volcados terminados, incluido f2. No borres ningún archivo, carpeta ni corrida, y no toques f3\b4, los .ini, el código ni la carpeta de ningún juego. Haz antes un inventario con SHA256, prueba con 5 carpetas y enséñame el resultado; si todas las rutas y los SHA256 coinciden, sigue con el resto sin preguntarme. No lo ejecutes mientras haya un juego o una prueba en marcha. Al terminar, comprueba todos los SHA256, dime los GB libres antes y después, haz que las pruebas nuevas enlacen sus DLL en vez de copiarlas y anota la herramienta en los dos README. Deja la fase 4 (un solo demo con -diag, -diag-group y -diag-seq, y la tabla de los 793 elementos) como propuesta para el cierre de 1_B y recuérdamela entonces. De la fase 5 no hagas nada sin preguntarme."
