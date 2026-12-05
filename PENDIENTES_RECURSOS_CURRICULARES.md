# Recursos y capacidades curriculares

Work mantiene este registro y retira cada ficha o subencargo al confirmar que su integración está completa. Work conserva en [PENDIENTES_WORK.md](PENDIENTES_WORK.md) las incorporaciones de capacidades ya implementadas que esperan la revisión curricular de su lección. Los encargos a Codex se registran cuando se identifica una capacidad pendiente o un fallo técnico reproducible del motor o sus herramientas de autoría.

La revisión visual y la escucha rutinarias corresponden al usuario durante el estudio y no mantienen abiertos encargos técnicos concluidos. Sus anomalías concretas sí se registran y atienden. Las capturas reales necesarias para enseñar proyectos siguen siendo responsabilidad de Work.

## IMÁGENES POR GENERAR E INTEGRAR

Sin pendientes.

## CAPACIDADES POR IMPLEMENTAR E INTEGRAR

### Programación 1 · U4L2, página 3 · Encabezados y datos de una tabla de casos

Work solicita a Codex una tabla de lectura con columnas y celdas declaradas por el autor. En la lección española «For y límites de un recorrido», el bloque `u4l2_comparacion_de_paneles` usa la vista de tabla de una traza. Esa vista fija «Caso», «Variables», «Condición» y «Consola acumulada» y representa cada variable con sus valores anterior y actual. La tabla que necesita esta página compara tres ejecuciones completas. El total de vueltas se obtiene contando las ejecuciones del cuerpo. El programa declara las variables `panel` y `ultimoPanel`.

**Contenido para integrar.** Título «Qué números de panel aparecen en la consola según el último panel elegido». Cada línea corresponde a una ejecución del programa visible en la página. En la primera columna, el encabezado identifica qué significa la entrada y cada celda contiene únicamente el número.

| Último panel solicitado | Primera comparación del bucle | Total de vueltas | Salida final de la consola |
| --- | --- | --- | --- |
| 2 | `3 <= 2` → `false` | 0 | `Listo` |
| 3 | `3 <= 3` → `true` | 1 | `3 Listo` |
| 5 | `3 <= 5` → `true` | 3 | `3 4 5 Listo` |

**Comprobación de Codex.** Admitir estos datos en un recurso de lectura sin respuesta obligatoria. Mostrar los encabezados una vez en la cuadrícula. Al reducir el ancho, conservar la asociación de cada dato con su encabezado. Respetar el marcado de las comparaciones C++, los booleanos y la salida literal. Conservar el sombreado inicial y la iluminación conforme se lee cada dato, incluida la primera celda numérica. La prueba publicada de sombreado en `step_card_reading_test.hpp` exige literalmente «Último panel solicitado: 2» en esa celda. Adaptar esa prueba para comprobar el sombreado del valor `2` bajo su encabezado y mantener la cobertura de las tablas anteriores.

**Integración de Work.** Cuando el lector y el validador admitan la tabla, incorporar las tres filas al lado del programa y comprobar en Windows su lectura y la reapertura con el progreso previo.
