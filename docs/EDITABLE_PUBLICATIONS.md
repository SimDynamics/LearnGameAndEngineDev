# Publicar una revisión curricular en Windows

## Organizar el catálogo

El archivo opcional `catalogLayout.json` de cada idioma enumera el material vigente en orden de estudio. Los catálogos que usan los índices tradicionales pueden seguir usándolos. Este ejemplo publica dos lecciones bajo una unidad.

```json
{
  "version": 1,
  "routes": [{
    "id": "programming", "title": "Programación",
    "courses": [{
      "id": "fundamentos", "title": "Fundamentos",
      "units": [{
        "id": "almacen", "title": "Almacén",
        "lessons": [
          {"id": "cajas", "title": "Las cajas", "asset": "recursos/cajas.json", "domain": "programming"},
          {"id": "inventario", "title": "El inventario", "asset": "recursos/inventario.json",
           "domain": "programming", "prerequisites": ["cajas"]}
        ]
      }]
    }]
  }],
  "successors": {"unidad_anterior": "almacen"}
}
```

Cada identidad es única en el idioma. Para trasladar o renombrar una lección, conserva su `id` y cambia su posición, `title` o `asset`. El archivo de destino debe tener el mismo `id`. Conserva su ámbito de trabajo (`programming` o `math_physics`) cuando cambie de ruta. Un requisito puede declararse en cualquier nivel y debe referirse a una lección anterior. Al retirar un elemento, indica en `successors` dónde continúa el estudiante. Conserva los destinos históricos para los perfiles que se saltan publicaciones.

## Revisar una lección

Usa una lección publicada con `stateLayout` de versión 2 como punto de partida. El comando `prepare` permite preparar este mapa desde la edición publicada. Edita el contenido en una copia de trabajo. El plan sigue la forma de `stateLayout.current` y enumera las páginas y los bloques en su nuevo orden. Conserva las identidades que mantienen su función y asigna identidades nuevas a las incorporaciones. Para combinar, sustituir o retirar contenido, entrega los destinos de reanudación mediante un archivo como este.

```json
{"pages": {"pagina_anterior": "pagina_combinada"}, "blocks": {"ejemplo_anterior": "ejemplo_actual"}}
```

```console
python scripts/curriculum/stable_state_layout.py revise editada.json --previous publicada.json --plan plan.json --successors destinos.json --output revision.json
python scripts/curriculum/stable_state_layout.py check revision.json --previous publicada.json
```

La salida guarda las publicaciones anteriores, las direcciones de progreso y el plan vigente. Usa esa salida como base de la próxima edición. Publica la lección y sus recursos junto con el catálogo que los referencia. Desde la raíz del proyecto, valida la estructura completa contra el commit anterior.

```console
python scripts/curriculum/catalog_layout.py app/src/main/assets/content --locale es
python scripts/curriculum/stable_state_layout.py check-tree . --base-ref COMMIT_ANTERIOR
```

Para tablas de lectura con encabezados, filas y celdas editables, consulta [Tablas y simulaciones](SIMULATIONS.md).
