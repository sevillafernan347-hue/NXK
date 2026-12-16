# NXK 0.0.46 · Memoria de procesos entre turnos

Rama local `kernel/memoria-turnos-v046`. La base es `859bc99` (v0.0.45).
El arranque principal sigue siendo BIOS x86 de 32 bits.

## Qué cambió

El asignador físico busca de 1 a 32 páginas dispersas en una sola operación.
Primero comprueba la capacidad y encuentra todas las direcciones. Después
presta las páginas, las pone en cero y publica las direcciones. Un rechazo
conserva el vector de salida, los datos y la contabilidad del asignador.
La creación de procesos y el crecimiento de sus datos usan esta operación.
La lista de salida pertenece al kernel y debe ser escribible. El contrato
requiere una CPU y ejecución fuera de IRQ.

Cada proceso conserva una raíz y una tabla privada para su ventana de
usuario. Código, pila y datos tienen respaldos físicos propios. Las tablas
de hojas supervisoras que cubren el heap se comparten con el kernel. Las
guardas nuevas quedan visibles en todos los procesos al activarlos. Cambiar
permisos, reservar o liberar datos actualiza sus entradas y, si el mapa está
activo, invalida la traducción de la página. El despacho únicamente carga
CR3 cuando cambia el espacio. Esta decisión presupone que el kernel mantiene
estable la estructura de directorios compartida y limita los cambios de
hojas supervisoras a las tablas compartidas. Una futura reasignación de
directorios o cambio en la parte duplicada requerirá sincronización explícita.

La comprobación del mapa BIOS E820 ahora exige RAM utilizable para las
tablas que se construirán. En clásico cubre `[0x200000, 0x301000)` y en PAE
cubre `[0x200000, 0x205000)`. Antes, un byte reservado en `0x205000`
impedía el arranque PAE aunque quedara fuera de sus cinco páginas de tablas.
El límite de RAM administrada sigue siendo 1 GiB.

## Comparación medida en QEMU

Imágenes x86 de pruebas, cuatro espacios ya creados y sin datos opcionales.
Se alternaron los cuatro durante 32 activaciones en una máquina de 64 MiB.
Cada espacio escribió y recuperó una marca distinta en su propia pila. Se
instrumentó la misma rutina de preparación en la base y en esta rama.
Las páginas se midieron mediante la diferencia del contador físico libre.

| Configuración | Páginas básicas para los cuatro espacios | Preparaciones completas en 32 activaciones |
| --- | ---: | ---: |
| Base v0.0.45, clásico | 20 (80 KiB) | 32 |
| Rama v0.0.46, clásico | 16 (64 KiB) | 0 |
| Base v0.0.45, PAE/NX | 20 (80 KiB) | 32 |
| Rama v0.0.46, PAE/NX | 20 (80 KiB) | 0 |

En la base cada preparación copiaba tres páginas de 4096 bytes. En esta
carga se evitaron 384 KiB de copias en cada modo. La medición cubre reservas
y operaciones del kernel. El tiempo de ejecución, la latencia global y el
consumo eléctrico quedan por medir.

## Evidencia y reproducción

Desde esta carpeta, con las herramientas del proyecto:

```powershell
.\test.ps1 -Architecture x86 -MemoryMatrix
.\test.ps1 -Architecture x64 -MemoryMiB 64
$env:NXK_PRUEBA_CPU = 'qemu32,-pae,-nx'
.\tools\python\python.exe lenguaje/pruebas_memoria_procesos.py
.\tools\python\python.exe lenguaje/pruebas_proteccion_procesos.py
.\tools\python\python.exe lenguaje/pruebas_lectura_diferida.py
```

Para repetir las tres últimas pruebas con PAE, usa
`$env:NXK_PRUEBA_CPU = 'qemu32,+pae,+nx'`. La matriz ejecuta el ensamblador
NEXTRY y construye imágenes de pruebas con un mapa E820 conocido. Solo cambia
el sector de arranque de las copias temporales. El kernel ejecutado es el de
la misma imagen de pruebas.

| Dirección de un byte reservado por el firmware | Clásico | PAE/NX |
| --- | --- | --- |
| `0x204fff` | Rechaza | Rechaza |
| `0x205000` | Rechaza | Arranca |
| `0x300fff` | Rechaza | Arranca |
| `0x301000` | Arranca | Arranca |

El rechazo esperado se verifica por el mensaje de paginación y el código
de salida de la imagen instrumentada. Cada arranque aceptado completa las
pruebas internas. También se comprueban mapas fragmentados, un hueco de
un byte, rangos solapados y desbordamiento de una entrada BIOS.

NXK también arrancó en VirtualBox 7.2.22 sobre el host Windows 11, con BIOS,
IDE PIIX4, un procesador virtual, 64 MiB y PAE habilitado. El disco de pruebas
se convirtió temporalmente a VDI. La consola serial confirmó PAE/NX,

```text
NXK: MAPAS 4 ESPACIOS 32 TURNOS: paginas=20 reconstrucciones=0
NXK: BOOT PASS
```

Después de comprobar la salida, se apagó y desregistró la VM temporal. La
salida serial queda en:

```text
build/vbox-v046-check/serial.log
```

Una segunda VM arrancó en paginación clásica. Para activarla, la VM ocultó a
NXK las hojas CPUID extendidas que anuncian NX; VirtualBox mantuvo PAE visible.
La salida confirmó `NXK: PAGINACION CLASICA`, cuatro espacios y 32 turnos, con
16 páginas y cero reconstrucciones. Su registro queda en
`build/vbox-v046-classic-mask/serial.log`. Ambas VM temporales se apagaron y
desregistraron después de guardar su salida.

La matriz de memoria de cuatro tamaños y los perfiles Atom N270/Pentium III se
ejecutaron en QEMU. Falta probar VirtualBox con PAE ausente de CPUID y hacer
pruebas físicas.

Las pruebas internas cubren reservas de hasta 32 páginas, argumentos
inválidos, agotamiento, memoria fragmentada, conservación del resultado al
fallar, reutilización en cero y liberación de todos los recursos. La prueba
de guardas instala una guarda real en una página cedida por la prueba
después de crear los cuatro espacios y comprueba sus entradas supervisoras.

## Archivos de la entrega

| Archivos | Motivo |
| --- | --- |
| `kernel/paginas.c`, `lib/paginas.h`, `kernel/pruebas_paginas.c` | Asignación dispersa y pruebas de atomicidad y saneamiento |
| `kernel/paginacion.c`, `lib/paginacion.h` | Tablas supervisoras compartidas, selección del intervalo E820 y contador de prueba |
| `kernel/espacios.c`, `lib/espacios.h` | Creación, activación y liberación del mapa persistente, prueba de guardas |
| `kernel/procesos.c`, `kernel/dependencias_demo.c`, `kernel/pruebas_espacios_fragmentados.c` | Comprobación del coste físico de los espacios y de sus dependencias |
| `kernel/main.c`, `test.ps1` | Registro del coste, reserva de la página de prueba y ejecución de la matriz |
| `lenguaje/pruebas_e820_paginacion.py` (nuevo), `lenguaje/pruebas_memoria_procesos.py` | Arranques con mapas BIOS controlados y contabilidad desde la consola |
| `lib/version.h`, `README.md`, `ESTADO.md`, `MAPA-MEMORIA.md`, `PENDIENTES-KERNEL.md`, `CAMBIOS.md`, `VERSIONES.md` y esta guía (nueva) | Versión y arquitectura de la rama |

## Arquitectura revisada y límites

El arranque y las rutinas de copia x86 usan NEXTRY ASM. Los puentes C
gestionan tablas x86, asignación física, estados de los procesos e IPC.
Las aplicaciones NEXTRY usan la ABI NXE2 existente. El núcleo dispone de
cuatro procesos CPL3 con preempción por PIT, ocho tareas cooperativas de
kernel, buzones, semáforos y mutex. ATA PIO, RAMFS y NXFS cubren E/S básica.
La vía x64 se comprueba como regresión del arranque experimental.

El asignador y el cambio de mapa presuponen una sola CPU. Antes de activar
SMP se necesita proteger la propiedad de las páginas, coordinar la invalidación
de traducciones entre CPU y verificar la reutilización concurrente. El heap
todavía es incremental, la ventana de datos de cada proceso admite cuatro
páginas y no se han medido políticas de energía ni controladores de GPU.
La ASUS física de 1 GiB sigue pendiente. El siguiente paso de memoria es
definir y probar la sincronización antes de compartir páginas entre procesos.

## Procedencia

Se extendió el código de NXK sin incorporar dependencias nuevas. El formato
de tablas, los niveles de privilegio y las traducciones son parte de la
arquitectura de la CPU. Referencia de arquitectura [manual de Intel IA-32,
volumen 3](https://www.intel.com/content/www/us/en/developer/articles/technical/intel-sdm.html).
Los tipos de región y el contrato del firmware se documentan en
[ACPI 6.5, capítulo 15](https://uefi.org/specs/ACPI/6.5/15_System_Address_Map_Interfaces.html).
Las herramientas de construcción y emulación mantienen las licencias de sus
distribuciones locales. [Inventario de herramientas](HERRAMIENTAS.md).
