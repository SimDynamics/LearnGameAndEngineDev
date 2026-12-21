# Recursos y capacidades curriculares

Work mantiene este registro y retira cada ficha o subencargo al confirmar que su integración está completa. Work conserva en [PENDIENTES_WORK.md](PENDIENTES_WORK.md) las incorporaciones de capacidades ya implementadas que esperan la revisión curricular de su lección. Los encargos a Codex se registran cuando se identifica una capacidad pendiente o un fallo técnico reproducible del motor o sus herramientas de autoría.

La revisión visual y la escucha rutinarias corresponden al usuario durante el estudio y no mantienen abiertos encargos técnicos concluidos. Sus anomalías concretas sí se registran y atienden. Las capturas reales necesarias para enseñar proyectos siguen siendo responsabilidad de Work.

## IMÁGENES POR GENERAR E INTEGRAR

Sin pendientes.

## CAPACIDADES POR IMPLEMENTAR E INTEGRAR

### Editar los encabezados y las etiquetas de una tabla publicada

- PENDIENTE_ID `edicion_rotulos_tablas_publicadas_u5l2`
- ESTADO `PENDIENTE`
- UBICACIÓN. Programación 1, U5L2, página 5. Archivo `app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__colecciones_y_recorridos/lesson_indices_y_limites_de_acceso.json`. Curso `cpp_fundamentals`, unidad `cpp_fundamentals__edition_es_1__colecciones_y_recorridos`, lección `cpp_fundamentals__edition_es_1__colecciones_y_recorridos__indices_y_limites_de_acceso`. Actividad `indices_retirar_pieza_tres_inventarios`, bloque `block_0004_0005`, respuesta `cajas` de tipo `math_multi_input`.
- OBJETIVO. La última caja es la única de la que se retira una pieza. Distinguir la caja modificada de la caja consultada en cada encabezado y en las etiquetas de las casillas, incluso al escucharlas por separado. Work ya aclaró el título, la explicación previa a la tabla y las explicaciones.
- CAPACIDAD. Permitir a Work revisar los textos visibles de los encabezados y las etiquetas de tablas publicadas con su marcado semántico. En `stable_state_layout.py`, `revise_math_text_editorial` rechaza tanto `/responses/0/headers/2` como `/responses/0/fields/1/label` con «Unsupported mathematical editorial text field». Admitir revisiones sucesivas en autoría, validación y lector de Windows, incluidas tablas con revisiones previas de enunciado y explicaciones.
- REVISIONES COMBINADAS. Comprobar también una tabla con una revisión de `/prompt` ya publicada. En una sola entrega, volver a redactar `/prompt` y revisar por primera vez `/feedback/correct` e `/feedback/incorrect`. La autoría y el lector de Windows aceptaron los tres textos, pero `validar_json_programacion.py --course cpp_fundamentals --base-ref HEAD` rechazó la combinación en U5L2 con «campos previos modificados sin autorización: prompt p5 b10». Comprobar la comparación contra la versión publicada al combinar campos nuevos y existentes, incluidos encabezados y etiquetas.
- INTEGRACIÓN DE WORK. En las columnas tercera y cuarta y las seis etiquetas asociadas, usar «Piezas restantes en la primera caja después de retirar una pieza de la última caja» y «Piezas restantes en la última caja después de retirar una pieza de esa caja». En cada campo identificar también el inventario correspondiente.
- VERIFICACIÓN. Comprobar los encabezados y las etiquetas revisados al reabrir la tabla, su lectura y la conservación de borradores, errores, aciertos e intentos. Mantener orden, identificadores, distribución, validadores y respuestas. Para los inventarios `{6}`, `{6, 6}` y `{6, 2, 1}` las filas correctas siguen siendo `0, 5, 5`, `1, 6, 5` y `2, 6, 0`. Rechazar cambios de evaluación encubiertos como revisiones de texto.
