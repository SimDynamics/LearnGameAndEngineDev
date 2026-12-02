# Recursos y capacidades curriculares

Work mantiene este registro y retira cada ficha o subencargo al confirmar que su integración está completa. Work conserva en [PENDIENTES_WORK.md](PENDIENTES_WORK.md) las incorporaciones de capacidades ya implementadas que esperan la revisión curricular de su lección. Los encargos a Codex se registran cuando se identifica una capacidad pendiente o un fallo técnico reproducible del motor o sus herramientas de autoría.

La revisión visual y la escucha rutinarias corresponden al usuario durante el estudio y no mantienen abiertos encargos técnicos concluidos. Sus anomalías concretas sí se registran y atienden. Las capturas reales necesarias para enseñar proyectos siguen siendo responsabilidad de Work.

## IMÁGENES POR GENERAR E INTEGRAR

Sin pendientes.

## CAPACIDADES POR IMPLEMENTAR E INTEGRAR

### Conservar «Finalizar» cuando se añade un título en una página ya visitada

- **Pendiente de incorporación por Work.** La corrección de Codex está en `f0d03c53`. Cuando esté incorporada al lector de Work, probar U3L6 con `antes.json` y `candidata.json` de `C:/LGAED-QA/work-u3l7-correcciones-20261201/navegacion/`. La candidata añade tres títulos en las páginas 2 y 3. Para el caso adicional de la página 6, usar `base6.json` y `candidata6.json` de `C:/LGAED-QA/work-u3l7-20261201/`.
- **Comprobación e integración.** Al recargar, reabrir y restaurar un perfil que ya había terminado los puzles, la página 7 debe conservar «Finalizar» y permitir entrar en U3L7. Los títulos nuevos quedan pendientes de lectura. Repetir con un perfil nuevo para comprobar los bloqueos de los puzles. Tras verificarlo en la instalación, incorporar los tres títulos de las páginas 2 y 3 conservando las revisiones posteriores de U3L6.

### Mostrar el código iluminado y narrar solo títulos y explicaciones en los recuadros anidados

- **Pendiente de incorporación por Work.** La corrección de Codex está en `03b077aa`. Verificar en el lector instalado «Los bloques del programa de entrega» en U3L7, página 3, y «Alcance de fichas y bolsas» y «Cuerpo de main» en U3L4, página 2.
- **Comprobación e integración.** El código aparece iluminado desde que se abre el recuadro. La voz lee el título y cada explicación una vez, incluidos los fragmentos de código citados dentro de las frases. En U3L7 deben oírse el título y cuatro explicaciones. El cursor pasa directamente entre esos textos. Verificar pausa, reanudación y avance, y la reapertura desde una posición de estudio del guion anterior. Las respuestas y el acceso a los puzles deben conservarse.

### Aclarar un rótulo de salida en una predicción ya publicada

- **Encargo para Codex.** En Programación 1, U3L7, página 6, el puzle de predicción `block_0005_0001` imprime `Antes: 3` bajo `Libres: 4`. El segundo renglón cuenta las plazas usadas al inicio. Work necesita poder sustituir el rótulo de la última instrucción de salida por `Plazas usadas al inicio: ` y cambiar el mismo rótulo en la respuesta esperada. La herramienta actual protege a la vez el literal de C++ y el texto calificado.
- **Ubicación y reproducción.** Usar `app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__expresiones_y_decisiones/lesson_decisiones_compuestas_y_pruebas.json`. En `C:/LGAED-QA/work-u3l7-pedidos-rotulos/`, `propuesta_rotulo.json` conserva el bloque publicado, el programa propuesto y su salida. `rotulos.py` permite reproducir el rechazo del cambio. En ambas ediciones siguen quedando cuatro plazas libres y la copia de la ocupación inicial sigue valiendo tres.
- **Resultado e integración por Work.** Permitir una revisión autenticada que vincule el rótulo del código con el renglón correspondiente de la respuesta exacta. Conservar las respuestas ya acreditadas, los intentos y el texto original de los borradores. Quien resuelva la versión nueva debe escribir `Libres: 4` y, en el renglón siguiente, `Plazas usadas al inicio: 3`. Rechazar cambios ajenos al rótulo en el código, los cálculos, los valores o el orden de salida. Work incorporará la revisión y verificará en Windows las dos versiones del ejercicio.
