# Recursos y capacidades curriculares

Work mantiene este registro y retira cada ficha o subencargo al confirmar que su integración está completa. Work conserva en [PENDIENTES_WORK.md](PENDIENTES_WORK.md) las incorporaciones de capacidades ya implementadas que esperan la revisión curricular de su lección. Los encargos a Codex se registran cuando se identifica una capacidad pendiente o un fallo técnico reproducible del motor o sus herramientas de autoría.

La revisión visual y la escucha rutinarias corresponden al usuario durante el estudio y no mantienen abiertos encargos técnicos concluidos. Sus anomalías concretas sí se registran y atienden. Las capturas reales necesarias para enseñar proyectos siguen siendo responsabilidad de Work.

## IMÁGENES POR GENERAR E INTEGRAR

Sin pendientes.

## CAPACIDADES POR IMPLEMENTAR E INTEGRAR

### PENDIENTE_ID `diagnostico_definicion_segun_contexto_cpp`

- **ESTADO** — PENDIENTE. Ajuste transversal de la explicación del rechazo. La evaluación de los resultados y del procedimiento ya funciona.
- **UBICACIONES** — Curso `cpp_fundamentals`, unidad `cpp_fundamentals__edition_es_1__funciones_y_contratos`. Directorio `app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__funciones_y_contratos/`.
  - Caso reproducido en `lesson_contexto_y_pila_de_llamadas.json`, lección `cpp_fundamentals__edition_es_1__funciones_y_contratos__contexto_y_pila_de_llamadas`, página 6, `block_0005_0009`. Comprobar también el editor de construcción libre de la página 8, `block_0007_0011`.
  - Contrastes en `lesson_recursion_finita_y_comparacion.json`, lección `cpp_fundamentals__edition_es_1__funciones_y_contratos__recursion_finita_y_comparacion`, páginas 7, 11 y 14, `block_0006_0009`, `block_0010_0007` y `block_0013_0012`.
- **OBJETIVO PEDAGÓGICO Y EXPERIENCIA DESEADA** — Al comprobar un programa, el estudiante debe reconocer qué función le falta definir y qué parte de la consigna debe revisar. Mencionar un archivo concreto o un espacio de nombres únicamente cuando el ejercicio realmente pide esa ubicación.
- **TIPO DE INTERACCIÓN Y DATOS** — En el único editor de la página 6, conservar la plantilla y escribir dentro de `main` la instrucción `cout << "M+4\nC+7\nP+7\nP-14\nC-7:14\nM-4:21";` sin definir las dos funciones. Se imprimen las seis líneas esperadas. El lector rechaza correctamente el programa pero indica «Define una sola función conjunto en el espacio de nombres y el archivo solicitados». El enunciado nunca pide elegir un archivo ni declarar un espacio de nombres.
- **CAPACIDAD FALTANTE Y RETROALIMENTACIÓN** — Adaptar el aviso compartido de definición ausente al contexto real del contrato. En este caso bastaría «Falta la definición de la función conjunto. Escribe el cuerpo de esa función para que el programa pueda llamarla». Distinguir, cuando se pueda determinar, la ausencia de una definición de una definición duplicada o situada en otro archivo. Evitar instrucciones sobre requisitos inexistentes. Mantener la misma información en pantalla y en la narración.
- **RESPUESTA Y VERIFICACIÓN** — Conservar el rechazo, permitir corregir y reintentar, aceptar soluciones equivalentes y conservar aciertos al reabrir. Contrastar un único archivo sin espacio de nombres obligatorio y un proyecto distinto que sí exija una ubicación. Verificar que en el segundo caso siga apareciendo la indicación pertinente y que ninguna pista revele ensayos privados. Usar el mismo mecanismo para prácticas nuevas sin condiciones por lección.
- **RECURSO** — Aviso compartido en `native/core/cpp_plan_source.hpp`, comprobación de la definición de cada función. Sin otras dependencias.
