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

## Resultados en QEMU de la etapa 3ce0ccc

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

## Selección de procesadores desde 3ce0ccc

Contrato interno. Leer la dirección del APIC local y su sustitución de
64 bits en MADT. Comprobar CPUID y el registro IA32_APIC_BASE del procesador
de arranque. En la imagen de laboratorio elegir una CPU secundaria de la
lista verificada. Alcance en madt, paginación, consola y pruebas ACPI y TLB.
Sin cambio de ABI ni envío de interrupciones en el arranque normal.

Contrato de enlace de la imagen x86. Conservar las direcciones virtuales y
el límite de disco. Colocar los valores iniciales de .data en el hueco de
alineación si caben y trasladarlos en entrada32.nxa antes de iniciar C.
Verificar direcciones y contenido en el enlace. El laboratorio y x64
mantienen el enlace sin traslado.

El campo de dirección de 32 bits admite una única sustitución de tipo 5.
Se conservan los 64 bits para detectar direcciones que este puente no puede
mapear. Para seleccionar un destino se exigen APIC y MSR en CPUID, el bit
BSP y el APIC activo en IA32_APIC_BASE, x2APIC desactivado, una dirección
alineada fuera de la identidad de RAM y coincidencia con la MADT. La
enumeración sigue disponible si falla esta comprobación. Un ID de difusión
o de más de ocho bits impide usar el modo xAPIC.

En la imagen normal la consola muestra el ID inicial, la base y, si existe,
un candidato. Para comprobar que la lógica no depende del ID 1 se usa el
último ID habilitado distinto del BSP. Solo el laboratorio envía INIT,
SIPI e interrupciones TLB. La máscara lógica del ensayo sigue teniendo dos
participantes incluso si el firmware informa de cuatro procesadores.

La primera compilación de pruebas excedió el límite debido a la alineación
de la sección de datos. El empaquetador usa los segmentos PT_LOAD del mismo
ELF que resolvió NEXTRY ASM y valida la copia. El enlace sin traslado se
conserva para x64 y para la entrada alternativa del laboratorio.

Referencia técnica para APIC y CPUID en los
[manuales de Intel, volúmenes 2 y 3](https://www.intel.com/content/www/us/en/developer/articles/technical/intel-sdm.html).
Sin dependencias nuevas.

### Verificación de la selección dinámica

- En BIOS x86 con 2 CPU el laboratorio inició el APIC 1. Con 4 CPU inició
  el APIC 3. En ambos casos pasaron paginación clásica y PAE+NX con cuatro
  interrupciones confirmadas y una tardía por ensayo.
- Pasaron los ocho arranques de la matriz BIOS x86, UEFI IA32 y la
  regresión BIOS y UEFI x64 en QEMU. El arranque habitual usa una CPU.
- Imagen x86 normal de 103064 bytes y de prueba de 119344 bytes.
  Las tres pruebas de `lenguaje/pruebas_imagen_elf32.py` pasaron.
  Se comprobaron rangos, solapamientos, permisos y datos truncados.
- La dirección de APIC alternativa de 64 bits y los identificadores no
  consecutivos se probaron con tablas sintéticas. Sin prueba física.
