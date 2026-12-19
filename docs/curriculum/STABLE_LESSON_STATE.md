# Conservación de estado al reordenar una lección

## Alcance

`stateLayout` permite permutar páginas y mover bloques existentes entre páginas
sin cambiar la dirección original con la que se guardaron sus respuestas,
intentos y borradores. La misma identidad se utiliza para relacionar la lectura
con el contenido original. El código anterior a esta capacidad guardaba parte
de ese estado por índice de página y bloque; conservar solamente el `id` del
puzzle no protegía los demás datos.

Esta integración no reordena ningún curso automáticamente. Work debe preparar
un mapa de identidades a partir de la versión publicada **antes del primer
reordenamiento** y conservarlo en todos los cambios posteriores. Se puede
publicar el mapa y el primer reordenamiento juntos: el estudiante no necesita
instalar una versión intermedia para que sus coordenadas antiguas sigan siendo
las mismas.

El contrato de versión 1 admite permutaciones. No autoriza añadir, eliminar,
dividir ni fusionar páginas o bloques, modificar respuestas, cambiar opciones
de lugar dentro de un ejercicio, ni sustituir el programa de un laboratorio.
Esas operaciones necesitan una migración diferente y explícita. Los corazones,
las compras y los archivos de audio no forman parte de este contrato.

En versión 1, la primera adopción y cada reordenamiento conservan el contenido
completo de los bloques, incluidas sus explicaciones. Las revisiones editoriales se publican
antes o después, con el orden estable. Separar esas transiciones evita que dos
párrafos con la misma forma intercambien por accidente su cobertura de lectura;
sus firmas de estado excluyen el texto para admitir correcciones posteriores.

## Contrato v1 e invariantes compartidas

El objeto de lección conserva sus campos anteriores y añade `stateLayout` con
estas tres claves:

| Campo | Significado |
| --- | --- |
| `version` | Entero `1`. Otras versiones y `null` se rechazan. |
| `origin` | Lista inmutable de páginas originales. Cada página tiene `id` y una lista `blocks`; cada bloque tiene `id` y `sha256`. El índice de cada entrada es su dirección histórica de almacenamiento. |
| `current` | Lista de páginas en orden visible. Cada página tiene `id` y una lista `blocks` de identificadores, en el orden visible actual. |

El generador asigna `page_0000`, `block_0000_0000`, etcétera, tomando como base
las coordenadas publicadas. Los nombres representan **el origen**, no el índice
que ocupará el elemento después de moverlo. También reciben identidad los
párrafos y los editores que no tenían un ID curricular.

Las páginas actuales deben contener exactamente los mismos identificadores de
página que el origen, una sola vez cada uno. Los bloques actuales deben contener
exactamente los mismos identificadores de bloque, también una sola vez, aunque
se trasladen a otra página. El número de bloques por página puede cambiar; el
número total de páginas y el conjunto total de bloques permanecen iguales.

`sha256` no es el hash del archivo ni de su indentación. Se calcula con la
representación canónica compartida por Python y Kotlin del contrato del bloque.
Protege los tipos, identificadores, código, respuestas, opciones y reglas de
evaluación. Se excluyen campos editoriales concretos de texto o retroalimentación
según `state_payload`; el validador curricular existente sigue decidiendo qué
revisiones editoriales están autorizadas. Los puzzles matemáticos mantienen la
huella de su payload completo, con las revisiones exactas de rótulos y la
proyección contextual de enunciado descritas abajo. No se deben editar ni recalcular los hashes de
origen para hacer pasar una modificación incompatible.

Una lección sin `stateLayout` conserva el comportamiento posicional anterior.
Un mapa presente pero inválido no se trata como una lección antigua. Una vez
publicado el mapa, no se puede retirarlo ni regenerar el origen después de mover
contenido. Reiniciar el progreso de un estudiante tampoco cambia ese contrato
curricular.

El progreso de una lección con mapa conserva la agrupación y el peso de sus
páginas originales. Redistribuir ejercicios correctos y pendientes entre las
páginas visibles no cambia por sí solo el porcentaje ni la finalización. Para
evaluar cada grupo se localizan sus bloques en la presentación actual y se leen
sus respuestas en las direcciones originales. La cobertura de teoría se calcula
con las identidades de los bloques del grupo; una página original vacía usa su
identidad de página. La navegación y la comprobación de ejercicios pendientes
continúan utilizando las páginas visibles.

Las huellas matemáticas existentes dependen también del orden de las claves
JSON. La puerta de transición conserva ese orden, incluso dentro de objetos
anidados. No se deben ordenar las claves de un bloque matemático al trasladarlo;
su hash canónico de `stateLayout` no sustituye su huella histórica de respuesta.

El lector conserva su límite de tres posiciones, incluidas las lecturas
finalizadas. Las posiciones añaden identidades estables de página y bloque para
reubicar la frase correspondiente cuando cambia el orden. En la actualización
directa, la integración reconstruye el guion en el orden de origen y contrasta
la identidad del guion antiguo. Una pausa solo conserva sus milisegundos cuando
coinciden el bloque, la frase o audio, la ocurrencia, el idioma y la voz. Si no
se demuestra esa correspondencia, se conserva la posición anterior sin inventar
un tiempo de reproducción para un audio distinto. Este mecanismo no amplía la
cuota de posiciones ni borra audios.

## Identidades persistentes de opciones en una revisión de publicación

En una revisión general con `stable_state_layout.py revise`, un bloque
`multiple_choice` puede declarar `optionIds`, una lista de IDs únicos y
estables en exactamente el mismo orden que `options`. La evaluación sigue
usando el `correctIndex` vigente; el identificador no revela la respuesta.

Para adoptar IDs en una actividad ya publicada que todavía no los tiene,
`legacy_option_0`, `legacy_option_1`, etc. designan las opciones de la
publicación inmediatamente anterior, en sus posiciones de entonces. Work
debe declarar la correspondencia real al reformular o mover cada opción.
Por ejemplo, si se permutan tres opciones existentes y se reescribe su texto:

```json
{
  "options": ["Texto revisado de C", "Texto revisado de A", "Texto revisado de B"],
  "optionIds": ["legacy_option_2", "legacy_option_0", "legacy_option_1"],
  "correctIndex": 1
}
```

La lista de guías `reviewFeedback` y el marcado `textSemantics` se
reordenan con sus opciones. Las huellas históricas y las respuestas
originales no se editan. Las nuevas opciones reciben IDs propios, fuera
del prefijo reservado `legacy_option_`. Una vez declarados, los IDs
se conservan al cambiar redacción y orden; una opción retirada no puede
recuperar su ID para representar una respuesta distinta. No se permite
retirar la lista de una actividad que conserva su tipo y propietario.

El cargador y la herramienta de autoría verifican las identidades y su
historial; el motor vuelve a evaluar la selección recuperada con el criterio
actual, sin dar por enviado un borrador ni acreditar una opción retirada.
Las publicaciones antiguas sin esta declaración conservan su política de
correspondencia por texto: no se presupone que una reformulación ambigua
histórica conservó la posición.

## Idiomas en v1

Todos los archivos de idioma que se distribuyan para una misma lección deben
adoptar el mapa en la misma publicación. El origen de ES, EN y FR debe describir
las mismas identidades y actividades. Sus hashes pueden diferir porque cada
idioma tiene su propio texto y respuestas traducidas. Su orden visible también
puede diferir si cada archivo conserva el mapa correcto.

El control de familias recorre todas las rutas y cursos bajo
`app/src/main/assets/content`, no solo Programación 1 en español. Un idioma que
todavía utiliza la lección de respaldo y no tiene archivo propio no necesita un
archivo artificial. Cuando se añada su traducción, debe heredar el mismo origen
que los idiomas ya publicados. Una traducción nueva sin mapa se rechaza si la
familia ya lo utiliza.

## Ampliación v2: idiomas históricos, altas y revisión editorial

La versión 2 permite adoptar el mapa en español conservando intactos los archivos
ingleses y franceses publicados, aunque históricamente tengan otras actividades.
No se reconstruyen traducciones ni se rellenan sus orígenes para hacerlos coincidir.
La primera familia se ancla al SHA publicado; al adoptar después otro idioma se
reutiliza esa misma familia, sin cambiar la referencia histórica.

Una familia realmente nueva puede entregarse directamente en v2, con su marcado
de texto, sin publicar antes una lección artificial sin mapa. El control contra
`--base-ref` debe demostrar que ningún idioma de esa familia existía y que su ID
no pertenecía a otra lección publicada. Cada idioma incluido lleva un mapa v2
completo: origen e identidades corresponden exactamente a las páginas y bloques
entregados, sin movimientos, adiciones, retiros ni revisiones anteriores. El SHA
inicial autentica el documento literal sin `stateLayout` ni el overlay validado
`textSemantics`; no se quitan programas, respuestas, relaciones ni otros datos.
Las marcas se validan aparte contra sus fuentes exactas. Una vez publicada esa
primera entrega, su manifiesto v2 pasa a ser la referencia inmutable habitual.
Esta regla no permite regenerar familias anteriores ni añadir un idioma a una
familia existente sin acreditar su procedencia.

El objeto `stateLayout` v2 contiene estos campos obligatorios y admite los archivos
opcionales `retired`, `retirementHistory`, `orderRefinements`,
`choiceRevisions`, `compilerRevisions` y `mathTextRevisions` descritos más abajo:

| Campo | Contrato |
| --- | --- |
| `version` | Entero `2`. |
| `locale` | Idioma real del asset: `es`, `en` o `fr`. El respaldo español sigue siendo español aunque la interfaz use otro idioma. |
| `origin` | Origen inmutable del idioma seleccionado, con el formato v1. |
| `current` | Páginas originales y bloques visibles; incluye explícitamente los bloques nuevos. |
| `family` | Por idioma publicado: `sha256` del documento histórico sin `stateLayout` y su propio `origin`. Se calculan desde Git, sin exportar copias históricas. |
| `additions` | Altas con `id`, `sha256`, `storage: {page, block}` y `progressPage`. |
| `editorial` | Pruebas encadenadas `{id, beforeSha256, afterSha256}` de los bloques completos cuya prosa cambia. |
| `retired` | Opcional. Archivo acumulativo de bloques retirados del recorrido, con `{id, page, next, block}`. No sustituye ni modifica `origin`, `family` o `additions`. |
| `retirementHistory` | Opcional para archivos anteriores. Presentaciones anteriores completas, una por lote nuevo de retiro, para comprobar las identidades y dependencias de lectura publicadas. |
| `choiceRevisions` | Opcional. Archivo acumulativo de ocho revisiones cerradas españolas con `{id, block}` y de revisiones editoriales compatibles con `{id, block, optionIndex, replacement, semanticBefore}`; la variante con nuevos rangos añade `semanticAfter` y `semanticRootBefore`. En ambos casos `block` conserva el bloque completo anterior; U11L14 token mantiene su revisión cerrada atómica de opción y explicación. No permite alterar arbitrariamente los contratos de respuesta. |
| `compilerRevisions` | Opcional. Archivo acumulativo de las diez ampliaciones españolas de comprobación autorizadas, con `{id, block}` y el editor publicado anterior íntegro. Las nueve baterías programadas U11L8/L10/L11/L12/L13/L14/L15/L16, incluidos ambos editores U11L15, incluyen obligatoriamente `references: [{id, block}]` con su referencia completa anterior. Sólo el segundo editor U11L15 admite además el inicial ampliado exacto. No permite cambiar otros programas o esperados. |
| `compilerCaseOrderRevisions` | Opcional. Permutaciones autenticadas de casos completos, con archivo anterior, biyección y procedencia editorial. |
| `compilerCaseRevisions` | Opcional. Sustituciones autenticadas de los casos, con bloque anterior completo y semántica anterior/posterior explícita. `client` puede cambiar además un archivo compilado existente y su alias. La modalidad excluyente `recipe` cambia sólo un archivo CMake existente y conserva los casos. Ambas abren un objetivo nuevo. |
| `mathTextRevisions` | Opcional. Archivo inmutable por propietario y campo para precisar texto de un `math_puzzle` en los casos editoriales descritos abajo: `{id, field, rawJson, semanticBefore}`. Conserva el bloque completo y su descriptor anterior; no altera el contrato de respuesta. |
| `outputLabelRevisions` | Opcional. Revisiones autenticadas de un literal de rótulo y del prefijo correspondiente en las respuestas publicadas de una predicción C++. Conservan el bloque anterior y su procedencia editorial; no admiten cambios de cálculo, valores u orden. |

### Revisión editorial general de una opción existente

Para precisar una opción sin cambiar cuál es correcta, Work puede usar
`revise_choice_editorial(document, identity, option_index, replacement)`.
La función comprueba el origen, conserva íntegra la actividad anterior y
agrega a `stateLayout.choiceRevisions` la siguiente declaración:

```json
{
  "id": "block_0007_0002",
  "block": { "type": "multiple_choice", "question": "...", "options": ["..."], "correctIndex": 0 },
  "optionIndex": 0,
  "replacement": "Redacción revisada de la opción original.",
  "semanticBefore": {
    "block": "block_0007_0002",
    "path": "/options/0",
    "sourceSha256": "3b045ec5f155cd6fbfb0fb089cbe0165ec05ad5cea96b07a6336ee4ccf23c8f0",
    "spans": []
  }
}
```

El objeto `block` del ejemplo es abreviado **sólo para documentar la
estructura**. En un archivo real debe contener el bloque anterior completo,
incluidas todas las opciones, la pregunta, la explicación y las guías. No
se permite sustituir ese archivo por un resumen.

La opción revisada debe ser distinta de la original y contener texto
significativo. Se rechazan tanto `""` como cadenas formadas únicamente por
espacios Unicode, incluidos el espacio sin separación (U+00A0), NEL
(U+0085) y el espacio eme (U+2003). El generador y ambos cargadores Windows
aplican el mismo requisito, sin alterar las opciones históricas.

La propiedad `semanticBefore` archiva el descriptor completo del
campo `textSemantics` que existía antes de la corrección, con el SHA-256
real del texto y todos sus segmentos de resaltado. Cuando el campo no
existía, su valor es `null`. Si Work omite el parámetro opcional `spans`,
la revisión conserva exactamente los segmentos anteriores y sólo actualiza
su `sourceSha256`. Una nueva redacción que invalide esos rangos se rechaza.

Para cambiar conscientemente las marcas de la opción, Work utiliza
`revise_choice_editorial(document, identity, option_index, replacement,
spans=[...])`, declarando los rangos UTF-16 del **nuevo texto**.
`spans=[]` es una declaración explícita de ausencia de marcas; si
las anteriores no estaban vacías, no se permite borrarlas todas.
Esta vía añade `semanticAfter`, el nuevo descriptor completo, y
`semanticRootBefore`, que registra si el contenedor de marcas ya existía.
La versión anterior conserva su descriptor real y sus marcas; la
proyección histórica no le atribuye la lectura de la opción modificada.

El CLI `revise-choice-editorial` acepta `--semantic-spans` con un archivo
JSON de rangos además de los argumentos de identidad, opción, reemplazo
y destino. Work obtiene las selecciones mediante `text_semantics.select`
sobre la redacción nueva, sin inferirlas ni reutilizar posiciones inválidas.
También se puede añadir el primer descriptor a una opción sin marcas.
Las revisiones históricas de cinco campos siguen admitidas sin migración.
Ni una huella nueva ni el descriptor adicional autorizan cambiar otras
opciones, guías, preguntas, explicaciones o la respuesta correcta.
Las pruebas de autoría y los comportamientos nativos necesitan ejecución
en Windows antes de acreditar el cierre técnico.

En una revisión general válida, el lector Windows reconstruye también
los segmentos del texto anterior, asociándolos a su fuente histórica,
en vez de conservar el texto nuevo o descartar sus resaltados. El archivo
anterior se usa sólo para comprobar pausas y procedencia de lectura;
el texto activo exige su propia narración cuando cambian sus palabras.
Al comparar la edición nueva con la anterior, `align_for_previous_validation`
restaura además la huella y los rangos del descriptor de la opción antigua;
conserva los marcadores de otros campos actuales y no reutiliza la huella
nueva sobre un texto anterior. Se comprueba la consistencia de esa
proyección mediante el validador de `textSemantics`.
Las ocho revisiones cerradas anteriores conservan sus reglas de lectura.
La prueba `native.general_choice_editorial_reader` utiliza dos
perfiles QA ocultos y dos variantes temporales de U9L13. La primera
cambia de `precondición` (marcado previo) a `condición para aceptar
la transición` (marcado actual), y exige recuperar el descriptor
`semanticBefore` sin trasladar los nuevos desplazamientos UTF-16.
La segunda incorpora marcas a una opción que originalmente no tenía
descriptor; el lector debe conservar la **ausencia** histórica de
marcado y mostrar únicamente las marcas nuevas en la vista actual.
En ambos casos reabre el lector, comprueba sus regiones de lectura,
conserva la respuesta aprobada y no modifica el currículo de Work.
No sustituye una prueba audible de voz ni acredita escucha humana.

El mecanismo admite exactamente un cambio de texto de opción por
actividad en la versión inicial. El índice correcto y su posición,
el resto de las opciones, las preguntas y las guías se conservan
literalmente. La cadena editorial comprueba el hash completo anterior
y el posterior; el mapa de estado mantiene las mismas direcciones
históricas. A diferencia de las ocho revisiones cerradas, una precisión
editorial general demostrablemente compatible conserva la **misma clave
de respuesta y de intentos**. Una selección correcta, sus intentos y
sus metadatos opacos siguen siendo válidos después de abrir o importar
la lección revisada, sin exigir otra comprobación por el simple cambio
de palabras. La evaluación usa el mismo índice correcto y la explicación
vigente; el lector conserva la fuente anterior solamente para comprobar
la procedencia de las pausas, y no atribuye escucha de la frase nueva.
Si cambia la solución, el significado evaluado o las guías, no
corresponde a este mecanismo y requiere un contrato distinto. La decisión de que la nueva redacción conserva el significado
y la autoría del marcado semántico pertenecen a Work.

Las ocho revisiones cerradas preexistentes conservan sus contratos,
sin convertirse en excepciones de la nueva modalidad. La prueba
`native.general_choice_editorial_authoring` valida el primer ejemplo
real sin modificar los JSON curriculares; `native.general_choice_editorial`
comprueba el cargador y el estado nativo Windows sobre archivos
de prueba generados en el directorio de construcción.

Para realizar únicamente estas tres comprobaciones en el checkout
físico y autorizado `LearnGameAndEngineDev-Codex` de Windows, usar:

```powershell
& '.\scripts\windows\Test-GeneralChoiceEditorial.ps1' -Preset windows-x64-debug
```

El script exige la rama local `Codex`, crea sólo los ejecutables
nativos correspondientes y sus fixtures de autoría, verifica los tres
nombres exactos de CTest y los ejecuta en serie. Conserva los registros
bajo `out/build/<preset>/logs/general-choice-editorial-qa.*.log`.
Si se ha movido el checkout y la caché CMake contiene una ruta vieja,
añadir `-Fresh` únicamente en esa ocasión. No ejecuta CI ni modifica
perfiles personales. **Publicar los casos y el ejecutor no acredita
que hayan sido compilados o ejecutados en Windows**.

Los orígenes y hashes familiares no se regeneran. Los archivos hermanos sin mapa
deben conservar exactamente su documento publicado; la puerta verifica esa
condición. Las fijaciones de identidad y la cobertura de lectura son independientes
por idioma real. Un mapa retirado de su idioma o un origen incompatible se rechaza
sin reinterpretar datos. Los mapas v1 siguen funcionando y pueden adoptar v2 sólo
si se demuestra su origen anterior; sus metadatos se conservan.

Cada alta tiene identidad y dirección reservadas, fuera de las páginas históricas
de todos los idiomas de la familia. Las altas son acumulativas: no se pueden
borrar, reasignar ni reciclar sus direcciones. Su retiro del recorrido requiere
el archivo explícito descrito más abajo. `progressPage` asigna el bloque
a un grupo de progreso original. El peso de las páginas originales se conserva;
una actividad nueva comienza pendiente y puede añadir un requisito a su grupo.
Esta ampliación no añade, divide ni fusiona páginas.

Las respuestas, intentos y borradores de las altas usan además un espacio de
claves derivado de la familia, idioma e identidad de alta. Ni siquiera un dato
posicional antiguo en su dirección reservada se hereda. Los editores históricos
mantienen exactamente sus claves, incluido el propietario del historial de proyecto.

V2 permite revisión editorial y permutación en una misma entrega. El generador
relaciona cada bloque con su identidad anterior y registra hashes completos antes
y después. La puerta exige una cadena continua, conserva las pruebas anteriores
y contrasta el resultado con el archivo publicado. La firma de estado del bloque
debe permanecer igual. El validador curricular sigue autorizando las revisiones:
no se flexibilizan respuestas ni código.

### Revisión general de preguntas y explicaciones de actividades ordinarias

Work puede revisar `/question` y/o `/explanation` de `multiple_choice`,
`output_prediction`, `fill_code`, `order_code`, `drag_fill_code` e
`inline_fill_code` sin registrar cada frase en una lista de autorizaciones.
Puede modificar uno de esos campos o ambos en la misma revisión. Si
`/question` o `/explanation` ya existían en el bloque publicado, su
texto debe ser no vacío antes y después del cambio. **Excepción
general y acotada:** si una actividad de esos tipos no tiene la propiedad
opcional `/explanation`, Work puede añadirla con una revisión editorial
autenticada y un descriptor `textSemantics` explícito. No se permite
introducir una pregunta ausente, sustituir una propiedad anterior inválida
ni vaciar o retirar una explicación ya publicada.

Opciones, índice correcto, programas, fragmentos, respuestas, reglas de
comparación, tipo, identidad y cualquier campo no revisado conservan
igualdad completa. Una revisión ordinaria también puede cambiar pistas
`reviewFeedback` ya existentes, pero **sólo junto con una pregunta o
explicación auténticamente revisada**, nunca como modificación aislada.
Cada guía conserva su tipo; las opciones y su orden no se alteran.
Sólo puede añadirse la propiedad opcional
`/explanation` anteriormente ausente; no se autorizan otros campos
nuevos o retirados ni cambios de evaluación. El historial de origen
y las direcciones de respuesta permanecen intactos.

La autorización necesita las dos lecciones completas. El validador curricular
lee la anterior desde el commit publicado indicado en `--base-ref`, verifica
la familia y la transición, y conserva el documento entregado antes de proyectar
sus bloques a posiciones históricas. Comprueba la dirección inmutable, los dos
bloques reales y la cadena editorial completa de ese propietario; no basta con
que coincidan sus firmas de estado, que excluyen varios campos públicos.
Las preguntas y explicaciones de selección múltiple también pasan esta
comprobación cuando cambian. Las autorizaciones históricas concretas conservan
su alcance anterior.

Para preparar la revisión, Work utiliza `revise_ordinary_editorial` con la
lección publicada, la identidad y los campos que decide corregir:

```python
revised = stable_state_layout.revise_ordinary_editorial(
    published, identity, {
        "question": {"text": revised_question, "spans": question_spans},
        "explanation": {"text": revised_explanation, "spans": explanation_spans},
    })
```

Se omite la entrada del campo que no cambia. Cada entrada declara exactamente
`text` y `spans`; el helper calcula la huella del texto y añade la prueba
editorial completa. `spans: []` declara explícitamente prosa; la ausencia de
descriptor no cumple esta vía general. Work indica los rangos UTF-16 mediante
los helpers de autoría existentes. Si un campo ya tenía segmentos, el helper
rechaza borrarlos todos silenciosamente. Los descriptores de opciones, guías y
otros campos **no revisados** permanecen exactos, al igual que los idiomas ajenos.
La preparación existente mediante `prepare_v2` continúa admitida cuando Work
entrega los textos, sus descriptores y la publicación anterior correspondientes.

#### Pistas `reviewFeedback` junto con una pregunta o explicación

Para actividades ordinarias con guía de texto simple, Work añade al
mismo objeto de revisión la entrada:

```python
"reviewFeedback": {"text": "Revisa el dato que aparece primero.", "spans": []}
```

En `multiple_choice`, `reviewFeedback` es una lista vinculada a
`options`: Work declara **sólo los índices que cambian**, por ejemplo:

```python
"reviewFeedback": {
    "0": {"text": "Comprueba la primera alternativa.", "spans": []},
    "2": {"text": "Distingue la tercera alternativa.", "spans": []},
}
```

Esos fragmentos acompañan una entrada `question` o `explanation`
revisada en la misma operación. Se conservan el índice correcto, la
cantidad y el orden de opciones, el texto de los demás incisos, las
respuestas anteriores y el identificador estable. El helper archiva
`reviewPaths` en la arista editorial con el orden numérico de las pistas
afectadas, y crea un descriptor `textSemantics` por cada texto
modificado. Una guía sin la correspondiente modificación de prosa, una
ruta repetida o inexistente, un marcador ausente y cambios de
respuesta se rechazan. Para una guía escalar, la ruta es
`/reviewFeedback`; para una alternativa, `/reviewFeedback/0`, etc.

Esta operación es diferente de una **revisión de formato físico de
código con guía de revisión** ya publicada: esa transición sigue
requiriendo un archivo `sourceFormatRevisions` que conserve todos
los tokens y el contrato anterior. No necesita una pregunta
modificada ni autoriza usar la vía de formato para alterar el
contenido de una respuesta. La revisión semántica y la conservación
se comprueban en
`test_review_feedback_prose_revision.py` y en la prueba nativa
`native.course_edition` con un fixture de guía propia. Las pruebas
en Linux verifican el contrato Python, pero no acreditan la carga
nativa en Windows.

El comando `revise-ordinary-editorial` recibe el archivo de campos mediante
`--editorial-fields`, además de la identidad, fuente publicada y destino nuevo
habituales. Para incorporar una explicación opcional anteriormente ausente,
Work proporciona el objeto de campos
`{"explanation": {"text": "Explicación desarrollada.", "spans": []}}`.
`spans: []` declara de forma explícita una lectura de prosa sin marcado
técnico; no es equivalente a omitir el descriptor semántico. Si hacen
falta marcas técnicas, Work incluye los rangos UTF-16 compatibles en
ese mismo objeto. La identidad estable se busca en el `stateLayout`
publicado y puede diferir de la posición física tras reorganizar las
páginas; la adición no modifica respuestas ni atribuye una lectura
anterior al texto nuevo.

La nueva explicación opcional puede incorporarse **en la misma transición**
que un espaciado físico del código que conserve todos sus tokens. Work prepara
el código y el texto nuevos con su descriptor explícito de `/explanation`,
incluidos `spans: []` cuando es prosa sin resaltados, y entrega la edición
con `prepare_v2`. El generador archiva el bloque previo completo en
`sourceFormatRevisions` y añade una arista editorial auténtica. El cargador
Windows exige la nueva marca, no transfiere a esa explicación las pausas
anteriores y conserva la clave histórica del ejercicio. La regla sólo admite
una explicación ausente en un ejercicio ordinario: no permite inventar
`/question`, crear guías nuevas en `compileCheck` o `outputCheck`, añadir
`reviewFeedback` sin autorización, alterar respuestas ni sustituir tokens.
La regresión `native.ordinary_explanation_authoring` contempla las
cinco clases con fuente física, sus respuestas, el origen y los rechazos de
revisiones encubiertas; la selección múltiple sin fuente sigue el contrato
ordinario anterior. La nueva `native.optional_prose_format` genera una
lección sintética con una predicción de salida y un `drag_fill_code` como
el de U1L4. Contrasta el formato físico del código, las dos explicaciones
añadidas con su marcado explícito y la conservación independiente de ambas
respuestas y sus identidades. La regresión usa los `slots` JSON que realmente
guarda `CppFillView`, no `Response.order` (reservado a `order_code`).
También protege la evaluación de las tres fichas, los distractores, los
intentos incorrectos revisados, sus metadatos y los logros previos sin
conceder aciertos nuevos. En ambos cargadores Windows rechaza doce variantes:
ocho con marcas ausentes o adulteradas, respuestas cambiadas o tokens
sustituidos y cuatro con prosa compuesta únicamente por espacios Unicode.
Los casos Unicode incluyen NEL (U+0085), con huellas coherentes para comprobar
el rechazo de una explicación opcional combinada con formato, una pregunta
reformulada y una explicación nueva en `drag_fill_code`, tanto marcada como
sin marca y sin archivo de formato. En esta última situación, el cargador
exige el descriptor de `/explanation` cuando una arista editorial autenticada
demuestra que se añadió únicamente ese campo. La regla común de autoría se
aplica a preguntas y explicaciones con descriptor explícito, sin
reescribir las versiones históricas ni las respuestas.
Se incluye en ReaderBuild y en la construcción completa de
pruebas mediante CTest, sin cambiar recursos curriculares de Work. Estas
regresiones están **preparadas, no ejecutadas en el PC Windows autorizado**;
su ejecución allí sigue siendo necesaria para acreditar el resultado.

Cuando una actividad está en una página distinta de la original, el
validador resuelve su propietario mediante el `origin` y el `current`
autenticados. En las comprobaciones históricas, `(pn, bn)` indica la
posición de **origen**, no las coordenadas físicas actuales: señalar por
error la posición nueva no autoriza la edición. Los marcadores de otras
actividades, incluidos los de preguntas ya publicadas, permanecen
idénticos. Se puede revisar la pregunta de la misma actividad
y añadir su explicación opcional en **una única revisión atómica**, con
los descriptores separados de ambos campos y una sola arista editorial.

Si el bloque completo recupera una versión anterior de su propia
cadena, los campos incluyen `returnTo` con el ordinal auténtico de esa revisión.
No se recorta el historial ni se simula una redacción inédita para eludir el
retorno explícito.

`preserves_previous_exercise` acepta `previous_document` y `current_document`
como argumentos nombrados para este caso. Ambos proceden del mismo flujo de
validación contra Git; una pareja de bloques aislados conserva las reglas
anteriores y no obtiene por sí sola este permiso. La función interna
`preserves_ordinary_explanation_revision` conserva su nombre histórico, pero
comprueba tanto preguntas como explicaciones. Sólo puede añadirse la
propiedad opcional `/explanation` antes ausente; ninguna propiedad de
respuesta, firma, dirección de almacenamiento o regla del runtime cambia.
Las guardas especiales siguen activas, incluida la pareja protegida de opción
y explicación de tokens, los retornos editoriales explícitos y los archivos
de procedencia de las revisiones exclusivamente bibliográficas.

La verificación focalizada de autoría y nueva edición se ejecuta **sólo
en el checkout Windows autorizado de Codex** mediante un script que prepara
los dos ejecutables y las fuentes sintéticas necesarias, sin compilar toda la app
ni ejecutar la batería completa:

~~~powershell
& '.\scripts\windows\Test-Curriculum-Edition.ps1' -Preset windows-x64-debug
~~~

Si CMake conserva la ruta de un checkout trasladado, añadir `-Fresh` para
renovar la configuración generada del preset. No modifica fuentes ni datos
del estudiante y no hace falta repetirlo en las ejecuciones siguientes.

La comprobación exige encontrar y ejecutar exactamente estas cuatro pruebas
CTest, de manera secuencial:

`native.ordinary_explanation_authoring` comprueba los seis tipos de
actividad ordinaria, la incorporación de una explicación opcional, el
desplazamiento de página con identidad de origen intacta, dos revisiones
consecutivas, la combinación atómica con una pregunta revisada y los
rechazos de historiales o marcadores alterados. Incluye una regresión
del **validador curricular completo**, con las tres fuentes de idioma
ancladas al commit publicado de U1L4: acepta la nueva explicación de
`piezas_estructura` bajo su propietario estable `block_0004_0001`,
aunque esté en otra página, y rechaza modificar su `correctOrder`
incluso si se recalcula la huella editorial. La propuesta de prueba
incluye rangos semánticos explícitos para `main`, `<<`, `std::cout`
y el resultado mostrado; el validador debe rechazar además una huella
semántica alterada aunque el contrato de respuesta siga intacto.
La prueba usa archivos temporales y no incorpora la propuesta al
currículo de Work.

`native.course_edition_authoring` comprueba la publicación autenticada
de una edición de curso con nuevas identidades y recursos históricos
conservados.

`native.course_edition` comprueba la carga nativa Windows de esa edición
con las fuentes sintéticas generadas para QA.

`native.optional_prose_format` comprueba la misma explicación opcional
junto con el formato físico de C++, sus marcas de autoría, los rechazos
Unicode y los recibos históricos conservados en ambos cargadores Win32.

El script verifica la rama `Codex` antes de construir, confirma la
presencia exacta de las cuatro pruebas, oculta su consola, conserva la
salida y errores en `out/build/<preset>/logs/curriculum-edition-qa.*.log`
y restaura las variables de entorno temporales. No toca `main`, los
perfiles personales ni el currículo de Work. Registrar los resultados
reales de esta ejecución antes de acreditar una capacidad; **publicar
el script no equivale a haber ejecutado las pruebas en Windows**.

La comprobación acredita conservación contractual y procedencia editorial,
no la corrección pedagógica de una redacción ni una escucha anterior. Los
pasajes revisados utilizan la recuperación de lectura existente; no se concede
crédito de escucha, no se reproduce audio automáticamente ni se conservan
milisegundos de un pasaje incompatible.

### Opción y enunciados de actividades distintas en una misma entrega

Una revisión de opción puede combinarse con preguntas o explicaciones corregidas
de otras actividades de la misma lección. Work prepara cada cambio mediante
`revise_choice_editorial` y `revise_ordinary_editorial`, conserva sus pruebas
editoriales y valida el resultado acumulado contra la publicación anterior.
La revisión completa admite ambos órdenes de preparación; no exige publicar
cada paso por separado.

El archivo de la opción mantiene su bloque anterior exacto y su
`semanticBefore`. La variante de rangos explícitos autentica además `semanticAfter` y `semanticRootBefore`, sin modificar otros campos. Para cada otro propietario
revisado, únicamente pueden cambiar `/question` y/o `/explanation`, con texto
existente y no vacío en ambas versiones y su descriptor actual explícito.
Código, opciones, respuesta, guías y demás campos de ese propietario deben
permanecer exactos. Un campo que ya estaba marcado conserva segmentos; la
corrección no puede borrar todos sus resaltados.

Los descriptores de los campos que no cambian, su orden relativo y las
propiedades de la raíz siguen protegidos. Corregir una pregunta no permite
recolorear una opción ni usar las marcas de otra actividad. El propietario de
la opción revisada conserva el alcance exclusivo de su revisión: esta composición
no autoriza modificar también su pregunta, explicación o respuesta.

La puerta de publicación comprueba también las preguntas de selección múltiple
cuando su explicación permanece igual. Una cadena editorial válida no sustituye
el descriptor de la pregunta nueva ni permite alterar marcas de campos ajenos.
Las regresiones de autoría y de publicación se encuentran en
`test_general_choice_editorial.py` y `test_ordinary_explanation_revision.py`;
su ejecución y las comprobaciones funcionales corresponden al PC Windows
autorizado.

### Revisión autenticada de un rótulo de salida en una predicción

Una predicción C++ puede precisar el rótulo de un renglón
sin sustituir el cálculo ni perder las respuestas ya acreditadas. La operación
`revise_output_label(document, identity, literal_index, replacement, answer_line)`
de `stable_state_layout.py` vincula en una sola revisión el literal del programa
y el prefijo de ese renglón en cada respuesta aceptada. Devuelve la lección
revisada; no publica archivos ni modifica el currículo por sí sola. Requiere
una lección española con `stateLayout` v2 y `language: "cpp"` en el puzle.

El CLI `revise-output-label` recibe la lección de entrada y las opciones
`--identity`, `--literal-index`, `--replacement`, `--answer-line` y `--output`.
El destino es un archivo nuevo. Work valida después la propuesta acumulada
contra su publicación anterior antes de incorporarla.

La identidad es la del propietario en `stateLayout`, aunque el puzle se haya
desplazado. `literal_index` cuenta desde cero **todos** los tokens producidos
por el analizador C++ compartido, incluidos comentarios y directivas; no es un
índice de caracteres ni un ordinal entre las cadenas. `answer_line` cuenta los
renglones desde cero. `replacement` contiene el texto del rótulo sin comillas.

La operación admite un literal ordinario que sea el primer dato de una
sentencia `std::cout << "Rótulo: " << valor`. Los rótulos anterior y nuevo
terminan en `: ` y su cuerpo es texto significativo sin cifras ASCII, signos
de dos puntos, controles ASCII, barras invertidas ni comillas. Se exige una ubicación
inequívoca en el código y en la respuesta. No se admiten cadenas raw, prefijos
de codificación, sufijos de usuario, concatenación de literales, macros ni
continuaciones físicas de línea. Las inclusiones literales se conservan.
Estas restricciones delimitan la revisión verificable; no sustituyen una
compilación ni pretenden analizar cualquier programa C++.

La revisión conserva exactamente todos los demás bytes del programa y de las
respuestas: valores, operaciones, nombres, condiciones, orden de salida,
espacios y terminadores. También conserva los restantes campos del puzle.
Cambiar el valor calculado, introducir otro renglón o reemplazar un fragmento
de cadena usado fuera de esa instrucción se rechaza, aunque se recalculen las
huellas del archivo. La prosa se corrige con la operación editorial ordinaria,
con sus descriptores explícitos; la revisión de rótulo no la reescribe.

El archivo acumulativo `stateLayout.outputLabelRevisions` admite hasta 64
entradas con exactamente estos campos. Los índices de literal y renglón están
entre 0 y 1 000 000; el editorial, entre 0 y 100 000, dentro de su lista:

| Campo | Contrato |
| --- | --- |
| `id` | Propietario estable de la predicción. |
| `block` | Bloque anterior completo, incluidas pregunta, código, respuestas y retroalimentación. |
| `literalIndex` | Índice entero del token de cadena anterior. |
| `replacement` | Texto nuevo del rótulo, sin comillas C++. |
| `answerLine` | Índice entero del renglón correspondiente en las respuestas. |
| `beforeSha256`, `afterSha256` | Huellas del bloque completo anterior y del bloque resultante. |
| `editorialIndex` | Índice de la transición correspondiente en `stateLayout.editorial`. |
| `historySha256` | Huella de `{lessonId, locale, editorial}` con el prefijo editorial anterior a esa transición. |

El generador y los cargadores autentican el propietario original, el bloque
anterior, la operación declarada, las huellas y su transición editorial. El
archivo es acumulativo: una publicación posterior conserva sus entradas y
puede añadir otra revisión. La comprobación contra Git exige que el primer
antecedente nuevo sea la versión realmente publicada, no una reconstrucción
inventada. La proyección histórica restaura únicamente `code` y `answers`
para comparar el contrato previo; no transfiere automáticamente lectura ni
cambia las direcciones del progreso.

Después de una revisión de rótulo, `revise_ordinary_editorial` añade el archivo
`outputLabelProse` a cada transición editorial de ese propietario. Conserva
los bloques anterior y posterior completos, los descriptores de texto de ambas
versiones, `semanticRootBefore` y la huella del prefijo editorial. Así pueden
intercalarse aclaraciones de prosa y revisiones de rótulos sin ocultar una
alteración intermedia del programa o de las respuestas. Los antecedentes
anteriores a la primera revisión de rótulo mantienen su contrato publicado.

#### Respuestas e importación en Windows

Los intentos nuevos se evalúan exclusivamente contra las respuestas vigentes.
Una respuesta con el rótulo antiguo no se convierte en una alternativa nueva.
La operación conserva `outputComparison` y su valor por omisión: precisar un
rótulo no modifica la tolerancia de espacios exteriores que ya tenía el puzle.
Al cargar o importar una respuesta que ya estaba acreditada, el motor puede
validarla contra las respuestas anteriores autenticadas de ese mismo
propietario. Se conservan su texto original, los intentos, las vidas y la
dirección estable de almacenamiento. El perfil registra la procedencia de las
revisiones y rechaza eliminar o reordenar antecedentes que ya había adoptado;
ese metadato no modifica el texto ni el resultado guardado del alumno.

Los borradores y los intentos incorrectos conservan sus bytes y su condición;
la existencia de una revisión no los transforma en aciertos. Tampoco se
acepta un acierto importado con valores u orden falsos. Reabrir, recargar o
restaurar un perfil no reescribe el texto del alumno para adaptarlo al rótulo.

La regresión utiliza la publicación real de U3L7 y genera las dos variantes
en datos QA aislados. Compila y ejecuta ambos programas con MSVC, comprueba
la conservación del cálculo y ejercita los controles Windows, la recarga,
la reapertura y la importación. Los resultados solo acreditan esas acciones
cuando la tanda Windows correspondiente ha terminado correctamente. Work
integra después la revisión y sus ajustes de prosa en el currículo vigente.

### Revisión exclusivamente bibliográfica de una explicación

`scripts/curriculum/bibliography_revision.py` reconoce una revisión conservadora
en `/explanation` de `multiple_choice`, `output_prediction`, `fill_code`,
`order_code`, `drag_fill_code` o `inline_fill_code`. Sólo permite retirar por
completo los localizadores opcionales de uno o varios componentes autor-año de
una cita parentética. Por ejemplo, una referencia con páginas o secciones puede
quedar en autor-año; no se cambia ese autor, año, orden ni el resto de la cita.
Las continuaciones `; sección…` siguen perteneciendo al mismo autor hasta que
aparece otro componente autor-año. Los separadores entre autores, los otros
componentes y todo el texto exterior deben permanecer exactos.

El reconocimiento exige paréntesis equilibrados y una gramática acotada de
autores, años y localizadores etiquetados con números o rangos. No autoriza
retocar sus valores, añadir localizadores ni retirarlos parcialmente. Las formas
ambiguas o no admitidas permanecen protegidas; no es un corrector automático de
APA. No se permiten estas retiradas dentro de cadenas, comillas, código
delimitado, comentarios o paréntesis anidados, ni inmediatamente después de una
cita textual entre comillas. La presencia de código o cadenas anteriores no
autoriza cambiarlos y tampoco convierte una paráfrasis posterior en una cita
textual.

La forma admitida conserva un autor con letras Unicode, marcas diacríticas y
puntuación de nombre, al menos una mayúscula, seguido de coma y año de cuatro
cifras con sufijo minúsculo opcional. Los localizadores admiten las etiquetas
de página (`p.`, `pp.`, `page/pages`), párrafo, sección, capítulo, tabla, figura,
apéndice, anexo y artículo, con sus abreviaturas reconocidas, variantes inglesas
incluidas en el parser y `§`/`§§`. Sus valores son números enteros o jerárquicos,
con sufijo de letra opcional, o numerales romanos, y rangos con guion o raya.
Cada elemento debe conservar su etiqueta; no se interpreta una sucesión de años
o números sin etiqueta como una lista de localizadores. Los espacios, comas,
conjunciones y separadores se conservan exactamente, salvo los que pertenecen a
la secuencia completa retirada.

El paréntesis debe estar separado de la prosa anterior; el contexto de una
llamada o expresión ambigua permanece protegido, también con un espacio antes
del paréntesis. La comprobación excluye prefijos que sólo nombran una función,
operadores o asignaciones sin prosa, declaraciones/control con palabras del
léxico C++23 y sus operadores alternativos. No pretende distinguir un tipo
definido por el usuario de dos palabras de prosa ni interpretar cualquier
pseudocódigo sin marcas. El código explícitamente delimitado permanece protegido;
los campos de programa, respuestas y evaluación se comparan íntegramente.
Esto es una restricción de conservación bibliográfica, no una clasificación
automática de color o narración. Las grafías no admitidas, años sin fecha,
localizadores sin etiqueta y contextos ambiguos necesitan otra revisión
editorial verificable; el mecanismo no los normaliza para hacerlos pasar.

`only_parenthetical_locator_removal(antes, después)` comprueba los textos;
`is_bibliography_only_revision(bloque_antes, bloque_después)` exige además que
todos los otros campos sean exactos, incluidas preguntas, opciones, respuestas,
código y guías. No depende de autores concretos, ubicaciones ni listas de
huellas. Work redacta el texto y actualiza su marcado; el mecanismo no abrevia
contenido. Las guardas generales y las pruebas editoriales siguen vigentes.

Cuando `prepare_v2` reconoce esa revisión redactada por Work, su arista
editorial conserva `beforeSha256` y `afterSha256` y añade `bibliography` con
cinco claves obligatorias: `historySha256`, `previousBlock`, `currentBlock`,
`previousTextSemantics` y `currentTextSemantics`. Los bloques son las dos fuentes
completas reales. El sello enlaza el propietario, idioma y prefijo editorial
anterior; sus hashes y contratos se verifican contra ambos documentos. Cada
campo semántico es `null` si no existía descriptor, o el descriptor completo
`{block, path, sourceSha256, spans}` del mismo propietario para `/explanation`.
`null` y un descriptor presente con `spans: []` conservan significados distintos.
Esto archiva procedencia de lectura; no crea otra actividad ni modifica el
origen, la familia o las direcciones de respuesta.
Una transición bibliográfica nueva exige ese archivo completo; retirar el
archivo y conservar sólo los hashes no autoriza la revisión. Las aristas
históricas ordinarias sin archivo mantienen su formato anterior.

La autorización editorial no acredita por sí sola la recuperación de una pausa.
El lector necesita contrastar ese archivo con el guion y el marcador auténticos,
sin aplicar semejanza textual, inventar escucha ni reproducir automáticamente.
La conservación de posiciones y audios sólo puede afirmarse tras la comprobación
nativa correspondiente; una explicación distinta no hereda por esta regla un
certificado de escucha anterior.

### Retorno editorial explícito en Windows

Una revisión puede recuperar exactamente la presentación de una revisión anterior
del mismo bloque. No se restauran los metadatos antiguos ni se quitan pruebas de
la lista `editorial`: se añade una arista nueva. Las aristas ordinarias siguen
rechazando firmas repetidas y toda arista sigue exigiendo un cambio real.

El retorno añade a su arista el campo opcional
`returnTo: {revision: N, historySha256: "…", previousBlock: BLOQUE_PREVIO_COMPLETO}`.
`revision` es un entero que señala
un nodo anterior de la cadena de **esa misma identidad**: cero corresponde al
`beforeSha256` de su primera arista y los nodos siguientes a sus sucesivos
`afterSha256`. La firma de destino debe coincidir con ese nodo y la firma de
partida con el extremo actual. El campo no sirve para aprobar un destino nuevo,
un cambio de identidad o un cambio de respuesta, programa u otro dato protegido.

`previousBlock` conserva el bloque completo inmediatamente anterior a esa
arista. Su huella debe ser exactamente `beforeSha256` y su contrato protegido
debe coincidir con el bloque actual de la misma identidad. La herramienta lo
copia del documento anterior; no se reconstruye a partir de una firma. Esto
permite comprobar el guion de lectura anterior incluso cuando quitar formato
cambia la preparación lingüística o los límites de sus frases.

`historySha256` utiliza `fingerprint` sobre el objeto
`{lessonId: ID_DE_LECCION, locale: IDIOMA, editorial: PREFIJO_COMPLETO}`. El prefijo
incluye, en su orden publicado, **todas** las aristas globales anteriores al nuevo
retorno, también las de otros bloques. Así la prueba queda vinculada al
propietario, idioma y procedencia completa. No se interpreta el ordinal como
una posición dentro de esa lista global.

El autor solicita los retornos mediante el argumento de `prepare_v2`
`editorial_returns={identidad: revision}` o la opción repetible de `prepare`
`--editorial-return identidad:revision`. La herramienta calcula la prueba y
conserva el origen, familia, direcciones y prefijo anterior. No marca retornos
automáticamente al encontrar un ciclo. Un salto de publicación A a A→B→A se
acepta sólo con la cadena añadida completa, conectada a los dos documentos y
con el retorno explícito válido.

Para una región textual visible, el lector puede contrastar ese guion archivado
con un marcador existente. Si sólo cambian delimitadores que el renderizador
oculta y el pasaje conserva sus límites visibles, traslada la posición al pasaje
actual dentro del mismo hueco del historial. No reproduce el archivo anterior
ni añade otro marcador. Los otros dos huecos permanecen intactos. Las grabaciones
existentes se conservan; sólo se reutilizan cuando son compatibles. Una fuente
o grabación distinta no hereda certificados de escucha del archivo anterior.

Windows adopta un registro adicional por lección e idioma al encontrar un
retorno: `lesson_<id>_state_editorial_returns_v1_<locale>`. Guarda un array JSON
con las firmas canónicas de todas las aristas publicadas. Las ampliaciones deben
conservarlo como prefijo exacto; recortarlo, reordenarlo, corromperlo o volver a
metadatos anteriores se rechaza sin modificar los datos. La adopción inicial
desde versiones anteriores añade esa protección sin reemplazar respuestas,
borradores, posiciones ni cobertura de lectura. El restablecimiento del progreso
conserva esta procedencia, como las otras fijaciones de estado.

Este contrato pertenece al cargador y herramientas Windows. La app Android
independiente conserva su contrato anterior. El retorno editorial tampoco
declara implementado el color neutro ni el subrayado tipográfico.

### Revisión general del enunciado matemático en Windows

Work puede aclarar el campo `/prompt` de un `math_puzzle` español
con mapa v2 mediante la API compatible existente:

```python
revised = stable_state_layout.revise_math_prompt_editorial(
    published, identity, revised_prompt, spans=authored_spans)
```

`published` es la lección completa anterior; `identity` es su propietario
estable en `stateLayout.current`. El nuevo texto debe ser distinto, existente
y no vacío. `spans` es la lista explícita de segmentos UTF-16, incluido `[]`
cuando Work declara prosa sin marcas. La herramienta genera el SHA-256 exacto
de `/prompt`, conserva los descriptores de los otros campos y no permite
eliminar silenciosamente todos los segmentos de un enunciado ya marcado.

La acción CLI equivalente es `revise-math-prompt-editorial`, con los argumentos
`SOURCE --identity ID --replacement TEXT --semantic-spans SPANS.json --output NEW`.
`SPANS.json` contiene la lista de segmentos, sin envolverla en otro objeto.
El origen se comprueba mediante `--previous PUBLISHED`, o mediante
`--locale es --base-ref SHA` para leer la familia publicada desde Git. `SHA`
debe identificar la publicación verificada. La salida se crea exclusivamente
en una ruta nueva; repetir el comando sobre un archivo existente falla sin
sobrescribirlo. Después de integrar la propuesta, se ejecuta el control de
transición de todo el árbol contra esa misma publicación.

Para un bloque con **una respuesta `math_multiple_choice_single`**, también
pueden aclararse las etiquetas visibles existentes
`/responses/0/options/N/label` y los mensajes existentes
`/feedback/correct` y `/feedback/incorrect`. No se modifican IDs, orden de
opciones, tipo de respuesta ni validador. Cada opción conserva su selección
por ID, por ejemplo `antes_de_return`.

En un bloque con **una respuesta `math_multi_input`** también se pueden
revisar ambas explicaciones, `/feedback/correct` y `/feedback/incorrect`,
incluyendo párrafos y marcado semántico. La tabla, sus celdas, encabezados,
identificadores, valores esperados y validadores permanecen íntegros. Se
conserva la semántica explícita de todos los posibles orígenes de la
retroalimentación, incluidas las etiquetas de respuesta y de campo.

```python
revised = stable_state_layout.revise_math_text_editorial(
    published, identity,
    {path: {"text": authored_text, "spans": authored_spans}
     for path, authored_text, authored_spans in field_edits})
```

La función devuelve una copia y deja intacta la publicación recibida.
`field_edits` procede de la autoría de Work y contiene exclusivamente campos
existentes; no se inventan textos ni marcas. Permite editar varios campos en
una publicación o en publicaciones separadas, incluso después de una revisión
de `/prompt` ya publicada. Cada campo necesita su propio descriptor actual,
y los marcados anteriores no pueden perder todos sus segmentos de forma
silenciosa. El comando CLI anterior sigue dedicado a `/prompt`.

La primera revisión de cada campo añade una entrada en
`stateLayout.mathTextRevisions`:

| Campo | Contenido y protección |
| --- | --- |
| `id` | Propietario estable del bloque matemático, sin crear ni renombrar una actividad. |
| `field` | `"/prompt"`, o uno de los campos de etiqueta o retroalimentación admitidos arriba. El par `id, field` es único. |
| `rawJson` | Cadena JSON con el bloque original **completo**, incluyendo su orden de claves y sus valores numéricos. La primera revisión la crea desde el propietario publicado; los demás campos reutilizan esos mismos bytes, sin editar ni reconstruir el archivo con el serializador de Windows. |
| `semanticBefore` | Descriptor anterior completo del campo declarado, o `null` si no existía. Un descriptor presente con `spans: []` se conserva como tal. |

Cada entrada permanece inmutable en revisiones posteriores. Todos los campos
de un mismo propietario comparten **exactamente los mismos bytes `rawJson`**
del primer archivo de evaluación; añadir etiquetas después de `/prompt` no
rearchiva una versión artificial ni modifica la entrada publicada.
La cadena
`editorial` añade una prueba de bloque completo por revisión; admite nuevas
redacciones sin registrar cada frase en el motor. Un retorno a una redacción
publicada anterior debe declararse mediante `return_to` en la función o
`--return-to` en la CLI. Usa la prueba `returnTo` habitual, conserva la cadena
completa y mantiene la fuente original de evaluación.

Los cargadores completo y de progreso comprueban el propietario, la firma
histórica, la cadena editorial y el descriptor actual. Para contrastar el
contrato protegido, restituyen únicamente los campos explícitamente archivados.
Permanecen exactos el tipo, `schemaVersion`, ID, representaciones, herramientas,
IDs y orden de respuestas/opciones, pares, validadores, esperados y todos los
campos no declarados. La transición comprueba
también el orden de claves y la representación numérica; el hash canónico de
`stateLayout` no reemplaza esas comprobaciones. No se recalculan `origin`,
`family`, direcciones ni claves de respuesta para aceptar una revisión.

El JSON visible y su `prompt` siguen conteniendo la redacción actual. El
cargador conserva aparte el `rawJson` autenticado de evaluación, que utilizan
el envío de respuestas, la recuperación de respuestas guardadas y el cálculo
de progreso del catálogo. Así el puente matemático conserva exactamente su
algoritmo y la `contentFingerprint` anterior. Al presentar un resultado,
`LessonView` sustituye únicamente los fragmentos de `feedbackSources`
cuyo puntero y texto coinciden con el campo archivado. Muestra su redacción
vigente y recalcula las posiciones UTF-16, conservando los diagnósticos
dinámicos y todo texto ajeno a esos intervalos. No cambia el veredicto, la
huella ni los datos guardados de evaluación; la reapertura usa la misma
presentación. El archivo no se acepta como una
propiedad arbitraria del bloque ni sirve para aprobar otros cambios
matemáticos. Esta integración pertenece a Windows y no cambia el contrato de
la app Android independiente.

El lector utiliza el texto y marcado actuales y conserva la fuente original
para contrastar procedencia de lectura. No atribuye escucha a palabras nuevas,
no reproduce automáticamente y no reescribe audios. Una pausa sólo reutiliza
sus datos cuando supera las comprobaciones de compatibilidad existentes.

`math_prompt_fixture_source.py` obtiene de Git la lección auténtica de
AssetCheck en una publicación fijada y comprueba su hash de bytes independiente.
Genera el antes y la propuesta en el directorio de pruebas, conservando los
assets. `test_math_prompt_revision.py` verifica autoría, revisiones encadenadas,
retornos, procedencia, marcado y rechazo de cambios ajenos. La prueba Windows
focal usa el bridge matemático real para comprobar la misma huella anterior,
recuperación, guardado, reapertura e importación en un perfil QA. Su alcance no
incluye escucha humana ni integración de la propuesta en el currículo; esta
última corresponde a Work.

### Correcciones exactas de rótulos matemáticos en Windows

`CPP_CORRECCION_EDITORIAL_MATH_PUZZLE_CON_ESTADO` admite exclusivamente en
U9L13, `block_0007_0001`, respuesta `contratos`, origen `construccion`, el cambio
de «Construcción que termina normalmente» a «Construcción desde código y unidades
que termina normalmente». Work utiliza `prepare_v2` con la familia publicada y
el documento anterior, conservando `origin`, `family` y las direcciones; el helper
añade la prueba editorial completa. No hay que añadir un campo al puzzle.

`CPP_CASO_DOMINIO_RESULTADO_U11L15` añade exclusivamente `block_0008_0002`,
respuesta `casos`, origen `dominio`, de U11L15: `100+1;` pasa a `99+2;`.
Se conservan los seis pares, sus IDs, validadores y respuestas. La tabla de
autoría y el cargador autentican los payloads completos antes y después;
el puente conserva sólo para ese bloque exacto su huella histórica de respuesta.
No permite renombrar otras etiquetas ni reinterpretar una elección anterior.

La autorización contrasta el bloque completo antes/después. Pares, validadores,
IDs, otros textos y orden de claves JSON se conservan. El cargador Windows exige
su identidad, idioma español y prueba exacta. El puente matemático conserva la
huella de respuesta anterior sólo para el bloque revisado completo; la vista y
el lector reciben el rótulo nuevo. Cualquier otro cambio sigue necesitando su
contrato propio. Esta excepción Windows no cambia el motor Android conservado.

Estas dos autorizaciones no vuelven obligatorio el campo `id` de los demás
`math_puzzle`: los puzzles que lo omiten conservan su dirección calculada y
se cargan también en el catálogo. Si el campo está presente, debe seguir siendo
texto. Un puzzle sin ese ID exacto no recibe ninguna autorización de rótulo.

## Siete revisiones exactas de opciones en Windows

`CPP_DISTRACTOR_EDITORIAL_CON_ESTADO_U11L5` admite exclusivamente una opción en
U11L5 (`block_0006_0004`, índice 2), U11L6 (`block_0005_0004`, índice 2),
U11L7 (`block_0000_0004`, índice 0) y dos en U11L8 (`block_0003_0002` y
`block_0006_0001`, ambas de índice 2). La identidad completa de la lección,
el idioma español, el índice y los contratos protegidos antes/después forman
parte de la autorización cerrada. U11L7 ajusta el nombre del campo a «Entrada»;
las otras cuatro revisan un distractor y su guía correspondiente. Se mantienen
el índice correcto, las demás opciones, la pregunta, la explicación, los IDs,
las dependencias, los programas y las direcciones históricas.

`CPP_PRECISION_EXCEPCIONES_U11L14` añade dos revisiones cerradas de la misma
lección `diagnosticar_y_recuperar_hasta_fin_de_operacion`: `block_0007_0001`,
índice 1, cambia «Lanzar un diagnóstico de recuperación» por «Lanzar una
excepción de recuperación»; `block_0003_0004`, índice 0, cambia la opción sobre
la primera unidad por el token inicial e incorpora simultáneamente su explicación
exacta revisada. Ambas opciones siguen siendo las correctas, con sus índices y
guías intactos. La segunda transición es una pareja indivisible de opción y
explicación; no autoriza otra redacción de esos campos ni cambios independientes
en la explicación. Los bloques anteriores completos permanecen archivados.

`revise_choice_option(documento_v2, identidad_estable)` prepara una copia en
memoria, añade a `stateLayout.choiceRevisions` una entrada
`{"id": "identidad_estable", "block": bloque_publicado_anterior_completo}`
y añade la arista editorial exacta del bloque anterior a la primera versión
revisada, incluida su guía o su explicación pareada cuando corresponda. El CLI `revise-choice-option` usa `--identity`,
`--locale es`, `--base-ref` publicado y `--output` nuevo. No modifica el asset
de origen ni consulta progreso. Si falta el mapa, primero se prepara v2 con
la familia publicada; no se regeneran familias ni orígenes existentes.

El archivo anterior es inmutable y acumulativo. Una transición que lo añada
debe conservar exactamente el bloque completo de la publicación anterior;
no basta fabricar un snapshot con el mismo tipo de ejercicio. El cargador y
las herramientas exigen su firma completa, la arista editorial revisada dentro
de la cadena y el contrato protegido nuevo exacto. Una versión sin mapa, v1,
otro idioma, otra identidad o una alteración de otra opción se rechaza.
La firma de estado conserva el contrato protegido histórico sólo para esas
siete sustituciones. No se cambian los hashes de `origin`, `family` o
`additions`, ni se reasignan posiciones.

Salvo la explicación pareada cerrada de U11L14, las revisiones posteriores de pregunta, explicación o guías conservan las
reglas editoriales ordinarias: añaden su procedencia sin reescribir el snapshot
original ni sustituir la primera arista revisada. La proyección usada por el
validador curricular restaura exclusivamente la opción histórica, después de
validar la transición completa. Sólo para la pareja de token U11L14 restaura
también su explicación exacta anterior; no reemplaza el bloque entero ni oculta
otros cambios de prosa. El cargador y la autoría rechazan versiones mezcladas
de esa pareja, incluso con una arista editorial posterior o dentro de una
presentación histórica. La revisión de otra opción necesita su propio contrato.

El soporte técnico no activa automáticamente estas sustituciones en los JSON.
Work integra las revisiones y comprueba rechazo, acierto, reapertura,
presentación y escucha. Los intentos históricos conservan su respuesta y su
procedencia; una elección anterior no se presenta como una elección del texto
nuevo. La aceptación curricular y visual queda separada de las pruebas de
contrato Python y de conservación nativa Windows.

Las siete sustituciones, incluidas las dos de U11L14, ya tienen integración
curricular. Sus pruebas conservan también la preparación histórica en memoria
sin escribir los assets activos y la idempotencia después de integrarlas.
Un acierto histórico conserva su opción y su explicación originales: la nueva
explicación del token sólo corresponde a una elección nueva comprobada. Los
intentos históricos, incluidos borradores, rechazos y aciertos, mantienen sus
datos y procedencia; no heredan el texto de una representación que aún no existía.

La explicación de la predicción U11L14 `block_0006_0002` (p7 b3 histórica)
tiene una autorización editorial independiente y exacta: «lanza» pasa a
«lanza una excepción» dentro de la redacción revisada completa. El validador
fija ambos hashes, la coordenada, el tipo y la ausencia original de `id`;
no autoriza otras explicaciones ni cambios de programa, respuesta o guía.
Esta precisión ya está integrada en el JSON activo; las pruebas conservan su
transición histórica exacta sin revertir el contenido publicado.

Otras dos autorizaciones editoriales cerradas permiten que Work integre el
marcado de `4` en la pregunta de U2L3 `block_0005_0004` y la precisión
«Lanzar la excepción» en la explicación de U11L16 `block_0002_0002`.
Ambas fijan campo, tipo, identidad, coordenada histórica y par de hashes;
U2L3 exige la ausencia original de `id`, y U11L16 exige su ID publicado.
Programas, huecos, fragmentos, respuestas y demás campos quedan protegidos.
Las pruebas antes/después parten de snapshots Git autenticados, independientes
de la integración posterior en los assets; no exigen conservar el texto antiguo
en el currículo vivo. El CLI de las elecciones U11L14 también contrasta cambio
histórico real e idempotencia del activo integrado sin sobrescribirlo.

## Diez ampliaciones exactas de comprobación en Windows

`CPP_CASOS_ADICIONALES_CON_PROGRESO` admite exclusivamente las ampliaciones
revisadas de U11L7 (`block_0003_0005`), U11L8 (`block_0004_0004`), U11L10 y
U11L11 (ambas `block_0004_0003` de sus respectivas lecciones), U11L12
(`block_0004_0003`), U11L13/L14 (ambas `block_0004_0004`), ambos editores de
U11L15 (`block_0002_0002` y `block_0006_0003`) y U11L16 (`block_0003_0004`). La primera añade
dos casos al final de los 19 publicados, manteniendo cada caso previo y su orden.
Las otras nueve añaden sus informes revisados al esperado de su caso
existente y las llamadas correspondientes al `main` de su referencia estática
completa posterior. Sólo el segundo editor U11L15 añade también esos mismos
49 bytes de cabecera y llamada a su `initialCode`. Los demás iniciales, entradas
iniciales, modos de comparación, propietarios y campos protegidos permanecen iguales.

`revise_compiler_cases(documento_v2, identidad_estable)` prepara una copia en
memoria y añade a `stateLayout.compilerRevisions` una entrada
`{"id": "identidad_estable", "block": editor_publicado_anterior_completo}`.
Para U11L8/L10/L11/L12/L13/L14/L15/L16 añade también `references: [{"id": "referencia_estable",
"block": referencia_publicada_anterior_completa}]`, modifica esa referencia con
las llamadas exactas antes del `return 0;` final y conserva ambas aristas
editoriales anteriores/ampliadas. U11L8 usa `block_0007_0001`; U11L10/L11/L12/L14
usan `block_0008_0001`; U11L13 y el primer editor U11L15 usan `block_0009_0001`;
el segundo editor U11L15 usa `block_0010_0001`; U11L16 usa
`block_0006_0001`. Cada identidad pertenece
exclusivamente a su lección. El CLI
`revise-compiler-cases` recibe `--identity`, `--locale es`, el `--base-ref`
publicado y un `--output` nuevo; nunca sobrescribe el asset ni una propuesta
existente. No consulta preferencias ni progreso del estudiante.

La autorización contrasta la lección española, identidades estables, bloques
originales completos, contratos ampliados y aristas iniciales exactas dentro de
la cadena editorial. El esperado y su referencia crecen juntos; una ampliación
parcial o una referencia prestada de otro editor se rechaza. Ambos bloques
conservan sus identidades activas; no se retiran como parte de esta revisión.
El archivo se conserva acumulativo e inmutable. No se sustituyen `origin`,
`family`, `additions` ni direcciones históricas. Quitar el archivo, cambiar su
propietario, restablecer el contrato antiguo como si no hubiera revisión o
inventar el contrato ampliado dentro de una presentación archivada se rechaza.
Las presentaciones anteriores al cambio conservan su contrato anterior; un
retiro posterior de otros bloques conserva la presentación ampliada real.

La proyección para el validador curricular restaura únicamente esos casos o
esperados, las nueve referencias y el único inicial ampliado exacto después de
validar la transición completa. Las guías posteriores
siguen pasando por las guardas editoriales existentes. Añadir una exigencia
`standardError: "nonBlank"` conserva su regla propia: una publicación posterior
no puede retirarla. Las diez revisiones no autorizan respuestas generales,
otras ampliaciones de casos ni cambios de fuentes.

Las pruebas de ejecución anteriores permanecen vinculadas a su objetivo,
idioma y programa capturado. En U11L7 sólo las pruebas válidas de casos idénticos
del mismo programa pueden contribuir a los 21; los dos casos nuevos siguen
pendientes. En las otras nueve actividades el esperado completo cambia: el logro
anterior conserva su procedencia, pero la ampliación necesita una nueva ejecución
completa. Una acreditación anterior no se convierte en prueba del contraste nuevo.
Reiniciar explícitamente impide recuperar pruebas anteriores como intento activo.

Las seis baterías U11L12–L16 tienen un único caso de ejecución, con stdin
vacío; sus informes son líneas del stdout producido por llamadas en `main`,
no comprobaciones individuales del campo Entrada:

| Lección | Llamadas añadidas al final de la batería | Informes y bytes LF |
| --- | --- | --- |
| U11L12 | `probar("11*10/2;");` | 11→12; 199→233 bytes. Rechaza el parcial 110 antes de dividir. |
| U11L13 | `probar("11*10/2;");` y `probar("(((((((((1)))))))));");` | 14→16; 248→310 bytes. Rechaza el parcial y la novena agrupación. |
| U11L14 | `std::cout << "Caso 11\n";` y `probar("?z;4;");` | 10→11 casos impresos; 357→406 bytes. Descarta sin retokenizar y conserva el resultado 4. |
| U11L15, primer editor | Cabeceras Caso 15–19 y `probar("11*10/2;");`, `probar("(((((((((1)))))))));");`, `probar("?z;4;");`, `probar("2+3*4;");`, `probar("9-4-2;");` | 14→19 informes; 1122→1518 bytes. Contrasta dominio intermedio, profundidad, recuperación, prioridad y asociación. |
| U11L15, segundo editor | Cabecera Caso 5 y `probar("2;2;");`, tanto en inicial como referencia | 4→5 informes; 420→521 bytes. Dos valores positivos repetidos exigen un recuento de 2. |
| U11L16 | Cabeceras Caso 10–12 y `probar("-14/5;");`, `probar("2+3*4;");`, `probar("(((((((((1)))))))));");` | 9→12 informes; 677→895 bytes. Contrasta división negativa, prioridad y profundidad. |

Conservan íntegros y ordenados todos los informes y llamadas anteriores. El
logro anterior completo conserva su 1/1 histórico; al adoptar la ampliación
deja 0/1 ejecuciones del esperado nuevo. Los estados sin comprobar siguen sin
crédito. No
acredita el contraste añadido por conservar sus informes anteriores.
Autoría y cargador contrastan los hashes exactos de ambos bloques completos.
Las propuestas U11L15/L16 conservan fixtures auténticos anteriores y ampliados;
no requieren que el asset activo permanezca sin integrar. Las pruebas de autoría contrastan
también los SHA de JSON compacto de la evidencia de Work cuando difieren de
los fingerprints con framing tipado del cargador: se trata de los mismos
payloads completos, no de una autorización alternativa. El soporte técnico no
significa que Work ya haya modificado los assets activos.

El segundo editor U11L15 (`block_0006_0003`) exige una transición indivisible de
inicial, esperado y referencia. La propuesta anterior que cambiaba sólo la
salida sigue rechazada. El archivo conserva el inicial anterior íntegro y
Windows lo restaura al reconstruir la identidad histórica del objetivo. Un
logro de cuatro informes conserva un único recibo anterior y deja pendiente
la ejecución del esperado nuevo completo.

Un objetivo nuevo sin borrador usa el inicial de cinco llamadas. Los borradores
guardados, incluso el documento intencionadamente vacío o una solución de cuatro
llamadas, conservan su código y entrada. Windows ofrece el fragmento aprobado
en «Caso adicional de la batería», dentro de la misma lección, con un botón
para copiarlo. No lo inserta automáticamente ni muestra la solución de las
consultas. Copiar conserva documento, selección, intentos, logros y marcadores;
el cuerpo de ese código no se incorpora al guion del lector. Reiniciar sigue
siendo la acción explícita que sustituye el documento por el inicial nuevo y
limpia únicamente los recibos del segundo objetivo, conservando el primero.
El fragmento y el inicial histórico son datos derivados del cargador autenticado;
no se añaden propiedades de autoría JSON ni otra copia activa del currículo.

El soporte no modifica automáticamente los JSON. Work incorpora las consignas,
casos y referencias correspondientes después de preparar esta transición y
comprueba su aceptación curricular. La capacidad descrita es Windows; no acredita
soporte de `compilerRevisions` en Android ni escucha o aceptación visual completa.

## Permutaciones de casos publicados en Windows

`reorder_compiler_cases(documento_v2, identidad, orden, return_to=None)`
prepara una copia con el mismo editor y los mismos casos completos en otro
orden. Cada entero indica el índice anterior del caso que ocupará esa posición:
`[21, 0, 1, ..., 20]` sitúa el último de 22 casos primero y conserva el orden
relativo de los otros 21. La lista debe ser una biyección exacta; no admite
duplicaciones, omisiones, índices booleanos, índices fuera de rango ni un orden
idéntico. Esta operación no divide una batería ni añade o retira casos.

El helper añade una entrada a `stateLayout.compilerCaseOrderRevisions`:

| Campo | Contenido autenticado |
| --- | --- |
| `id` | Identidad estable del editor activo. |
| `block` | Bloque anterior completo, con todos sus canales, esperados y guías. |
| `order` | Índice anterior de cada caso en el nuevo orden. |
| `editorialIndex` | Posición exacta de su arista editorial anterior→permutada. |
| `historySha256` | Fingerprint tipado de `{lessonId, locale, editorial}` con el prefijo anterior a esa arista. |
| `semanticBefore` | Lista ordenada de descriptores previos de ese editor bajo `/outputCheck/cases/`; `[]` significa que no había ninguno. |

El bloque posterior se obtiene moviendo objetos de caso íntegros. Permanecen
iguales `initialCode`, archivos, entrada inicial, comparación, salidas, stderr,
código de salida, ejecutable, guías y todas las relaciones de actividad y
referencia. La transición remapea exclusivamente el índice del caso en los
descriptores semánticos afectados: conserva el texto, el hash, los rangos, la
función declarada y su orden. Las posteriores revisiones editoriales y marcas
válidas siguen usando sus mecanismos de autoría propios.

La historia es acumulativa. Cada nueva entrada parte del propietario publicado
anterior y mantiene íntegro el prefijo existente. Un retorno a un payload ya
publicado necesita el `return_to` explícito de la revisión editorial; conserva
ambas permutaciones y sus pruebas. No se regenera `origin`, `family`, las altas
ni las direcciones de progreso. La proyección distingue el bloque activo, su
archivo de formato y las presentaciones de otros retiros en su prefijo exacto.
La ampliación cerrada `compilerRevisions` puede preceder a esta permutación y
conserva su contrato independiente. Esta extensión mantiene el límite vigente
que impide retirar el propio editor revisado.

Windows fija los fingerprints completos de las entradas del diario en el estado
de la lección y rechaza una historia truncada o alterada antes de guardar cambios.
Los recibos anteriores conservan su objetivo y programa. Una permutación puede
proyectar un recibo a su índice nuevo sólo para el mismo programa capturado;
haber completado el antiguo primer caso no acredita otro caso que ahora sea el
primero. Sí puede acreditarlo una comprobación opcional anterior de ese mismo
caso y programa. No se combinan pruebas de programas distintos ni se prestan
guías de otra entrada. Los retornos pueden completar posiciones antes vacías
del mismo programa, sin sustituir pruebas ya existentes ni logros guardados.
Reiniciar elimina los recibos del editor en todas sus versiones; reabrir no los
resucita. Los borradores, selecciones, respuestas y pausas permanecen aparte.

`test_compiler_case_order.py` y
`compiler_case_order_fixture_source.py --output-dir DIR` preparan propuestas
aisladas y casos negativos. Las regresiones nativas comprueban almacenamiento,
importación Android real, reapertura, navegación y controles Win32. Los recibos
modelados para probar estados se distinguen de las dos ejecuciones MSVC de la
referencia publicada de U11L7. Ninguna prueba reescribe los assets; Work publica
la aplicación curricular de la capacidad.

### Revisión general de los casos de un editor

`revise_compiler_cases(document, identity, cases, case_semantics=...)` permite
sustituir la lista completa de casos de un editor activo español con mapa v2.
La llamada histórica de dos argumentos conserva las ampliaciones cerradas del
apartado anterior. Los casos nuevos y sus descriptores semánticos son datos
explícitos de autoría; `case_semantics` debe proporcionarse incluso cuando sea
`[]`.

Esta operación sólo cambia `outputCheck.cases`. Conserva exactamente el
programa inicial, el cliente, los archivos del proyecto, sus objetivos, el modo
de comparación y los demás campos del bloque. No transforma una ejecución
agrupada en varias ejecuciones ni adapta automáticamente un cliente que tenga
las entradas escritas en el código. Ese cambio de programa requiere su propia
capacidad compatible.

El archivo acumulativo `stateLayout.compilerCaseRevisions` contiene:

| Campo | Contenido autenticado |
| --- | --- |
| `id` | Identidad estable del editor activo. |
| `block` | Bloque anterior completo y exacto. |
| `cases` | Lista nueva completa, con entradas, esperados, canales, retornos y guías. |
| `editorialIndex` | Arista editorial exacta de esta revisión. |
| `historySha256` | Fingerprint del ID de lección, idioma y prefijo editorial anterior a esa arista. |
| `semanticBefore` | Descriptores de campos públicos de los casos anteriores. |
| `semanticAfter` | Descriptores explícitos de los nuevos casos del mismo propietario. |

El sucesor se deriva del predecesor sustituyendo únicamente su lista de casos.
Cada transición comprueba el bloque publicado anterior y conserva intacto el
prefijo de ambos archivos de revisiones. Las permutaciones de
`compilerCaseOrderRevisions` y las sustituciones de `compilerCaseRevisions`
comparten una cronología por `editorialIndex`; una permutación conserva su
biyección dentro de su propia versión. La proyección valida primero el contrato
de esa versión y sólo después retrocede por las operaciones autenticadas.
Conserva también la composición con formato, ediciones posteriores de guías o
semántica y retirada de otros propietarios. No autoriza retirar el propio
editor revisado.

El CLI `revise-compiler-cases` selecciona esta operación al recibir
`--cases casos.json --case-semantics semantica.json`, además de la identidad,
la fuente publicada y el destino nuevo habituales. Un retorno utiliza
`--return-to` y la prueba editorial de retorno correspondiente; no borra los
pasos intermedios. Sin los dos archivos nuevos permanece la operación cerrada
anterior.

Windows conserva un prefijo tipado de fingerprints en
`lesson_<id>_state_compiler_case_revisions_v1_<locale>`. Eliminar, sustituir o
reordenar registros ya adoptados rechaza toda la adopción antes de escribir
preferencias. Cada etapa tiene su marcador propio bajo
`case-revision-adopted/<record_sha256>`. La importación y la reapertura aplican
las mismas guardas.

Un recibo sólo puede reutilizarse para el **mismo caso completo, el mismo
programa capturado y la misma época de cliente**: entrada, salidas admitidas, stderr, retorno, objetivo y
reglas de comparación deben coincidir. El progreso actual conserva su
programa si ya lo tiene; si todavía no lo tiene, se toma la versión anterior
más reciente que tenga un recibo reutilizable. Después sólo pueden sumarse
recibos auténticos de ese mismo programa. Una entrada que desaparece y vuelve
puede recuperar su comprobación de una versión archivada. No se cortan
recibos de agregados, no se mezclan programas distintos y no se sobrescriben
logros ya completos. Sólo un recibo válido del primer caso actual permite
acreditar esa versión; los otros casos siguen siendo opcionales.

Las propuestas de prueba para AssetCheck conservan las lecciones publicadas
completas: U4L4 pasa de cuatro grupos a dieciséis entradas y U4L6 de cuatro a
nueve. U4L7 conserva seis colecciones individuales y los dos agregados
distintos, ocho casos activos únicos: los otros dos casos históricos ya eran
individuales y siguen presentes una vez. Los cuatro contratos anteriores
quedan íntegros en cada archivo. No se publican modificaciones curriculares
mediante el generador de pruebas.

`compiler_case_revision_fixture_source.py` prepara estas propuestas y sus
alternativas inválidas. Las pruebas de estado distinguen los recibos
modelados para verificar conservación de las ejecuciones reales de los
programas completos. La prueba Win32 utiliza el editor U4L4 y comprueba su
historia, su primer caso obligatorio, el borrador, la reapertura y el reinicio;
sus prerrequisitos de relaciones se evalúan mediante un adaptador aislado de
prueba, sin atribuir esa comprobación al motor matemático general.

### Revisión explícita del cliente y de sus casos

`revise_compiler_client_cases(document, identity, client, cases,
case_semantics=..., return_to=None)` prepara una transición de un editor C++
de fuente única, de un proyecto C++ ordinario o de un proyecto CMake.
`client` es un objeto con exactamente `path` y `source`: el cliente existente
que se revisa y su nuevo código completo.
`cases` y `case_semantics` son explícitos, incluso cuando los descriptores sean
`[]`. La API `revise_compiler_cases` conserva su contrato anterior: sigue
permitiendo únicamente cambios en los casos.

Esta capacidad sirve, por ejemplo, para sustituir un cliente que ejecutaba
cinco llamadas escritas dentro de `main` por otro que lee una pareja desde
`std::cin`, mientras conserva las auxiliares que el estudiante debe construir.
Cada ejecución del nuevo cliente corresponde entonces a una entrada y una
salida completas. Work redacta el cambio de actividad y sus referencias;
la herramienta recibe el código y los casos que Work haya decidido utilizar.

El ámbito es un `cpp_compiler` activo, español, con mapa v2 y `outputCheck`,
sin `compileCheck`. La transición conserva su forma de almacenamiento:

| Forma del editor | Selección del cliente | Fuente que se sustituye | Límites nativos |
| --- | --- | --- | --- |
| Fuente única, sin `projectFiles`, `sourceFiles` ni `cmake` | `path` debe ser exactamente `main.cpp`; es el nombre virtual del programa existente | Sólo `initialCode`; no se crean archivos de proyecto | Fuentes anterior y nueva no vacías, sin recortar espacios: hasta 4 MiB UTF-8 cada una |
| Proyecto C++ ordinario, sin `cmake` | Un archivo existente seleccionado por `sourceFiles`, o por la selección implícita de extensiones C++ | Ese archivo y su alias superior `initialCode`, cuando ya existe y coincide exactamente con la fuente previa seleccionada | Hasta 256 archivos, 16 MiB por archivo y 32 MiB en total |
| Proyecto CMake, con `projectFiles` y sin `sourceFiles` | Un archivo C++ existente; CMake determina sus relaciones reales de construcción | Sólo ese archivo; el `initialCode` superior es independiente y se conserva íntegro | Hasta 128 archivos y 8 MiB UTF-8 en total |

Las extensiones C++ admitidas son `.cpp`, `.cc`, `.cxx` y `.c++`, sin distinguir
mayúsculas ASCII. La ruta seleccionada conserva exactamente su escritura
publicada. En proyectos se mantienen las reglas nativas de rutas portables,
la ausencia de colisiones de nombres y de conflictos archivo/directorio;
cada entrada de `projectFiles` conserva exactamente `path` e `initialCode`.
La operación no convierte una forma de editor en otra, ni añade o retira
archivos, rutas o selecciones.

En CMake también se valida la configuración existente: objetivo admitido,
tipo `Debug`, `Release`, `RelWithDebInfo` o `MinSizeRel`, y hasta 64 opciones
con nombres no reservados y valores de hasta 4096 bytes UTF-8 sin controles
ASCII. Se conservan exactamente `cmake.target`, las opciones, el tipo de
construcción y todos los archivos de descripción. No se interpreta
`CMakeLists.txt` para decidir si el cliente pertenece a un objetivo ni para
reparar una receta: las descripciones incompletas o defectuosas que forman
parte del ejercicio siguen llegando a CMake real.

El código nuevo debe ser texto no vacío, sin NUL y diferente por bytes del
código anterior de ese archivo. La lista de casos puede conservar las mismas
expectativas: el cambio explícito del cliente sigue creando un objetivo
nuevo. Se aplican las reglas de rutas portables y los límites del proyecto
nativo correspondientes a su forma de almacenamiento. En el proyecto C++
ordinario, el alias superior existente se actualiza junto al archivo; si
no existe, conserva su ausencia. En CMake, un `initialCode` vacío, diferente
del cliente o coincidente con él se conserva sin interpretarlo como alias.
El validador curricular ordinario mantiene sus requisitos de campos publicados.

El registro usa el mismo archivo acumulativo `compilerCaseRevisions`:

```json
{
  "id": "identidad_estable_del_editor",
  "block": { "...": "bloque previo completo y exacto" },
  "client": { "path": "main.cpp", "source": "codigo nuevo completo" },
  "cases": [ { "standardInput": "3 5", "outputs": ["En curso: 2", "En curso: 2\n"] } ],
  "editorialIndex": 12,
  "historySha256": "huella real del prefijo editorial anterior",
  "semanticBefore": [],
  "semanticAfter": []
}
```

El ejemplo muestra la forma del registro; la API obtiene el bloque anterior,
la arista y las huellas de la publicación real. El sucesor debe ser exactamente
ese bloque con la fuente cliente de su modo, su alias cuando corresponda y
los casos sustituidos.
Los demás campos permanecen íntegros: auxiliares, cabeceras, receta, comparación,
entrada inicial y propiedades del editor. La ausencia histórica de
`initialStandardInput` se conserva; el lector habilita la entrada cuando los
casos nuevos la requieren. Los descriptores de casos se sustituyen mediante
la misma comprobación de autoría que utiliza la API de casos.

El CLI correspondiente es `revise-compiler-client-cases`. Recibe `--identity`,
`--client cliente.json`, `--cases casos.json` y
`--case-semantics semantica.json`, además de la fuente publicada y un
`--output` nuevo. `cliente.json` contiene el objeto `path`/`source` anterior.
Se conserva la elección habitual entre `--previous` y el origen verificado
con `--locale es --base-ref`. Un retorno al bloque completo anterior necesita
`--return-to` con su revisión auténtica. La operación no sobrescribe la fuente
ni un destino existente, y el comando de casos anterior rechaza `--client`.

**Historia de fuente y formato.** La validación comprueba primero el cliente
contra el código correspondiente a su época. Sin archivo de formato exige
los mismos bytes; con un `sourceFormatRevisions` autenticado admite sólo la
equivalencia léxica ya soportada. Después deshace los cambios de cliente y de
casos, en orden inverso, para comprobar el contrato original. Una diferencia
de instrucciones no puede desaparecer mediante esa proyección. El archivo
de formato conserva su bloque completo original, tanto si se creó antes
como después del cambio de cliente. Las capturas de lectura de una retirada
ajena conservan el cliente real y el prefijo editorial de su publicación.

**Progreso y borradores.** Cada registro con `client` introduce una época
autenticada por la huella completa de ese registro. Un retorno a los mismos
bytes introduce otra época; conserva las intermedias y necesita su prueba
editorial. Windows conserva los logros, recibos y borradores anteriores en
sus versiones históricas. El borrador existente sigue disponible para que
el estudiante realice el cambio de cliente en su editor. El cambio curricular
no reescribe automáticamente su código.

La acreditación nueva exige una ejecución válida del primer caso de la nueva
época. Un recibo de una época anterior no acredita ese objetivo, aunque sus
entradas, salidas o fuentes coincidan. Las revisiones posteriores que sólo
reordenan o sustituyen casos conservan la época y pueden reutilizar recibos
auténticos del mismo caso completo y programa capturado. El formato
compatible también conserva la época. Los demás casos permanecen opcionales;
las baterías pedagógicas conservan sus contratos separados. Sin `client`,
las huellas y la conducta de las publicaciones anteriores permanecen iguales.
Los objetivos adicionales de estructura CMake, reglas nombradas, ejecución o
Historial conservan sus validadores y condiciones. Admitir un modo de fuente
no autoriza a cambiar esos objetivos.

**Historial CMake y ensayos individuales.** `cmakeSelectiveRecoveryV1`
conserva íntegra su declaración `compilerWorkflowChecks`, con `activity`
`block_0010_0003` y el mismo `kind`. Sigue limitado al editor de
Programación 2, U3L2, en la lección española
`programming_practice_tools__comprobaciones_repetibles__reorganizar_la_descripcion_conservando_el_comprobador`.
Conserva las trece páginas, la identidad del editor, sus seis archivos y el
objetivo CMake `comprobar_cajas` en `Debug`.

El contrato admite dos formas cerradas. La forma histórica mantiene el caso
con entrada vacía y su salida completa: las comparaciones de 0, 4, 8, 20, 1, 5
y 17 en ese orden, seguidas de `Bateria: OK`, con sus saltos de línea.
La forma individual conserva las siete comparaciones, cada una en un caso
independiente. El primero debe ser `1\n`; los seis restantes pueden
reordenarse sin convertirse en obligatorios.

| Entrada exacta | Resultado esperado de `cajas_para` | Uso |
| --- | --- | --- |
| `1\n` | 1 | Primer caso obligatorio |
| `0\n` | 0 | Ensayo opcional |
| `4\n` | 1 | Ensayo opcional |
| `8\n` | 2 | Ensayo opcional |
| `20\n` | 5 | Ensayo opcional |
| `5\n` | 2 | Ensayo opcional |
| `17\n` | 5 | Ensayo opcional |

Cada entrada contiene sólo el entero indicado y un salto LF; no admite
espacios adicionales, otro dato, otro formato de número ni comparación por
tokens. Cada salida contiene exactamente una comparación, el resumen y un
salto LF al final. Por ejemplo, el primer caso declara:

```json
{
  "standardInput": "1\n",
  "outputs": ["piezas=1 esperado=1 obtenido=1 OK\nBateria: OK\n"],
  "exitCode": 0
}
```

Los otros casos usan su cantidad y resultado en esa misma estructura.
`target` puede omitirse o declarar `comprobar_cajas`.
`exitCode` debe ser cero, también cuando se omite y se aplica ese valor
por defecto. Se exige stderr vacío: `standardErrorExact` puede omitirse
o ser `""`, y no se admite `standardError: "nonBlank"`.
Se conservan las explicaciones, retroalimentaciones y marcas explícitas de
cada caso mediante los mecanismos de autoría existentes.

Para pasar al modo individual, Work prepara el cliente que lee una cantidad
y realiza una sola comparación, y usa `revise_compiler_client_cases`
con `path: "pruebas/cajas_casos.cpp"`, la fuente completa, los siete casos
y su `case_semantics` explícita. La API archiva el bloque anterior completo,
autentica la fuente y crea su época. No basta sustituir sólo `cases`.
La revisión que origina la época actual debe corresponder a ese comprobador
y declarar ya el contrato individual. Una revisión de otro cliente o de una
receta no reutiliza una época anterior del comprobador; tampoco se puede
volver al cliente agregado y añadir después los casos individuales sin una
nueva revisión de cliente. Las permutas de los seis ensayos opcionales, las
revisiones compatibles de sus guías y el formato admitido conservan la época.

La secuencia de Historial permanece completa: registrar la versión correcta,
introducir `return piezas / 4;`, compilar y observar el fallo del primer
caso, comparar la fuente y la receta, restaurar sólo la fuente conservando el
comentario independiente de la receta, y volver a compilar y ejecutar el
primer caso correctamente.

Si la compilación y la ejecución se realizan por separado, se selecciona o
carga el primer caso `1\n` antes de construir y se conserva esa entrada al
ejecutar y al reconstruir después de la restauración. Si entre la construcción
y la ejecución sólo se cambia la entrada, se vuelve a cargar `1\n` y se
construye otra vez, o se usa la acción que combina compilar y ejecutar. Esa
nueva construcción actualiza la revisión de la fase y permite continuar en
el mismo proyecto, con sus mismos archivos y configuración. Se conservan el
código, el comentario independiente y las comparaciones ya realizadas.
Ejecutar por separado sigue exigiendo la revisión exacta de la última
construcción; el flujo combinado realiza ambas operaciones con el primer caso.

Para `1\n`, la versión defectuosa devuelve
0 cajas, informa `FALLO`, escribe `Bateria: FALLO` y termina con
código 1; la recuperada informa 1 caja, `OK` y termina con código 0.
Ejecutar un ensayo opcional no sustituye esos pasos ni completa el objetivo.
Las evidencias deben corresponder al programa, revisión, compilación, entrada
y época vigentes; una salida escrita o un recibo del agregado no acredita la
secuencia nueva. Los logros y borradores anteriores permanecen conservados.

`selective_recovery_fixture_source.py` prepara para las pruebas Windows
la publicación completa de U3L2 fijada en `fa84e85`, su revisión individual
y la permuta de los seis opcionales. Comparte el mismo cliente y los mismos
casos con las pruebas de autoría y las comprobaciones nativas. Estos fixtures
no modifican los JSON curriculares y su generación no acredita una ejecución
de la aplicación.

Las pruebas comparten una sección `clientCases` del generador de fixtures,
separada de los escenarios que conservan el mismo programa. El piloto toma
U6L19, `block_0008_0008`, de la publicación completa `9871a393` y conserva
su agregado, la referencia `series_cinco_referencia_cliente`, sus auxiliares
y el formato histórico de `serie.h`. El cliente individual procede del
editor publicado `block_0020_0002` de esa misma lección. Las propuestas de
QA no modifican los JSON curriculares. Los fixtures distinguen cliente nuevo,
casos posteriores dentro de una época, otro cliente con los mismos casos,
retorno explícito, formato y capturas de lectura históricas.

`clientModes` añade pilotos independientes de las otras formas. U1L1 de
Programación 2, `block_0004_0008`, conserva la función de reposición y su
comparador dado; el cliente de QA recibe una pareja y un esperado explícito.
U2L2, `block_0005_0012`, conserva la biblioteca estática, la receta y la función
con el defecto de suma adicional; sólo su `main.cpp` recibe una pareja.
Ambos parten de publicaciones completas fijadas en `51d37865`, con seis
etapas equivalentes y fuentes e idiomas anteriores conservados. Las
composiciones de formato y retirada de `clientModeValid` comprueban también
el `initialCode` independiente de CMake. Un stdout vacío coincidente no
demuestra qué llamadas ejecutó un programa: la conservación distingue el
recibo de una época anterior de una comprobación nueva y no atribuye a la
comparación de salida una instrumentación de llamadas que no realiza.

### Revisión compatible de una receta CMake

`revise_compiler_cmake_recipe(documento, identidad, recipe, return_to=None)`
prepara una revisión explícita de un archivo CMake existente. `recipe` contiene
exactamente `path` y `source`, con la ruta relativa y el texto completo nuevo.
Admite `CMakeLists.txt` en la raíz o en un subdirectorio y archivos con extensión
`.cmake`, respetando las mayúsculas, rutas y límites del proyecto original.
No añade ni renombra archivos. El texto debe ser no vacío, distinto del anterior
y no contener NUL. El propietario debe ser un editor CMake español con mapa v2;
los diagnósticos intencionales de compilación no pertenecen a esta operación.

La revisión conserva todos los demás archivos, el `initialCode` independiente,
la entrada inicial, los objetivos y opciones de `cmake`, los casos completos,
sus reglas de comparación y sus marcas semánticas. Puede actualizar, por ejemplo,
una receta que transmitía opciones GCC para declarar las opciones correspondientes
al compilador real. La autoría debe comprobar lo que hace la receta nueva;
la transición autentica el cambio, sin demostrar equivalencia entre recetas.

El registro se incorpora a `stateLayout.compilerCaseRevisions` con `recipe`
en lugar de `client`. Conserva `block` completo, `editorialIndex`,
`historySha256`, `cases`, `semanticBefore` y `semanticAfter`, además de la
prueba editorial del antes y el después. Las dos modalidades son excluyentes.
Si el bloque declara `outputCheck`, `cases` debe ser exactamente su lista
anterior y ambos campos semánticos deben coincidir. No se puede aprovechar
una revisión de receta para cambiar una respuesta esperada o un programa C++.
Las revisiones separadas de cliente o de casos pueden encadenarse después,
manteniendo su propia procedencia.

Un editor cuyo objetivo procede de `compilerOpenBatteryChecks` puede carecer
de `outputCheck` en el bloque publicado. En ese caso se conserva esa ausencia:
el registro declara `cases: null`, `semanticBefore: []` y `semanticAfter: []`.
El contrato raíz debe pertenecer al mismo propietario y producir su objetivo
real. Un laboratorio sin ese objetivo no puede usar esta modalidad. Windows
mantiene la comprobación raíz al reconstruir cada versión histórica; no la
sustituye por una lista vacía ni inserta un `outputCheck` nuevo en el currículo.

El helper obtiene los casos y la semántica de la publicación actual, sin
pedir copias al autor. El comando `revise-compiler-cmake-recipe` recibe
`--identity`, `--recipe receta.json` y un `--output` nuevo, con la misma fuente
publicada verificada que los otros comandos. `receta.json` contiene el objeto
`path`/`source`. Un retorno a un bloque anterior requiere `--return-to` con
su revisión auténtica. No se aceptan `--client`, `--cases` ni
`--case-semantics` en este comando.

La receta nueva crea una época de ejecución propia. Conserva los recibos
anteriores con su alcance histórico, incluso si una revisión posterior
recupera exactamente la receta antigua. No modifica el borrador guardado ni
le atribuye la nueva receta: el alumno conserva sus archivos y puede adaptar
el CMake en el mismo editor. Un editor sin borrador utiliza la publicación
nueva. Sólo la primera comprobación correcta requerida por el objetivo actual
permite avanzar; los demás ensayos conservan su carácter opcional.

La QA de U3L10 `block_0006_0011` utiliza esta transición sobre una copia en
memoria de su publicación original. Carga tanto el modelo completo como el
de progreso, adapta los avisos de su receta y ejecuta la ampliación real de
la batería. También contrasta edición sin procedencia, historia alterada,
reapertura y retorno a la misma receta sin heredar un logro de otra época.
No modifica el JSON curricular ni convierte las pruebas del mecanismo en
la integración editorial que corresponde a Work.

## Piezas independientes de una línea en Windows

`refine_order_lines(documento_v2, identidad_estable)` prepara la presentación
de un `order_code` español como líneas independientes. Para un documento aún
sin mapa, primero se usa `prepare_v2` con los tres idiomas publicados; no se
regenera un origen existente. La opción CLI equivalente es `refine-order-lines`
con `--identity`, `--locale es`, `--base-ref` publicado y `--output` nuevo.

La extensión opcional `stateLayout.orderRefinements` contiene entradas
`{"id": "identidad_estable", "block": bloque_original_completo}`. El bloque
original queda íntegro, incluidas sangría, líneas vacías y separadores. Se
verifica contra su firma histórica y la procedencia editorial antes/después.
Los fragmentos actuales deben ser exactamente las líneas no vacías del original;
`correctOrder` debe ser la expansión de sus grupos. No se divide el escape
escrito `\n` dentro de un literal. Sólo el fragmento compacto exacto
`if (validar(candidata)) { tabla = candidata; }` tiene tres cortes explícitos;
sus espacios originales se conservan al principio de las dos últimas piezas.
Un refinamiento publicado no se elimina ni se reemplaza.
Se rechazan las continuaciones físicas con barra inversa y los literales crudos
multilínea: su separación requiere un contrato adicional para no cambiar el
programa. Los literales crudos de una sola línea conservan sus caracteres.

Windows proyecta los intentos anteriores por grupos, conserva los metadatos y
guarda las respuestas de la representación nueva en una clave separada por
idioma y firma de representación. La respuesta histórica permanece intacta para
las traducciones conservadas. Un acierto sólo se mantiene si la secuencia de
textos sigue siendo correcta. Intercambiar piezas de texto idéntico es válido;
omitir o repetir índices no lo es. Los consumidores de estado deben usar las
sobrecargas con `Lesson` y `Block`, no interpretar la respuesta histórica como
si ya tuviera el nuevo número de piezas. El soporte corresponde a Windows;
las pruebas JVM o de Android anteriores conservan su alcance propio.

### Órdenes equivalentes revisados

Los cinco intercambios ya verificados en Programación 1 permanecen reconocidos
por el motor Windows sin modificar los JSON históricos. Están vinculados a su
lección, identidad y firma del código original, y sus seis/otras permutaciones
autorizadas permanecen disponibles.

Para **nuevas** órdenes independientes, Work puede declarar en la **raíz de la
lección española v2** un contrato explícito. Este ejemplo reproduce el mismo
grupo de tres declaraciones de U12L15 sólo como prueba de compatibilidad del
nuevo mecanismo, sin añadirlo al archivo publicado:

```json
"orderEquivalenceGroups": [
  {
    "activity": "block_0004_0003",
    "sourceSha256": "4380d9b5e34bdda15027e6d92939d391ad4b22864f3ded1dac00d22717111af6",
    "groups": [[2, 3, 4]]
  }
]
```

`activity` debe identificar un `order_code` existente y `sourceSha256` es el
resultado real de `state_fingerprint(block)` para su **contrato evaluable actual**,
no el hash de la prosa o del archivo completo. Work lo obtiene con el script
`scripts/curriculum/stable_state_layout.py`, después de revisar los fragmentos
reales; no debe copiar la huella del ejemplo a otro ejercicio. El cargador
Windows y el validador Python comprueban ambos este vínculo.

Si Work incorpora después una revisión de **formato físico sin cambios de
tokens**, el `sourceSha256` original de `orderEquivalenceGroups` permanece
intacto. Los validadores aceptan ese vínculo anterior únicamente cuando
`stateLayout.sourceFormatRevisions` contiene el bloque previo completo y
su procedencia, equivalencia léxica y transición editorial ya están
autenticadas. El editor muestra el formato nuevo, pero el marco de respuesta
histórico conserva su identidad. Un cambio de instrucción, resultado u
orden canónico no puede valerse de ese archivo para heredar el grupo.

`groups` contiene listas de **índices físicos de tarjetas**, no números de
posición visual. Cada grupo contiene entre dos y ocho índices distintos y
ocupa un tramo contiguo del orden canónico. Las tarjetas de código de ese
editor deben contener exactamente una línea física no vacía cada una. Ninguna
tarjeta puede pertenecer a dos grupos. Work debe demostrar por los
razonamientos y casos del ejercicio que cada permutación interna conserva el
comportamiento, las dependencias y el objetivo; la mera continuidad de índices
no acredita independencia semántica.

El motor conserva `fragments`, `correctOrder`, `stateLayout`, identidades,
respuestas almacenadas, intentos, borradores y traducciones. El cambio sólo
amplía los órdenes que pueden comprobarse correctamente **en un nuevo
intento**, sin convertir automáticamente un error histórico en acierto. Una
declaración publicada no puede eliminarse, reordenarse o debilitarse durante
transiciones posteriores; sólo se admiten nuevos propietarios mediante la
validación de origen y contrato. El mismo propietario no puede contradecir
un grupo de los cinco revisados históricamente. La presentación opcional de
separadores vacíos, explicada después, es un mecanismo distinto: nunca altera
la evaluación.

### Separadores visuales optativos en puzles de orden

Para los `order_code` españoles con `stateLayout` v2, Work puede declarar de una a
cuatro tarjetas **visualmente vacías** en la raíz de la lección. No se escriben
dentro de `fragments` ni se añaden índices a `correctOrder`:

```json
"orderVisualSeparators": [
  {"activity": "block_0003_0002", "count": 1}
]
```

`activity` es la identidad estable de un bloque `order_code` real de la misma
lección; `count` es un entero entre 1 y 4. Cada tarjeta vacía puede moverse u
omitirse para dar aire visual entre instrucciones. La calificación conserva
**exclusivamente el orden y la presencia de las tarjetas de código**; un
separador visual no consume una respuesta obligatoria. La vista guarda y
restaura los intentos originales sin registrar las tarjetas decorativas en el
contrato de `stateLayout` o en una representación de respuesta nueva.

Esta ampliación no corrige la indentación original ni divide sintaxis. Los
saltos de línea verdaderos que pertenezcan a un literal crudo, un comentario,
una macro continuada o un archivo de proyecto mantienen su significado y no
deben alterarse. El escape escrito `\\n` no es un salto físico del fuente.
Los `drag_fill_code` ya admiten líneas vacías reales en su `template`; no
se agregan elecciones vacías a `choices` ni huecos extra porque cambiarían
sus respuestas. Work comprueba el contrato previo y el nuevo mediante
`validate_transition`, sin reescribir `pages`, `stateLayout` o las
traducciones. Los pasos de captura visual y escucha siguen correspondiendo a
la revisión durante el estudio, sin atribuir a esas comprobaciones un resultado
que no se haya observado.

## Recuperación de firmas en ejemplos de lectura

Una edición de un bloque `code` de lectura puede haber dejado dos manifiestos
de altas en perfiles distintos. Para recuperar la versión anterior, conserva
el ID, el ordinal de la adición, la dirección `storage` y el grupo
`progressPage`. En el bloque activo coloca el código histórico recuperado y
en la adición su firma histórica. Declara en `stateLayout.readingCodeRecoveries`
la lista ordenada de registros con `id` y `publishedBlock`. Este último es el
objeto completo que figuraba en la publicación inmediatamente anterior.

La herramienta contrasta los dos bloques completos con las firmas revisadas de
`native/core/reading_code_recovery_approvals.inc`. En la publicación de
recuperación solo admite cambios acreditados por ese lote y en revisiones
posteriores conserva la prueba. Windows reconoce el manifiesto histórico o el
publicado como un todo, y comprueba cada propietario, dirección y grupo al
abrir el catálogo y la lección.

Para reproducir U3L8, ejecuta
`python -B scripts/curriculum/reading_code_recovery_fixture.py --output-dir RUTA_QA`.
Las carpetas `published`, `original` y `repaired` contienen la publicación de
Git, la reconstrucción cotejada con las firmas guardadas y la candidata con su
procedencia, respectivamente. Antes de publicar, valida la candidata contra el
SHA publicado de la lección con las comprobaciones del procedimiento v2.

## Procedimiento v2 para Work

Usar el SHA publicado verificado, no un commit que ya contenga el mapa que se
quiere aprobar. El generador lee las versiones publicadas de los idiomas desde
Git en memoria. No necesita respaldos de lecciones, otra rama ni publicaciones
intermedias. Las modificaciones se guardan localmente; el usuario publica.

El plan es una lista con el formato de `current`. Los identificadores históricos
se derivan de sus índices originales desde cero: `page_0000`, `block_0000_0000`.
No se renombran al moverlos. Para un bloque nuevo, el plan incluye también el
identificador que Work elija. Su entrada de autoría en la lista de altas es:

```json
{
  "id": "ejecucion_original",
  "storage": {"page": 6, "block": 0},
  "progressPage": "page_0004",
  "block": {"type": "cpp_compiler", "initialCode": "PROGRAMA_DE_LA_ACTIVIDAD"}
}
```

El ejemplo sólo describe la forma de la entrada; Work define el programa,
objetivo y contrato real de la actividad. El `sha256` lo calcula la herramienta.
El índice reservado `6` sólo es válido si ninguna variante histórica tiene más
de seis páginas. Se comprueban los bloques añadidos con el validador completo.

```sh
python scripts/curriculum/stable_state_layout.py prepare RUTA_DEL_ASSET.json --locale es --base-ref SHA_PUBLICADO --plan plan.json --additions altas.json --output propuesta.json
python scripts/curriculum/stable_state_layout.py check RUTA_DEL_ASSET.json --locale es --base-ref SHA_PUBLICADO
python scripts/curriculum/stable_state_layout.py check-tree . --base-ref SHA_PUBLICADO
python scripts/curriculum/validar_json_programacion.py --base-ref SHA_PUBLICADO
python -m unittest discover -s scripts/curriculum -p "test_*.py"
```

`--additions` es opcional; `--plan` permite preparar y permutar en una operación.
El destino nuevo contiene la propuesta para incorporar al asset original; no es
un respaldo histórico. Después de incorporarla se ejecutan `check`, `check-tree`
y el validador contra el mismo SHA. Las puertas no acreditan ejecución Android.
No se deben generar archivos de traducción cuando no se esté traduciendo.

## Actividades dependientes en Windows

La propiedad raíz opcional `activityAfter` puede proteger un compilador o un
puzzle que recupera la implementación de una construcción anterior. Usa las
identidades estables de `stateLayout.current`, que pueden ser distintas del
campo `id` curricular del puzzle:

```json
"activityAfter": [
  {
    "activity": "puzzle_de_recuperacion",
    "requires": ["constructor_previo"]
  }
]
```

El ejemplo describe la relación, sin añadir esas identidades a ninguna lección.
`activity` admite `cpp_compiler`, `multiple_choice`, `fill_code`,
`output_prediction`, `order_code`, `drag_fill_code`, `inline_fill_code` o
`math_puzzle`. Cada identidad de `requires` debe ser un `cpp_compiler` con
`outputCheck` y debe estar antes del destino en el orden visual vigente, en la
misma página o en una anterior. Se necesitan todos los requisitos declarados.
No se admiten identidades desconocidas o repetidas, listas vacías, relaciones
consigo mismas ni dependencias hacia atrás que formen ciclos. Un puzzle no
puede actuar como requisito bajo este contrato.

Antes de cumplir el requisito, Windows protege el contenido y las acciones del
destino, incluidos su código, narración y accesibilidad. El selector y la
restauración de un marcador posterior respetan ese requisito y permiten volver
a la construcción pendiente. Al resolverla reaparece el puzzle original con
su respuesta e intento guardados; la relación no responde el puzzle ni concede
otro acierto. Un antiguo `correct=true`, una predicción o visitar una página no
acreditan la construcción. Un logro completo y comprobado del compilador sigue
las reglas de Windows: editar o recompilar no lo revoca; su reinicio explícito
vuelve a dejar pendiente el requisito y conserva los datos del destino.

Estas relaciones funcionan también sin `compilerPuzzlesRequired`: expresan la
dependencia pedagógica concreta, no la obligatoriedad global de todos los
compiladores de la lección. Si el destino es un puzzle, sus compiladores
requeridos directos y transitivos son puntos de detención del lector y del
avance hasta acreditar sus objetivos, aunque se omita esa propiedad. Una cadena
aislada de compilador a compilador conserva su comportamiento anterior. El
catálogo carga y valida las fuentes y la disponibilidad de estas relaciones,
manteniendo los conteos y respuestas históricos: un progreso antiguo no autoriza
mostrar el contenido protegido. `referenceAfter` conserva su contrato anterior:
sólo conecta un compilador comprobable con bloques posteriores `heading`,
`paragraph`, `note` o `code`; no se utiliza para esconder puzzles. Los
compiladores dependientes anteriores continúan usando la misma sintaxis.

Añadir o revisar `activityAfter` no modifica los bloques, respuestas, borradores,
origen, familia, direcciones ni pruebas editoriales. Las puertas de transición
siguen protegiendo todos esos datos. Las relaciones se declaran sobre el orden
visual validado después de mover un bloque, nunca sobre su dirección histórica
de almacenamiento. Las presentaciones archivadas en `retirementHistory`
conservan sus relaciones publicadas exactas y no se reescriben al proteger un
nuevo destino activo. Work incorpora las relaciones españolas en los JSON y
realiza su aceptación curricular; no se sincronizan traducciones ni se añaden
dependencias automáticamente a los assets.

## Retiro compatible en Windows

`stateLayout.retired` permite retirar del recorrido español un compilador
redundante y sus bloques de presentación. Las páginas y `current` contienen sólo
los bloques activos. La identidad retirada sigue perteneciendo a su origen o
alta y conserva íntegro su bloque en este archivo:

```json
{
  "id": "identidad_publicada",
  "page": "page_0004",
  "next": "siguiente_identidad_activa",
  "block": {"type": "cpp_compiler", "initialCode": "CODIGO_PUBLICADO_INTACTO"}
}
```

El ejemplo ilustra la forma, no un bloque curricular nuevo. `block` debe ser el
objeto completo de la versión publicada, con todos sus campos y valores.
`page` y `next` prueban la posición anterior; `next` es la primera identidad
posterior que sigue activa en esa página, o la cadena vacía si no existe.
Si esa identidad se retira después, se sigue su propio sucesor. No se admiten
ciclos, identidades duplicadas, identidades a la vez activas y retiradas ni
contratos nuevos bajo una dirección antigua.

La primera transición contrasta el archivo con el bloque publicado completo.
Después el archivo es acumulativo e inmutable: no se puede cambiar, borrar ni
reactivar una entrada bajo el mismo contrato. Se conservan `origin`, `family`,
las altas, sus direcciones y las pruebas editoriales. También se conservan los
datos históricos del estudiante; las respuestas y borradores archivados no se
convierten en aciertos de otra actividad. La persistencia fija además la firma
completa de cada entrada archivada y rechaza su eliminación o sustitución.

Los tipos retirables son `cpp_compiler`, `heading`, `paragraph`, `note` y `code`.
Esta autorización inicial corresponde a español. No habilita borrar puzzles,
cambiar su contrato ni modificar las traducciones. El lector y el catálogo usan
únicamente los bloques activos; una posición de lector archivada se resuelve
hacia contenido activo sin aplicar sus milisegundos a otra frase ni borrar el
registro histórico.

Cada lote nuevo añade una entrada inmutable a `retirementHistory`, con
`retired` (identidades retiradas por el lote, en el orden del archivo),
`current` (mapa visible anterior completo), `pages` (páginas anteriores completas,
incluidos todos sus bloques), `compilerPuzzlesRequired` (booleano efectivo anterior),
`referenceAfter` y `activityAfter` (relaciones anteriores exactas, o listas vacías).
El helper captura además `textSemantics`: el objeto completo anterior, incluidos
`rootFields` y los descriptores con `spans: []`, o `null` si no existía.
Los archivos antiguos de seis claves conservan su forma original.

Las nuevas capturas incluyen también `editorialPrefix: {count, sha256}`.
`count` es el número entero de aristas editoriales de la publicación capturada;
`sha256` autentica el objeto canónico
`{lessonId, locale, editorial: editorial[:count]}`. El generador toma ambos
valores del predecesor exacto, antes de retirar bloques. La puerta de transición
exige esos mismos valores en cada captura nueva; las capturas ya publicadas,
incluido su prefijo cuando existe, permanecen inmutables.

El generador captura estos valores antes de retirar bloques o cambiar relaciones.
La puerta de transición contrasta esa captura con la versión publicada; no permite
inventar texto anterior, marcas, orden, dependencias ni reglas de avance. Una
revisión de prosa simultánea conserva así el texto y la intención de lectura
que realmente estaban publicados.

Este archivo es procedencia histórica para verificar una lectura anterior; sus
bloques no crean controles, actividades ni narración nueva. El lector reconstruye
el guion con el mapa y las relaciones anteriores, comprueba su identidad y sólo
entonces busca un destino activo. Un editor que antes estaba oculto por una
dependencia no se incorpora por accidente al guion anterior. Se preserva el límite
de tres posiciones y ningún tiempo escuchado acredita otro audio. La persistencia
también fija estas capturas completas de forma acumulativa. Los retiros antiguos
sin `retirementHistory` siguen siendo válidos; su ausencia no permite inventar
una presentación anterior ni omitir la captura de un lote nuevo.

### Verificación de presentaciones intermedias

`validate_publication_transition(anterior, actual)` compara publicaciones v2
sin exigir un commit separado para cada presentación intermedia archivada.
Primero aplica `validate_transition`, que conserva su contrato estricto de un
salto. Si el historial se amplía y conserva exactamente las capturas anteriores,
reconstruye cada predecesor mediante su presentación completa y sus prefijos
acreditados de adiciones, revisiones editoriales y retiros.

Cada etapa parte del último documento verificado: no toma de la entrega final
metadatos contractuales ni presentaciones que todavía no existían. Valida el
documento reconstruido y cada enlace con las mismas guardas de una transición
ordinaria. Si falta el prefijo editorial autenticado, una captura está alterada
o una identidad ocupa una dirección ajena, la comparación se rechaza. Una
captura internamente consistente no sustituye la prueba de ambos enlaces.

`check_repository` y `align_for_previous_validation` usan esta comprobación
encadenada. Las operaciones de autoría mantienen `validate_transition` para
cada salto; no se modifican documentos ni datos del estudiante al verificarlos.

La API de autoría no escribe archivos ni deduce qué dependencias deben desaparecer:

```python
from scripts.curriculum import stable_state_layout as state

propuesta = state.retire(
    leccion_publicada,
    ["consigna_redundante", "editor_redundante"],
    activity_after=dependencias_activas_explicitas,
    reference_after=referencias_activas_explicitas,
    compiler_puzzles_required=True,
)
state.validate_transition(leccion_publicada, propuesta)
```

Las relaciones no pueden seguir apuntando al archivo retirado. El autor debe
preservar explícitamente las dependencias entre los intentos útiles y comprobar
la transición contra su referencia publicada habitual. El validador curricular
recupera los bloques archivados en sus coordenadas anteriores para seguir
verificando también su contrato; archivar no elude las guardas de código o
respuestas.

`compilerPuzzlesRequired` es un booleano opcional en la raíz de la lección,
independiente del archivo. Su ausencia conserva el flujo anterior; `true` activa
la obligatoriedad de los objetivos evaluables del compilador. Una publicación
que ya lo activa no puede desactivarlo silenciosamente. La propuesta concreta
de U1 debe integrar el retiro de las tres repeticiones y esta activación juntos;
el mecanismo técnico no modifica automáticamente ningún JSON del curso.

Este contrato y sus verificadores son de Windows. No acreditan soporte ni
ejecución de esta extensión en Android.

### Época de una captura después de un retorno

Un contrato puede cambiar de A a B y volver después a A conservando exactamente los bytes
originales. El hash del bloque no distingue la primera publicación de A de su
retorno posterior. Cuando una retirada de otro bloque captura esa lección,
Windows utiliza el prefijo editorial autenticado para reconstruir únicamente
las revisiones de casos y de orden que ya existían en ese momento.

La captura anterior a B no recibe sus logros ni guías históricas. La captura
posterior al retorno conserva el acceso a las ejecuciones auténticas de B,
aunque su editor visible vuelva a ser A. Esto no concede una ejecución nueva
ni cambia el primer caso obligatorio: cada recibo sigue perteneciendo a su
programa y contrato exactos. Las capturas antiguas sin prefijo conservan su
interpretación previa; no se les atribuye una época posterior por coincidencia
de hashes.

### Lecturas archivadas después de formatear código

Una retirada posterior de otro bloque puede capturar una lección que ya contiene
fuentes revisadas mediante `sourceFormatRevisions`. La captura conserva los
bloques completos, incluidos los espacios y saltos físicos que estaban publicados
en ese momento. Para comparar sus contratos, Python y Windows comprueban la
equivalencia léxica y proyectan únicamente los campos de fuente contra el archivo
autenticado del mismo propietario. La presentación histórica permanece intacta.

Cuando la fuente histórica utiliza un formato distinto del archivo original,
su bloque completo debe corresponder a un nodo exacto de la cadena editorial de
esa identidad. Conservar los mismos tokens no basta para inventar otra versión
histórica. También se mantienen los controles de respuestas, oráculos, rutas de
proyecto, relaciones y capturas acumulativas. Una lectura anterior a una ampliación
autenticada conserva la versión que realmente existía entonces; la fuente ampliada
posterior no sustituye ese programa previo.

Windows conserva además las fuentes y los fragmentos originales necesarios para
las claves de los borradores, objetivos y respuestas de las lecturas archivadas.
El código visible del archivo histórico mantiene sus bytes publicados. El mismo
contrato se comprueba en la carga completa de la lección y en la carga de progreso.

El plan de retiro sigue sujeto a los propietarios admitidos por cada contrato.
Un bloque `code` o `cpp_compiler` que ya tenga `sourceFormatRevisions` puede
retirarse mediante la misma operación `retire()`. Su archivo original completo
permanece bajo la identidad histórica; `retired.block` conserva exactamente la
última presentación publicada, incluidos sus saltos físicos y sus guías. Antes
de aceptar el retiro, Python y Windows comprueban la equivalencia léxica,
proyectan sólo las fuentes para contrastar el contrato original y verifican
la cadena editorial y la captura de lectura correspondientes.

Windows conserva las fuentes originales de ese editor retirado al resolver
sus borradores, objetivos y recibos históricos. Un diagnóstico de compilación
formateado se carga con su fuente original autenticada; no se reinterpreta como
un objetivo nuevo. El propietario deja de crear controles y obligaciones
activas, pero sus datos y lecturas anteriores permanecen disponibles. Cambiar
tokens, archivos, respuestas, casos, identidad o procedencia sigue rechazado.
Los propietarios con revisiones cerradas de compilador, de casos o de tarjetas
conservan sus requisitos propios de actividad; esta ampliación no los retira.

### Marcado semántico de las lecturas retiradas

`retire()` archiva el mapa semántico anterior y retira del mapa de la raíz
únicamente los campos de los propietarios que dejan el recorrido activo.
Conserva los campos de los demás bloques, el título, el orden de los descriptores
y un objeto explícitamente vacío si ya existía. No altera las cadenas, los
fragmentos marcados, sus roles ni sus intenciones de narración. Work utiliza la
misma API de retiro y valida la transición contra la publicación anterior.

Cada captura valida sus marcas contra sus propias páginas e identidades. El
SHA-256 se calcula sobre el campo histórico exacto; se mantienen los controles
de rutas públicas, duplicados, rangos UTF-16, caracteres Unicode, roles e
intenciones. Cuando la captura contiene `textSemantics`, el bloque completo
de cada propietario retirado en ese lote debe coincidir con su entrada en
`retired`. Los campos del bloque archivado se recuperan exclusivamente de ese
lote, sin tomar marcas de otra versión ni de otro propietario.

Las capturas son acumulativas e inmutables. Una corrección editorial o un cambio
posterior de marcado en un bloque que sigue activo no modifica el descriptor
capturado antes del retiro. Tampoco se reconstruyen las marcas históricas a
partir de sus coincidencias con el texto actual. La ausencia de la clave en un
archivo antiguo significa que no se archivó esa información; `null` documenta
que la publicación capturada no tenía mapa semántico. No se rellena ninguno de
esos casos con el mapa actual.

Windows carga las mismas marcas históricas en el lector completo y en el
catálogo de progreso. Al reconstruir las regiones de lectura admitidas, utiliza
los campos históricos exactos y conserva el marcado al componer la
retroalimentación. La identificación del guion incluye esa semántica, de modo
que una pausa anterior sólo se recupera bajo el contrato de lectura que le
corresponde. Esta reconstrucción no crea respuestas, actividades ni audios, y
mantiene las reglas existentes de destino activo y conservación de datos.

## Lectura y alcance de la recuperación

El acceso Windows también conserva qué páginas se han visitado, sin confundir
esa llegada con resolver una actividad o escucharla. En mapas v1/v2 se reutilizan
los conjuntos `_read_pages_...` y `_read_blocks_...`, autenticados por la misma
familia. La identidad en `_read_pages_...` conserva la visita y permite volver a
esa página aunque se añadan o trasladen bloques que todavía no tienen cobertura.
La cobertura actual exige además que consten todos sus bloques visibles en
`_read_blocks_...`. Preparar o importar el estado y consultar el acceso no
incorporan los bloques nuevos a ese conjunto ni mueven el marcador de una página
visitada. Entrar efectivamente en una página registra los bloques presentes sólo
en esa página.

Una primera llegada sólo se admite hasta la primera página todavía no visitada
y con las puertas de ejercicios satisfechas. Las páginas visitadas posteriores
siguen disponibles para revisión, sin inventar visitas intermedias. Finalizar
exige haber visitado todas las páginas y completar sus puzles y editores
obligatorios. El texto nuevo en una página ya visitada queda pendiente de lectura
y no revoca la finalización si se cumplen esos requisitos, tanto al guardar como
al recargar, reabrir o restaurar el estado. Las actividades pendientes siguen
controlando la entrada y el avance; conservar una visita no equivale a resolverlas.

Para lecciones sin mapa se guarda únicamente la frontera máxima de llegada en
`learning_progress/lesson_<id>_reached_page_v1_<locale>`. Volver atrás no reduce
esa frontera. Al adoptar un mapa, el marcador posicional histórico válido y esa
frontera se proyectan mediante `origin`, conservando los conjuntos ya existentes.
No se usan respuestas, porcentajes, `completed` ni marcadores de audio para
fabricar visitas nuevas. Los marcadores futuros se conservan aunque el acceso
se acote; no se borran para imponer la secuencia ni se exige reproducir audio.

El lector sigue usando tres posiciones recientes, incluidas las finalizadas,
y pausa liberando `MediaPlayer`. El orden nuevo no cambia el audio ni su caché.
Un bloque añadido no hereda lectura ni crédito de retroalimentación antigua.

Las posiciones con identidad estable pueden seguir al mismo bloque y audio
cuando cambian otras partes de la página. Una posición muy antigua sólo contiene
la huella de la página completa, segmento y desplazamiento. Si también cambia
su texto hablado, los hashes no permiten reconstruir el guion anterior: se
conserva ese registro sin aplicarlo a otro audio ni inventar milisegundos. Para
una página hablada intacta se puede verificar el guion de origen y recuperar
exactamente su pausa después de moverla. Los lotes de retiro con
`retirementHistory` aportan la presentación publicada verificable descrita arriba;
fuera de ese contrato no se inventa ni conserva una copia alternativa de la
lección para sortear la falta de procedencia. La política de posiciones se mantiene.

## Compatibilidad de herramientas v1

La API v1 y su opción `--previous` permanecen compatibles para las herramientas
que ya disponen de un documento anterior verificado. No se deben crear ni
conservar respaldos históricos para adoptar v2: se utiliza el procedimiento
anterior con `--locale` y `--base-ref`, que también admite un origen v1 publicado.

`check-tree` exige `--base-ref`, lo resuelve una vez a un commit y compara los
mapas con ese árbol. Detecta lecciones o mapas retirados y familias incompatibles.
El validador curricular exige la misma referencia explícita cuando hay metadatos
de estado actuales o en el HEAD local. Un commit local posterior no reemplaza
el SHA publicado usado como referencia.

El generador no consulta la red. Obtener y comprobar el HEAD remoto corresponde
al flujo de integración. Si otro trabajo publica antes de terminar, hay que
revisar el nuevo HEAD, integrar sin perder sus cambios y repetir las comprobaciones
afectadas contra esa nueva referencia. No se deben aprobar los cambios tomando
como base el propio origen regenerado que se está intentando verificar.

## Qué debe comprobar la verificación

La prueba de actualización directa debe empezar con preferencias de la versión
posicional anterior y cargar la lección ya reordenada con su mapa. Debe comprobar
por separado respuestas correctas e incorrectas, borradores de código, entrada
estándar, proyectos, intentos y progreso de lectura. Debe incluir movimientos
entre páginas, cambio de idioma, segundo reordenamiento, reinicio de la app y
reinicio explícito de la lección. Las direcciones originales se siguen usando;
no se necesita copiar, borrar ni redistribuir los datos para aplicar la permutación.

Las pruebas Python acreditan el contrato, el generador y las transiciones de
archivos. Las pruebas Kotlin de host acreditan solo lo que ejecutan en JVM. Una
compilación Gradle de la app o del APK de pruebas acredita compilación, no
ejecución. Solo una ejecución instrumentada en Android acredita las operaciones
de Android que efectivamente probó. El informe de una publicación debe mantener
separadas esas evidencias y declarar cualquier prueba en dispositivo pendiente.

## Objetivos de diagnóstico intencional en Windows

`cpp_compiler.compileCheck` incorpora un objetivo a los cinco editores de fuente
única de U9 y a los doce multifichero de U6. Sus ubicaciones y valores de
`diagnostic` figuran en `docs/CPP_OUTPUT_CHECK.md`. No autoriza cambios
generales de fuentes, respuestas, propietarios o mapas.

El bloque inicial completo conserva `type` e `initialCode` exactamente como se
publicaron. Los diecisiete fingerprints anteriores y sus parejas lección/identidad
forman el contrato cerrado. `compileCheck` declara `diagnostic` y opcionalmente
`explanation` no vacía. No se combina con `outputCheck`, `initialStandardInput`
o `cmake`. Los cinco de U9 no admiten `projectFiles`/`sourceFiles`; los doce de
U6 exigen sus archivos y selección originales, incluidos los fallos de enlace.
Origen, familia, coordenadas, IDs, respuestas, borradores y traducciones no se
regeneran ni trasladan.

`add_compile_check(document, identity, explanation=None)` de
`scripts/curriculum/stable_state_layout.py` devuelve una propuesta independiente
con el objetivo revisado y una prueba editorial completa del bloque anterior
al actual. No escribe assets; exige el mapa v2 español existente y el editor
activo exacto. Es idempotente y no sobrescribe una explicación publicada. Para
revisar después una guía se usa la revisión editorial general, no se vuelve a
incorporar el diagnóstico. Work
también puede añadir el contrato al documento y usar `prepare_v2` con la lección
y la familia publicadas; la explicación puede entrar en esa misma transición,
sin un paso intermedio artificial. Validar transición y traducciones antes de
integrar.

La proyección de estado elimina sólo un `compileCheck` validado cuyo bloque
anterior coincide íntegramente con el hash revisado: conserva el contrato del
borrador histórico sin confundirlo con el objetivo nuevo. La validación exige
lección, identidad, idioma y procedencia editorial correctos también en bloques
retirados y presentaciones históricas. `referenceAfter` y `activityAfter` admiten
el objetivo con las mismas reglas de orden de los objetivos de stdout; no se
crean relaciones nuevas automáticamente.

Las transiciones no pueden retirar, sustituir o debilitar un `compileCheck`
publicado. Su `explanation` sí admite la revisión editorial pública descrita
abajo, sin cambiar `diagnostic` ni la fuente. Un retiro explícito conserva el
bloque completo. Incorporar después
el objetivo no reescribe una presentación histórica anterior a él.

Windows mantiene en `learning_progress` el pin
`lesson_<lessonId>_state_compile_checks_v1_<locale>` con identidad de editor,
objetivo y SHA-256 de la fuente inicial para objetivos activos y archivados.
Adopción y comprobaciones son atómicas: metadatos o recibos incompatibles no
reemplazan datos anteriores. El pin impide aceptar después un contrato retirado
o cambiado bajo la misma identidad, incluso al cargar un asset anterior. Es
procedencia interna, no un campo de autoría ni otra base de progreso.

Las pruebas acreditan el objetivo y el programa capturados de la compilación
nueva. Un acierto antiguo o importado desde Android no prueba el rechazo
semántico; se conservan los datos y código sin fabricar recibos Windows.
Reiniciar actúa sólo sobre esa actividad. La integración y aceptación visual,
interactiva y de escucha de Work siguen siendo verificaciones independientes.

## Guías del compilador y contrato ejecutable en Windows

Las guías `outputCheck.cases[i].explanation`,
`outputCheck.cases[i].reviewFeedback` y `compileCheck.explanation` pertenecen a
la presentación editorial. `prepare_v2` y la validación de transición permiten
añadirlas o revisarlas mediante las aristas completas antes/después, conservando
familia, propietario, origen y direcciones. No hay una autorización por frase ni
una lista de hashes de redacciones permitidas.

`without_compiler_guidance` retira únicamente las dos propiedades de guía de cada
caso y la explicación de `compileCheck` para comparar el contrato ejecutable.
Conserva `diagnostic`, fuentes, selección, configuración, entradas, casos y su
orden, esperados, objetivos CMake, stderr y retorno. Los permisos cerrados de
ampliación de casos o de representación CRT siguen validándose por separado;
la revisión de guías no los sustituye ni amplía.

La proyección de estado mantiene compatible un recibo válido cuando cambia sólo
la explicación. El getter nativo de guía actual autentica ese recibo y el
propietario v2 antes de seleccionar el campo tipado de un objetivo de un solo
caso o de diagnóstico. Los objetivos de varios casos y los datos anteriores sin
esa procedencia conservan su tratamiento previo. Una última revisión incorrecta
no se oculta con el acierto histórico. No se reescribe el recibo ni se simula una
ejecución nueva para actualizar una guía.

En los archivos históricos de diagnóstico se conserva además la procedencia del
bloque completo en su cadena editorial, para su mismo propietario. La igualdad
del contrato ejecutable no autoriza inventar una presentación histórica. Los
retornos y archivos de retiro conservan los objetivos existentes y las guardas
de identidad; no deben eliminar `compileCheck` al comparar sólo sus guías.

La recuperación del lector autentica el guion anterior completo y sus campos de
origen. Si cambia una guía acreditada, vuelve a su inicio sin conceder una
escucha ni conservar un desplazamiento sobre palabras diferentes. Los pasajes
compatibles conservan sus posiciones dentro de los tres marcadores existentes;
no se crea una cuarta entrada ni se inventa texto histórico a partir de un hash.

Los retornos intencionales U12L13 y U12L26 y la representación CRT revisada de
U12L20 se describen en [CPP_OUTPUT_CHECK.md](../CPP_OUTPUT_CHECK.md). Sus objetivos
nuevos requieren recibos de ejecución propios; un logro de stdout anterior no
prueba un código de salida distinto ni una condición nueva.

## Autoría explícita de texto público en Windows

`textSemantics` es un objeto opcional **en la raíz de la lección**. Admite
`version: 1`, `fields` obligatorio y `rootFields` opcional. Las entradas de
`fields` requieren el `stateLayout` v2 existente y válido; cada una declara
exactamente:

| Campo | Contrato |
| --- | --- |
| `block` | Identidad estable del bloque visible en `stateLayout.current`; no una posición ni un ID nuevo. |
| `path` | JSON Pointer canónico, relativo al bloque original, de un texto público admitido. |
| `sourceSha256` | SHA-256 hexadecimal minúsculo de los bytes UTF-8 exactos de ese campo. |
| `spans` | Fragmentos ordenados, sin solaparse: `start`, `end`, `text`, `role` y opcionalmente `reading`. |

`rootFields` permite anotar los textos propios de la lección, sin inventar un
bloque. Cada entrada contiene exactamente `path`, `sourceSha256` y `spans`, con
las mismas reglas de fuente, límites, roles e intención. La ruta admitida es
`/title`, relativa a la raíz. Un descriptor del título no cambia la cadena,
su identidad ni las direcciones de los ejercicios. Una lección anterior sin
`stateLayout` puede usar `fields: []` y `rootFields`; esto no crea un mapa de
estado ni permite declarar propietarios de bloques inexistentes.

`start` es inclusivo y `end` exclusivo, contados en unidades UTF-16 del texto
original, antes de ocultar delimitadores, convertir CRLF o añadir un veredicto.
`text` debe coincidir exactamente con esa selección; un rango no puede partir
un carácter representado por un par sustituto. No se recortan espacios, cambian
escapes ni normalizan acentos al obtener el hash. Se rechazan campos repetidos,
propietarios ajenos, rutas internas, hashes obsoletos, rangos desordenados y
propiedades desconocidas. El límite es 8 MiB por fuente y 100000 campos o
fragmentos por lista.

Un descriptor hace **explícito todo su campo**: los huecos son prosa natural,
también con `spans: []`. No reciben clasificación técnica por proximidad. Un
campo sin descriptor mantiene la compatibilidad anterior. El autor decide los
límites y el significado; el motor usa las paletas y fondos existentes.

| `role` | Presentación e intención predeterminada (`reading: "auto"`) |
| --- | --- |
| `prose` | Prosa, sin fondo de referencia; lectura natural. |
| `cpp` | Sintaxis y paleta C++; fondo de referencia y lectura técnica. |
| `string` | Tinta vigente de cadena C++; fondo de referencia y lectura técnica. |
| `data` | Dato literal con tinta neutra y fondo de referencia; lectura natural. |
| `output` | Salida o resultado con tinta neutra y fondo de referencia; lectura natural. |
| `math` | Expresión matemática con su proyección y lectura matemáticas. |
| `citation` | Cita bibliográfica, sin fondo técnico ni clasificación C++ de sus números; lectura natural. |

`reading` cambia la intención de voz, no el rol visual:

- `auto` usa la regla de la tabla.
- `natural` conserva prosa y puntuación natural. Un rótulo `Total: 7` no añade la
  locución «dos puntos» por estar marcado como salida.
- `technical` utiliza la lectura de código; es apropiada cuando se analiza la
  notación técnica, no para convertir toda salida en operadores.
- `characters` nombra cada carácter literalmente, incluidas mayúsculas/minúsculas,
  espacios, controles y signos, manteniendo los rangos de origen. Sirve también
  para signos de un formato de datos sin darles tinta de operador. Los caracteres
  sin nombre disponible usan su código Unicode; no es un campo de transcripción
  fonética libre.

Por ejemplo, una cadena citada del código puede ser `string`; la misma palabra
citada como salida es `output`. Una conjunción de la prosa sigue siendo prosa.
La puntuación que queda fuera del fragmento no hereda su tinta, fondo ni lectura
técnica. Las referencias pendientes de lectura se muestran grises; después de
leerse recuperan su tinta contextual. El fondo neutro conserva el mismo color,
límites y dimensiones en ambos estados. Las citas completas deben delimitarse
como `citation`, incluidos sus localizadores; no se marcan sus años como datos
del programa.

### Campos admitidos

La lista exacta está centralizada en
`scripts/curriculum/text_semantics.py::public_text_fields` y se contrasta en los
cargadores nativo y JVM. Entre los campos disponibles están:

- `heading`, `paragraph`, `note`: `/text`.
- `image`: `/alt` y `/caption` si está presente. Son regiones independientes,
  aunque sus textos coincidan; `/src` e `/imageId` no son texto anotable.
- Actividades ordinarias: `/question`, `/explanation`, opciones de selección
  `/options/i` y las formas públicas existentes de `/reviewFeedback`.
- Compiladores: `/compileCheck/explanation`,
  `/outputCheck/cases/i/explanation` y
  `/outputCheck/cases/i/reviewFeedback/j/text`.
- Actividades matemáticas: pregunta, feedback, textos/fórmulas y celdas de texto
  de representaciones compatibles, instrucciones, tarjetas ricas, etiquetas,
  unidades y segmentos fijos de los campos compatibles. Los paths conservan
  sus índices reales de representación, respuesta y componente; no se aplanan.

No son campos públicos anotables los programas editables, respuestas correctas,
esperados de stdout, entradas de prueba, IDs, configuraciones internas, etiquetas
Canvas/GDI ni las opciones del desplegable. Las guías de esas opciones sí pueden
ser públicas por su ruta admitida. No añadir etiquetas o paths porque se parezcan
a los de otra interacción; consultar el inventario real.

La retroalimentación matemática se compone de varios orígenes posibles. Si se
marca uno, se deben declarar todos los orígenes públicos de su grupo que devuelve
`feedback_origins`, incluidos los vacíos de marcas cuando sean prosa. Esta regla
no obliga a marcar toda la lección ni a igualar las frases de distintos campos.

### Preparación de marcas y conservación

Los helpers no escriben los assets ni alteran mapas. Desde la raíz del proyecto,
con una lección v2 ya cargada en `document`, se prepara la selección desde su
fuente exacta:

```python
from scripts.curriculum.text_semantics import make_field, public_text_fields, select, validate

owner = "block_0000_0001"  # identidad ya existente del bloque elegido
block = document["pages"][0]["blocks"][1]
source = public_text_fields(block)["/text"]
span = select(source, "Total: 7", "output", reading="natural")
field = make_field(document, owner, "/text", [span])
```

El fragmento debe existir en ese campo. Si se repite, `select` exige `occurrence`
desde uno, sin escoger silenciosamente una coincidencia. Work incorpora el
descriptor a `document["textSemantics"] = {"version": 1, "fields": [...]}`,
conservando los otros descriptores existentes, y ejecuta `validate(document)`
además de la transición y el validador curricular habituales. El ejemplo prepara
una entrada; no autoriza sustituir la lista completa ni regenerar el origen.

Para el título, `make_root_field(document, "/title", spans)` prepara la misma
forma exacta sin propiedad `block`. Work incorpora esa entrada en
`textSemantics.rootFields`, conservando `fields` y los demás descriptores.
`validate` comprueba el conjunto completo y conserva su resultado histórico de
propietarios de bloques; `validate_root_fields` devuelve por separado los
descriptores de la raíz. `public_lesson_text_fields` enumera sus rutas admitidas.
Los preparadores y validadores de transición conservan estas marcas como
presentación, sin regenerar las huellas o la familia histórica.

Las marcas son presentación; no cambian respuestas, programas o huellas de
estado. Si cambia el texto público, se conserva la cadena editorial del bloque
y se actualizan su fuente, hash y rangos. La lectura inmediata y la anticipada
consumen la misma proyección y el modo efectivo del componente. Las guías
marcadas del compilador se anticipan con el veredicto/separador de la revisión,
sin extraer oráculos ni mostrarlas antes de responder.

La identidad de fuente sigue siendo propietario y path, no la igualdad de
frases. Al recuperar lectura anterior, el motor comprueba la prueba del guion
completo antes de reutilizar audio o posición. Una pronunciación distinta no
hereda desplazamiento ni escucha de la anterior. La validación de estas marcas
acredita estructura, límites y fuentes; no sustituye la revisión de significado
de Work ni la observación visual y escucha durante el estudio del usuario.



## Nueva edición de un curso con progreso independiente en Windows

Esta operación sirve cuando el usuario autoriza rehacer un curso y los objetivos
anteriores deben comenzar pendientes. La autorización vigente corresponde a
Programación 1 en español. Habilitar el mecanismo no publica contenido nuevo ni
reinicia por sí solo un perfil: Work prepara y publica la nueva edición.

Una edición tiene unidades y lecciones con identidades curriculares nuevas. Las
respuestas, intentos, borradores y posiciones de lectura continúan usando el
mecanismo normal de almacenamiento, pero bajo esas identidades nuevas. Los
archivos anteriores permanecen donde estaban, fuera del índice activo. No se
copian a otra carpeta histórica, no se borran y no se convierten sus aciertos en
aciertos de objetivos nuevos. Los demás cursos, preferencias generales,
proyectos y grabaciones conservan sus ubicaciones. Un audio compatible puede
reutilizarse sin acreditar la escucha del nuevo curso.

Al comprobar o reiniciar un conjunto de lecciones de la edición activa, el
catálogo rechaza identidades incompletas y combinaciones de generaciones o
idiomas distintos del mismo curso. La validación se realiza antes de modificar
el estado; dos unidades de una misma edición sí pueden comprobarse juntas.
Los recibos históricos del curso no se borran al reiniciar solamente la nueva
edición.

### Descriptor y nombres

El índice de curso, cada índice de unidad activo y cada lección activa llevan
exactamente el mismo objeto:

~~~json
"courseEdition": {
  "version": 1,
  "courseId": "cpp_fundamentals",
  "locale": "es",
  "id": "programar_desde_cero_2026",
  "generation": 1
}
~~~

`version` identifica este contrato. `generation` empieza en 1 y aumenta
exactamente una unidad al publicar otra edición. La ausencia del descriptor
identifica el contenido histórico. Una edición publicada no puede volver a esa
ausencia, bajar su generación, saltar generaciones ni cambiar su descriptor
dentro de la misma generación. Su `id` descriptivo debe diferir del de la edición
inmediatamente anterior. Reutilizar un nombre descriptivo de una edición más
antigua no reutiliza su estado, porque la generación forma parte de los IDs.

`courseId` utiliza de 1 a 256 caracteres ASCII alfanuméricos, guion o guion bajo,
sin la secuencia reservada `__edition_`. El `id` descriptivo utiliza esos mismos
caracteres, entre 1 y 64, y no puede ser `legacy`. La generación es un entero de
1 a 1 000 000; `true`, decimales y exponentes no representan enteros válidos para
este campo. `locale` identifica el recurso realmente escrito: `es`, `en` o `fr`.

La forma de las identidades es:

~~~text
Unidad:  <courseId>__edition_<locale>_<generation>__<nombreUnidad>
Lección: <courseId>__edition_<locale>_<generation>__<nombreUnidad>__<nombreLeccion>
~~~

Los nombres de unidad y lección tienen entre 1 y 128 caracteres ASCII; empiezan
y terminan con letra o cifra, admiten guion y guion bajo interior y no contienen
`__`. La identidad completa tiene como máximo 256 caracteres. Esta separación
permite conservar las reglas de rutas del cargador y evita confundir dos
divisiones distintas de un mismo nombre.

Por ejemplo, para la primera edición española:

| Recurso | Ejemplo |
| --- | --- |
| ID de unidad | `cpp_fundamentals__edition_es_1__inicio` |
| Carpeta de unidad | `edition_es_1__inicio` |
| Índice de unidad | `unit_edition_es_1__inicio.json` |
| ID de lección | `cpp_fundamentals__edition_es_1__inicio__primer_programa` |
| Archivo de lección | `lesson_primer_programa.json` |

Estos nombres son ejemplos de la capacidad, no una organización curricular
impuesta. Work decide los nombres, el orden, los programas y la práctica. El
índice `course_cpp_fundamentals.json` conserva el ID del curso; sus entradas
activas pasan a las unidades de la edición actual. Las unidades históricas
permanecen como recursos existentes, sin entradas activas en ese índice.

El cargador comprueba la coincidencia del descriptor, la identidad y la ruta en
los tres niveles. En Windows, la carga completa, la proyección de progreso y
el catálogo comparten la comprobación física de las rutas de ediciones
activas: índices de curso y unidad, lecciones y sus carpetas intermedias
deben estar libres de enlaces simbólicos y uniones de directorio, aunque los
bytes coincidan con la publicación original. El cargador directo verifica
también los ancestros de `content`, hasta la raíz física del volumen: un
enlace en el directorio de instalación o en el perfil QA no puede ocultarse
por estar situado fuera de esa carpeta. La comprobación usa rutas Win32
extendidas y no resuelve enlaces previamente.
El catálogo comprueba el recurso hijo antes de consultar su identidad
almacenada en caché; la proyección de progreso también vuelve a comprobar
la ruta antes de reutilizar metadatos con la misma fecha y tamaño.
Estas comprobaciones y las aperturas nativas de los JSON utilizan las rutas
Win32 extendidas, como el almacenamiento del proyecto. Así, un directorio
profundo o identificadores extensos no deben producir un rechazo falso por
`MAX_PATH`. La regresión `physical_edition_long_paths` crea un árbol QA de
más de 260 caracteres y comprueba atributos, lectura completa de la lección,
proyección de progreso, índices activos y rechazo de un recurso inexistente.
La prueba requiere ejecución real en Windows antes de acreditarse.
`native.course_edition` reproduce enlaces reales de índice de curso,
índice de unidad, archivo de lección, carpeta de unidad y directorio
superior a `content` en árboles QA aislados, después de poblar las cachés
con rutas originales válidas. Para cada enlace intenta primero el modo
Developer Mode y, si no está habilitado, el modo Win32 ordinario que puede
estar autorizado a una cuenta elevada. El registro indica exactamente cuántas
de las cinco variantes se ejecutaron realmente. Si ninguno de los dos modos
permite crear el enlace, informa `SKIP` para ese caso y no lo declara acreditado.
La comprobación de los recursos históricos
durante publicación sigue siendo una obligación separada de la carga nativa.
La navegación también valida las identidades de edición antes de
consultar el recurso. Si una ubicación guardada contiene una generación
malformada, un idioma inexistente o un nombre de unidad o lección inválido,
se recupera el ancestro publicado más cercano sin reutilizar el índice
numérico anterior ni modificar el progreso.

Una edición española no toma silenciosamente una unidad o lección inglesa,
francesa o histórica como respaldo. Los recursos EN/FR anteriores permanecen
sin editar; sus familias y su edición no se atribuyen a las lecciones españolas
nuevas.

### Preparar una lección nueva

1. Verificar la publicación de referencia de la rama que se esté editando.
2. Redactar el índice de curso con el descriptor y sus unidades nuevas. Redactar
   los índices de esas unidades con el mismo descriptor y sus lecciones.
3. Crear cada lección en su ruta nueva con el ID correspondiente. El documento
   contiene sus páginas, bloques y relaciones actuales, sin un `stateLayout`
   anterior. No tomar el mapa de otra edición ni regenerarlo dentro de un
   archivo ya publicado.
4. Ejecutar `prepare-edition` sobre esa fuente nueva. La acción autentica el
   curso publicado en Git, comprueba su generación, verifica la referencia del
   índice de unidad y exige que la ruta y el ID de lección sean nuevos.
5. Revisar el resultado generado e incorporarlo únicamente al archivo nuevo
   correspondiente. Repetir la preparación para las demás lecciones de la
   edición.

La acción admite que otras lecciones nuevas estén todavía en redacción. Esa
tolerancia solo corresponde a la preparación: la validación de publicación
exige que todas las lecciones activas estén completas.

Ejemplo completo de preparación, desde PowerShell en el PC Windows, cuando Work
ya haya redactado el índice y la fuente nueva del ejemplo:

~~~powershell
$ErrorActionPreference = 'Stop'
Set-Location 'E:\Projects\LearnGameAndEngineDev-Work'

$published = & git ls-remote --exit-code origin refs/heads/main
if ($LASTEXITCODE -ne 0 -or -not $published) {
    throw 'No se pudo identificar la publicación actual de main.'
}
$baseCommit = ($published -split '\s+')[0]
& git cat-file -e ($baseCommit + '^{commit}')
if ($LASTEXITCODE -ne 0) {
    throw 'Incorpora primero esa publicación con el flujo de actualización autorizado.'
}

$qaDirectory = 'C:\LGAED-QA\course-edition-authoring'
New-Item -ItemType Directory -Force -Path $qaDirectory | Out-Null
$source = '.\app\src\main\assets\content\es\programming\cpp_fundamentals\edition_es_1__inicio\lesson_primer_programa.json'
$prepared = Join-Path $qaDirectory ('lesson_primer_programa-' + [guid]::NewGuid().ToString('N') + '.json')

python .\scripts\curriculum\stable_state_layout.py prepare-edition $source --locale es --base-ref $baseCommit --output $prepared
if ($LASTEXITCODE -ne 0) {
    throw 'La lección nueva no quedó preparada.'
}
Write-Output "Resultado para revisar e incorporar a la fuente nueva: $prepared"
~~~

El bloque lee Git y la fuente; crea únicamente el resultado nuevo en QA.
`--output` utiliza creación exclusiva y rechaza un archivo que ya exista.
Antes de preparar, el comando comprueba que la lección seleccionada y los
índices de curso y unidad sean archivos físicos, sin enlaces simbólicos ni
uniones de directorio en sus ancestros. Conserva la ruta solicitada hasta
terminar esta comprobación: resolver un enlace antes la ocultaría. Las mismas
restricciones se aplican al validar la publicación. La regresión aislada de
`native.course_edition_authoring` cubre la preparación ante esos alias y
comprueba que el rechazo no cambie las fuentes.
No modifica el original, el índice de Git, una rama ni datos del estudiante.

La función equivalente para generadores de autoría y fixtures es
`course_edition.prepare_edition_lesson(document, descriptor)`. Devuelve una
copia y valida sus relaciones. Sus páginas reciben `page_0000`, `page_0001`,
etcétera; los bloques reciben `block_0000_0000`, `block_0001_0000`, etcétera.
Se pueden declarar relaciones como `referenceAfter` con esas identidades antes
de preparar la fuente; el resultado completo se valida después de construir el
mapa. La función pura no sustituye la autenticación del árbol contra Git que
realizan la CLI y la puerta de publicación.

El mapa v2 inicial describe literalmente esa nueva fuente. Su familia contiene
solo el locale de la edición y su SHA corresponde a la fuente inicial con el
descriptor incluido, excluyendo únicamente `stateLayout` y el overlay validado
`textSemantics`, como en las demás primeras entregas v2. No inventa revisiones,
retiros ni adiciones anteriores. Después de publicar esa fuente se aplican las
reglas ordinarias de autenticación, revisión y conservación de su propia
edición. `prepare-edition` rechaza volver a preparar una ruta ya publicada.

### Copias exactas con objetivos ya revisados

Las lecciones históricas que contienen diagnósticos, opciones, etiquetas
matemáticas o comprobaciones revisadas pueden conservar esos objetivos bajo
una identidad nueva. Para preparar esta copia, se entrega a
`course_edition.prepare_edition_lesson(document, descriptor,
source_document=original, source_path=published_path)` el documento candidato
sin `stateLayout`, con su ID nuevo, y la lección histórica completa, incluido
su mapa v2. `published_path` es la ruta relativa de ese recurso en Git.

El resultado incorpora `courseEditionSource` con `version: 1`, `sourcePath`,
`sourceDocumentSha256` y `document`. La huella SHA-256 corresponde a la
representación canónica del documento completo; `document` conserva el original
que la produjo. La fuente debe ser una lección histórica válida, sin edición
ni procedencia anidada. La copia conserva todo su contenido salvo `id`,
`courseEdition`, `courseEditionSource` y `stateLayout`.

En estas copias se conservan las etiquetas locales de páginas y bloques de
`stateLayout.current` del original, incluidas las usadas en `referenceAfter`
y otras relaciones. Se reconstruyen las coordenadas actuales, las huellas de
los bloques completos y una familia propia. El mapa nuevo no incorpora las
adiciones, revisiones ni archivos de estado históricos. Las claves efectivas
incluyen el ID nuevo de la lección: respuestas, entradas, borradores, logros,
pausas y referencias comienzan pendientes aunque el original esté completado.

La publicación autentica la prueba contra el recurso real de la base Git y
exige conservar sus bytes históricos en una ruta física. Origen y destino
deben pertenecer al mismo idioma, categoría y curso. Un documento y un checksum
coherentes entre sí no sustituyen ese cotejo. La CLI `prepare-edition` admite
un candidato con esta prueba completa y realiza la misma autenticación.
El cargador Windows valida el original con sus contratos vigentes y compara
el contenido copiado; no relaja los reconocedores de las lecciones históricas.

**Límite de la versión 1:** admite la copia exacta y su republicación sin
cambios. Una revisión propia de contenido, formato, orden, retiradas o historial
de esta copia se rechaza; requiere una capacidad posterior de revisión
compatible. Esta restricción se refiere a `courseEditionSource`, no a las
lecciones de nueva autoría preparadas sin esa prueba.

La regresión `native.edition_source` prepara un catálogo QA con las 18
lecciones afectadas y 41 propietarios, monta las copias con sus identidades
nuevas y compara evaluaciones reales, persistencia y rechazo de alteraciones.
El proveedor conserva los originales autenticados por commit, blob y SHA-256.
`native.edition_source_authoring` comprueba preparación y procedencia, y
`native.edition_source_legacy` mantiene las regresiones de edición y contratos
especiales. El worker matemático QA usa el protocolo y las fuentes reales,
con dependencias aisladas y sin cambiar el runtime ni los modelos del producto.

### Publicación y comprobación

Publicar conjuntamente el índice de curso, los índices de unidad y todas las
lecciones activas de la nueva edición. La frontera de edición exige rutas e IDs
nuevos y conserva literalmente todos los recursos anteriores del curso bajo su
directorio, salvo su índice de curso actualizado. La conservación exige también
rutas físicas dentro del repositorio: se rechazan enlaces simbólicos y uniones
de directorio de Windows en cualquier ancestro de los recursos históricos,
aunque sus bytes coincidan exactamente con la publicación original. La prueba
de autoría `native.course_edition_authoring` incluye esta regresión sin requerir
privilegios para crear enlaces simbólicos. El árbol incompleto no es una
edición aceptada. Tampoco se admite activar una lección de otra unidad, dejar
una lección nueva fuera de su índice, mezclar descriptores ni activar una unidad
histórica dentro de la edición actual.

El validador principal ya llama a la comprobación global de ediciones. Después
de incorporar todos los archivos nuevos, comprobar de nuevo la publicación de
referencia y ejecutar este bloque completo en PowerShell:

~~~powershell
$ErrorActionPreference = 'Stop'
Set-Location 'E:\Projects\LearnGameAndEngineDev-Work'
$published = & git ls-remote --exit-code origin refs/heads/main
if ($LASTEXITCODE -ne 0 -or -not $published) {
    throw 'No se pudo identificar la publicación actual de main.'
}
$baseCommit = ($published -split '\s+')[0]
& git cat-file -e ($baseCommit + '^{commit}')
if ($LASTEXITCODE -ne 0) {
    throw 'Incorpora primero esa publicación con el flujo de actualización autorizado.'
}
python .\scripts\curriculum\validar_json_programacion.py --course cpp_fundamentals --base-ref $baseCommit
if ($LASTEXITCODE -ne 0) {
    throw 'La edición no supera el contrato curricular y su procedencia.'
}
~~~

Esta comprobación no acredita reproducción de audio ni interacción nativa.
Las pruebas pertinentes deben ejecutarse en el PC Windows autorizado. Los
targets `native.course_edition_authoring` y `native.course_edition` cubren la
autoría y la integración nativa con datos QA; no deben presentarse como
ejecutados por existir en el proyecto.

Después de incorporar la publicación, cerrar y volver a abrir la app Windows:
la sesión de generación de audio conserva el catálogo que cargó al iniciarse.
Comprobar el recorrido desde la primera página, los objetivos pendientes y la
ausencia de respuestas o pausas de la edición anterior. Las grabaciones
compatibles se conservan; la edición no borra la caché para hacer esa
comprobación.

### Límites que se conservan

Una nueva edición permite redactar otra organización y otros objetivos mediante
las interacciones generales que el motor admite. No habilita automáticamente
capacidades técnicas cerradas. Por ejemplo, `compileCheck` conserva sus
diagnósticos y propietarios publicados; añadir el descriptor no transforma una
capacidad cerrada en una regla de evaluación libre.

También se conservan los controles de los pocos payloads históricos que tienen
una revisión especial de respuesta, referencia o compilador. No se omiten sus
archivos de procedencia ni se normalizan otros hashes para hacerlos pasar por
nuevas fuentes. Si la nueva enseñanza necesita una capacidad general adicional,
corresponde implementarla expresamente. Las pruebas de autoría incluyen el
rechazo de este intento de eludir una protección histórica.

