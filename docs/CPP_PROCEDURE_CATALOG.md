# Autoría de procedimientos C++ con el catálogo versionado

Elige primero la destreza de la actividad. Para comprobar únicamente el
resultado usa `outputOnly`. Una tabla de seguimiento sirve para predecir
valores. Cuando el estudiante deba escribir un bucle, añade al editor una
obligación que compruebe el cálculo realizado durante la ejecución.

El [catálogo](../native/core/cpp_plan_capabilities.inc) alimenta la autoría y
el evaluador de Windows. Cada entrada indica desde qué versión se admite el
hecho, su clase, las opciones compatibles y qué evidencia aporta. En la raíz
del repositorio puedes consultarlo con este comando.

```powershell
python -B scripts/curriculum/procedure.py --catalog
```

Elige `catalogVersion` por plan. Al omitirla se conserva el catálogo 1.
La versión 2 incorpora `accumulation` y `outputField`. La versión 3 añade
`callForms`, `preserveVectors` y `localTotals`. La versión 4 añade
`distinctGroup` y `functions[].functionCases`. La versión 5 incorpora
`headers` y `fixedFiles` en proyectos MSVC. La versión 6 añade
`argumentOrigins` para los argumentos de funciones. La versión del catálogo
determina qué capacidades admite el plan. Por separado, `revision` identifica
la modificación de ese objetivo en el editor. Los planes existentes conservan
su versión y sus requisitos hasta que se revisen explícitamente.

## Ejemplo completo de una tarifa

El [mapa adaptable](../scripts/curriculum/procedure_examples/hybrid/map.json)
configura tres editores de la misma
[lección de prueba](../scripts/curriculum/procedure_examples/hybrid/after.json).
Las [soluciones de contraste](../scripts/curriculum/procedure_examples/hybrid/samples.json)
permiten probar alternativas correctas e incorrectas. Desde PowerShell en la
raíz del repositorio, esta previsualización comprueba el mapa y la dependencia
local sin escribir en la lección ni modificar perfiles.

```powershell
$ejemplo = "scripts/curriculum/procedure_examples/hybrid"
python -B scripts/curriculum/procedure.py "$ejemplo/after.json" "$ejemplo/map.json" --preflight
```

Con cuatro horas se acumulan 1, 3, 5 y 7 puntos. El estado final vale 16.
La función devuelve tres veces ese estado más dos, es decir, 50. La llamada
constante para dos horas devuelve 14. El bono impreso es el doble de 14 más
uno. La consola muestra `50|29`.

| Editor | Qué exige | Qué puede variar |
| --- | --- | --- |
| `tarifaTerms` | Los cuatro sumandos de una de las dos secuencias y el uso de los resultados | Varias sumas en una vuelta o varias escrituras para un sumando |
| `tarifaTurns` | Un aporte de la secuencia por vuelta y el uso de los resultados | Ramas y pasos internos dentro de cada vuelta |
| Tercero | `outputOnly` | Cualquier cálculo compatible con los resultados exigidos |

Los dos primeros comparten la plantilla `tarifa`. La plantilla `puntos`
expresa el mismo efecto para distintos tamaños y órdenes. Una ejecución de
contraste sustituye 50 por 62 para comprobar el uso del retorno. Con cero
horas se comprueba la llamada y el resultado base sin exigir un bucle que
se ejecute al menos una vez. Los ensayos privados sirven al contrato de la
actividad. Solo el primer caso público es obligatorio para avanzar.

### Acumulación y transformación

Este fragmento corresponde a un elemento de `cases[].calls[].effects`.

```json
{
  "source": "accumulation",
  "target": "return",
  "grouping": "terms",
  "sequences": [[1, 3, 5, 7], [7, 5, 3, 1]],
  "scale": 3,
  "offset": 2,
  "responseDelta": 3
}
```

- `target` elige el retorno entero con `"return"` y `returns`, o el índice
  desde cero de un argumento `intRef` cuyo valor final figure en `after`.
  Para una referencia las variaciones se miden desde su estado de entrada.
- Cada fila de `sequences` es una alternativa completa. Elige `terms` para
  observar sumandos en los cambios del acumulador o `turns` para observar la
  variación neta por vuelta. El motor sigue las escrituras reales del mismo
  objeto en el recorrido. Un cambio único de seis unidades no aporta por sí
  solo evidencia de tres operaciones de uno, dos y tres.
- `scale` y `offset` relacionan el estado final con el destino mediante
  `destino = scale * estado + offset`. Por defecto valen 1 y 0. La escala es
  un entero distinto de cero y el desplazamiento es entero. Declara solo
  transformaciones admitidas por la consigna.
- `responseDelta` exige adicionalmente que variar en una unidad la escritura
  que completa cada aporte cambie el destino en la cantidad indicada.
  Comprueba antes que todas las soluciones admisibles deban reaccionar así.
  Los contrastes deben ser seguros para las entradas elegidas.
- No añadas `minHits` ni `occurrence` a esta observación. Tampoco añadas un
  mínimo de vueltas con otro efecto si se admite agrupar sumandos.
  `contributions` conserva su significado histórico de comparación de
  ejecuciones truncadas. Los valores obtenidos tras interrumpir el bucle
  no describen necesariamente su estado real.
- Las obligaciones sin `anyOf` se exigen juntas. Para aceptar una entre
  varias alternativas, repite el mismo identificador `anyOf` en al menos
  dos efectos de la misma llamada. Para dos recorridos independientes,
  asigna identificadores distintos a `loopGroup`. Añade `loopCoverage`
  con el valor `"all"` a todas las llamadas de un grupo si se exige una
  por vuelta. Omítelo en todo el grupo si se permiten filtros.

#### Cómo separar un ajuste posterior

Supón que una reserva empieza en 18, baja dos unidades en cada una de dos
vueltas y al final se descuenta una unidad por preparación. El estado a la
salida del recorrido es 14. El dato final de `after` es 13. Si se quiere
verificar también la decisión de aplicar ese ajuste, estos dos efectos
pueden convivir en una misma llamada.

```json
[
  {"source":"accumulation","target":1,"grouping":"turns","sequences":[[-2,-2]],"offset":-1,"responseDelta":1},
  {"source":"branch","target":1}
]
```

Para un caso sin descuento, omite `offset` y exige la rama solo si invertirla
debe cambiar el destino. Antes de migrar un contrato histórico sobre una
referencia, calcula el estado que debería haber al terminar el recorrido.
Revisa por separado el estado de entrada, la suma de los cambios y cualquier
transformación posterior. Una discrepancia entre los dos estados puede ser
legítima. No añadas el ajuste a la última vuelta si sucede fuera del bucle.

### Campo numérico procedente de una constante

Este elemento de `functions[].constantCalls` comprueba la llamada constante
y el origen del segundo campo numérico de salida.

```json
{"arguments": [2], "returns": 14, "outputField": 1, "scale": 2, "offset": 1}
```

Los índices empiezan en cero y cuentan grupos de dígitos decimales con
signo opcional en el orden de impresión. Usa un formato inequívoco con un
separador como `|`. Cada caso ordinario sin `replace` ni `literal` necesita
una salida de control compatible con todos los campos declarados. El
valor observado se calcula como `scale * returns + offset`. Cuando se
aumenta el productor de 14 a 15, el bono debe pasar de 29 a 31. Una copia
que transporta el valor es admisible. Imprimir un literal tras una condición
que consulta la constante solo acredita que se decidió cuándo imprimirlo.

Usa como referencia la inserción directa de enteros en `std::cout`.
Se siguen también copias enteras, asignaciones ejecutadas, ramas de un
condicional y conversiones directas mediante `std::to_string`. Si el dato
se formatea en un objeto de texto opaco y se imprime más tarde, puede faltar
la conexión observable con el campo. En ese caso queda pendiente y se
conserva el trabajo. Contrasta el caso `formato_opaco` con
`numero_convertido` en las muestras antes de usar este requisito. Consulta
[las garantías y los límites](CPP_PROCEDURE_EVIDENCE.md) para decidir si la
observación cubre las soluciones que permite el enunciado.

Para este contrato se requiere una función `constexpr` de retorno `int`,
con argumentos escalares de lectura. Tanto la transformación original como
la de contraste deben caber en `int`. Los índices admitidos van de 0 a 2047.
Los campos identifican números enteros en el texto completo. Las fechas,
los decimales o los textos con cifras también pueden producir varios campos.

## Versión 3. Nombres de llamada, vectores y totales locales

Las tres obligaciones son independientes. Se pueden combinar entre sí y
con las de versiones anteriores, también en un proyecto con varias unidades
compiladas. Todas requieren el analizador local. Activa solo los controles
que pida la práctica. Si el enunciado acepta cualquier algoritmo con la
salida correcta, conserva `outputOnly`.

### Aplicación a los dos editores de pedidos

Usa como base el plan completo de cada editor de la lección. En el mapa,
las claves de los dos editores son `block_0007_0027` y `block_0008_0019`.
Para pasar de la revisión 1 a la 2 del objetivo `pedidos`, actualiza en ambos
planes los campos de este fragmento. **Conserva los `cases` de cada plan**,
incluidos los contrastes con `replace` y el valor de `ordered`. Mantén además
`prohibitUsingNamespace: true` en el segundo editor. El fragmento muestra
solo la parte común. El mapa necesita los planes completos.

```json
{
  "kind": "procedure",
  "id": "pedidos",
  "revision": 2,
  "catalogVersion": 3,
  "preserve": "none",
  "functions": [
    {"name":"Estuches::necesarios","parameters":["intValue"],"returnType":"int","localUsing":true},
    {"name":"Cajas::necesarios","parameters":["intValue"],"returnType":"int","localUsing":true},
    {"name":"Pedido::datosValidos","parameters":["constIntVectorRef"],"returnType":"bool",
     "matchBySignature":true,"preserveVectors":[0]}
  ],
  "callForms": [
    {"caller":"main","functions":["Estuches::necesarios","Cajas::necesarios"],"short":1,"qualified":1}
  ],
  "localTotals": [
    {"function":"Estuches::necesarios","outputField":0},
    {"function":"Cajas::necesarios","outputField":1}
  ]
}
```

La herramienta recalcula los requisitos y la marca de cobertura. Verifica en
la vista previa que los campos 0 y 1 correspondan a los estuches y las cajas,
respectivamente. El caso con tres pedidos muestra 5 y 4. El de cuatro pedidos
muestra 8 y 5. La guarda admite un nombre elegido por el estudiante dentro
de `Pedido`. El editor de observación mantiene su contrato anterior.
Al cambiar el objetivo de un editor se necesita una nueva comprobación de
ese objetivo. No edites manualmente los recibos de progreso.

### Formas de llamada

Cada entrada de `callForms` reúne un llamador y un conjunto de funciones de
la lista `functions` del plan. Usa `main` o el nombre de un rol declarado
como `caller`. Los recuentos enteros no negativos `short` y `qualified` suman
el número de **funciones distintas** del grupo. Una función llamada varias
veces debe mantener su forma en ese caso. En el ejemplo se puede intercambiar
qué función se nombra por completo. Un alias del espacio de nombres también
permite calificar la llamada.

Para pedir que todas las llamadas a una función desde otra usen el nombre calificado,
configura el grupo con el nombre de esa función en `caller`, una lista
de un elemento, `"short":0` y `"qualified":1`. La cantidad de invocaciones
sale de `cases[].calls`. `localUsing` exige una declaración local en `main`
para al menos una de sus candidatas. Combínala con un grupo de `main` que
exija nombres cortos para comprobar la importación en la llamada ejecutada.
`prohibitUsingNamespace` controla por separado las directivas de importación.

Cada grupo admite las funciones que quepan en el plan, hasta 12, sin
repetir. Se permiten hasta 64 grupos. Si el llamador no invoca a ningún
miembro en un caso, se omite ese grupo en ese caso. Si invoca a alguno,
debe invocarlos a todos. Para recorridos condicionales define grupos
distintos. Cada grupo necesita al menos un caso completo. Se rechaza repetir
el mismo conjunto para el mismo llamador. La validación del mapa no resuelve
la compatibilidad conjunta de todos los grupos solapados. Ensaya las
combinaciones con un programa de referencia y con roles intercambiados.

### Conservación del objeto entregado

En la firma, `preserveVectors` contiene índices distintos desde cero de
parámetros `constIntVectorRef`, hasta cuatro. La función necesita al menos
una llamada. El argumento de esa llamada sigue especificando los valores
de entrada, incluso para una lista vacía o con duplicados. Se toma como
referencia el vector entregado y se observa el mismo objeto durante su vida.
Las referencias que designan ese objeto comparten la observación. Una
segunda llamada no restablece el estado de partida. Recorrerlo en sentido
inverso o reordenar una copia independiente es compatible con la conservación.

El motor compara la longitud, el orden y los valores al entrar y salir de
funciones observadas, al escribir en la consola capturada y al abandonar
el ámbito del propietario local registrado.
Una escritura temporal que se deshace entre observaciones puede pasar
inadvertida. Dos elementos iguales intercambiados son indistinguibles.
El contrato tampoco identifica cuál de dos copias iguales se pretendía
entregar antes de la primera llamada. Si no se puede establecer la vida
del objeto, por ejemplo con un temporal o un subobjeto sin propietario
observable, la comprobación queda pendiente.

### Procedencia y ámbito de un total

Cada entrada de `localTotals` indica una función de retorno `int` y el índice
del entero impreso, de 0 a 2047 según la numeración de `outputField`.
Se admiten hasta 64 parejas distintas. El productor necesita al menos una
llamada del cliente `main`. En cada caso se suman sus retornos efectivos
desde ese llamador, incluidos ceros, negativos y repeticiones. Declara
`returns` en todas esas llamadas. Cuando una lleva `replace`, cuenta el valor
sustituido. Por ejemplo, si dos aportes valen 4 y el contraste sustituye
uno por −4, el campo esperado cambia de 8 a 0. Un caso sin llamadas de
ese productor desde `main` omite ese total. Una
misma salida de cada caso debe satisfacer a la vez todos sus campos activos.

La suma escrita debe proceder de un acumulador automático local de `main`.
Puede residir en un bloque interior. Reiniciar un global o copiar su
resultado a un local al final no acredita la acumulación local. Usa
`ordered:false` si se admite otro orden. Para pruebas de procedencia añade
contrastes `replace` que cambien un aporte por vez y verifica qué campos
cambian y cuáles permanecen intactos. Las rutas observadas no bastan para
demostrar la necesidad matemática de cada operación en todas las entradas.
La coincidencia numérica de la tabla
solo permite validar los datos de autoría. La comprobación de variables,
llamadas y salida se realiza sobre el programa ejecutado.

#### Delegar la suma

Declara en `localTotals` el productor y el campo que recibe el total.
Si el estudiante elige cómo sumar, deja sus auxiliares fuera de `functions`.
Por ejemplo, para la primera columna del
[inventario](../scripts/curriculum/procedure_examples/identities/map.json),
estas tres formas pueden cumplir el mismo contrato.

```cpp
altas += entrada(x);                    // suma directa
incorporar(altas, entrada(x));          // void incorporar(int& t, int v) { t += v; }
altas = actualizado(entrada(x), altas); // int actualizado(int v, int t) { return t + v; }
```

Elige una forma en cada solución. Mantén en la traza la llamada a
`entrada` con `caller` igual a `main`. Las funciones auxiliares libres
pueden encadenarse, recibir referencias en distintas posiciones y tener
definiciones en otros archivos fuente del proyecto. El cliente también
puede obtener el aporte dentro del auxiliar. Si se exige una forma de
llamada o un `using` en `main`, se sigue comprobando en ese ámbito.

Una copia modificada y descartada no actualiza el total. Para probarlo,
incluye un ejemplo que pase dos enteros iguales al auxiliar y use solo el
recalculado. Añade otro que use el retorno exigido. En los
[programas de inventario](../scripts/curriculum/procedure_examples/identities/samples.json)
puedes comparar `ref_ternario_aporte` y `ref_ternario_copia`. Utiliza
`distinctGroup` si varios campos necesitan acumuladores separados.

## Versión 4. Identidad de los acumuladores y pruebas directas

Las dos opciones se pueden activar por separado. Con `distinctGroup` se
compara la identidad de los objetos que acumulan los totales. Con
`functions[].functionCases` se ensaya el retorno de una función con datos
que el programa principal podría no suministrarle.

### Exigir objetos distintos

Asigna el mismo `distinctGroup` a las entradas de `localTotals` que deban
usar acumuladores distintos. El grupo necesita un identificador de hasta
64 caracteres, como `recipientes`, y al menos dos productores diferentes.
Cada productor aparece una sola vez dentro de su grupo. Para cada pareja
hace falta al menos un caso en que `main` llame a ambos. Se pueden usar
casos diferentes para parejas diferentes. El evaluador compara únicamente
los productores activos en cada ejecución.

Dos referencias al mismo objeto comparten su identidad. Guardar el primer
resultado en una copia y reiniciar su acumulador para producir el segundo
incumple el requisito. En cambio, se admiten dos recorridos, alias de dos
objetos distintos y copias de los totales para imprimir. Si la consigna
permite reutilizar un objeto, omite `distinctGroup` en esos totales. Mantén
`localTotals` cuando deban seguir siendo locales y contribuir a la salida.

### Probar la función con argumentos propios

Cada fila de `functions[].functionCases` especifica `arguments` y `returns`.
La llamada se realiza junto a la definición resuelta, también cuando se usa
`matchBySignature` o la definición pertenece a otro archivo compilado.
Este campo se añade a la firma del plan. El antiguo campo homónimo de
`compilerInputChecks[]` conserva su formato y finalidad.

- Se admiten entre 1 y 64 filas distintas por función. Los parámetros pueden
  ser `intValue`, `boolValue`, `constIntRef` y `constIntVectorRef`. Los retornos
  admitidos son `int` y `bool`. Escribe los booleanos como 0 o 1 y los enteros
  entre −1 000 000 y 1 000 000.
- Un vector admite de 0 a 256 enteros. `"arguments":[[]]` entrega un vector
  vacío. `"arguments":[]` corresponde a una función sin parámetros.
- El retorno debe coincidir con los resultados exigidos para esos mismos
  argumentos en las aserciones, las llamadas constantes y los controles
  sin sustitución. Si la función tiene `relations`, cada ensayo debe
  pertenecer al dominio declarado y coincidir con su fila. En una prueba
  con `replace`, se conserva el retorno original de la llamada intervenida.
  Sus llamadores pueden reaccionar a la sustitución.
- La llamada aislada no satisface ninguna llamada exigida a `main`.
  Puedes omitir `cases` si el único objetivo de procedimiento es comprobar
  retornos. Para comprobar también cómo se usan, conserva las trazas y
  los contrastes. Por ejemplo, forzar una respuesta falsa pone a prueba
  la reacción de `main`. Entregar un vector inválido pone a prueba la
  función que decide si debe aceptarse.
- Para comprobar también la conservación de los vectores en esos ensayos,
  añade `preserveVectors` a la misma firma. Cada ensayo recibe sus propios
  vectores y el observador comprueba los argumentos designados incluso si
  `main` nunca llama a esa función. Puedes omitir `cases` en este supuesto.
  Las pruebas de otra función no cubren esta obligación. Si exiges también
  una llamada desde el programa del estudiante, declárala en `cases[].calls`.
- Estas pruebas preparan argumentos propios y no suministran datos por
  entrada estándar. Evita funciones cuyo resultado dependa de estado
  global acumulado por ejecuciones anteriores. Los resultados solo
  acreditan las entradas ensayadas. `functionCases` por sí solo no requiere
  el analizador de Clang. `preserveVectors` y `distinctGroup` sí lo requieren.

### Actualizar los dos editores de pedidos a la revisión 3

En los planes completos de la revisión 2, conserva las firmas, los
`callForms`, las trazas y los contrastes. Sustituye la revisión, la versión
del catálogo y los totales por los siguientes campos.

```json
{
  "revision": 3,
  "catalogVersion": 4,
  "localTotals": [
    {"function":"Estuches::necesarios","outputField":0,"distinctGroup":"recipientes"},
    {"function":"Cajas::necesarios","outputField":1,"distinctGroup":"recipientes"}
  ]
}
```

En ambos planes, usa la siguiente firma para el rol de validación. El
fragmento es para el **mapa de autoría**. Los dos `$each` producen 34 ensayos
directos. Diez esperan aceptación y veinticuatro esperan rechazo. Los casos
incluyen las longitudes límite y los errores en posiciones diferentes.

```json
{
  "name": "Pedido::datosValidos",
  "parameters": ["constIntVectorRef"],
  "returnType": "bool",
  "matchBySignature": true,
  "preserveVectors": [0],
  "functionCases": [
    {
      "$each": "v",
      "in": [
        [], [0], [20], [1,5,8], [5,14], [5,16,0,20], [5,16,0,20,7],
        [0,0,0,0,0,0], [20,20,20,20,20,20], [0,20,11,3,20,0]
      ],
      "emit": {"arguments":[{"$ref":"v"}],"returns":1}
    },
    {
      "$each": "v",
      "in": [
        [0,0,0,0,0,0,0], [20,20,20,20,20,20,20], [2,3,4,5,6,7,8], [1,1,1,1,1,1,1,1],
        [-1], [21], [-1,12,16], [9,-1,16], [9,12,-1],
        [-1,20,11,3,20,0], [0,-1,11,3,20,0], [0,20,-1,3,20,0],
        [0,20,11,-1,20,0], [0,20,11,3,-1,0], [0,20,11,3,20,-1],
        [21,12,16], [9,21,16], [9,12,21],
        [21,20,11,3,20,0], [0,21,11,3,20,0], [0,20,21,3,20,0],
        [0,20,11,21,20,0], [0,20,11,3,21,0], [0,20,11,3,20,21]
      ],
      "emit": {"arguments":[{"$ref":"v"}],"returns":0}
    }
  ]
}
```

Antes de generar la lección, verifica con `--preflight` que aparezcan
`functionCases · ensayos aislados 34` y los dos `distinctGroup recipientes`
en cada editor revisado. Los 8 y 33 casos de las trazas se mantienen.
El editor de observación de la página 10 conserva su revisión.

## Versión 5. Interfaz compartida de un proyecto MSVC

En un proyecto de compilación directa, añade las obligaciones al mismo
plan que comprueba las llamadas. La plantilla del editor ya contiene
`projectFiles` y `sourceFiles`. Las rutas se refieren a la raíz del
proyecto y deben escribirse igual que en la plantilla. Por ejemplo, al
preparar una práctica de trayectos se puede fijar el cliente y dejar que
el estudiante escriba las dos implementaciones y sus cabeceras.

```json
{
  "kind": "procedure",
  "id": "trayecto",
  "revision": 1,
  "catalogVersion": 5,
  "preserve": "none",
  "functions": [
    {"name": "Viaje::duracion", "file": "tramo.cpp", "returnType": "int",
     "parameters": ["intValue", "intValue"]},
    {"name": "Terminal::llegada", "file": "terminal.cpp", "returnType": "int",
     "parameters": ["intValue", "intValue"]}
  ],
  "headers": [
    {"file": "tramo.hpp", "declarations": ["Viaje::duracion"],
     "includedBy": ["tramo.cpp", "main.cpp"], "guard": "RUTA_TRAMO_HPP"},
    {"file": "terminal.h", "declarations": ["Terminal::llegada"],
     "includedBy": ["terminal.cpp", "main.cpp"], "guard": "RUTA_TERMINAL_H"}
  ],
  "fixedFiles": ["main.cpp"]
}
```

El [ejemplo completo](../scripts/curriculum/procedure_examples/headers/after.json)
añade `cases` al plan para observar llamadas y sustituir un resultado.
Su segundo editor exige únicamente la inclusión de una cabecera. Consulta
también las [soluciones de contraste](../scripts/curriculum/procedure_examples/headers/samples.json).

| Si la consigna pide… | Campo opcional | Qué comprueba el motor |
| --- | --- | --- |
| Ofrecer una operación a otros clientes | `headers[].declarations` | Un cliente independiente por cabecera debe poder tomar la dirección de cada función con el tipo descrito en `functions` y enlazar. El nombre puede ser cualificado. Los parámetros pueden renombrarse y las declaraciones pueden reordenarse. |
| Incluir directamente una cabecera | `headers[].includedBy` | MSVC debe procesar una inclusión directa activa en cada fuente indicada antes de `main` o de las definiciones pedidas en esa cabecera. Si se piden declaraciones también se comprueban los tipos en ese contexto. |
| Mantener una guarda con nombre | `headers[].guard` | La condición exterior debe proteger el contenido, definir esa macro y cerrarse. El cliente comprueba que la macro siga definida e incluye la cabecera dos veces. |
| Conservar archivos completos | `fixedFiles` | Compara los tokens con los de la plantilla. Conserva los literales y directivas significativos. Admite cambios de formato y comentarios ordinarios. El archivo sigue siendo editable. |

Para liberar el cliente elimina `fixedFiles`. Si el resto del proyecto se
puede escribir desde cero, deja `preserve` en `none`. Usa `program` cuando
todo el programa esté dado y el alumno solo vaya a cambiar la entrada.
Para exigir solo una inclusión, una guarda o un archivo fijo se admite
`"functions": []`. Omite las listas opcionales sin obligaciones. Cada
cabecera debe pedir al menos una comprobación. Las declaraciones nombran
funciones del plan con nombre obligatorio. La ubicación de la definición
se pide por separado con `functions[].file`.

Al cambiar un objetivo existente incrementa su `revision`, regenera el
contrato con el mapa de autoría y revisa el cambio antes de integrarlo.
Conserva los ensayos públicos y privados, los casos opcionales y los
diagnósticos de reparación. Comprueba que un borrador guardado se pueda
corregir, volver a verificar y reabrir. La nueva obligación requiere una
nueva comprobación del editor afectado. Los planes de versiones anteriores
conservan su formato de huella.

### Alcance de la comprobación

Se prueba la interfaz que ve el cliente con la configuración actual de
MSVC. Una declaración reexportada por una cabecera puede estar disponible
aunque su texto se encuentre en otro archivo. Una inclusión indirecta por
sí sola no satisface `includedBy`. Las guardas admiten `#ifndef N` o
`#if !defined(N)`, con o sin paréntesis en el operando de `defined`.
Una directiva `#pragma once` por sí sola no prueba la macro solicitada.

Las comprobaciones se realizan en copias privadas. Se compila y enlaza
el cliente adicional sin ejecutarlo. Las pruebas de comportamiento usan
sus propios ensayos. La observación admite condiciones alrededor de
inclusiones y alias literales locales acotados. Las transformaciones
arbitrarias con macros, las ramas con sentencias y las continuaciones
de línea pueden impedir el análisis. El motor debe dejar la actividad
sin acreditar y conservar el intento si falta evidencia. Un fallo de la
herramienta privada o un tiempo agotado tampoco demuestran un error del
estudiante. Estas pruebas no abarcan todas las configuraciones posibles
del preprocesador, otros compiladores ni proyectos CMake.

## Versión 6. Objetos utilizados en las llamadas

Elige las posiciones que deben proceder de un objeto en
[`argumentOrigins`](CPP_PROCEDURE.md#procedencia-de-los-argumentos-con-el-catálogo-6).
Combina `local`, `constant`, `binding` y `distinctGroup` según el objetivo.
Puedes conservar la selección de funciones por firma, las reglas de
cabeceras, los cambios por referencia y las pruebas del uso del retorno.
Para un cliente que solo debe producir la salida o leer datos libremente,
omite las restricciones de origen que correspondan.

Prueba una pareja de datos de igual valor. Intercámbialos en una sola
llamada y observa si se incumple la identidad exigida. Si la variable
se declara en un bucle, cada ejecución de la declaración automática crea
otro objeto. Una local `static` conserva su identidad. Dos llamadas en
invocaciones distintas del llamador no bastan para demostrar reutilización.
Los casos de [geometría y sesiones](../scripts/curriculum/procedure_examples/origins/samples.json)
ilustran estas diferencias.

## Componer mapas sin código adicional

Las siguientes expresiones solo se usan en el mapa de autoría. La herramienta
las expande antes de validar los tipos, los límites y la cobertura de cada
obligación. El archivo curricular final contiene exclusivamente planes
concretos, incluidas las secuencias y las variaciones privadas.

| Expresión del mapa | Uso |
| --- | --- |
| `$templates` | Diccionario de plantillas compartidas en la raíz del mapa |
| `{"$use":"tarifa","with":{"objetivo":"coste","modo":"terms"}}` | Instancia la plantilla con parámetros locales explícitos |
| `{"$ref":"fila.importe"}` | Lee un parámetro o campo de la fila y conserva su tipo |
| `{"$range":[7,1,-2]}` | Produce `[7,5,3,1]`. El paso es opcional y debe alcanzar el límite incluido |
| `{"$text":["total=",{"$ref":"fila.importe"}]}` | Concatena cadenas y enteros |
| `{"$each":"fila","in":[{"importe":2},{"importe":4}],"emit":{"$ref":"fila.importe"}}` | En una lista inserta un elemento por fila, en este caso 2 y 4 |

Las plantillas pueden instanciar otras pasando parámetros mediante `with`.
Se rechazan referencias circulares, datos ausentes y expresiones desconocidas.
Los rangos y las tablas contienen como máximo 256 elementos. La expansión
de un editor se acota a 32 niveles, 100 000 nodos visitados y dos millones
de caracteres procesados. Cada efecto admite hasta ocho secuencias de
hasta 128 enteros y el plan completo admite 16 384 elementos de secuencia.
Consulta los [límites del plan y los proyectos](CPP_PROCEDURE.md).

## Comprobaciones antes de publicar

1. Adapta el mapa a los identificadores de los editores. Usa `revision: 1`
   para un plan nuevo. Para revisar un objetivo publicado conserva su
   identificador y aumenta en uno su revisión. No cambies las revisiones de
   los editores que conserven el objetivo.
2. Ejecuta la previsualización sobre tu lección. Usa `--new` únicamente
   cuando tenga `courseEdition` y todavía carezca de `stateLayout`. El
   indicador `--expect` permite comparar requisitos independientes por
   editor. `--output` hace la comprobación previa y exige un archivo nuevo.
3. Si el mapa pide una operación desconocida, el diagnóstico identifica el
   editor y la obligación sin evidencia. Por ejemplo, para un efecto
   `requiresExceptionType` revisa el caso y la llamada señalados y consulta
   `--catalog`. Observar el texto de un mensaje no demuestra qué excepción
   se lanzó. Conserva pendiente esa exigencia hasta disponer de una
   observación equivalente.
4. Comprueba la referencia, las soluciones equivalentes y los programas
   que obtienen el resultado con otro método en el evaluador nativo.
   Distingue resultado funcional, incumplimiento demostrado y observación
   incompleta. Una ejecución sin evidencia suficiente queda pendiente.
   Comprueba también el reintento, la reapertura y el mensaje narrado.
   Una matriz finita solo respalda las propiedades observadas en sus casos.

### Dependencia del analizador en Windows

MSVC x64 sigue compilando y enlazando el C++ del alumno. Las observaciones
marcadas con `analyzer` requieren además la biblioteca x64 de Clang fijada en
[el manifiesto](../native/core/cpp_plan_analyzer.inc). `--preflight`
verifica su tamaño y SHA-256 sin ejecutar la biblioteca. La comprobación del
contrato JSON y la vista previa simple pueden ejecutarse sin ella.

Para verificar la instalación existente y la licencia en Windows PowerShell
5.1, utiliza este comando desde la raíz del repositorio.

```powershell
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File scripts/windows/Install-ProcedureAnalyzer.ps1 -VerifyOnly
```

La instalación, cuando esté autorizada, utiliza el mismo script sin
`-VerifyOnly`. Descarga el paquete NuGet `libclang.runtime.win-x64` de
la versión fijada, verifica su SHA-512 y extrae únicamente `libclang.dll`
y `LICENSE.TXT`. Ambos archivos se verifican antes de crear el destino
final `C:\LGAED-Dep\Clang\23.1.5`. El instalador no sustituye copias
existentes ni modifica el PATH. El equipo necesita espacio para la DLL
de 89 387 448 bytes y su licencia. Comprueba posteriormente la carga real
con los proyectos de prueba. El hash por sí solo no acredita que la
biblioteca se pueda cargar.
