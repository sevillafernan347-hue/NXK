# Distribucion fisica x86 de NXK

Revisada para v0.0.63. Límites de región, no medición de consumo del sistema.
El extremo derecho de cada intervalo es exclusivo.

| Region | Inicio | Fin | Uso |
| --- | --- | --- | --- |
| Mapa BIOS E820 | 0x5000 | 0x5290 | Cabecera y hasta32 registros |
| Datos ACPI de UEFI IA32 | 0x5600 | 0x5708 | RSDP físico y hasta 32 rangos reservados. Marca 0xac32 en 0x5004. |
| Sector BIOS | 0x7c00 | 0x7e00 | Cargador NEXTRY ASM |
| Archivo kernel | 0x10000 | 0x2e000 | Maximo120KiB leidos en32+32+56KiB |
| Imagen y variables kernel | 0x10000 | 0x40000 | Reserva192KiB; linker exige fin menor |
| Pila alternativa IA32 | 0x70000 | 0x80000 | Solo si UEFI deniega la habitual y concede los 64 KiB alternativos. Tope en 0x5008. |
| Pila inicial | 0x80000 | 0x90000 | ESP inicial 0x90000. PE32 valida solo el bloque de pila activo. |
| VGA grafico optativo | 0xa0000 | 0xafa00 | Framebuffer320x200, solo supervisor |
| Heap de laboratorio | 0x100000 | 0x180000 | Incremental512KiB, pilas y buffers kernel |
| Aplicacion NXE1 | 0x180000 | 0x1a0000 | Laboratorio ring0, hasta128KiB |
| Tablas kernel clásicas | 0x200000 | 0x301000 | Identidad supervisor hasta 1 GiB, modo clásico |
| Tablas kernel PAE | 0x200000 | 0x205000 | PDPT, directorio y tres tablas de hojas. Páginas grandes desde 6 MiB |
| PE32 de laboratorio | 0x400000 | 0x420000 | Hasta128KiB en mapa kernel |
| Metadatos de paginas | 0x600000 | 0x610000 | Dos mapas de bits, RAM verificada |
| Paginas asignables | 0x800000 | hasta0x40000000 | Solo RAM util E820, limite1GiB |

En la imagen x86 con entrada NEXTRY ASM, el enlazador puede colocar los
valores iniciales de `.data` junto a las constantes en disco. Antes de
inicializar C se copian al inicio de su propia página de escritura en RAM.
El hueco de alineación solo se aprovecha si cabe la sección completa.
El empaquetador comprueba el límite de 120 KiB y los bytes del ELF.

La reserva de variables hasta0x40000 no se lee del disco: la entrada32 limpia
__bss_start..__bss_end. El linker impide exceder tanto el archivo120KiB como la
reserva192KiB. Los primeros8MiB estan excluidos del asignador fisico. La zona
adicional0x30000..0x40000 no tiene otro consumidor en el codigo actual; no se
amplia el cargador BIOS ni se cambian las direcciones de aplicaciones.

Solo en la [imagen de prueba BIOS y UEFI IA32 con secundarios](ENTREGA-PARALELO.md),
la entrada común de los secundarios ocupa una página desde 0x5d000.
Cada CPU secundaria i (1..7) usa 16 KiB desde base + (i-1) × 0x4000.
El gestor elige [un bloque contiguo](ENTREGA-PILAS-AP.md) a partir de 8 MiB
en la RAM disponible. La página inferior está ausente y las tres superiores
forman la pila. PAE usa la última página adicional para la tabla de 512 hojas.
La página virtual 0x5c000 corresponde al APIC local validado contra la MADT,
solo supervisor y sin caché. El mapa normal no contiene esta ventana.
Los espacios privados gestionados requieren confirmación de las demás CPU
que usan su raíz antes de modificar tablas o devolver marcos.
[Prueba de cambio de marco](ENTREGA-SINCRONIZACION-TLB.md).

Cada proceso NXE2 usa otro CR3, código virtual 0x400000 RO, pila 0x401000 RW y
datos a partir de 0x402000. El perfil normal admite cuatro páginas y el amplio
24. Los respaldos físicos se obtienen bajo demanda a partir de 8 MiB. Cada
región de datos mantiene su longitud lógica en bytes. El perfil extendido usa
128 páginas de datos entre 0x403e0000 y 0x40460000. Dos tablas privadas cubren
la ventana, fuera del primer GiB donde el kernel accede a sus alias físicos.
Desde 0.0.59, cada hoja se mantiene solo mientras haya datos en su tramo.
La primera cubre 32 páginas y la segunda 96, separadas por 0x40400000.
En PAE comparten un directorio adicional que se libera al retirar ambas.
[Coste y ciclo de vida](ENTREGA-TABLAS-DEMANDA.md).
[Contrato de regiones](ENTREGA-REGIONES-PRIVADAS.md).
En modo clásico el proceso reserva directorio, tabla de usuario, código y
pila. Con PAE reserva además el PDPT. Las tablas que cubren las guardas del
heap son supervisoras y se comparten. El kernel prepara el mapa privado al
crear el espacio y actualiza las hojas al modificar datos o permisos.
Durante el arranque, E820 debe cubrir el intervalo de tablas correspondiente
al modo elegido en la tabla anterior. Los datos pueden ser RO/RW. Pila y datos
son NX con PAE. El resto de alias permanece supervisor. La dirección
virtual 0x400000 de CPL3 no comparte el PE del mapa kernel.

NXE3 con pila fija conserva el inicio del código y la ventana alta de 128 páginas.
El intervalo 0x400000..0x404000 admite hasta cuatro páginas de código RO.
0x404000 y 0x409000 son entradas ausentes en la tabla privada. La pila
ocupa 0x405000..0x409000 y crece hacia abajo. Los marcos adicionales se
retiran junto con los datos al destruir el espacio.
[Contrato y límites](ENTREGA-PILA-PROTEGIDA.md).

En NXE3 dinámico la pila ocupa como máximo [0x405000, 0x415000).
Comienza solo con la página 0x414000. Las páginas 0x404000 y 0x415000
permanecen ausentes. Un fallo admisible puede añadir un marco de 4 KiB
por debajo del tramo respaldado. La destrucción incluye todas las páginas
acumuladas, hasta 154 marcos en total con código, datos y tablas PAE.
Antes de terminar, el proceso puede devolver el tramo bajo en páginas
completas. Se conservan la página superior y el intervalo desde ESP menos
32 bytes hasta el tope. Las páginas retiradas vuelven a quedar ausentes.
[Reglas de crecimiento](ENTREGA-PILA-DINAMICA.md) y
[recuperación explícita](ENTREGA-RECORTE-PILA.md).

Este mapa describe el prototipo actual. El arranque BIOS aun presupone memoria
convencional suficiente; las pruebas QEMU no certifican un equipo fisico. La
variante x64 comparte este linker, con ruta de arranque separada y limite de
archivo de 96 KiB adicional en build.ps1.

## Variante x64 desde 0.0.70

El mapa de regiones usa el mismo formato en 0x5000..0x5290. BIOS emplea
PML4, PDPT, directorio y tabla baja en 0x1000..0x5000. UEFI sitúa el
bloque GOP en 0x5500, PML4 en 0x6000, PDPT en 0x7000, directorios en
0x8000..0xc000 y la tabla baja en 0xc000..0xd000. Los metadatos físicos
ocupan 0x600000..0x680000 desde 0.0.77 (dos mapas de 256 KiB).
Seis directorios en 0x1a3000..0x1a9000 cubren las entradas 1, 2 y
4 a 7 del PDPT. La entrada 3 conserva la configuración de vídeo del
arranque. La página 0x1a9000..0x1aa000 aloja las copias de despacho
de los siete AP, solo supervisor y NX. El compilador comprueba los límites.

El asignador solo presta páginas útiles completas en 0x800000..0xc0000000
y 0x100000000..0x200000000. Ambos intervalos tienen identidad supervisora
con NX si está disponible. El mapa de x86 de la tabla inicial conserva
sus límites. [Permisos iniciales](ENTREGA-MEMORIA-X64.md) y
[ampliación a memoria alta](ENTREGA-RAM-CUARENTENA-X64.md).

Desde 0.0.71 se retira la página 0x80000..0x81000 en la base de la
pila del BSP x64. Desde 0.0.74, si UEFI reserva ese intervalo, NXK solicita
0x70000..0x80000, usa su primera página como guarda y transmite el tope
en 0x5008. La BSS contiene siete pilas IST alineadas a 4 KiB.
Cada una reserva 12 KiB, con 4 KiB de guarda inferior y 8 KiB útiles.
Otra página de 4 KiB contiene IDT, GDT y TSS en solo lectura tras cargar
TR. El enlazador comprueba que la BSS no exceda la reserva del núcleo.
[Excepciones en modo largo](ENTREGA-EXCEPCIONES-X64.md).

La sexta IST se dedica a las interrupciones del PIC. El gestor protege
también las [pilas de tareas x64](ENTREGA-RELOJ-X64.md) en el heap.
Cada ranura reserva al primer uso 16 KiB, de los que 8 KiB son útiles,
4 KiB corresponden a la guarda inferior y 4 KiB cubren la alineación.
Ocho ranuras consumen 128 KiB que se reutilizan. La cuenta de guardas
pasa de ocho al arrancar a dieciséis con las ocho ranuras inicializadas.
La séptima IST atiende la salida y los servicios por los vectores 48 y 49.

Al iniciar los [AP x64](ENTREGA-SMP-X64.md), NXK usa 0x1a0000..0x1a2000
para directorio y tabla de la página xAPIC en 0x200000000. La tabla en
0x1a2000..0x1a3000 divide una hoja de 2 MiB de la identidad en páginas de
4 KiB. Cada AP reserva 27 de ellas. La primera contiene IDT, GDT y TSS,
las 21 siguientes alojan siete IST y las últimas cinco la pila principal.
Ocho guardas por AP quedan ausentes. El resto de la hoja sigue disponible
para el asignador. NXE1 conserva sus 128 KiB en 0x180000..0x1a0000.

Cada [proceso x64](ENTREGA-USUARIO-X64.md) reserva siete marcos de 4 KiB.
Cuatro contienen PML4, PDPT, directorio y tabla. PML4[0] conserva el mapa
supervisor. En PML4[1], desde `0x8000000000`, las páginas 0, 1 y 3
corresponden a código RX, datos RW/NX y pila RW/NX. Las páginas 2 y 4
están ausentes. Estos huecos privados no cuentan como guardas del núcleo.
