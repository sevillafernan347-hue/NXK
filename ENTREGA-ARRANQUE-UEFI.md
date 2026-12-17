# Arranque UEFI IA32 en NXK 0.0.55

El mismo kernel x86 arranca por BIOS o como aplicación UEFI IA32. La compilación
optativa genera `build/x86/uefi/EFI/BOOT/BOOTIA32.EFI` con el kernel incluido.
El sector BIOS sigue escrito en NEXTRY ASM. La entrada UEFI usa un puente en C
y ensamblador x86 para aplicar el convenio del firmware, reservar las direcciones
que usa el kernel y transferirle el control.

## Compilar y comprobar

```powershell
.\build.ps1 -Architecture x86 -Uefi
.\test.ps1 -Architecture x86 -MemoryMatrix -Uefi
```

Para una prueba en una VM IA32, usar un volumen FAT con el directorio `EFI`
en la raíz. El cargador se ejecuta por la ruta estándar de medios extraíbles.
La consola comprobada usa el puerto serie. La imagen BIOS sale en
`build/x86/nxk.img`.

## Integridad y rendimiento

El cargador comprueba todos los bytes con CRC-32 antes de reservar las páginas
fijas. Una tabla de 64 bytes procesa cada byte en dos pasos, con el mismo
resultado que la versión por bits. La transferencia copia palabras de 32 bits
y los últimos 0 a 3 bytes tras salir del firmware. El CRC detecta corrupción
accidental. La autenticidad del ejecutable corresponde a la firma UEFI.

El cargador recupera las reservas si encuentra una dirección ocupada. Traduce
la memoria convencional al formato de mapa que ya consume el kernel y conserva
las regiones reservadas del firmware fuera del asignador. Si cambia la clave del
mapa, vuelve a obtenerla antes de repetir la salida de los servicios de arranque.

La prueba de CRC en Windows x86 usó el mismo kernel de 102.412 bytes durante
nueve series de 128 verificaciones. Las medianas fueron 1.730,80 µs por bits
y 827,16 µs con la tabla, una reducción del 52 % en esa operación.

La comparación de seis pares de arranques en QEMU a 64 MiB, con el mismo kernel,
dio medianas de 3,411 s y 3,556 s hasta la consola. Los intervalos de
3,240–3,782 s y 3,355–3,767 s se solapan. La medición del arranque completo
no muestra una reducción reproducible.

## Pruebas de arranque

- BIOS x86 en QEMU a 32, 64, 128 y 1024 MiB con paginación clásica y PAE.
  Pasaron las pruebas de límites del mapa E820 y los seis casos de lectura
  de la carga de 120 KiB. El arranque BIOS x64 pasó a 64 MiB.
- UEFI IA32 llegó a la consola y respondió a `version` con 64 y 1024 MiB.
  Con 32 MiB, OVMF no encontró una opción arrancable y no llegó al cargador.
  Las autopruebas del kernel terminaron con `BOOT PASS` a 64 MiB.
- UEFI rechazó una carga modificada. Otra imagen comprobó con OVMF que el
  cargador libera reservas al detectar un conflicto, obtiene otra clave del mapa
  y arranca tras un primer `ExitBootServices` rechazado por una clave caducada.

## Criterios de cierre pendientes

- Arrancar con un medio extraíble en la ASUS o en el equipo físico de destino
  que corresponda y comprobar reinicios en frío, almacenamiento y salida en pantalla.
- Completar la ruta UEFI x64 para los equipos cuyo firmware exige `BOOTX64.EFI`.
- Añadir consola gráfica por GOP para equipos sin salida VGA de texto o puerto
  serie accesible y comprobar la imagen con firmware físico.
- Definir y probar la firma del ejecutable para plataformas con Secure Boot
  activado. La entrega actual usa OVMF IA32 sin Secure Boot.

El cargador IA32 usa las direcciones fijas del kernel y puede rechazar firmware
que reserve una de ellas. Las pruebas de arranque físico deben comprobar esa
condición. La validación virtual usa discos y variables de firmware temporales.

El código del cargador se implementó a partir de los contratos del firmware
y del mapa de memoria de NXK. La prueba virtual usa el firmware EDK II
distribuido con QEMU.
[Gestor de arranque UEFI 2.10](https://uefi.org/specs/UEFI/2.10/03_Boot_Manager.html)
[Servicios de arranque UEFI 2.10](https://uefi.org/specs/UEFI/2.10/07_Services_Boot_Services.html)
