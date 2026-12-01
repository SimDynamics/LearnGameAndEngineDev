# Recursos y capacidades curriculares

Work mantiene este registro y retira cada ficha o subencargo al confirmar que su integración está completa. Work conserva en [PENDIENTES_WORK.md](PENDIENTES_WORK.md) las incorporaciones de capacidades ya implementadas que esperan la revisión curricular de su lección. Los encargos a Codex se registran cuando se identifica una capacidad pendiente o un fallo técnico reproducible del motor o sus herramientas de autoría.

La revisión visual y la escucha rutinarias corresponden al usuario durante el estudio y no mantienen abiertos encargos técnicos concluidos. Sus anomalías concretas sí se registran y atienden. Las capturas reales necesarias para enseñar proyectos siguen siendo responsabilidad de Work.

## IMÁGENES POR GENERAR E INTEGRAR

Sin pendientes.

## CAPACIDADES POR IMPLEMENTAR E INTEGRAR

### Conservar el acceso a una página visitada cuando se añade un párrafo

- **Encargo para Codex.** En Windows, abrir las seis páginas de Programación 1 U3L5 en un perfil de prueba y dejar el marcador en la sexta. Añadir un párrafo de lectura con identidad nueva en las páginas 2 y 5 y retirar las dos notas que sustituye. Tras abrir esa edición con el mismo perfil, la página 5 deja de estar disponible aunque el historial conserva las seis páginas visitadas y el marcador sigue en la sexta.
- **Reproducción.** El ensayo local está en `C:/LGAED-QA/work-u3l6-qa-c60710c2/repro`. Incluye las dos versiones de la lección, `fallo.cpp` y `acceso.log`. Desde la carpeta superior, `.\repro\fallo.exe` reproduce el caso con un perfil sintético. La edición curricular activa usa párrafos existentes y conserva el acceso.
- **Comprobación de la corrección.** Al reabrir e importar el perfil, las seis páginas previamente visitadas deben seguir accesibles y el marcador debe continuar en la sexta. Los párrafos añadidos quedan pendientes de lectura. Con un perfil nuevo, comprobar que se mantienen el avance en orden y los requisitos de los puzles.
