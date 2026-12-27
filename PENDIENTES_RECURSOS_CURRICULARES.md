# Recursos y capacidades curriculares

Work mantiene este registro y retira cada ficha o subencargo al confirmar que su integración está completa. Work conserva en [PENDIENTES_WORK.md](PENDIENTES_WORK.md) las incorporaciones de capacidades ya implementadas que esperan la revisión curricular de su lección. Los encargos a Codex se registran cuando se identifica una capacidad pendiente o un fallo técnico reproducible del motor o sus herramientas de autoría.

La revisión visual y la escucha rutinarias corresponden al usuario durante el estudio y no mantienen abiertos encargos técnicos concluidos. Sus anomalías concretas sí se registran y atienden. Las capturas reales necesarias para enseñar proyectos siguen siendo responsabilidad de Work.

## IMÁGENES POR GENERAR E INTEGRAR

Sin pendientes.

## CAPACIDADES POR IMPLEMENTAR E INTEGRAR

### PENDIENTE_ID `ampliar_comprobaciones_de_entrada_publicadas_u5l12`

- **ESTADO** — PENDIENTE.
- **UBICACIONES** — `app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__colecciones_y_recorridos/lesson_informes_y_transferencia_de_colecciones.json`. Curso `cpp_fundamentals`, unidad `cpp_fundamentals__edition_es_1__colecciones_y_recorridos`, lección `cpp_fundamentals__edition_es_1__colecciones_y_recorridos__informes_y_transferencia_de_colecciones`. Página 7, editor C++ `block_0006_0020` con entrada inicial `4 2 8 3 3`.
- **OBJETIVO PEDAGÓGICO** — Conservar la mitad de una unidad al promediar dos cantidades centrales cuya suma es impar.
- **TIPO DE INTERACCIÓN, DATOS Y CONDICIONES** — En un perfil nuevo de Windows, usar la solución de referencia y cambiar únicamente la mediana del caso par por `mediana = (izquierda + derecha) / 2;`. Se acredita el programa porque la prueba inicial y las ocho comprobaciones internas admiten ese error. Al ejecutar el ensayo opcional `2 1 2` aparece `Media=2.5 Mediana=2` y el lector detecta la diferencia.
- **CAPACIDAD FALTANTE Y EXPERIENCIA DESEADA** — Permitir a Work añadir una comprobación automática a editores publicados con ocho comprobaciones, conservando las existentes, su orden y los aciertos anteriores. El estudiante sigue ejecutando solo el primer caso para avanzar. Los ensayos adicionales siguen siendo opcionales.
- **RESPUESTA O ESTADO CORRECTO Y RETROALIMENTACIÓN** — Con `2 1 2` las cantidades corregidas son dos y tres. La suma de cinco dividida entre dos debe dar `Mediana=2.5`. En un intento nuevo, si la salida difiere, indicar que se revise el cálculo con otros datos, sin revelar la solución ni acreditar ese intento. Aceptar la división que conserva la fracción y los dos finales de salida admitidos.
- **CRITERIOS DE VERIFICACIÓN** — Comprobar en autoría y Windows que se admite la ampliación y se impide alterar las comprobaciones anteriores. Probar el error, la corrección, el avance y la reapertura con borrador, entrada, intentos y aciertos preservados. Verificar el uso con otro editor sin excepciones por lección.
- **RECURSO O IMPLEMENTACIÓN** — `compilerInputChecks`, `scripts/curriculum/stable_state_layout.py` y `docs/CPP_OUTPUT_CHECK.md`. Tras la ampliación de Codex, Work incorporará el caso `2 1 2` con las salidas del ensayo ya publicado y verificará la integración.
