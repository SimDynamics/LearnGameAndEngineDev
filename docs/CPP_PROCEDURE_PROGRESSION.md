# Procedimientos C++ que necesitarán las siguientes prácticas

## Alcance de la revisión

La referencia es la revisión `329798de` de Codex. El índice español
[de Programación 1](../app/src/main/assets/content/es/programming/cpp_fundamentals/course_cpp_fundamentals.json)
de la edición `cpp_desde_cero_2026` llega a U6L17. Las carpetas históricas
permiten anticipar el resto del curso. Este inventario no activa las lecciones,
no redefine sus objetivos y tampoco certifica la ejecución de los editores.
Para preparar un contrato, consulta [la guía de autoría](CPP_PROCEDURE.md).

Hay una diferencia importante entre comprobar una llamada y saber de dónde
salió su resultado. Una traza puede contener las llamadas previstas y la
salida correcta aunque un cálculo independiente haya producido esa salida.
Para cada obligación hay que identificar **qué dato cambia, en qué ejecución
y qué consecuencia observable debe cambiar con él**. Una comparación de
resultado basta cuando el ejercicio deja libre el método.

## Inventario reproducible de Programación 1

Bajo `app/src/main/assets/content/es/programming/cpp_fundamentals/`, sigue
`lessons` de cada `unit_<carpeta>.json` indicado abajo, por número. Abre el
`lesson_*.json` que tiene el mismo `id`. Cuenta las páginas y los bloques de
`pages[].blocks[]` de tipo `cpp_compiler`. Clasifica cada editor por
`outputCheck` o `compileCheck` y por la presencia de `sourceFiles` con
elementos. La última columna cuenta `outputCheck.cases[]` completos. Una
entrada con varias operaciones puede representar una sola sesión. Contar
sus líneas como casos independientes rompería la relación entre ellas.

| Tramo histórico | Carpeta | Páginas | Salida de un archivo | Salida de proyecto | Diagnóstico | Casos de salida |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| U6L18–20 | `funciones_y_contratos` | 50 | 3 | 15 | 9 | 59 |
| U7L1–7 | `errores_y_construccion_gradual` | 42 | 18 | 0 | 0 | 18 |
| U8L1–5 | `excepciones_y_recuperacion` | 23 | 9 | 0 | 0 | 9 |
| U9L1–14 | `datos_propios_y_estado_valido` | 127 | 33 | 0 | 5 | 33 |
| U10L1–6 | `aleatoriedad_y_reproducibilidad` | 49 | 20 | 0 | 0 | 20 |
| U11L1–22 | `texto_interpretacion_y_flujos` | 189 | 42 | 0 | 0 | 98 |
| U12L1–37 | `archivos_y_programa_completo` | 270 | 71 | 2 | 0 | 106 |
| **94 lecciones** | | **750** | **196** | **17** | **14** | **343** |

Los 227 editores incluyen 213 de salida. U6L19 contiene siete de salida y
siete diagnósticos de proyecto. U6L20 contiene ocho de salida y dos
diagnósticos de proyecto. Los cinco diagnósticos restantes son de un archivo
en U9. Las lecciones sin editor también cuentan en el inventario.

## Qué observar en cada tramo

La columna central indica controles útiles con el evaluador disponible.
La última identifica propiedades adicionales que esos controles por sí solos
dejan abiertas. Antes de exigir una de ellas hay que poder expresar y
comprobar la observación concreta durante la autoría.

| Lecciones | Controles aprovechables | Qué quedaría sin acreditar con esos controles |
| --- | --- | --- |
| U6L18–20 | Definición calificada, archivo, llamada observada, argumentos, omisión, retorno sustituido y salida de cliente. Mantener los diagnósticos de compilación y enlace por separado. | Que un vector conserve su contenido en todo instante, incluso entre dos observaciones iguales. La presencia del nombre de una función tampoco identifica por sí sola la sobrecarga seleccionada. |
| U7L1–7 | Contrastar fronteras, rechazo antes del cálculo, acumulación en una sesión, entrada vacía y comportamiento después de refactorizar. | Que toda ruta respete el dominio, que un valor de coma flotante se obtenga con la precisión solicitada o que el estudiante haya depurado la causa. |
| U8L1–5 | Comparar una secuencia válida, una operación rechazada y otra válida. Observar qué llamadas se omiten y qué estado queda visible. | Que se lance una excepción concreta, que se propague hasta el manejador indicado y que la recuperación ocurra en ese nivel. Una rama puede imprimir el mismo mensaje. |
| U9L1–6 y L7–14 | Diagnóstico exigido cuando corresponda. Contrastar construcción, consultas y cambios sucesivos mediante una interfaz observable. Probar copia y mutación posterior del original. | Identidad y vida de cada instancia, miembros privados, copia profunda y conservación continua de invariantes. Una instantánea de valores solo cubre el instante muestreado. |
| U10L1–6 | Repetir semilla, avanzar, reiniciar y variar el tamaño de la población. Comprobar intervalos, casos degenerados y repetición de candidatos según el objetivo. | Que dos operaciones usen el mismo generador y consuman exactamente su estado. Una muestra reproducible tampoco prueba la distribución. |
| U11L1–7, L8–16 y L17–22 | Ensayar lecturas, separación de tokens, precedencia y recuperación. Encadenar declaración, fallo, consulta y reasignación en una misma entrada. Contrastar qué llamada aporta un resultado interno. | Posición real del cursor, ocupación del búfer, estructura del análisis, modificación parcial de la tabla y restauración tras el fallo. Harían falta eventos de consumo y cambios de estado identificables. |
| U12L1–15 y L16–26 | Variar datos y formato. Ensayar registros duplicados, grupos, rechazo y lectura tras escritura. Verificar el informe y el estado posterior cuando sean observables. | Persistencia física, reemplazo atómico, identidad de flujos y procedencia de los datos recargados. Una respuesta de consola podría proceder de una copia en memoria. |
| U12L27–37 | Contrastar modelo, cliente y variante donde existan editores. Conservar las pruebas de integración del proyecto InspectionLog. | Instalación, depuración, documentación, publicación y reproducción en otro equipo requieren evidencias de proyecto. La lección final reúne referencias. |

## Progresión entre cursos

Se consultaron en lectura los dos libros de `D:\1_Computing\PAYAM\` indicados
en el apartado 3 de las instrucciones maestras. Sus numeraciones tienen
alcances distintos. Las familias siguientes son previsiones técnicas y no
añaden requisitos automáticos a ningún editor.

* En **Ruta Amazon.xlsx**, hoja **Ruta Amazon**, filas 12–23, se ordenan
  once cursos y una etapa de integración. **Cobertura Amazon**, filas 7–27,
  precisa la evidencia esperada. El primer proyecto es InspectionLog. La
  integración combina un problema nuevo de archivo único y un cambio de
  repositorio. La etapa figura también en **Ruta completa**, fila 54, del
  segundo libro.
* En **Programación Avanzada y Arquitectura de Motores.xlsx**, **Cursos**,
  filas 5–162, se cotejaron los pares de orden y título con **Ruta completa**.
  Coinciden los 137 cursos numerados y las 21 materias UTEL. Los recursos y
  las prácticas de integración o medición se distinguen de los cursos.
* En [el catálogo local](../app/src/main/assets/content/es/programming/courses.json)
  hay 45 entradas. Los índices de `programming_practice_tools` y
  `cpp_language_memory_oop` contienen 27 y 79 lecciones respectivamente,
  incluidas referencias. `systems_architecture_toolchain` solo aporta una
  lección de prueba. La secuencia posterior se infiere de los libros guía.

| Familia y fuente | Evidencia que interesa conservar o incorporar |
| --- | --- |
| Construcción y prueba. Amazon 2, 5 y 12, plan avanzado 2, 5, 27 y 43 | Identidad de unidad, destino, cliente, fichero permitido y fase de fallo. Separar salida del programa, diagnóstico del compilador, enlace y pruebas CMake. Los objetivos CMake conservan su comprobador propio. |
| Memoria e interfaces. Amazon 3–4, avanzado 17, 25, 52, 85, 95 y 112 | Identidad de objeto y de subobjeto, intervalo de vida, vistas, propiedad, copia, movimiento, sobrecarga seleccionada y destrucción. Distinguir una obligación del compilador de un efecto observado al ejecutar. |
| Secuencias y estructuras. Amazon 6–8, avanzado 11, 28 y 111 | Asociar cada aparición a su índice y a su selección, incluso con duplicados. Contrastar vacío, empates, límites y cambio de un solo elemento. Diferenciar valor, cardinalidad, orden y procedencia. |
| Recursión y búsqueda. Amazon 9–11, avanzado 57, 75 y 105 | Distinguir cada invocación, sus hijos, rutas omitidas y retorno usado. Comprobar la restauración de estado al retroceder. El recuento de operaciones en ejemplos no demuestra una cota asintótica. |
| Cálculo científico, simulación y gráficos. Avanzado 8–10, 29–33, 41, 68, 116 y 137 | Identificar iteraciones, pasos de tiempo, estado inicial y transformaciones. Definir tolerancias, dominio y residual según el problema. Separar reproducibilidad de exactitud y estabilidad. |
| Concurrencia y sistemas. Avanzado 34, 40, 84, 90, 102–107 y UTEL 16 | Registrar identidad del actor, eventos y restricciones parciales de orden. Una traza secuencial no certifica todas las intercalaciones posibles ni el rendimiento en otra máquina. |
| Lenguajes y verificación. Avanzado 72, 76 y 113, UTEL 09 | Distinguir sintaxis, entidad resuelta, dependencia de control y efecto. Reservar las afirmaciones universales para una prueba con hipótesis, modelo y límites explícitos. |

## Criterio para una combinación nueva

Para acumular enteros y comprobar su uso ya existe un
[ejemplo adaptable](CPP_PROCEDURE_CATALOG.md). La
[guía de evidencia](CPP_PROCEDURE_EVIDENCE.md) separa estas operaciones
de las familias que todavía requieren un observador nuevo. Este inventario
describe objetivos previstos y conserva los recuentos históricos.

1. Declarar por separado las obligaciones de estructura, ejecución, uso y
   resultado. Elegir la granularidad del caso para que no se pierda el estado.
2. Usar un control que cumpla la consigna y una alternativa equivalente.
   Cambiar un único productor cada vez y precisar el efecto esperado en el
   consumidor. Probar además una versión que descarte el dato y reconstruya
   la respuesta por otra vía. Si el cambio no permite distinguirlas, registrar
   el límite de la evidencia.
3. Comprobar también una actividad libre de método. Si una obligación exigida
   queda sin soporte, señalarla en autoría y dejar la práctica pendiente.
   Reclasificarla como `outputOnly` alteraría la consigna.
4. La aceptación requiere que Work configure una combinación inédita con el
   mismo ejecutable. Los recuentos anteriores y las pruebas de desarrollo
   sirven para preparar esa revisión independiente.
