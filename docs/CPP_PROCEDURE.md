# Autoría y prueba de procedimientos C++ en Windows

El [catálogo 6](#procedencia-de-los-argumentos-con-el-catálogo-6) permite
comprobar qué objetos se usan en llamadas C++ por valor o por referencia.
La [guía del catálogo](CPP_PROCEDURE_CATALOG.md) incluye plantillas de datos,
un mapa completo y la comprobación previa de dependencias.
El [diseño del evaluador](CPP_PROCEDURE_EVIDENCE.md) explica las garantías,
las decisiones técnicas y los límites de la observación.

## Qué se evalúa

Para cada editor curricular nuevo o cuyo objetivo cambia, Work declara qué
debe demostrar la solución. La decisión corresponde a la actividad. El título,
los comentarios del programa y la redacción de la consigna no activan reglas.

* Con `outputOnly` se conserva el criterio de resultado. En un `outputCheck`
  son admisibles algoritmos distintos que produzcan las respuestas requeridas.
  Pueden existir variaciones de entrada. En un `compileCheck` se mantiene el
  diagnóstico de compilación o enlace ya definido.
* Con `procedure` se añaden observaciones privadas a un `outputCheck` C++ de
  un archivo o un proyecto MSVC con `sourceFiles`. Siguen vigentes el primer
  caso obligatorio, los ensayos optativos y las pistas públicas. Una salida
  acertada con una obligación incumplida no completa la actividad.

`readUsage` registra trazas acotadas. `operationSequence` y `functionFlow`
unen firmas y comprobaciones según combinaciones ya publicadas. El problema
de extender esas familias es que cada nueva secuencia puede exigir cambios
coordinados en autoría, carga, ejecución y progreso. El plan `procedure`
describe directamente las firmas, los ensayos y sus consecuencias. Una suma
binaria puede comprobarse sola, dentro de otra función o junto con una
escritura por referencia. Una actividad puede pedir cero, una u once llamadas.

## De la consigna a los datos

1. Identifica el editor por `stateLayout.current[].blocks[]`. Anota por separado
   las obligaciones de fuente, compilación, ejecución y salida. Indica los
   casos en que se omite una operación.
2. Prepara un mapa JSON de identificador a `"outputOnly"`, a un plan o a una
   lista de planes independientes. Las llamadas que deban observarse juntas
   pertenecen al mismo plan. Mantén los casos públicos, las pistas y los
   `probes` en sus lugares habituales.
3. Previsualiza con la herramienta. Si falta evidencia, revisa los datos o
   agrupa las prácticas que necesitan la misma nueva observación. Conserva
   el objetivo pendiente hasta poder comprobarlo.
4. Prueba la referencia, al menos una alternativa legítima y un programa que
   imprime lo correcto mientras incumple cada obligación. Contrasta también
   cambios de datos, omisiones y reintentos.

Este mapa compara dos editores que podrían compartir el mismo resultado.
El primero exige recibir y usar la respuesta de `sumar`. Al sustituir
privadamente el 7 devuelto por 11 debe cambiar el informe. El control
negativo de entrada requiere omitir todas las llamadas del plan.

```json
{
  "block_0000_0000": {
    "kind": "procedure",
    "id": "importe",
    "revision": 1,
    "preserve": "none",
    "functions": [
      {"name": "sumar", "returnType": "int", "parameters": ["intValue", "intValue"]}
    ],
    "cases": [
      {
        "standardInput": "3 4",
        "outputs": ["7", "7\n"],
        "calls": [
          {"caller": "main", "function": "sumar", "arguments": [3, 4], "returns": 7}
        ]
      },
      {
        "standardInput": "3 4",
        "outputs": ["11", "11\n"],
        "calls": [
          {"caller": "main", "function": "sumar", "arguments": [3, 4], "returns": 7, "replace": 11}
        ]
      },
      {"standardInput": "-1 4", "outputs": ["Rechazado", "Rechazado\n"], "calls": []}
    ]
  },
  "block_0001_0000": "outputOnly"
}
```

## Preparación sin activar contenido

Desde la raíz de la copia de trabajo, con el intérprete Python del proyecto,
usa archivos de QA para los resultados. El siguiente ejemplo prepara una copia
de los diez editores de conteos. La primera invocación solo informa.
La segunda requiere un destino nuevo. El archivo fuente queda intacto.

```powershell
$fuente = 'app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__funciones_y_contratos/lesson_recursion_finita_y_comparacion.json'
$mapa = 'scripts/curriculum/procedure_examples/counts.json'
$qa = 'C:\LGAED-QA\practica-procedimientos'
New-Item -ItemType Directory -Path $qa -Force | Out-Null
python -B scripts/curriculum/procedure.py $fuente $mapa
python -B scripts/curriculum/procedure.py $fuente $mapa --output "$qa\after.json"
```

* Para una primera publicación usa `--new` con la lección de la edición
  que contiene `courseEdition` y aún carece de `stateLayout`. Sus identificadores
  iniciales son `block_pppp_bbbb`, con página y posición desde cero.
* Para un documento español v2 publicado se añade una revisión de autoría.
  Si la fuente ya incorpora cambios, indica `--baseline anterior.json` para
  cotejar el objetivo con la publicación real. Una consulta sin mapa permite
  inspeccionar la fuente. Cuando se omite `--baseline` se toma esa misma
  fuente como referencia. Por sí sola no identifica altas anteriores.
* Para controlar por separado la intención usa `--expect exigencias.json`.
  Por ejemplo, `{"block_0000_0000":["procedure:importe:replace","procedure:importe:omit"]}`.
  Si solo se declaró el resultado devuelto, falta `replace`. Los nombres
  desconocidos o sin evidencia se agrupan por condición y editor y bloquean
  la generación. Puede declararse así un requisito pendiente compartido
  por varias prácticas sin inventar un tipo de comprobación ejecutable.
* El control de publicación `stable_state_layout.py check-tree`, también
  utilizado por `validar_json_programacion.py`, compara con la revisión base
  verificada. Detecta editores nuevos y objetivos revisados sin clasificación.
  Los históricos no necesitan reclasificarse para abrirse ni para editar
  únicamente sus explicaciones. Mantén el procedimiento habitual de
  comprobación del árbol completo antes de activar contenido.

Para automatizar la preparación se puede llamar a `procedure.configure(fuente,
mapa)` o a `procedure.attach(borrador, editor, plan)`. La primera devuelve
una lección validada. La segunda modifica solo el borrador en memoria y
requiere completar y validar la revisión antes de usarlo. Ambas usan los
mismos datos JSON. No se necesita un generador específico por actividad.

## Conservación y comprobaciones de fuente

Cada plan tiene `kind` igual a `procedure`, un `id` de identificador ASCII
de hasta 64 caracteres, una `revision` entera positiva, `preserve` y
`functions`. Los campos `relations` y `cases` son independientes y opcionales.

| Campo | Evidencia |
| --- | --- |
| `preserve: "none"` | Construcción libre salvo las demás condiciones. |
| `preserve: "program"` | Se conservan los símbolos del programa inicial, admitiendo cambios de espacios y comentarios. Admite `functions: []` cuando solo se conserva el programa. |
| `preserve: "slots"` | Se completa cada función en su declaración y se conserva lo demás, incluido `main`. |
| `functions[].preserve: true` | La definición indicada se mantiene como en la plantilla. Permite conservar solo funciones concretas. |
| `name`, `returnType`, `parameters` | Una definición identificable por nombre, incluidos nombres calificados como `Cajas::necesarios`. Retornos `int`, `bool`, `void` o `string` (para `std::string`). Parámetros `intValue`, `intRef`, `constIntRef`, `boolValue` o `constIntVectorRef`. |
| `file` | Ruta exacta de la unidad de traducción que debe contener la definición. Opcional en proyectos. |
| `matchBySignature: true` | Usa `name` como identificador del rol en el plan. Permite elegir el nombre local de una única función con ese espacio de nombres, retorno y parámetros. |
| `localUsing: true` | Marca una función calificada como candidata. Se pide al menos una declaración local en `main` y una llamada posterior por el nombre corto dentro de ese ámbito. |
| `callForms` | En el plan, agrupa por llamador las funciones que deben invocarse por nombre corto o calificado. Elige los recuentos. |
| `preserveVectors` | En cada firma, enumera desde cero las posiciones de los vectores que deben conservar longitud, orden y valores a partir de la llamada. |
| `localTotals` | En el plan, asocia cada productor de enteros con el campo impreso que debe sumar sus retornos mediante objetos locales de `main`. |
| `localTotals[].distinctGroup` | Dos o más productores con el mismo grupo deben acumular en objetos distintos. Se admiten referencias y copias para imprimir. Sin grupo se permite reutilizar el objeto. |
| `functions[].functionCases` | Ensaya con argumentos privados una función de retorno `bool` o `int`, incluso si el cliente nunca le pasa esos valores. Se puede combinar con `preserveVectors`. |
| `prohibitUsingNamespace: true` | Campo del plan con candidatos a `localUsing`. Prohíbe las directivas `using namespace` en las unidades compiladas. |
| `constexpr: true` | Se exige el especificador en la definición. |
| `loop: true` | Se exige la presencia de `for` o `while` en la función. |
| `assertionPlacement: "afterDefinitionBeforeMain"` | Exige las aserciones a nivel global entre la definición y `main`, en esa misma unidad. Sin esta opción se permite otra ubicación. |
| `assertions` | Comprobaciones explícitas con `static_assert`, cada una con `arguments` y `returns`. |
| `constantCalls` | Inicialización `constexpr` en `main` con la llamada especificada. Se contrasta el efecto de cambiar la constante en una copia privada de `main`. |

Los dos últimos campos necesitan una función `constexpr` de lectura que
devuelve un valor. Cada lista admite de 1 a 64 comprobaciones sin argumentos
repetidos. `constantCalls` requiere también un caso de control sin sustituciones.
Cada constante debe afectar la salida en al menos un control. Se verifica la
traza completa en los controles originales. Al variar la constante se admite
que cambien también los argumentos o la ruta de llamadas. Se mantienen los
límites de ejecución y se exige una salida distinta de las admitidas en ese
control. El contraste suma uno al entero o invierte el booleano.
Para las comprobaciones constantes usa llamadas directas con enteros decimales
y una comparación por aserción. Se admiten agrupaciones con paréntesis,
igualdades invertidas y un mensaje opcional. El evaluador también somete el
valor al compilador.
Esto no mide instrucciones de máquina ni exige que el optimizador deje una
llamada física en el ejecutable. Un bucle presente puede no participar en el
cálculo. Exige por separado las operaciones observables que correspondan.

Si la consigna solo fija la firma y el espacio de nombres de una guarda,
se puede declarar la siguiente función.

```json
{"name":"Pedido::validar", "matchBySignature":true, "returnType":"bool", "parameters":["constIntVectorRef"]}
```

Usa `Pedido::validar` en `calls` aunque la solución la llame `Pedido::revisar`.
Sin calificador se busca en el ámbito global. La búsqueda considera las
definiciones de las unidades seleccionadas y puede acotarse con `file`.
Si hay cero o varias candidatas, o dos roles coinciden en una definición,
la actividad queda sin acreditar. Para permitir varias funciones con la
misma firma en ese ámbito, identifica por nombre las que deban observarse.
Una plantilla conservada puede fijar nombres por separado.

## Ejecución y trazas

Cada elemento de `cases` incluye `standardInput`, `outputs` y `calls`.
`outputs` enumera de una a cuatro salidas exactas. Incluye las dos variantes
si se admite omitir el salto final. El plan puede tener entradas privadas y
resultados contrafactuales distintos de los casos públicos.

* `calls` enumera todas las entradas a funciones observadas salvo las
  autorrecursiones cubiertas por una relación. Cada llamada declara
  `caller`, `function` y la lista completa `arguments`. El llamador es `main`
  o una función del plan. La lista vacía exige omisión. El orden es el de
  entrada por defecto. `ordered: false` permite otras secuencias con los
  mismos extremos y argumentos. Si se repiten el llamador, la función y los
  argumentos, cada aparición consume la primera coincidencia pendiente.
  El llamador es el antecesor observado más cercano. Incluye las funciones
  intermedias si también importa el recorrido por ellas.
* `returns` exige el valor devuelto. `replace` lo cambia después de comprobarlo.
  Usa una sustitución por contraste y aporta un control con la misma entrada,
  sustitución de literal si existe, llamador, función, argumentos y retorno
  real, sin `replace` y con salidas disjuntas. Ajusta también los valores
  posteriores del informe y de los llamadores. Para probar dos resultados,
  cambia cada uno por separado.
* `after` es la lista de argumentos al salir. Solo los `intRef` pueden cambiar.
  Por ejemplo, para `void acumular(int&, const int&)` se pueden declarar
  `"arguments":[2,4],"after":[6,4]`. Esto verifica valores en los límites
  de la llamada. No identifica por sí solo la dirección del objeto original.
* `writes` atribuye un texto a la función activa. `mainWrites` describe el
  texto escrito fuera de las funciones observadas. El orden global se comprueba
  con `outputs`. La atribución admite un salto de línea adicional al final,
  incluso para un texto vacío. La salida global sigue siendo exacta.
  Declara también las funciones auxiliares cuya autoría deba distinguirse.
  Si una función recursiva escribe, el campo de su llamada externa observa
  lo que escribe esa invocación. La salida global incluye también a los hijos.
* `literal`, por ejemplo `{"from":7,"to":-1}`, sustituye el dato en una copia
  de `main` para observar la respuesta de un programa con entrada fija.
  Sin argumentos marcados requiere una única aparición del literal decimal
  no negativo en `main`. Con `mutableArguments` en llamadas de `main` sigue
  los nombres usados como argumentos hacia sus inicializaciones, incluidas
  copias y referencias locales sencillas. Otro literal en una comparación o
  declaración ajena no se cambia. Si hay varios orígenes posibles se pide
  revisar el dato. El ensayo debe seguir comprobando los argumentos y la
  respuesta tras la sustitución.

## Procedencia de los argumentos con el catálogo 6

Usa `argumentOrigins` si importa **qué objeto se pasó** en una llamada,
incluso por valor. Por ejemplo, dos medidas pueden valer 4 y proceder de
objetos distintos. La lista `arguments` de cada llamada sigue comprobando
los valores. Con `replace` puedes comprobar además si el retorno de la
función influyó en la salida.

En el plan `marco` de [origins/after.json](../scripts/curriculum/procedure_examples/origins/after.json),
el cliente llama a `superficie(ancho, 1, alto)` y a
`perimetro(alto, ancho, 1)`. Las posiciones de las medidas cambian entre
las dos llamadas. Este fragmento va en el plan, al mismo nivel que
`functions` y `cases`.

```json
{
  "catalogVersion": 6,
  "argumentOrigins": [
    {"caller":"main","function":"superficie","argument":0,"local":true,"constant":true,"binding":"horizontal","distinctGroup":"lados"},
    {"caller":"main","function":"superficie","argument":2,"local":true,"constant":true,"binding":"vertical","distinctGroup":"lados"},
    {"caller":"main","function":"perimetro","argument":0,"local":true,"constant":true,"binding":"vertical","distinctGroup":"lados"},
    {"caller":"main","function":"perimetro","argument":1,"local":true,"constant":true,"binding":"horizontal","distinctGroup":"lados"}
  ]
}
```

Cada entrada identifica una única combinación de `caller`, `function` y
`argument`. El llamador puede ser `main` u otra función del plan. Usa los
nombres del plan también con `matchBySignature`. El índice empieza en cero.
Cada posición seleccionada exige un objeto, incluso si omites las cuatro
opciones siguientes. Las posiciones omitidas quedan libres de esta regla.
Por eso el literal del borde es válido en las dos llamadas de `marco`.

| Opción | Qué exige |
| --- | --- |
| `local: true` | Declaración dentro del cuerpo del llamador, incluida una variable local `static`. Un parámetro por valor y una variable global quedan fuera de este requisito. |
| `constant: true` | El objeto de origen es constante. Se admiten `const int`, `int const` y `constexpr int`. Si una referencia de solo lectura apunta a un objeto modificable, este requisito falla. |
| `binding` | Los usos con la misma etiqueta deben designar el mismo objeto durante una invocación del llamador. Las etiquetas pertenecen al plan. El alumno elige los nombres de las variables. |
| `distinctGroup` | Los miembros del grupo deben proceder de objetos diferentes. Cada etiqueta de `binding` forma un miembro y cada posición sin etiqueta forma otro. Sin grupo, dos etiquetas distintas permiten compartir objeto. |

Para desactivar `local` o `constant`, omite el campo. Para dejar libre toda
la procedencia, retira la entrada. Si no queda ninguna, omite la lista.
En el tercer editor, `solo_borde`, la única entrada es
`{"caller":"main","function":"perimetro","argument":2}`. El borde puede
ser una variable global modificable. Pasar directamente `1` incumple esta
regla aunque dé la misma salida.

### Llamadas desde otra función

El plan `sesiones` comprueba dos llamadas a `minutos` dentro de cada
invocación de `sesion`. Su primer argumento requiere una variable local que
puede ser modificable. El segundo reutiliza una constante que puede ser global.
El tercero reutiliza el objeto que guarda la duración. La pausa y la duración
deben proceder de objetos distintos aunque valgan lo mismo.

```json
{
  "argumentOrigins": [
    {"caller":"sesion","function":"minutos","argument":0,"local":true,"distinctGroup":"tiempos"},
    {"caller":"sesion","function":"minutos","argument":1,"constant":true,"binding":"vueltas"},
    {"caller":"sesion","function":"minutos","argument":2,"binding":"duracion","distinctGroup":"tiempos"}
  ]
}
```

Al volver a entrar en `sesion` se pueden elegir otros objetos. Las
etiquetas se comparan dentro de cada invocación del mismo llamador. Una
rama que contiene `minutos(2, 3, 2)` y no se ejecuta en el ensayo no afecta
al veredicto de ese ensayo.

### Autoría y alcance de la evidencia

* Declara de 1 a 624 posiciones únicas. Se admiten `intValue`, `boolValue`,
  `intRef` y `constIntRef`. La posición debe existir en la firma. Una
  posición `intRef` o incluida en `mutableArguments` es incompatible
  con `constant: true`. Para las etiquetas usa identificadores de hasta
  64 caracteres ASCII, sin dígito inicial ni prefijo `__`.
* Incluye cada llamada requerida en al menos un `cases[].calls`. Para
  reutilizar una sola posición mediante `binding`, repite la llamada en
  un mismo caso. Para comparar posiciones distintas, proporciona un caso
  común por cada pareja de usos de la etiqueta y por cada pareja de
  miembros del grupo. Un grupo necesita al menos dos miembros. Comprueba
  con la referencia que los usos coincidan en la misma invocación.
* Conserva las comprobaciones de interfaz y de cálculo al añadir el
  requisito a un proyecto MSVC. Work decide en qué editores exigirlo.
  Usa `catalogVersion: 6` y aumenta `revision` en uno al revisar un plan
  publicado. Las versiones 1 a 5 conservan sus reglas y sus aciertos
  compatibles. La herramienta genera `procedure:ID:argumentOrigins` y
  vincula cada posición y sus opciones a la marca `flow_…`.
* MSVC compila el programa. El [analizador de Clang](CPP_PROCEDURE_CATALOG.md#dependencia-del-analizador-en-windows)
  identifica la función por su símbolo semántico (USR), también entre
  archivos. La ejecución instrumentada determina qué llamada se realizó.
  Se admiten distintas inicializaciones, paréntesis y referencias locales
  directas que se puedan resolver. Por ejemplo, `const int& alias{alto}`
  permite pasar `(alias)` conservando la identidad de `alto`. En cambio,
  `const int copia{alto}` crea otro objeto y falla si se exige reutilizar
  el original.
* Pasar un literal o un cálculo directo como `alto + 0` en una posición
  seleccionada demuestra un incumplimiento. Si una llamada indirecta o una
  referencia oculta el origen y el analizador no puede resolverlo, la
  evidencia queda pendiente, sin acreditar ni descontar un intento.
  La comprobación se limita a las llamadas observadas en los ensayos.

Para revisar las posiciones y la dependencia del analizador, ejecuta
`python -B scripts/curriculum/procedure.py scripts/curriculum/procedure_examples/origins/after.json --preflight`.
La prueba nativa `native.procedure_origins` contrasta los
[programas de ejemplo](../scripts/curriculum/procedure_examples/origins/samples.json).
`native.procedure_origins_reader` usa `--reader --only copia_equivalente`
para comprobar el rechazo, la pista, la reapertura y la corrección.

## Cómo comprobar de dónde procede un resultado

Declara la exigencia en la llamada concreta de `cases[].calls[]`. Así se
puede pedir una acumulación en un caso y admitir cero vueltas en otro. En
este ejemplo la función triplica un factor en tres etapas. Para distinguir
el cálculo de una asignación repetida del valor final, se modifica la
primera actualización. Las dos multiplicaciones restantes deben amplificar
el cambio de una unidad hasta nueve.

```json
{
  "caller": "main", "function": "escala", "arguments": [3],
  "mutableArguments": [0], "returns": 27,
  "effects": [
    {"source": "loopUpdate", "target": "return", "minHits": 3,
     "occurrence": "first", "responseDelta": 9}
  ]
}
```

| Campo de la llamada | Observación exigida |
| --- | --- |
| `mutableArguments` | Índices desde cero de argumentos escalares. El compilador debe ver una expresión lvalue modificable antes de convertirla al parámetro. Una referencia a una variable es válida. Un temporal o una constante no lo son. |
| `loopGroup` | Identificador local al caso. Las llamadas marcadas comparten llamador y ejecución de un mismo bucle, en vueltas distintas de orden creciente. Se admiten vueltas sin llamada. Una sola marca exige estar dentro del bucle. |
| `loopCoverage: "all"` | Exige exactamente una llamada del grupo en cada vuelta de ese recorrido. Debe aparecer en todas las llamadas del grupo. Omite la clave en todo el grupo cuando se permita filtrar. |
| `effects` | Entre una y ocho observaciones. Cada una exige una consecuencia del origen en el destino. Los efectos sin agrupar son obligatorios. |

Cada efecto selecciona un `source` y un `target`. Usa `"return"` para un
retorno `int` o `bool` comprobado con `returns`, o un índice numérico para
comprobar un argumento `intRef` cuyo valor final se declare en `after`.

| Origen | Cambio en una repetición privada |
| --- | --- |
| `loopUpdate` | Añadir uno al valor entero recién actualizado en el bucle o invertir el booleano. Se observan asignaciones directas, operaciones compuestas, incrementos, decrementos y cambios por `intRef` de auxiliares declarados en el plan. |
| `contributions` | Comparar los cambios sucesivos del destino al dejar ejecutar cada vez una vuelta más. `sequences` enumera las secuencias completas admitidas. |
| `accumulation` | Catálogo 2. Contrastar las escrituras en un mismo objeto durante la ejecución completa. Elige sumandos o vueltas, destino y transformación. |
| `iteration` | Salir del bucle justo antes de ejecutar la vuelta seleccionada. |
| `branch` | Invertir el resultado de una condición de `if` en tiempo de ejecución. |

* Salvo para `contributions` y `accumulation`, `minHits` vale 1 por defecto y admite hasta 4096. Cuenta ejecuciones de
  un mismo punto en la invocación observada. Para un auxiliar por referencia
  el punto se identifica por función y posición del parámetro que cambió.
* `occurrence` selecciona `first` o `last` (por defecto). Para un acumulador
  interesa especialmente la primera escritura que debe sobrevivir a las
  siguientes. Tras el cambio se compara el destino con su valor de control,
  antes de aplicar un eventual `replace` al retorno de esa llamada.
* Sin `responseDelta` basta cualquier diferencia para `loopUpdate`, `branch`
  e `iteration`. En `loopUpdate` se puede
  exigir una diferencia final exacta, entera y distinta de cero. Determina
  si esa respuesta es común a las implementaciones admisibles antes de
  exigirla. Una transformación algebraicamente equivalente puede responder
  de otra forma a una intervención intermedia.
* Si dos o más efectos comparten una etiqueta `anyOf` dentro de la misma
  llamada, debe cumplirse al menos uno del grupo. Cada grupo es obligatorio.
  Por ejemplo, se puede permitir una decisión o una vuelta efectiva junto
  con otra obligación independiente.

```json
[
  {"source":"branch", "target":"return", "anyOf":"metodo"},
  {"source":"iteration", "target":"return", "anyOf":"metodo"}
]
```

Combina esta observación con `replace` y su control para seguir el retorno
hasta la salida. Para exigir un recorrido marca las llamadas con un mismo
`loopGroup`. Si solo importa el resultado, utiliza `outputOnly`.
El [ejemplo de autoría](../scripts/curriculum/procedure_examples/flow/after.json)
y sus [programas de contraste](../scripts/curriculum/procedure_examples/flow/samples.json)
incluyen un proyecto de varias unidades, variantes sin cada obligación y
una actualización delegada a otra función. Se ejecutan con
`native.procedure_flow` o indicando la carpeta `flow` al mismo ejecutable.

Para aislar la práctica de saldo con bono, usa `--only block_0013_0000`
en esa carpeta. En sus once programas se cambia el nombre de la función,
se pasa una copia o una referencia, se traslada el cálculo a la cláusula
de avance y se repite el literal en otra comparación. El caso de cero
días solo pide la llamada con su resultado. Para dos y cuatro días se
exige que intervengan la decisión, el recorrido y la primera actualización.
El informe se comprueba de nuevo al sustituir únicamente el retorno.
Estas variantes se añaden en los datos de prueba sin construir otra
versión del evaluador.

### Aportes de cada vuelta

Un cambio en una sola escritura puede alterar el resultado incluso si el
programa ya calculó casi todo antes de empezar. Además, la misma actualización
lógica puede repartirse entre ramas o realizarse por unidades en un bucle
interior. Para exigir aportes concretos en la ejecución completa, usa
[`accumulation`](CPP_PROCEDURE_CATALOG.md#Acumulación-y-transformación).
El ejemplo histórico siguiente usa `contributions` para observar el resultado
que produciría un prefijo. Solo es apropiado si interrumpir el recorrido
conserva el significado del cálculo. Acepta dos órdenes y comprueba además
la disminución de una reserva recibida en el segundo parámetro.

```json
{
  "caller": "main", "function": "preparar", "arguments": [3, 15],
  "returns": 14, "after": [3, 9],
  "effects": [
    {"source": "contributions", "target": "return",
     "sequences": [[1, 4, 9], [9, 4, 1]], "responseDelta": 1},
    {"source": "contributions", "target": 1,
     "sequences": [[-2, -2, -2]], "responseDelta": 1}
  ]
}
```

Para cada destino se busca una ejecución concreta del bucle cuya longitud
coincida con una secuencia. Se repite el mismo ensayo, deteniendo ese bucle
justo antes de iniciar cada vuelta. Se conserva el código posterior al bucle.
Si el valor de retorno con cero, una, dos y tres vueltas es respectivamente
0, 1, 5 y 14, las diferencias son 1, 4 y 9. Una reserva que pasa de 15 a 13,
11 y 9 aporta −2 por vuelta. Una operación fija posterior puede desplazar
todos los valores observados sin cambiar esas diferencias. El destino se lee
antes de la sustitución de un retorno. Los valores corresponden a la salida
de la función en cada repetición, no necesariamente a una variable local.

Con `responseDelta` se repite además el recorrido completo para buscar, en
cada vuelta, una escritura cuyo cambio llegue al destino con la magnitud
y el signo pedidos. El recorrido debe conservar su longitud. Esto distingue
un acumulador de una fórmula que recalcula correctamente cada total parcial
pero descarta lo escrito en las vueltas anteriores. Se registran las
escrituras ejecutadas dentro de la vuelta, incluidas las de vueltas anidadas
y la cláusula de avance de un `for`. Pueden proceder de líneas diferentes.
El valor `1` comprueba que añadir una unidad a la actualización se traduzca
en una unidad adicional al final, incluso cuando la operación normal resta.

Cada efecto acepta de una a ocho secuencias distintas de 1 a 128 enteros
con signo. El máximo por plan es de 16 384 valores de secuencia. Se elige
una secuencia completa, sin mezclar posiciones de alternativas diferentes.
No se permiten `minHits` ni `occurrence` con este origen. Si un caso permite
cero vueltas, omite ese efecto para el caso y comprueba el resultado base.
Una contribución cero representa una vuelta real. Con `responseDelta` se
exige una escritura observable también en esa vuelta. Elige únicamente
las condiciones que correspondan a la consigna.

La cobertura del recorrido de llamadas se configura por separado. Por
ejemplo, dos llamadas con `"loopGroup":"envios"` y `"loopCoverage":"all"`
requieren dos vueltas del mismo bucle. Se comprueba el número final de
vueltas además del orden de las llamadas. Se detectan omisiones al principio,
entre llamadas y después de la última, incluidas las causadas por `continue`.
Al omitir `loopCoverage`, las dos llamadas pueden ocupar dos vueltas de
un recorrido más largo. En ambos modos siguen vigentes los argumentos,
el llamador y la cantidad de llamadas declarados.

Los [contratos de recorridos](../scripts/curriculum/procedure_examples/turns/after.json)
y sus [soluciones de contraste](../scripts/curriculum/procedure_examples/turns/samples.json)
incluyen un ejercicio de cuadrados y un proyecto con varias unidades.
Se ejecutan con `native.procedure_turns` o pasando la carpeta `turns` al
mismo ejecutable. Antes de publicar, contrasta la referencia y las opciones
legítimas con cada exigencia activada y desactivada.

### Qué evidencia aporta la ejecución

La presencia de una instrucción, los valores en los extremos de una llamada
y una salida correcta son hechos independientes. Ese era el motivo por el
que un bucle descartado podía satisfacer una actividad. Ahora una ejecución
de control registra los puntos alcanzados. Cada repetición altera un punto
de una sola invocación. Las llamadas posteriores pueden cambiar de ruta.
Se exige volver a superar el control sin cambios. El original se compila y
se evalúa por separado. Ninguna variación se guarda en el borrador.

* La posición y las agrupaciones se comprueban sobre símbolos equilibrados.
  MSVC resuelve tipos, categorías de expresión, firmas y evaluación constante
  con el mismo perfil C++23 que la práctica. El camino constante conserva el
  cuerpo original. Las variaciones de flujo corresponden al camino dinámico.
* Con `accumulation` u `outputField`, libclang resuelve en el árbol de
  sintaxis las declaraciones, los operadores y sus operandos. La ejecución
  instrumentada identifica el recorrido, la escritura, la rama ejecutada
  y el campo emitido. Se vuelve a ejecutar con una variación controlada
  cuando se exige comprobar el uso. La configuración se expresa por
  invocación y destino. Se conservan los contratos históricos y su versión.
* Un efecto acredita **sensibilidad en los casos probados**. No demuestra
  necesidad para todas las entradas, identidad de un algoritmo ni equivalencia
  entre programas. Dos efectos pueden tener testigos distintos. Una condición
  decorativa que no afecta el destino falla. Dos métodos indistinguibles bajo
  todas las intervenciones elegidas pueden recibir el mismo veredicto.
  En particular, un aporte por vuelta no identifica el operador aritmético
  ni prueba que dos destinos distintos usen el mismo objeto o el mismo bucle.
  El contraste por prefijos requiere que salir anticipadamente sea seguro.
  Las condiciones con efectos laterales, las salidas tempranas o el estado
  persistente pueden alterar la interpretación de un prefijo.
* Se admiten cuerpos simples o con llaves en `for`, `while` y `do while`.
  El análisis de nombres y copias es local. Expresiones con alias complejos,
  efectos ocultos en llamadas sin contrato, operadores sobrecargados, lambdas,
  declaraciones en condiciones, selección por `switch` o por `?:` y escrituras
  en miembros o subíndices pueden quedar fuera de la observación. Un contador
  de inducción usado por la condición del `for` se excluye de las variaciones
  de su cláusula de avance. El valor máximo del entero no se incrementa.
* Elige entradas que admitan también las variaciones. Alterar una condición
  que protege un acceso o una división puede producir una ejecución inválida.
  Una prueba interrumpida o sin testigo no acredita el procedimiento. Antes
  de activar un ejercicio, comprueba una referencia y soluciones alternativas
  en QA. La previsualización detecta incompatibilidades en los datos y avisa
  sobre el alcance de las observaciones. No puede certificar por adelantado
  el código que escribirá un estudiante.

El [inventario de progresión](CPP_PROCEDURE_PROGRESSION.md) distingue las
combinaciones de estas operaciones de capacidades futuras que requerirían
evidencia adicional.

## Cómo observar un proyecto entre archivos

El editor conserva su lista `projectFiles` y el orden de `sourceFiles`.
Cada archivo seleccionado se compila por separado y se enlazan los objetos
seleccionados, tanto para la ejecución pública como para la prueba privada.
El observador comparte entre archivos una pila de llamadas y una tabla de
referencias por ensayo. Los encabezados se incluyen normalmente. Una
declaración o una definición en un archivo omitido no acredita una llamada.
El contrato se aplica a proyectos MSVC directos. Las prácticas de CMake y
los diagnósticos intencionales conservan su evaluación propia.

La interfaz pública está disponible desde el [catálogo 5](CPP_PROCEDURE_CATALOG.md#versión-5-interfaz-compartida-de-un-proyecto-msvc).
En `headers` combina `declarations`, `includedBy` y `guard`. Cada cabecera tiene
su propia lista de condiciones. `fixedFiles` conserva archivos completos de
la plantilla. El [ejemplo de trayectos](../scripts/curriculum/procedure_examples/headers)
incluye un cliente fijo con dos cabeceras y un editor que solo exige una inclusión.

Si la distribución forma parte de la consigna, anota `file` en las funciones
correspondientes. Si se admite redistribuirlas, omítelo. Con `program` y
`slots` se protege también el contenido de los archivos auxiliares. Para
pedir que dos funciones operen sobre el mismo entero, usa el mismo nombre de
`bindings` en las posiciones de referencia, aunque se trate de archivos o
nombres de variable distintos. Este ensayo procede del plan `registro` de
[projects/after.json](../scripts/curriculum/procedure_examples/projects/after.json).

```json
{
  "standardInput": "",
  "outputs": ["14", "14\n"],
  "calls": [
    {"caller": "main", "function": "mover", "arguments": [4, 3],
     "after": [7, 3], "bindings": ["saldo", ""]},
    {"caller": "main", "function": "resumen", "arguments": [7],
     "bindings": ["saldo"], "returns": 14}
  ]
}
```

Cada nombre debe aparecer al menos dos veces en el ensayo. Solo se permite
en `intRef` o `constIntRef`. Deja una cadena vacía en las posiciones libres.
La prueba compara direcciones durante el ensayo. Acepta un alias y distingue
una copia en otra dirección. No distingue objetos sucesivos que ocupen la
misma dirección ni exige direcciones distintas para etiquetas diferentes.
Para comprobar además que el cliente utiliza el resultado, el segundo ensayo
conserva el 14 real, añade `"replace": 21` en la última llamada y espera 21.
Los retornos de texto usan cadenas en ambos campos. Variar el retorno de
una guarda permite comprobar que también cambia la ruta posterior.

Un argumento `constIntVectorRef` se representa con una lista de hasta 256
enteros por posición. Usa `"arguments": [[0, 4, 4]]` para un único vector y
`"arguments": [[]]` para el vector vacío. La comparación conserva el orden
y las repeticiones. Observa el contenido en la entrada a la llamada. No
identifica el almacenamiento del vector ni la procedencia de sus elementos.

Cada comprobación queda vinculada al contenido de los archivos, incluidos
los encabezados, y a la lista de compilación. Cambiar un solo archivo exige
una ejecución nueva para acreditar esa versión. Una incidencia de la herramienta
privada o un bloqueo persistente de Windows deja el intento sin calificar.
Se puede volver a ejecutar conservando el borrador y el saldo de intentos.

## Dominio aislado, bases y uso de un retorno interno

Una relación nombra una función de lectura con retorno `int`. Las filas
enumeran el dominio completo que se desea comprobar, incluso si `main`
solo usa un dato. En cada fila, `arguments` define el punto de entrada y
`returns` su respuesta. Por ejemplo, para recorrer un contador por pasos
de uno o dos se puede añadir este campo al plan.

```json
{
  "relations": [{
    "function": "contar",
    "rows": [
      {"arguments": [0], "returns": 0},
      {"arguments": [1], "returns": 1, "children": [[0]], "delta": 3, "responseDelta": 3},
      {"arguments": [2], "returns": 2, "children": [[0], [1]], "delta": 3, "responseDelta": 3}
    ]
  }]
}
```

Una fila sin `children` exige cero llamadas a sí misma. Si incluye `children`
se exige una llamada a sí misma con una de las tuplas enumeradas. Todas las
alternativas deben estar en el dominio y acabar en una base. Los ciclos se
rechazan en autoría. Una relación sin hijos en ninguna fila también sirve
para probar valores de una función ordinaria.

Con `delta` se cambia únicamente la respuesta del hijo inmediato en una
segunda ejecución de la fila. `responseDelta` exige el cambio correspondiente
en el resultado del padre. Ambos son enteros distintos de cero y se declaran
juntos. Para comprobar el uso en cada paso incluye este par en **cada** fila
no terminal. Sin él solo se comprueban la llamada, la reducción y el resultado
ordinario. Para comprobar además qué hace `main` con ese resultado usa `cases`
y `replace`.

## Evidencias, revisión y límites

La herramienta escribe los planes en `compilerInputChecks[].referenceChecks`
y declara separadamente `compilerProcedureRequirements[].requires`. Para un
procedimiento genera `referenceChecks`, `procedure:ID` y los nombres de los
rasgos exigidos con sufijo, por ejemplo `procedure:ID:after`. Un editor
clasificado solo por resultado declara `["outputOnly"]`. Los planes incompletos
o incompatibles, un nombre obligatorio sin evidencia y una observación no
declarada impiden aceptar la configuración. Las obligaciones por nombre
describen **el plan en conjunto**. Si se desea exigir por separado una
capacidad para dos firmas, se pueden declarar dos planes o revisar todos los
ensayos que la aplican. Para las nuevas observaciones de flujo se añade
automáticamente una marca `flow_…` por plan con las posiciones, rutas y
opciones. Permite detectar incluso la pérdida parcial de una obligación
repetida frente a la declaración existente. No sustituye al sello del
progreso. Una llamada omitida al diseñar los datos no se reconstruye desde
la consigna.

Un plan nuevo comienza en 1. Para modificar uno existente mantén su `id` y
aumenta `revision` en uno. Se conservan las comprobaciones previas de otros
editores. Una edición del criterio cambia la evidencia de ese editor. La
autoría no elimina un plan publicado para convertirlo en un simple resultado.
Para comparar ambos criterios antes de publicar, prepara dos copias de QA a
partir de la misma fuente original.

Los límites acotan el coste de las pruebas privadas.

* Hasta 32 editores con clasificación, cuatro contratos de referencia por
  editor y 96 nombres de obligación por editor.
* Hasta 12 funciones por plan, cuatro argumentos por firma, una relación
  por función y 64 filas por relación. Cada fila admite hasta 64 reducciones.
* Hasta 256 ensayos por plan y 128 llamadas declaradas por ensayo. Los enteros
  están entre −1 000 000 y 1 000 000. Los booleanos de la práctica se
  representan con 0 o 1. Los indicadores de autoría usan booleanos JSON.
  Los textos de entrada y salida admiten hasta 4096 bytes UTF-8 sin NUL.
* Se observan definiciones directas en las unidades seleccionadas, con parámetros
  identificables y `main` sin argumentos. No se garantiza instrumentar macros,
  sobrecargas, definiciones solo en cabeceras, plantillas o expresiones
  constantes arbitrarias. Por sí solo, `localUsing` comprueba la fuente.
  Para resolver el alias y exigir la llamada corta ejecutada, combínalo
  con un grupo de `callForms` de `main` que requiera al menos un nombre
  corto entre las candidatas. La captura
  atribuye escrituras de `std::cout` según la función observada activa.
* Cada ejecución privada admite hasta 16 384 entradas a funciones observadas
  y 128 niveles de llamada. Hay un límite de 262 144 entradas instrumentadas
  de cuerpo o avance por ejecución, 262 144 escrituras registradas por
  invocación y 2048 intervenciones por caso. Cuando se solicitan aportes
  cada prefijo histórico y cada escritura ensayada consume una intervención.
  El catálogo 2 admite hasta ocho secuencias de 128 valores por efecto
  y 16 384 valores por plan.
  Al agotar el presupuesto se interrumpe la comprobación sin acreditar.
  Un mismo programa de prueba ejecuta varios casos.
  Evita depender del reinicio de estado global o estático entre casos.
* Los valores de `arguments` por sí solos no distinguen una copia del
  objeto original. Usa `argumentOrigins` para seleccionar los objetos de
  origen y `bindings` para comparar las direcciones de los enteros
  recibidos por referencia. Las perturbaciones prueban
  dependencia en los ensayos elegidos. No constituyen una prueba matemática
  de equivalencia para todas las entradas.

## Revisión de los objetivos históricos siguientes

El inventario abarca 36 editores de Programación 1. Hay 12 con salida de un
archivo, 15 con salida de proyecto y nueve con diagnóstico de compilación o
enlace. Son objetivos inventariados, no 36 fallos. Las ubicaciones siguientes
identifican ejemplos de autoría y no condicionan al evaluador.

| Fuente | Aplicación y condiciones que requieren otra evidencia |
| --- | --- |
| U6L16, 3 editores | La traza y las marcas permiten separar las escrituras de cada llamada, la omisión y el retorno interior. No prueban cómo se llamaban dos variables locales ni dónde ocupan memoria. |
| U6L17, 4 editores | Firma, bucle, aserciones, constante, cálculo en ejecución, conservación y once llamadas. La presencia de un comentario de precondición y la identidad de la variable local de entrada no se deducen de los valores. |
| U6L18, 3 editores | [namespaces](../scripts/curriculum/procedure_examples/namespaces) conserva el contrato histórico. La [revisión de los editores libres](CPP_PROCEDURE_CATALOG.md#actualizar-los-dos-editores-de-pedidos-a-la-revisión-3) añade las dos obligaciones del catálogo 4. El editor de observación conserva sus reglas. |
| Composición en el cliente | [Balance de sensores](../scripts/curriculum/procedure_examples/client) combina conservación, totales con signo y control de entradas. [Carrera por tramos](../scripts/curriculum/procedure_examples/client_project) combina formas de llamada, tres campos de salida, identidad y cambios por referencia entre cuatro unidades. |
| Objetos y pruebas de función | [Movimientos de inventario](../scripts/curriculum/procedure_examples/identities) exige dos acumuladores, admite compartir una variable intermedia y ensaya por separado una función que el cliente nunca llama. |
| U6L19, 14 editores | En [projects](../scripts/curriculum/procedure_examples/projects), el cliente de la serie utiliza retornos de texto y de entero. Otra actividad acepta el mismo informe por salida. Se conservan siete editores de salida y siete diagnósticos históricos. |
| U6L20, 10 editores | En el proyecto del estante se contrastan la guarda, la omisión con datos inválidos y las dos rutas de cálculo, desde el cliente y desde la descripción. Se conservan ocho editores de salida y dos diagnósticos históricos. |
| U7L1, 2 editores | La misma firma y los mismos contrastes de uso sirven para ambas tarifas. Cambian los casos y las respuestas esperadas. |

## Prueba independiente de una actividad por datos

La carpeta [reuse](../scripts/curriculum/procedure_examples/reuse) incluye
`after.json` y `samples.json` con los ejemplos de pila, constantes, recorrido,
conservación, pedidos, espacios de nombres, cambios por referencia, suma
binaria y resultado libre. El ejemplo [nested](../scripts/curriculum/procedure_examples/nested)
combina una relación recursiva con una suma auxiliar de dos argumentos,
comprobación constante y contraste de retorno. [counts.json](../scripts/curriculum/procedure_examples/counts.json)
es el mapa para preparar una copia privada de los conteos.

Una vez compilado el evaluador de QA y su auxiliar en el perfil Windows, se
puede ejecutar el mismo binario para otra carpeta de prácticas. La compilación
de las soluciones C++ forma parte de cada intento. No exige reconstruir la
aplicación para cada mapa.

```powershell
$pruebas = 'out\build\windows-x64-debug\lgaed_procedure_tests.exe'
$datos = 'scripts\curriculum\procedure_examples\reuse'
& $pruebas $datos 'C:\LGAED-QA\procedimientos-reutilizacion'
```

La prueba CTest equivalente es `native.procedure_reuse`. El control de autoría
`native.procedure_plan_authoring` también carga los datos de ejemplo. Para el ejemplo
combinado se pueden ejecutar `native.procedure_nested` y
`native.procedure_nested_reader`. La segunda equivale a elegir esa carpeta
con `--reader --only omite`.

Para una actividad inédita, guarda en otra carpeta de QA su `after.json` y un `samples.json`
que asocie el nombre de cada ensayo a `activity`, `kind` y `source`. Las clases
son `referencia`, `valida`, `procedimiento` y `salida`. Como alternativa a
`source` se admite `path` a un `.cpp` y su `sha256`. Usa `--manifest ruta.json`
para indicar otras muestras, `--only nombreOActividad` para seleccionar y
`--shard i/n` para particionar la matriz. Con `--reader --only nombreDeUnIncumplimiento`
se contrasta un rechazo y su corrección en un lector de prueba con un editor
y una solución en la primera página y una página posterior. Se admite una
copia focalizada `reader.json`.

Para un proyecto sustituye `source` por `files`, un mapa de ruta a código
fuente. Las rutas ausentes conservan su contenido inicial. Por ejemplo,
`"files": {}` compila el proyecto de referencia si la plantilla ya lo
resuelve. [projects/samples.json](../scripts/curriculum/procedure_examples/projects/samples.json)
incluye alternativas que cambian solo un archivo. Ejecuta `native.procedure_projects`,
`native.procedure_project_reader` y `native.procedure_namespaces` para contrastar
estos ejemplos con el lector y el evaluador. Los controles históricos
`native.procedure_interfaces` y `native.procedure_construction` usan
`--historical rutaLeccion.json --manifest rutaMuestras.json`. Comprueban
cada caso público y la fase de cada diagnóstico con los archivos declarados,
incluidos los que se excluyen deliberadamente del enlace.

Conserva la huella del ejecutable, las versiones de herramientas y los datos.
Compara el resultado alternativo con el rechazo al exigir el procedimiento.
Comprueba el reintento, la reapertura y el cambio de una sola obligación
manteniendo los demás aciertos. Los archivos opcionales `before.json`,
`edited.json` y `revised.json` permiten contrastar la publicación previa,
el cambio de prosa y la revisión de un objetivo. El archivo opcional
`free.json` asocia el identificador de editor a `standardInput` y `outputs`
para ensayos libres. Se prueban con las muestras de clase `referencia`.
Los ejemplos que los dos cargadores deben rechazar se colocan en
`invalid/*.json`.
