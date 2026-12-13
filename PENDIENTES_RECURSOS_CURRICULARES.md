# Recursos y capacidades curriculares

Work mantiene este registro y retira cada ficha o subencargo al confirmar que su integración está completa. Work conserva en [PENDIENTES_WORK.md](PENDIENTES_WORK.md) las incorporaciones de capacidades ya implementadas que esperan la revisión curricular de su lección. Los encargos a Codex se registran cuando se identifica una capacidad pendiente o un fallo técnico reproducible del motor o sus herramientas de autoría.

La revisión visual y la escucha rutinarias corresponden al usuario durante el estudio y no mantienen abiertos encargos técnicos concluidos. Sus anomalías concretas sí se registran y atienden. Las capturas reales necesarias para enseñar proyectos siguen siendo responsabilidad de Work.

## IMÁGENES POR GENERAR E INTEGRAR

Sin pendientes.

## CAPACIDADES POR IMPLEMENTAR E INTEGRAR

### Edición de todo el contenido curricular después de publicar

Work debe poder editar todo el currículo de Windows desde sus archivos, tantas veces como haga falta, incluso si el estudiante ya inició o terminó el material. El encargo a Codex abarca el lector, el catálogo, la validación de autoría, las pruebas y la recuperación del progreso. Una vez implementada esta capacidad, una revisión curricular ordinaria se completa cambiando los datos de autoría y comprobando el resultado. El ejecutable y sus pruebas de comportamiento deben admitir las sucesivas revisiones.

**Qué debe poder editar Work**

- Crear, reordenar, mover, dividir, combinar, sustituir o retirar rutas, cursos, unidades, lecciones, páginas y bloques. Editar sus nombres, relaciones, requisitos de acceso y orden de estudio.
- Editar cada elemento de lectura y práctica, incluidos textos, títulos, código, ejemplos, tablas, fórmulas, simulaciones, diagramas, imágenes y audios. En una tabla de casos, Work elige los encabezados, las filas, las columnas, su orden y el contenido de cada celda.
- Añadir, revisar, sustituir o retirar cualquier ejercicio o actividad curricular. También son editables sus enunciados, pistas, código inicial, opciones, entradas, respuestas válidas, soluciones, salidas esperadas y criterios de evaluación.

**Qué debe ocurrir con el estudiante.** Cuando Work modifique la organización, debe poder indicar dónde continúa el material trasladado, dividido, combinado o sustituido. El catálogo y el lector deben abrir la edición vigente, resolver la posición guardada y aplicar sus requisitos. Conservar las respuestas, los intentos, los borradores y la lectura que correspondan al contenido vigente. Un cambio de redacción debe conservar el acierto compatible; un cambio de criterio requiere volver a evaluar la evidencia del ejercicio afectado. Si la respuesta anterior aún satisface el criterio, conserva el acierto. Si deja de satisfacerlo, el estudiante puede resolver ese ejercicio en su nueva versión y conserva el resto de su avance. Una revisión curricular no requiere empezar de nuevo el curso.

**Cómo comprobar la capacidad general.** Usar un currículo de prueba independiente de las lecciones publicadas y un perfil con lecturas, respuestas y borradores guardados. Aplicar al menos dos revisiones sucesivas cambiando solo los archivos curriculares. En una revisión, renombrar y mover una lección a otra unidad, dividir una página, editar texto, código y recursos, y variar el número, el orden y los encabezados de las columnas de una tabla. En otra, combinar o retirar contenido, modificar un requisito y corregir el criterio de un ejercicio. Abrir desde el catálogo con un perfil nuevo y con perfiles guardados antes de cada revisión. Verificar el destino de reanudación, la conservación del trabajo compatible y los dos resultados posibles de la revalidación con respuestas previas distintas. Comprobar que los datos inválidos aún producen un diagnóstico útil. Las pruebas del motor deben seguir comprobando navegación, evaluación, narración y sombreado cuando Work cambie una frase, una celda, una respuesta o el orden de una página real.

Probar también la actualización directa de la primera a la tercera versión y una segunda reapertura. El contenido vigente y el progreso recuperado deben coincidir con los obtenidos al actualizar por etapas. Los elementos trasladados se cuentan una sola vez en el catálogo. El texto nuevo comienza pendiente de lectura. Las comprobaciones automáticas conservan los intentos del estudiante y sus borradores. Si se necesitan identidades o datos de migración, la herramienta de autoría debe admitirlos mediante el mismo procedimiento para cualquier curso.

**Bloqueos comprobados en la versión publicada.** En una copia de la U4L2, cambiar solo «Último panel solicitado: 2» por «Último panel elegido: 2» en una celda de lectura produjo el error `A response/code contract changed`. La prueba de sombreado en `step_card_reading_test.hpp` abre esa lección real y exige el texto anterior. La vista de tabla fija cuatro encabezados en el lector. En pruebas independientes, el procedimiento de reordenación rechazó añadir una página nueva al mismo recorrido y el validador rechazó cambiar la opción correcta de un ejercicio publicado conservando su identidad. Revisar estas restricciones y las excepciones por actividad en `validar_json_programacion.py` y `stable_state_layout.py`. Una referencia rota o una solución incoherente sigue siendo un error de autoría; una edición válida debe poder expresarse y comprobarse de forma general.

**Prueba de conservación en U4L10 de Programación 1.** En Windows, al actualizar un perfil de prueba con la lección terminada, reformular varias opciones a la vez en cuatro preguntas dejó sin acreditar cuatro de los once aciertos. Añadir una línea en blanco con cuatro espacios después del comentario de los editores de las páginas 2 y 4 hizo que el lector pidiera volver a comprobar esos dos programas. Los tres códigos y sus entradas se conservaron. Al mantener las opciones y plantillas originales se recuperaron los once aciertos y los tres editores acreditados. Esta es la versión activa.

Para comprobar la edición general, repetir cada cambio por separado. Cuando solo cambie la redacción de varias opciones, permitir identificar la correspondencia de cada opción sin suponer que siempre conserva su posición. Al añadir la línea de escritura a las dos plantillas, conservar los logros si siguen siendo válidos el programa guardado y sus criterios de evaluación. Verificar también un cambio de criterio que sí requiera evaluar de nuevo. Cuando se compruebe la conservación, Work podrá incorporar esas líneas a las plantillas.

**Primera aplicación en contenido real.** Programación 1, U4L2, página 3, bloque actual `u4l2_comparacion_de_paneles`. Título «Qué números de panel aparecen en la consola según el último panel elegido». Cada fila resume una ejecución del programa. El total se obtiene contando las ejecuciones del cuerpo. Mostrar «Último panel solicitado» una vez como encabezado y escribir únicamente el número en cada celda de esa columna.

| Último panel solicitado | Primera comparación del bucle | Total de vueltas | Salida final de la consola |
| --- | --- | --- | --- |
| 2 | `3 <= 2` → `false` | 0 | `Listo` |
| 3 | `3 <= 3` → `true` | 1 | `3 Listo` |
| 5 | `3 <= 5` → `true` | 3 | `3 4 5 Listo` |

La tabla es de lectura. Al estrechar la ventana, cada dato conserva su asociación con el encabezado. La narración respeta el marcado de las comparaciones C++, los booleanos y la salida literal. Las celdas empiezan sombreadas y se iluminan a medida que se lee su contenido. Mantener la cobertura de sombreado con una tabla de prueba que pertenezca a las pruebas del lector.

**Integración de Work.** Incorporar la tabla en la lección cuando esté disponible el soporte correspondiente y comprobar su lectura y reapertura con el progreso previo. La ficha general seguirá abierta hasta verificar las revisiones de estructura, materiales y evaluación.
