# Recursos y capacidades curriculares

Work mantiene este registro y retira cada ficha o subencargo al confirmar que su integración está completa. Work conserva en [PENDIENTES_WORK.md](PENDIENTES_WORK.md) las incorporaciones de capacidades ya implementadas que esperan la revisión curricular de su lección. Los encargos a Codex se registran cuando se identifica una capacidad pendiente o un fallo técnico reproducible del motor o sus herramientas de autoría.

La revisión visual y la escucha rutinarias corresponden al usuario durante el estudio y no mantienen abiertos encargos técnicos concluidos. Sus anomalías concretas sí se registran y atienden. Las capturas reales necesarias para enseñar proyectos siguen siendo responsabilidad de Work.

## IMÁGENES POR GENERAR E INTEGRAR

Sin pendientes.

## CAPACIDADES POR IMPLEMENTAR E INTEGRAR

### PENDIENTE_ID `procedimiento_cpp_alcance_resolucion_y_conservacion`

- **ESTADO** — PENDIENTE. Falta reconocer la actualización de un acumulador local por medio de una función auxiliar que recibe una referencia. Cuatro programas correctos reciben `TOTAL_USE`. Esta es la única discrepancia observada en la matriz actual de 86 programas.
- **UBICACIONES** — Curso `cpp_fundamentals`, unidad `cpp_fundamentals__edition_es_1__funciones_y_contratos`, lección `cpp_fundamentals__edition_es_1__funciones_y_contratos__espacios_de_nombres_y_nombres_calificados`. [U6L18](app/src/main/assets/content/es/programming/cpp_fundamentals/edition_es_1__funciones_y_contratos/lesson_espacios_de_nombres_y_nombres_calificados.json), página 9, `block_0008_0019`. Comprobar la reutilización en el editor de la página 8, `block_0007_0027`, y en proyectos con varios archivos. Mantener el programa de observación de la página 10.
- **OBJETIVO PEDAGÓGICO Y EXPERIENCIA DESEADA** — El estudiante debe poder separar la suma en una función que modifique el contador por referencia. Interesa qué objeto acumula cada aporte y qué total se imprime. La solución debe admitir tanto la suma en `main` como la delegación en una función auxiliar elegida libremente por el estudiante.
- **TIPO DE INTERACCIÓN** — Editor libre C++ en Windows con contratos de procedimiento. El mecanismo debe servir para cualquier actividad que combine procedencia, ámbito e identidad de los totales. El autor desconoce los nombres y las firmas de los auxiliares que elegirá cada alumno.
- **CAPACIDAD FALTANTE** — Seguir el valor devuelto por una llamada cuando atraviesa un auxiliar y contribuye al total a través de una referencia modificable. Distinguir el acumulador del parámetro que lo designa, de una copia y de otros objetos que coincidan en valor. Conservar la identidad del objeto al volver al llamador. Comprobar el comportamiento conjunto de estas reglas con auxiliares delegados, usos por valor, referencias en distintas posiciones, alias y definiciones en otros archivos. Evitar excepciones por nombre, ejercicio, texto de una línea o número de argumentos.
- **DATOS Y CONDICIONES** — En `auxiliar_ref`, ambos contadores nacen en `main`. Con la entrada `4 0 4 7 20`, el programa muestra `Estuches: 8` y `Cajas: 5`. Las siguientes líneas pertenecen a ese programa.

```cpp
void sumar(int& total, int aporte) {
    total += aporte;
}
```

En el bucle de `main`, la primera llamada modifica `totalEstuches` y la segunda modifica `totalCajas`.

```cpp
sumar(totalEstuches, Estuches::necesarios(cantidad));
sumar(totalCajas, necesarios(cantidad));
```

- **RESPUESTA O ESTADO CORRECTO** — Admitir `auxiliar_ref`, `auxiliar_nombre`, `auxiliar_ref_temporal` y `auxiliar_uno`. Los cuatro programas producen las 19 salidas esperadas cada uno. Aceptar también `misma_suma_directa` y `auxiliar_valor`. Rechazar `auxiliar_sin_efecto` y `ausencia_calculo` aunque también coincidan sus salidas. Mantener los rechazos por fusión de los dos contadores, uso de globales y modificación del vector.
- **SOLUCIÓN O RETROALIMENTACIÓN** — Si se demuestra que un aporte se descartó o llegó al objeto incorrecto, identificar el total afectado y explicar qué ocurrió. Cuando no se consiga seguir la escritura, conservar el borrador y los aciertos compatibles sin consumir intento, abrir la solución ni afirmar un incumplimiento. La falta de evidencia tampoco sustituye el acierto que corresponde a los cuatro programas anteriores.
- **RECURSO O IMPLEMENTACIÓN** — Catálogo 4, base `eb3b179c`. En `C:/LGAED-QA/work618-catalogo4/regresion86/`, usar `after.json` y `samples.json` con `lgaed_procedure_tests.exe` y perfil QA nuevo. [Veredictos de Work](C:/LGAED-QA/work618-catalogo4/revision.json) y [salidas directas con MSVC](C:/LGAED-QA/work618-catalogo4/salidas/ejecuciones.json). El manifiesto `medicion_rechazo` solo reproduce los rechazos registrados. Los criterios de aceptación están en `regresion86`. El fallo continúa al quitar solo `distinctGroup` y desaparece al retirar `localTotals`. Las dos pruebas de aislamiento están en `sin_grupo` y `sin_totales`. Conservar ambos requisitos en la lección.
- **COMPROBACIÓN EN EL LECTOR** — En el perfil de prueba de la página 9 se reprodujo el rechazo de `auxiliar_ref` con `4 0 4 7 20`. Aunque la consola mostró ocho estuches y cinco cajas, la devolución indicó un incumplimiento demostrado y no concedió el acierto. Al reabrir se conservaron el mensaje, el borrador y la entrada. El programa `auxiliar_valor` dio la misma salida y sí abrió el paso siguiente. Ambas formas de acumular son correctas. [Prueba de lector](C:/LGAED-QA/work618-lector-catalogo4/auxiliar.log).
- **CONTRASTE EN OTRA ACTIVIDAD** — En `C:/LGAED-QA/work618-catalogo4/marcos_auxiliares/`, el programa `con_referencia` calcula cuánto mide el contorno de cada marco. En la llamada `incorporar(contorno(ancho[i], alto[i]), cinta);`, el segundo parámetro referencia el acumulador local. Dentro del auxiliar se ejecuta `material = material + longitud;`. El resultado correcto suma 24 unidades de cinta y el evaluador lo rechaza por el mismo motivo. Verificar los cuatro casos de este directorio además de los 86 de la lección. Deben pasar la suma directa, la que devuelve el total y la que lo modifica por referencia. Debe rechazarse `suma_ajena`, que descarta el aporte y vuelve a calcular el contorno fuera del auxiliar.
- **CRITERIOS DE VERIFICACIÓN** — Contrastar los 86 programas, con 38 soluciones admisibles, 41 incumplimientos de procedimiento y siete errores de salida. Conservar los ensayos directos del mapa de Work en `C:/LGAED-QA/work618-catalogo4/integrado/map.json`, los 23 casos públicos, las nueve entradas privadas y las 41 trazas. Comprobar reintento, mensajes, reapertura, desbloqueo de soluciones y progreso anterior. Probar la reutilización en un programa de estructura distinta creado después de compilar y en un proyecto con varios archivos. Work verificará otra actividad con el mismo ejecutable y nuevos datos antes de retirar la ficha.
