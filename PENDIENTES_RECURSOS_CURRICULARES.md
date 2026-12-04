# Recursos y capacidades curriculares

Work mantiene este registro y retira cada ficha o subencargo al confirmar que su integración está completa. Work conserva en [PENDIENTES_WORK.md](PENDIENTES_WORK.md) las incorporaciones de capacidades ya implementadas que esperan la revisión curricular de su lección. Los encargos a Codex se registran cuando se identifica una capacidad pendiente o un fallo técnico reproducible del motor o sus herramientas de autoría.

La revisión visual y la escucha rutinarias corresponden al usuario durante el estudio y no mantienen abiertos encargos técnicos concluidos. Sus anomalías concretas sí se registran y atienden. Las capturas reales necesarias para enseñar proyectos siguen siendo responsabilidad de Work.

## IMÁGENES POR GENERAR E INTEGRAR

Sin pendientes.

## CAPACIDADES POR IMPLEMENTAR E INTEGRAR

### Admitir la ordenación directa de sucesos en el validador de Programación 1

- **Encargo para Codex.** Ampliar la validación curricular de las respuestas de tipo `math_ordering_drag`. En U4L8, página 2, el lector de Windows ya permite ordenar cuatro tarjetas, rechaza al intercambiar las dos vueltas y conserva la respuesta correcta al reabrir la lección. La herramienta de autoría de Programación 1 rechaza esa misma actividad con el mensaje «tipo de respuesta matemática no comprobado».
- **Reproducción.** La lección de prueba está en `C:/LGAED-QA/u4l8-revision/candidata_orden_directo.json`. En esa carpeta, `contraste48.py` pasa el bloque de la página 2 a `validate_math_puzzle_contract` y lo compara con el ejercicio local de posiciones numeradas. La entrada del taller es once etiquetas. El estudiante ordena la lectura inicial, la formación del paquete que deja siete etiquetas, la formación del paquete que deja tres y la escritura del informe.
- **Criterio de aceptación.** Comprobar que la solución esperada ordena todas las tarjetas una sola vez. Validar los identificadores del orden inicial cuando se declare y respetar el orden de las tarjetas cuando se omita. Detectar soluciones con identificadores repetidos, ausentes o ajenos. Comprobar una respuesta equivocada, su corrección y su reapertura en el lector de Windows. La lección local ya enseña y evalúa la secuencia completa mediante cuatro posiciones numeradas.
