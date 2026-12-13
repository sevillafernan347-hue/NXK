# Tareas iniciales

| ID | Responsable de implementar | Trabajo |
| --- | --- | --- |
| NXK-001 | Codex | Memoria privada y recursos por proceso |
| NXK-002 | Gemini | Escritura segura en NXFS2 |
| NXK-003 | Codex, con propuesta de DeepSeek | Canales IPC con permisos |
| NXK-004 | Gemini, con propuesta de DeepSeek | Integridad de NXFS2 |
| NXK-005 | Codex | Integración y regresiones |

[tareas.json](tareas.json) fija el commit base, los archivos y la aceptación de
cada paquete. Actualiza el SHA y verifica las rutas antes de preparar una tarea
sobre otra versión. Los equipos consultan sus entregas antes de editar.

## Seguimiento

- NXK-002 se trabaja desde `equipo/gemini-almacenamiento`.
- Para NXK-003, pedir a DeepSeek que revise el diseño de handles y esperas
  sobre las firmas reales. El paquete inicial usa `d8e6448`. Si la próxima
  propuesta modifica un canal existente, fijar un commit que ya lo incluya.
