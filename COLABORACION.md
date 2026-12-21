# Desarrollo y revisión de NXK

Codex desarrolla, ejecuta pruebas y prepara las entregas para el propietario.
Cada tarea usa una rama y una copia de trabajo propias. Conserva las copias
existentes y sus cambios pendientes. Por indicación del propietario, los cambios
propios se integran directamente en `main` tras verificarlos, sin abrir solicitudes.
Las contribuciones externas siguen requiriendo revisión y autorización.

1. Lee `AGENTS.md`, `ESTADO.md` y la documentación del área. Registra el commit
   base, el alcance y los archivos previstos antes de editar.
2. Desarrolla en la copia de la tarea. Si cambia un formato o un contrato entre
   módulos, registra la propuesta para revisión antes de habilitarlo.
3. Compila y prueba con las herramientas de la copia. Registra resultados,
   límites y procedencia. Las pruebas de almacenamiento usan imágenes desechables.
4. Actualiza las referencias de Git y comprueba que el commit probado incluye
   la punta de `origin/main`. Si avanzó, integra los cambios y vuelve a probar.
   Publica por avance directo sin forzar. Cuando haya versión, envía `main`
   y la etiqueta anotada de forma atómica y verifica ambos SHA en el remoto.

El puente y las ramas de colaboración conservan el historial de entregas.
Las propuestas existentes pueden consultarse durante la revisión. El flujo
actual funciona desde este repositorio, con Codex como único agente.
