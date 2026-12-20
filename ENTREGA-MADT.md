# Lectura inicial de la MADT

Base 87d3dac, rama kernel/madt-inicial. Alcance en kernel/madt.c,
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

Pendiente localizar la MADT mediante RSDP y RSDT o XSDT, validar los rangos
físicos antes de leer y contrastar el resultado con la configuración de QEMU.
El lector todavía no se enlaza en la imagen de arranque.
