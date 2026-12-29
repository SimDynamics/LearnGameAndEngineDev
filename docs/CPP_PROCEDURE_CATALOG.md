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
Usa la versión 2 para `accumulation` y `outputField`. La versión del catálogo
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
