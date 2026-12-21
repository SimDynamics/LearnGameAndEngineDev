# Recursos y capacidades curriculares

Work mantiene este registro y retira cada ficha o subencargo al confirmar que su integración está completa. Work conserva en [PENDIENTES_WORK.md](PENDIENTES_WORK.md) las incorporaciones de capacidades ya implementadas que esperan la revisión curricular de su lección. Los encargos a Codex se registran cuando se identifica una capacidad pendiente o un fallo técnico reproducible del motor o sus herramientas de autoría.

La revisión visual y la escucha rutinarias corresponden al usuario durante el estudio y no mantienen abiertos encargos técnicos concluidos. Sus anomalías concretas sí se registran y atienden. Las capturas reales necesarias para enseñar proyectos siguen siendo responsabilidad de Work.

## IMÁGENES POR GENERAR E INTEGRAR

Sin pendientes.

## CAPACIDADES POR IMPLEMENTAR E INTEGRAR

### Acreditar diagnósticos intencionales en lecciones nuevas y revisadas

- **PENDIENTE_ID** `diagnosticos_compilacion_ediciones_curriculares`
- **Estado** PENDIENTE
- **Ubicaciones** en [Programación 1, U6L2](app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__funciones_y_contratos/lesson_declaraciones_y_firmas.json), curso `cpp_fundamentals`, unidad `cpp_fundamentals__edition_es_1__funciones_y_contratos`, lección `cpp_fundamentals__edition_es_1__funciones_y_contratos__declaraciones_y_firmas`. Se necesita la comprobación entre la pregunta de diagnóstico y el editor de reparación en cada uno de estos puntos.
  - P15, `diagnostico_enlace`, antes de `block_0014_0014` (bloque 15), «Incorporar la fuente que contiene la definición». Con solo `main.cpp` seleccionado se compila la llamada, pero falta la definición de `diferencia(int,int)` en el enlace. MSVC comunica LNK2019 seguido de LNK1120.
  - P16, `diagnostico_retorno`, antes de `block_0015_0014` (bloque 15), «Corregir el tipo en el archivo de la definición». Se seleccionan ambas fuentes. La cabecera declara retorno `int` y `diferencia.cpp` define retorno `double` para la misma firma. MSVC comunica C2556 y C2371 al compilar esa fuente.
  - P18, `diagnostico_cabecera`, antes de `block_0017_0012` (bloque 13), «Reparar la inclusión en el archivo que contiene la llamada». Se seleccionan ambas fuentes. La primera inclusión de `main.cpp` pide `diferencia_ausente.h`. Solo existe `diferencia.h`. MSVC comunica C1083 durante el preprocesamiento.
- **Objetivo pedagógico y experiencia deseada.** El estudiante debe provocar y reconocer cada error antes de repararlo. El lector acredita haber obtenido el diagnóstico previsto y muestra la explicación de su causa. La reparación posterior sigue siendo independiente y exige la salida `7`.
- **Tipo de interacción.** Compilar un proyecto de varias pestañas con la selección de fuentes indicada. Conservar por separado el acierto del diagnóstico y el de la reparación.
- **Capacidad faltante y reproducción.** Al preparar una lección propia de la edición con el `compileCheck` de cada proyecto histórico, la autoría exige el bloque inicial, el propietario y la procedencia editorial originales. `courseEditionSource` solo permite copiar la lección completa sin revisarla. Se necesita autoría general para proyectos nuevos y revisiones de código, archivos, selección, explicaciones y ubicación, sin fijar en el motor cada edición o cada ejemplo.
- **Datos y condiciones.** Usar como casos de aceptación los tres proyectos iniciales de los editores indicados. Conservar la compatibilidad con los diagnósticos históricos y con el progreso válido. La comprobación de salida por sí sola no acredita qué fallo se produjo.
- **Respuesta o estado correcto y retroalimentación.** Solo acredita el fallo previsto en la etapa, fuente y causa pedidas. Explicar respectivamente qué definición falta, qué tipos se contradicen o qué archivo se solicitó. Ante un diagnóstico distinto mostrar la discrepancia y permitir reintentar. Un fallo de herramienta, una fuente distinta con otro error o una compilación exitosa no acreditan el diagnóstico.
- **Verificación e implementación.** Corresponde a Codex habilitar la capacidad en autoría y en el lector de Windows. Probar los tres aciertos, errores de la misma familia con otra causa, éxito inesperado, bloqueo lineal y reapertura con fuentes, selección, intentos y aciertos. Work incorporará y verificará las tres comprobaciones en el JSON indicado. Sin otras dependencias.
