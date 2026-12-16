# Desarrollo y revisión de NXK

Codex desarrolla, ejecuta pruebas y prepara las entregas para el propietario.
Cada tarea usa una rama y una copia de trabajo propias. Conserva las copias
existentes y sus cambios pendientes. La rama `main` se integra mediante pull
request con la revisión habitual del propietario.

1. Lee `AGENTS.md`, `ESTADO.md` y la documentación del área. Registra el commit
   base, el alcance y los archivos previstos antes de editar.
2. Desarrolla en la copia de la tarea. Si cambia un formato o un contrato entre
   módulos, registra la propuesta para revisión antes de habilitarlo.
3. Compila y prueba con las herramientas de la copia. Registra resultados,
   límites y procedencia. Las pruebas de almacenamiento usan imágenes desechables.
4. Publica los commits probados en la rama de la tarea y comprueba el SHA remoto.
   La revisión del propietario precede a la integración en `main`.

El puente y las ramas de colaboración conservan el historial de entregas.
Las propuestas existentes pueden consultarse durante la revisión. El flujo
actual funciona desde este repositorio, con Codex como único agente.
