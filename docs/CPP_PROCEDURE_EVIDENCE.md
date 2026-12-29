# Qué demuestra el evaluador de procedimientos C++

Esta guía técnica complementa el [mapa de autoría](CPP_PROCEDURE_CATALOG.md)
y el [inventario de necesidades](CPP_PROCEDURE_PROGRESSION.md). El mapa elige
qué debe demostrar el estudiante. Su texto, el identificador de la lección
y los nombres elegidos para los ejemplos carecen de significado para el motor.

## Elegir la evidencia

| Objetivo | Qué configurar | Qué se comprueba |
| --- | --- | --- |
| Resolver un problema con libertad de método | `outputOnly` con casos y variaciones | Los resultados y las propiedades ensayadas |
| Predecir una ejecución o interpretar una tabla | Un recorrido, una tabla o una plantilla | La interpretación o los huecos que completa el estudiante |
| Escribir un algoritmo con condiciones sobre su ejecución | `procedure` y los hechos exigidos por llamada | La solución funcional, las entidades seleccionadas y sus efectos observados |
| Diagnosticar un programa | `compileCheck` | El diagnóstico de compilación o enlace configurado |

Distingue el límite pedagógico del límite técnico. Predecir una suma no
demuestra que se haya programado el algoritmo. Si solo se pide el resultado,
reemplazar un recorrido por una fórmula puede ser una mejora perfectamente válida.

## Por qué se separan los hechos

La presencia de un bucle, el número de vueltas y el número de aportes son
tres hechos distintos. Una función puede acumular el número de vueltas y
convertirlo al final en una suma. Si se interrumpe tras cada prefijo, esa
conversión produce exactamente el total parcial esperado. A la inversa, una
función puede devolver el total desde la última vuelta y tener otro retorno
para el recorrido vacío. Interrumpirla fuerza un camino ajeno al caso original.

Algo parecido ocurre al imprimir. Al variar un dato, un `if` puede omitir
toda la línea. Eso acredita dependencia de control. Para atribuir un número
al dato se exige además una conexión de valores con el operando que realmente
lo escribe y la respuesta prevista al variar el productor.

## Elección técnica y distribución

MSVC x64 compila y enlaza el programa original y la copia de observación en
C++23. Clang proporciona información adicional para los dos hechos nuevos.
Una incompatibilidad de Clang con un programa aceptado por MSVC deja pendiente
la observación. El programa original conserva su resultado funcional.

| Estrategia | Ventaja | Coste o límite |
| --- | --- | --- |
| Análisis de símbolos y ejecución de contraste históricos | Instalación pequeña y compatibilidad con los contratos publicados | Un resultado de contraste no revela por sí solo qué objeto cambió ni qué operando produjo el campo |
| LibTooling con AST Matchers y grafo estático completo | Control detallado de tipos, sobrecargas, nodos y aristas potenciales | Exige compilar y mantener otra herramienta contra la API C++ de LLVM. Las rutas posibles todavía necesitan evidencia de ejecución |
| API C de libclang y observador de ejecución | Identidad de declaraciones, operandos y rangos en bytes, combinados con invocaciones, escrituras y destinos reales | Segunda lectura de las unidades relevantes, biblioteca adicional y diferencias posibles entre compiladores |

Se eligió el tercer enfoque tras ensayar el análisis de programas C++23
con cabeceras de MSVC y proyectos con varias unidades. La
[API C](https://clang.llvm.org/docs/LibClang.html) expone un subconjunto del
árbol. La [definición de la interfaz](https://clang.llvm.org/doxygen/Index_8h_source.html)
es la referencia para los operadores y cursores que usa el adaptador. Al
actualizar [la biblioteca](https://www.nuget.org/packages/libclang.runtime.win-x64/23.1.5)
hay que contrastar de nuevo los tipos, las opciones, el ABI, las cabeceras y
la matriz nativa. Los operandos de una asignación o de un incremento se
distinguen por clase de operador, aunque su nombre de cursor esté vacío.

La instalación está separada de la app. Comprueba el
[procedimiento de instalación](CPP_PROCEDURE_CATALOG.md#dependencia-del-analizador-en-windows).
Los contratos sin esas observaciones no necesitan cargar la DLL. El adaptador
para Windows carga la versión verificada bajo demanda y usa rutas virtuales
para las fuentes del proyecto. Cada unidad se analiza con el resto de sus
archivos en memoria. Se conservan hasta ocho análisis válidos por proceso
indexados por unidad, nombres y contenido completo del proyecto. El árbol se
libera tras extraer los hechos. La carga y el análisis fallidos se pueden
reintentar. La compilación de cada solución y sus contrastes sigue siendo
necesaria. Cambiar los datos admitidos por el catálogo no recompila la app.

## Del mapa a la decisión

1. [Autoría](../scripts/curriculum/procedure.py) expande datos y valida
   tipos, límites, destinos, cobertura y alternativas. El catálogo compartido
   enumera las capacidades y sus versiones. El [lector](../native/platform/windows/content_loader.cpp)
   vuelve a validar el contrato concreto. Un hecho desconocido, incompatible
   o sin datos obligatorios impide activar el plan.
2. El evaluador conserva el control funcional independiente y comprueba las
   firmas, unidades, regiones editables y requisitos estructurales elegidos.
   Los nombres de funciones proceden del plan o de la resolución por firma.
3. El [adaptador](../native/platform/windows/cpp_semantics.cpp) identifica
   declaraciones por posición, escrituras, posibles productores de un retorno,
   copias e inserciones numéricas. Una condición selecciona una rama. El
   literal de esa rama carece de la procedencia del predicado.
4. La [instrumentación](../native/core/cpp_plan_flow.hpp) combina esos hechos
   con límites estructurados de bucles y llamadas. El grafo observado cubre
   las rutas ejecutadas, con invocación, padre, recorrido, vuelta, origen y
   destino. No se construye un grafo de control completo de C++ arbitrario.
   Las unidades compiladas comparten el [observador](../native/core/cpp_plan_observer.hpp)
   y se distinguen las identidades de las referencias entre llamadas.
5. En el control sin perturbaciones, cada actualización conserva el objeto,
   la ocurrencia, el valor anterior y el posterior. Los intervalos de las
   vueltas anidadas comparten historial. Se busca una trayectoria continua
   hacia el destino. Una secuencia se compara en orden o con otra secuencia
   admitida. En modo `terms` se agrupan escrituras contiguas hasta completar
   cada aporte dentro de una vuelta. En `turns` se comprueba el cambio neto
   de cada vuelta. Para exigir el caso vacío describe el retorno o estado
   base sin exigir una escritura que nunca debe ejecutarse.
6. Se comprueba el valor final transformado. Para destinos indirectos se
   ensaya la sensibilidad al cambio de la última escritura. Con
   `responseDelta` se exige la variación declarada por cada aporte. El
   contraste comprueba el uso del estado observado, sin calcular su valor
   a partir de una ejecución truncada. El campo de salida se comprueba en
   el control y al variar el productor, con su índice, valor y procedencia.
7. El [lector](../native/platform/windows/compiler_completion.cpp) separa
   acreditación, contradicción y evidencia insuficiente. Ante falta de
   evidencia mantiene el borrador, entradas, saldo y logros compatibles.
   Muestra y narra la limitación. Permite repetir el caso. Un logro histórico
   se identifica por separado. Un ensayo opcional no cambia el requisito
   obligatorio. Antes de publicar contrasta la reapertura con y sin logro.

## Llamadas, objetos y resultados del cliente

Comprobar el valor de un argumento en la entrada de una función deja
abierta la pregunta de qué le ocurre después a ese objeto. Del mismo
modo, conocer la función llamada no determina cómo se nombró y una suma
correcta no identifica el objeto donde se acumuló. El catálogo 3 separa
esas tres observaciones. Cada una se activa desde el mapa de autoría.

* **Resolución.** Clang identifica la declaración de destino, el
  calificador de espacio de nombres y las importaciones del bloque. MSVC
  ejecuta las marcas de las llamadas. Se compara el número de marcas
  ejecutadas con las entradas a cada función por llamador. Un nombre
  calificado en una rama que no se toma no satisface la obligación.
* **Identidad.** Una guarda automática delimita la vida de cada vector
  local observado. El primer préstamo exigido fija una copia de sus valores
  y vincula la dirección del objeto, incluso cuando cambia su almacenamiento
  interno. Otra referencia al mismo vector conserva la primera copia.
  Se compara antes y después de llamadas observadas, al emitir caracteres
  y al abandonar el ámbito. Un cambio restaurado entre dos comprobaciones
  puede pasar inadvertido. Un objeto sin vida observable queda pendiente.
* **Ámbito y procedencia.** Cada retorno de interés recibe una identidad
  por ejecución. Las asignaciones propagan esas identidades hacia las
  inserciones de salida. Las actualizaciones de una suma conservan la
  clasificación de almacenamiento a través de las copias posteriores.
  El destino de una referencia directa se resuelve por declaración. Se
  distingue entre un resultado descartado por el operador coma, un valor
  intermedio, una suma y la copia de un total global. Al final se contrastan
  el campo escrito, la suma de los retornos efectivos y las contribuciones
  que llegaron a la inserción. Si falta el enlace de una escritura indirecta
  no se presupone que el objeto sea global.

La traza de dependencias es evidencia experimental. Una expresión que
anula algebraicamente una contribución y la reconstruye por otra vía
puede conservar el mismo conjunto de orígenes. Añade variaciones privadas
de un retorno por vez mediante `replace`. Las variaciones deben incluir
valores repetidos, ceros y ramas distintas cuando el dominio lo permita.
Los resultados no se extrapolan a entradas sin ensayar, temporales sin
propietario, destrucciones manuales, hilos ni alias arbitrarios.

## Identidad de las sumas y dominio de una función

El catálogo 4 permite separar dos preguntas que la salida final deja abiertas.

* **Dónde se acumuló cada total.** Para una lista de inicialización escalar
  se instrumenta la expresión dentro de las llaves. MSVC conserva la decisión
  sobre conversiones. Una asignación de lista vacía reinicia el valor y
  mantiene la identidad del objeto. Cada ejecución de una declaración local
  entera directa de un bloque recibe una identidad de vida. Las referencias
  directas comparten esa identidad. Las copias conservan el origen de la suma.
  Si un cálculo pasa por una temporal, se compara el conjunto de retornos
  antes y después de la escritura. Una semilla identifica el valor inicial
  antes de la primera contribución. Así se distingue compartir una temporal
  de reiniciar el mismo acumulador. El grupo se comprueba entre productores
  observados juntos en cada ejecución. La autoría exige cobertura por parejas.
* **Qué acepta la función.** El programa privado invoca la definición resuelta
  mediante un adaptador en su unidad de traducción. Cada fila recibe argumentos
  propios y una entrada estándar vacía. Las llamadas se ejecutan después de
  las trazas del cliente. No satisfacen llamadas pendientes de esas trazas.
  Si se pidió conservar un vector, su guarda también se activa en el adaptador.
  Esta separación reinicia el observador. El estado global y las variables
  estáticas del programa pueden persistir dentro del mismo proceso privado.
  Utiliza estas filas para funciones cuyo resultado dependa de sus argumentos.

En declaraciones fuera de los bloques observados, por ejemplo en una
cabecera de bucle, la identidad disponible puede limitarse a la declaración.
Una coincidencia de contribuciones es evidencia experimental de dependencia.
Los retornos iguales, las cancelaciones algebraicas o los alias indirectos
pueden ocultar diferencias. Combina estos requisitos con sustituciones
individuales y casos de control. Los ensayos directos prueban los valores
declarados. Para exigir que el cliente use el resultado hacen falta sus
propias trazas. La falta de evidencia queda pendiente sin gastar un intento.

### Cómo se sigue una suma delegada

Cuando se pide `localTotals`, Clang relaciona las llamadas libres directas
con las definiciones alcanzables desde el cliente mediante su identidad
semántica (USR). Esto distingue sobrecargas y enlaza declaraciones y
definiciones de distintas unidades. El programa privado compilado con MSVC
evalúa los argumentos originales una sola vez. En la entrada de cada auxiliar
asocia cada referencia directa con el objeto del llamador y reserva espacio
independiente para las copias y temporales de esa invocación.

La escritura por referencia actualiza el historial del objeto original.
Los valores devueltos conservan los orígenes de la expresión ejecutada.
Un argumento ignorado, el brazo no tomado de `?:` o el operando omitido por
cortocircuito no aportan su origen al resultado. Después de salir del
auxiliar siguen disponibles las escrituras del llamador y el retorno.
`distinctGroup` compara los objetos que acumularon las contribuciones, incluso
cuando el mismo parámetro formal recibió objetos diferentes en varias llamadas.

El seguimiento cubre auxiliares libres con cuerpo en los archivos fuente
analizados y retorno entero o `void`. Las llamadas por puntero, escrituras
indirectas, alias calculados y cuerpos ausentes de esas unidades pueden
impedir identificar el destino. Cuando falta esa evidencia el resultado
queda pendiente, sin crédito ni penalización. Un descarte observado en una
ruta analizable sí permite indicar el productor cuyo aporte falta. Las
sustituciones siguen siendo importantes para distinguir cálculos que
mencionan un valor y luego lo cancelan.

## Fronteras de la evidencia y ampliaciones

- Una traza finita, una trayectoria y una respuesta a perturbaciones prueban
  lo observado en esos ensayos. No prueban equivalencia algebraica universal,
  intención, necesidad en todas las entradas ni ausencia de rutas alternativas.
  Programas indistinguibles para esas observaciones pueden recibir el mismo
  veredicto. Incluye entradas y casos adversarios suficientes para el objetivo.
- Los acumuladores comprobados son enteros. Un solo almacenamiento que fusiona
  varios sumandos no revela cuántos se calcularon. Para contar aportes con
  `terms` deben distinguirse fronteras de escritura. El emparejamiento usa la
  primera frontera que completa cada aporte. Para cancelaciones, particiones
  ambiguas o efectos laterales prueba todas las alternativas antes de exigirlas.
- El análisis de retornos sigue declaraciones y copias locales posibles,
  selecciona el retorno ejecutado y lo contrasta dinámicamente. No proporciona
  análisis general de alias o de equivalencia entre iteradores, contenedores,
  llamadas opacas o memoria compartida. Evita macros, escrituras indirectas
  y redefiniciones de operadores ajenas al modelo. La procedencia de salida
  se circunscribe a inserciones enteras y conversiones decimales directas
  observables en el cliente. Se registra la posición en el momento de la
  inserción, pues el operando puede prepararse antes de que termine de
  imprimirse el campo anterior. Un texto literal con cifras tiene origen
  independiente. Un formateador sin observación queda pendiente. Formatos
  con relleno, bases distintas de diez o campos concatenados pueden ocultar
  el punto de emisión.
- Los límites de ejecución protegen el coste de cada caso. Si se agotan,
  falta una dependencia o falla la copia instrumentada, revisa el diagnóstico
  y repite la comprobación. No conviertas una limitación en una sanción ni
  relajes el requisito para obtener el acierto.
- En algoritmos y estructuras, reutiliza llamadas, orden y cambios de estado
  para las transiciones observables. Una identidad de nodo tras realojamientos
  o una cota de complejidad exigiría evidencia adicional. Para simulaciones
  y motores, los pasos de tiempo y estados enteros discretos pueden
  ensayarse hoy. Residuos con tolerancias, estabilidad temporal, trazas de
  GPU y sincronización concurrente requieren observadores especializados.
  Define cada hecho nuevo una vez, con dominio, límites, veredictos y
  contrastes. Mantén las combinaciones y los nombres de cada ejercicio en
  datos. El catálogo actual no ofrece un intérprete general de C++ ni de GPU.
