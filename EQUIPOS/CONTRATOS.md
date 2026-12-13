# Contratos compartidos

- **Núcleo y aplicaciones.** Mantener formatos NXE, direcciones, números de
  servicio y retornos vigentes. Ver [reglas de NEXTRY](../lenguaje/REGLAS.md).
- **Almacenamiento.** Conservar lectura NXFS1 y NXFS2. Las propuestas de
  escritura deben definir orden de publicación, recuperación y validaciones.
  Ver [NXFS extenso](../ENTREGA-NXFS-EXTENSO.md).
- **IPC.** Conservar permisos y el significado de los IDs con generación.
  NXK 0.0.50 añadió canales internos. Toda ampliación del ABI debe declarar
  números, argumentos, resultados y política de permisos. No reemplazar los
  buzones existentes como parte de una ampliación de canales.
- **Intercambio.** Cada propuesta debe indicar el SHA público exacto, archivos
  mínimos, procedencia y pruebas realizadas. Las colas locales del puente
  contienen propuestas; la decisión de integrar es independiente.
- **Integración.** Documentar base, archivos, procedencia y licencia de toda
  dependencia. Cualquier cambio de contrato se propone antes de editarlo.
