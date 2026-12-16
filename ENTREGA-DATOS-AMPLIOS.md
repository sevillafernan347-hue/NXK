# Datos privados para aplicaciones NXE2

Base de integración `d8e6448`, rama `kernel/datos-amplios-v049`.

## Propuesta de integración

La consola podrá cargar un proceso con capacidad de 24 páginas privadas de
datos mediante `proceso cargar-amplio nombre.nxe`. El cargador habitual
conservará cuatro. Solo el núcleo elige el perfil al crear el espacio.
La cuota se podrá reducir. Reservar, proteger, validar y liberar respetarán la
capacidad del espacio durante toda su vida. Las páginas se obtendrán bajo demanda.
El objetivo es poder conservar un recurso de 70.000 bytes en memoria de usuario.

Se prevén cambios en espacios, carga NXE2, procesos y consola, en sus cabeceras,
el runtime NEXTRY, un ejemplo y pruebas de proceso. Se mantendrán la cabecera NXE2,
los números de servicio, las direcciones base y los errores del perfil clásico.
La verificación cubrirá ambos perfiles, permisos de escritura, devolución de RAM
y arranque BIOS x86 con paginación clásica y PAE.

## Entrega 0.0.49

`proceso cargar-amplio nombre.nxe` permite reservar hasta 24 páginas (96 KiB).
La carga normal conserva cuatro páginas (16 KiB). Ambos perfiles reservan
las páginas de datos bajo demanda. Los permisos RO/RW son por página, la cuota
solo se reduce y la destrucción devuelve los marcos del proceso.
La rutina de paginación conserva la política NX del modo PAE.

`lenguaje/ejemplos/recurso_extenso.nxf` lee un recurso NXFS2 de 70.000 bytes
en tramos de hasta 256 bytes, protege las 18 páginas del recurso como RO
y recorre todo el contenido para calcular el resultado de la prueba.

Pruebas ejecutadas:

- `test.ps1 -Architecture x86 -MemoryMatrix`. Ocho arranques QEMU, clásico y
  PAE, con 32, 64, 128 y 1024 MiB. Pruebas de ATA, NXFS y límites E820 incluidas.
- `lenguaje/pruebas_datos_amplios.py`. QEMU con 32 MiB, CPU qemu32 y CPU max.
  Comprueba cuota y permisos, aislamiento entre dos procesos, devolución de
  memoria, puesta a cero y el resumen 2913285028 para los 70.000 bytes.
- `test.ps1 -Architecture x64 -MemoryMiB 64`. Arranque y pruebas base x64.

Quedan pendientes los canales IPC por objeto, la escritura transaccional
general de NXFS2 y validar este perfil de memoria en hardware físico.
