# Recursos y capacidades curriculares

Work mantiene este registro y retira cada ficha o subencargo al confirmar que su integración está completa. Work conserva en [PENDIENTES_WORK.md](PENDIENTES_WORK.md) las incorporaciones de capacidades ya implementadas que esperan la revisión curricular de su lección. Los encargos a Codex se registran cuando se identifica una capacidad pendiente o un fallo técnico reproducible del motor o sus herramientas de autoría.

La revisión visual y la escucha rutinarias corresponden al usuario durante el estudio y no mantienen abiertos encargos técnicos concluidos. Sus anomalías concretas sí se registran y atienden. Las capturas reales necesarias para enseñar proyectos siguen siendo responsabilidad de Work.

## IMÁGENES POR GENERAR E INTEGRAR

Sin pendientes.

## CAPACIDADES POR IMPLEMENTAR E INTEGRAR

### PENDIENTE_ID `pruebas_independientes_de_la_edicion_u6l3`

- **ESTADO** — PENDIENTE.
- **UBICACIONES** — Programación 1, U6L3, `app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__funciones_y_contratos/lesson_retorno_y_caminos.json`. Casos de prueba relativos a `block_0002_0029`, `block_0005_0019` y `block_0006_0022`. Afecta a las pruebas de autoría y a la preparación de la regresión nativa.
- **OBJETIVO PEDAGÓGICO** — Poder revisar una plantilla y ampliar los ejercicios sin que las pruebas automáticas dependan de que la lección siga en su edición anterior.
- **TIPO DE INTERACCIÓN, DATOS Y CONDICIONES** — En `9ce8f83d`, ejecutar las suites `test_input_dependency_authoring` y `test_publication_history` con el contenido anterior y luego con la revisión de U6L3. La primera compara la lista vigente con otra a la que quita `functionCases` y `earlyReturns`. La segunda intenta añadir otra vez los dos renglones que ya están en la plantilla de la página 3. La prueba nativa de publicación también presupone una plantilla anterior sin esos renglones. Los fallos aparecen aunque la plantilla nueva y las funciones ya se abran correctamente en el lector.
- **CAPACIDAD FALTANTE Y EXPERIENCIA DESEADA** — Preparar los estados anterior y posterior de los ensayos con datos de prueba independientes de la lección que se publique. Conservar las comprobaciones de formato, retorno anticipado, límites, llamada aislada, progresión y detección de alteraciones. Una revisión posterior de redacción debe dejar intacto el significado de las pruebas.
- **RESPUESTA O ESTADO CORRECTO Y RETROALIMENTACIÓN** — La revisión de formato por sí sola conserva los aciertos existentes. Incorporar los requisitos de procedimiento pide verificar solo los programas afectados. La prueba debe distinguir ambos motivos, conservar los borradores y fallar si se alteran los resultados que debe exigir el editor.
- **CRITERIOS DE VERIFICACIÓN** — Pasar ambas suites con el contenido previo, el actual y una nueva revisión de prueba. Comprobar en Windows `native.publication_history` con cero, uno y tres aciertos en el editor de la página 3, tabla parcial y dos reaperturas. Mantener el rechazo de cambios ejecutables presentados como espaciado. No cambiar la lección para satisfacer una precondición de los ensayos.
- **RECURSO O IMPLEMENTACIÓN** — `scripts/curriculum/test_input_dependency_authoring.py`, `scripts/curriculum/test_publication_history.py`, `scripts/curriculum/publication_history_fixture.py` y `native/platform/windows/publication_catalog_test.hpp`. Control y fallos en `C:\LGAED-QA\604integracion\original-result.txt`, `final-input.txt`, `final-history.txt` y `contrato.json`.

### PENDIENTE_ID `verificar_asignaciones_y_llamadas_u6l4`

- **ESTADO** — PENDIENTE.
- **UBICACIONES** — Programación 1, U6L4, «Parámetros por valor y ámbito», `app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__funciones_y_contratos/lesson_copia_y_ambito.json`, lección `cpp_fundamentals__edition_es_1__funciones_y_contratos__copia_y_ambito`. Página 3, `block_0002_0024`. Página 6, `block_0005_0004`. Página 7, `block_0006_0016`.
- **OBJETIVO PEDAGÓGICO** — Distinguir una asignación a una variable existente de una declaración, usar como argumento el resultado del primer avance y conservar la puntuación de una ronda antes de calcular la siguiente.
- **TIPO DE INTERACCIÓN, DATOS Y CONDICIONES** — En la página 3, devolver directamente el precio rebajado o el original con dos retornos produce las 21 salidas correctas sin ejercitar el ámbito de `total`. En la página 6, escribir `nivel = 5;` en lugar de llamar de nuevo a `siguiente` produce la salida solicitada para el nivel fijo tres. En la página 7, sustituir las dos asignaciones por `puntos = trasRonda(propuesta);` conserva las 21 salidas, pero omite guardar en `puntos` la puntuación de la primera ronda antes de la segunda llamada.
- **CAPACIDAD FALTANTE Y EXPERIENCIA DESEADA** — Permitir comprobar estos pasos del programa cuando constituyan el objetivo explícito del ejercicio. El mismo resultado de consola puede proceder de cálculos internos distintos. Admitir expresiones equivalentes que sí cumplan los pasos pedidos y preservar la libertad de implementación en los ejercicios que solo exijan un resultado.
- **RESPUESTA O ESTADO CORRECTO Y RETROALIMENTACIÓN** — En la página 3, orientar a declarar la variable antes del condicional y actualizarla dentro del bloque. En la 6, pedir que el segundo avance utilice el nivel que dejó el primero. En la 7, indicar en qué momento debe actualizarse la puntuación de la partida. Dar la pista específica sin mostrar la solución antes del acierto.
- **CRITERIOS DE VERIFICACIÓN** — Contrastar las tres variantes descritas con las referencias y soluciones válidas alternativas en Windows. Evitar acreditar el paso por su mera presencia en un comentario o en instrucciones que nunca se ejecutan. Verificar borradores, intentos, corrección, guardado, reapertura y conservación de los demás ejercicios. Mantener un único ensayo manual obligatorio por editor.
- **RECURSO O IMPLEMENTACIÓN** — Ejemplos contrastados con MSVC en `C:\LGAED-QA\editorial604-cpp\equivalencias_cbee48bfa16e6d.json`. Identidad de los casos con la edición de los recuadros en `equivalencia_total_0c3ec88a0cc400.json`.
