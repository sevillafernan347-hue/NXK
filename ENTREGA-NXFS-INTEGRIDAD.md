# Integridad de lectura y revisión de almacenamiento

Base `92516ef`, rama `kernel/nxfs-integridad-v052`.

## Alcance

Revisar el prototipo de escritura en una copia temporal, sin editar la copia de
Antigravity. En el lector NXFS existente, separar la verificación de los bytes
pedidos de la precarga opcional. El fallo en los bytes requeridos conserva el
destino intacto. Reducir la lectura duplicada al visitar archivos NXFS2 que
caben en el buffer de 4 KiB. Mantener la verificación de la tabla de huellas,
los formatos y los contratos de lectura completa y archivos grandes.

Archivos previstos: lector y cabecera de volumen, pruebas host de NXFS2,
registro de revisión y reglas del flujo con un solo mantenedor.

## Revisión de Antigravity

Se tomó una instantánea de los archivos pendientes de la rama
`equipo/gemini-almacenamiento` sobre la base de almacenamiento `d8e6448`.
La propuesta usa un formato nuevo, dos bancos de catálogo, datos por copia
en escritura y barreras ATA. Incluye pruebas de sectores partidos, reinicio
del canal, límites LBA, falta de espacio y lectura de imágenes NXFS1 y NXFS2.

- **Publicación de lectura.** `nxk_nxfs2_rw_leer` valida los datos en una primera
  pasada y vuelve a leerlos para copiar. Una falla ATA en esa segunda pasada deja
  modificado el prefijo de destino. Además, los bytes de la segunda lectura no se
  cotejan de nuevo antes de copiar.
- **Confirmación incierta.** `confirmar_catalogo` puede devolver error al fallar
  el FLUSH o la verificación posterior. El catálogo nuevo puede estar ya en disco
  mientras el catálogo en memoria continúa con la generación anterior. La prueba
  de FLUSH que persiste antes de reportar fallo fuerza un nuevo montaje, por lo que
  no cubre una consulta inmediata antes de ese montaje. Se necesita invalidación
  explícita y un contrato de reintento.
- **Recuperación.** `inspeccionar_bancos_v3` abandona al primer error ATA en
  un banco, aun cuando el otro pueda leerse. El protocolo debe distinguir un
  banco ilegible de un catálogo inválido y definir qué recuperaciones permiten
  volver a escribir.

Ambas suites de la instantánea pasaron con UBSan sobre imágenes desechables.
La suite que enlaza `kernel/ata.c` simula los puertos IDE y el comportamiento
de la caché. El módulo de escritura fue compilado como x86 freestanding y
se verificó su stub x64. No se incorporó la propuesta a la imagen de NXK ni
se habilitó escritura sobre volúmenes NXFS.

## Cambios propios de 0.0.52

- La lectura directa distingue el rango pedido del resto de la ventana.
  Si el primer sector que falla está después del rango, se conserva solo el
  prefijo verificado. Si se solicitó un byte del sector fallido, el destino
  permanece intacto. La tabla de huellas sigue validándose.
- Una visita de un archivo NXFS2 de hasta 4 KiB verifica y usa la misma
  ventana. El sector de datos del archivo breve de prueba se lee una vez,
  frente a las dos pasadas anteriores. Las visitas grandes conservan la
  verificación completa previa a la primera llamada.
- El mantenimiento vuelve a una sola copia de trabajo por tarea con Codex.
  Las ramas y los archivos pendientes de la colaboración quedan disponibles
  como historial de revisión.

## Pruebas de la entrega

- `test.ps1 -Architecture x86 -MemoryMatrix`: ocho arranques BIOS en QEMU
  con paginación clásica y PAE, a 32, 64, 128 y 1024 MiB. También pasaron los
  casos E820 y las regresiones host de ATA y NXFS.
- `lenguaje/pruebas_volumen_extenso.py`, dentro de la matriz: errores ATA y
  de huella durante precarga y dentro de la petición, recuperación y recuento
  de lecturas del archivo corto. La lectura secuencial de 70.000 bytes mantiene
  los 137 sectores de datos medidos.
- `lenguaje/pruebas_canales_usuario.py`: intercambio entre dos procesos
  NXE2 en QEMU con 32 MiB, como regresión de la entrega anterior.
- La suite ampliada de consola de Antigravity pasó 25 casos con imágenes
  desechables en QEMU a 32 MiB, tanto sobre 0.0.51 como sobre 0.0.52.
- `test.ps1 -Architecture x64 -MemoryMiB 64`: compilación y arranque básicos.

El siguiente paso en almacenamiento es definir la recuperación tras una
confirmación incierta y probarla sobre imágenes desechables antes de habilitar
cualquier formato escribible.
