# Arranque UEFI x64 y consola GOP

Base 15b3450. Rama `kernel/uefi-x64-gop-v056`. BIOS y UEFI cargan el mismo
binario x64. El cargador verifica su CRC-32, reserva las direcciones de
arranque y vuelve a consultar el mapa si el firmware rechaza la primera clave.
Tras salir del firmware, instala una GDT y tablas propias. Las tablas mapean
la zona de arranque, el código que cambia CR3 y los píxeles de GOP.

El registro RDI vale cero en BIOS. UEFI entrega en ese registro el bloque de
arranque con la descripción del framebuffer. La consola lee el modo activo de
GOP, comprueba resolución, paso, formato y tamaño de memoria, y escribe los
píxeles tras recibir el control. Dibuja los glifos propios de MINI NXK y
desplaza el texto desde una copia en RAM.

La imagen normal x64 ocupa 32.776 bytes. El sector BIOS x64 carga hasta 56 KiB
en una lectura extendida dentro de la frontera física de 64 KiB. BIOS x86
conserva el límite de 120 KiB.

## Compilar y comprobar

```powershell
.\build.ps1 -Architecture x64 -Uefi
.\test.ps1 -Architecture x64 -MemoryMiB 64 -Uefi
.\test.ps1 -Architecture x86 -MemoryMatrix -Uefi
```

El medio UEFI x64 contiene `build/uefi/EFI/BOOT/BOOTX64.EFI`. En x86,
el archivo es `build/x86/uefi/EFI/BOOT/BOOTIA32.EFI`. La prueba x64
guarda la captura local en `build/uefi/consola-gop.ppm`.

## Pruebas superadas

- BIOS x86 a 32, 64, 128 y 1024 MiB, con paginación clásica y PAE.
  Pasaron también las pruebas del mapa E820 y la consola MINI NXK por BIOS.
  BIOS x64 pasó a 64 MiB tanto en la imagen de pruebas como en la normal.
- UEFI IA32 y x64 llegaron a la consola con 64 y 1024 MiB, pasaron las
  autopruebas del kernel y rechazaron imágenes con la carga dañada.
  IA32 también pasó las pruebas de conflicto de reserva y reintento de salida.
- QEMU verificó los píxeles de los glifos y el desplazamiento con capturas QMP.
  Sin COM1, teclear `version` con PS/2 produjo la misma pantalla que por serie.
  Sin GOP, NXK x64 respondió desde el puerto serie.

## Límites pendientes

GOP está habilitado para UEFI x64 con RGB o BGR de 32 bits y framebuffer
bajo 4 GiB. Las variantes GOP con máscaras o solo BLT, y los equipos con
apertura gráfica por encima de 4 GiB, usan consola serie si hay COM1.
La ruta IA32 usa consola serie y su salida VGA de texto habitual.
Faltan la prueba en el equipo físico de destino y una imagen firmada para
Secure Boot. El teclado local usa PS/2.

Se usaron las especificaciones de UEFI y la fuente de MINI NXK del repositorio.
[Convención y estado de CPU x64](https://uefi.org/specs/UEFI/2.10/02_Overview.html#x64-platforms)
[Protocolo GOP](https://uefi.org/specs/UEFI/2.10/12_Protocols_Console_Support.html#efi-graphics-output-protocol)
