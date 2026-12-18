# Recursos y capacidades curriculares

Work mantiene este registro y retira cada ficha o subencargo al confirmar que su integración está completa. Work conserva en [PENDIENTES_WORK.md](PENDIENTES_WORK.md) las incorporaciones de capacidades ya implementadas que esperan la revisión curricular de su lección. Los encargos a Codex se registran cuando se identifica una capacidad pendiente o un fallo técnico reproducible del motor o sus herramientas de autoría.

La revisión visual y la escucha rutinarias corresponden al usuario durante el estudio y no mantienen abiertos encargos técnicos concluidos. Sus anomalías concretas sí se registran y atienden. Las capturas reales necesarias para enseñar proyectos siguen siendo responsabilidad de Work.

## IMÁGENES POR GENERAR E INTEGRAR

Sin pendientes.

## CAPACIDADES POR IMPLEMENTAR E INTEGRAR

### Cambiar las explicaciones de acierto y error de una tabla ya publicada

- PENDIENTE_ID `edicion_feedback_tabla_estaciones_u5l3`
- ESTADO `PENDIENTE`
- UBICACIONES. `app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__colecciones_y_recorridos/lesson_recorrer_valores_por_rango.json`. Curso `cpp_fundamentals`, unidad `cpp_fundamentals__edition_es_1__colecciones_y_recorridos`, lección `cpp_fundamentals__edition_es_1__colecciones_y_recorridos__recorrer_valores_por_rango`, página 3, actividad `copias_simular_tres_pedidos`, bloque `block_0002_0008`, respuesta `por_vuelta`.
- OBJETIVO PEDAGÓGICO Y EXPERIENCIA DESEADA. En la tabla de bicicletas, separar en párrafos la explicación de cada estación. Distinguir cuánto contiene la copia al inicio, cuánto contiene tras sumar dos y qué recupera el segundo recorrido del vector. Work necesita poder revisar la redacción de ambas respuestas de cualquier tabla de este tipo.
- TIPO DE INTERACCIÓN. Tabla de nueve campos numéricos de `math_multi_input`. Se conserva la evaluación existente.
- CAPACIDAD FALTANTE Y RECURSO. En `scripts/curriculum/stable_state_layout.py`, `revise_math_text_editorial` permite revisar `/prompt`, pero al revisar `/feedback/correct` o `/feedback/incorrect` de esta tabla rechaza el cambio con «Math option and feedback revisions require one single-choice response». Comprobar también la compatibilidad del lector de Windows.
- DATOS Y CONDICIONES. Mantener los identificadores, las nueve celdas, la validación, los intentos, el acierto y el progreso publicado. Permitir texto marcado y párrafos en ambas explicaciones junto con el enunciado revisado, sin exigir un cambio de respuesta.
- RESPUESTA O ESTADO CORRECTO. Las filas siguen siendo 5, 7, 5 para la primera estación, 0, 2, 0 para la segunda y 5, 7, 5 para la tercera.
- SOLUCIÓN O RETROALIMENTACIÓN. Al acertar, explicar por separado por qué la previsión cambia y el registro se conserva, incluso cuando la estación está vacía. Ante un error, orientar a localizar el elemento de la estación y la variable modificada antes de consultar el segundo bucle.
- CRITERIOS DE VERIFICACIÓN. Aceptar cambios sucesivos de ambas explicaciones sin modificar el contrato de la tabla. Rechazar un cambio de los valores esperados encubierto como edición de texto. Abrir y reabrir el ejercicio en Windows con una respuesta parcial y con un acierto anterior, verificar la recuperación y comprobar que se muestra la explicación nueva que corresponde en cada caso.
