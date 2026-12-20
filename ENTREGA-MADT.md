# Lectura inicial de la MADT

## Lector independiente de la primera etapa

Base 87d3dac, rama kernel/madt-inicial. Alcance inicial en kernel/madt.c,
lib/madt.h y pruebas/madt.c. Recibir una tabla ya localizada y acotada,
validarla e identificar los procesadores habilitados. Sin modificar el
arranque, programar el APIC ni activar CPU.

Referencia de formato [ACPI 6.5, sección 5.2.12](https://uefi.org/specs/ACPI/6.5/05_ACPI_Software_Programming_Model.html).
Código propio, sin dependencias nuevas.

Compilación independiente superada para x86 y x86_64 sin sistema anfitrión.
Prueba nativa en Windows con tablas sintéticas de APIC local y x2APIC.
Se verificaron entradas desconocidas, CPU deshabilitadas, datos truncados,
suma incorrecta, duplicados y el límite de 32 procesadores.

Para repetir desde la raíz con build creado, ejecutar en PowerShell

~~~powershell
.\tools\zig\zig.exe cc -Wall -Wextra -Werror -Ilib kernel/madt.c pruebas/madt.c -o build/madt.exe
.\build\madt.exe
~~~

## Reserva de pila IA32

Ampliación del contrato en boot/uefi.c, boot/uefi32.S y el validador PE32.
0x5008 guarda el tope de la pila de 64 KiB reservada por UEFI. Si la región
0x80000 está ocupada, intentar 0x70000 y devolver la reserva real en error.

## Integración x86 desde 4aa2a4e

Contrato interno para BIOS y UEFI IA32. En 0x5004, cero identifica BIOS y
0xac32 identifica el bloque ACPI de UEFI en 0x5600 dentro de la reserva de
arranque. El bloque guarda la dirección RSDP y los rangos ACPI legibles.
No modifica la RAM disponible. Alcance en arranque32.nxa, uefi.c, main.c,
módulo ACPI, cabeceras, compilación y pruebas. Sin activar CPU secundarias.

La consola de arranque informa de los procesadores lógicos habilitados y
sus identificadores APIC. Esa lista no determina cuál es la CPU de arranque
ni cuántos núcleos físicos tiene el equipo. No se usa para iniciar procesadores.

- BIOS busca RSDP alineado a 16 bytes en el primer KiB de EBDA y en la
  ventana de 0xe0000 a 0xfffff. Lee tablas de regiones ACPI E820 y acepta
  la reserva de SeaBIOS de hasta 1 MiB contigua a RAM debajo del primer GiB.
- UEFI IA32 consulta la tabla de configuración por GUID, con preferencia
  por ACPI 2. El cargador transmite hasta 32 rangos recuperables o NVS en
  cada intento de salida de los servicios de arranque.
- Se comprueban las sumas de RSDP, RSDT o XSDT y MADT y se exige que cada
  tabla completa quepa en un rango accesible. Se admiten hasta 256 entradas
  en el directorio y 64 KiB por tabla. Las direcciones de más de 32 bits
  no se truncan. Si no se obtiene una lista válida, continúa el arranque
  con una CPU. UEFI x64 conserva su ruta previa.
- En la imagen de pruebas x86 el compilador optimiza para tamaño, separa
  secciones de datos y permite omitir el puntero de marco. Se conserva el
  límite BIOS de 120 KiB, la alineación y la protección de solo lectura.

La prueba de tablas sintéticas en `pruebas/acpi.c` incluye directorios
desalineados, longitudes truncadas, sumas inválidas y punteros fuera de rango.
El comando `.\test.ps1 -Architecture x86 -MemoryMatrix -Uefi` ejecuta
también las comprobaciones de detección en QEMU.

Fuentes de formato [UEFI 2.10, tablas de configuración](https://uefi.org/specs/UEFI/2.10/04_EFI_System_Table.html)
y [ACPI 6.5, descripción de tablas](https://uefi.org/specs/ACPI/6.5/05_ACPI_Software_Programming_Model.html).

## Resultados en QEMU

- BIOS x86 y UEFI IA32 identificaron 1, 2 y 4 CPU lógicas y sus IDs APIC.
  BIOS sin ACPI llegó a la consola en modo de una CPU.
- Pasaron ocho arranques BIOS x86 con 32, 64, 128 y 1024 MiB, las pruebas
  de límites E820 y las pruebas de TLB en dos CPU de laboratorio.
- UEFI IA32 con dos CPU y 64 MiB o 1024 MiB completó las autopruebas,
  incluido PE32. Se verificó la devolución de la pila alternativa ante una
  reserva posterior fallida y el reintento de salida del firmware.
- BIOS x64 y UEFI x64 pasaron su regresión, incluido GOP. La enumeración
  nueva solo está conectada al núcleo de 32 bits. Sin prueba física.
- Imagen x86 habitual de 102416 bytes y autopruebas de 118800 bytes.
  El límite sigue en 122880 bytes.
