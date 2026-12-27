# Recursos y capacidades curriculares

Work mantiene este registro y retira cada ficha o subencargo al confirmar que su integración está completa. Work conserva en [PENDIENTES_WORK.md](PENDIENTES_WORK.md) las incorporaciones de capacidades ya implementadas que esperan la revisión curricular de su lección. Los encargos a Codex se registran cuando se identifica una capacidad pendiente o un fallo técnico reproducible del motor o sus herramientas de autoría.

La revisión visual y la escucha rutinarias corresponden al usuario durante el estudio y no mantienen abiertos encargos técnicos concluidos. Sus anomalías concretas sí se registran y atienden. Las capturas reales necesarias para enseñar proyectos siguen siendo responsabilidad de Work.

## IMÁGENES POR GENERAR E INTEGRAR

Sin pendientes.

## CAPACIDADES POR IMPLEMENTAR E INTEGRAR

### PENDIENTE_ID `pista_concreta_en_tablas_numericas_u5l6`

- **ESTADO** — PENDIENTE.
- **UBICACIONES** — `app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__colecciones_y_recorridos/lesson_acumular_contar_y_seleccionar.json`. Curso `cpp_fundamentals`, unidad `cpp_fundamentals__edition_es_1__colecciones_y_recorridos`, lección `cpp_fundamentals__edition_es_1__colecciones_y_recorridos__acumular_contar_y_seleccionar`. Página 3, actividad `acumular_cajas_y_piezas_por_vuelta` (`block_0002_0010`), respuesta `acumulados`, campo `piezas_4`.
- **OBJETIVO PEDAGÓGICO** — Distinguir cuántas piezas contiene la caja recién revisada de cuántas reúnen las cajas elegidas hasta ese momento.
- **TIPO DE INTERACCIÓN Y DATOS** — En la tabla numérica de Windows, escribir por filas `0, 0`, `1, 4`, `2, 10` y `2, 0`. Comprobar la respuesta. Solo el último valor es incorrecto. El lector presenta la pista del autor y, tras identificar la casilla, añade «Revisa qué relación debe cumplir tu respuesta y contrasta cada paso con la definición y los datos del enunciado antes de volver a intentarlo». También ocurre al recuperar el intento guardado.
- **CAPACIDAD FALTANTE Y EXPERIENCIA DESEADA** — En cualquier tabla numérica con una pista propia aplicable, identificar la casilla que se debe revisar y presentar la pista una sola vez. Poder prescindir del consejo genérico adicional tanto en pantalla como en la lectura. Mantener los diagnósticos específicos de campos incompletos o mal escritos y la orientación de reserva cuando falte una pista propia.
- **RESPUESTA O ESTADO CORRECTO Y RETROALIMENTACIÓN** — La cuarta caja tiene una pieza. Al no alcanzar cuatro, conserva los dos totales de la fila anterior. La última fila correcta es `2, 10`. Al fallar, orientar con la pista publicada sin revelar la solución ni acreditar el ejercicio. Al acertar, mostrar la explicación de las cuatro filas.
- **CRITERIOS DE VERIFICACIÓN** — Probar fallo, cierre y reapertura, corrección y avance en Windows. Conservar los ocho valores, intentos y aciertos al reabrir. Verificar los rótulos y la lectura en cada estado, una tabla sin pista propia y otra con diagnóstico específico. Respetar la protección de las opciones en respuestas mixtas.
- **RECURSO O IMPLEMENTACIÓN** — La pista está en `feedback.incorrect`. El añadido procede de `math_ui_review_process` al componer la respuesta en `native/narration/worker/WindowsMathBridge.kt`. Sin dependencias de otras fichas.
