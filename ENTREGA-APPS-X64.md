# NXK 0.0.74 · Aplicaciones y reparto x64

Base 1d74494, rama kernel/apps-x64-v074, integración de Codex.
Contrato aditivo para el perfil NX64 de NXE en volumen NXFS de lectura.
Cabecera de 16 bytes con firma NX64, versión 1, longitud de texto y datos
en u32 little endian. Código nativo verificado de repertorio limitado en
CPL3, una página por segmento y salida INT 48 sin cambios. INT 49 ofrece
PID, reloj, copia de texto, cesión y CPU. Reparto entre BSP y un AP xAPIC
con tablas de excepciones y pilas privadas por CPU. El BSP conserva
la propiedad del grupo. Arranque explícito, conservar la vía monoprocesador.

## Probar una aplicación propia

Desde la raíz del proyecto con las herramientas locales de NXK, crear un
volumen nuevo. El ensamblador rechaza sobrescribir un archivo existente.

```powershell
.\build.ps1 -Architecture x64
.\tools\python\python.exe -X utf8 lenguaje/nxe64.py lenguaje/ejemplos/hola64.nxa64 -o build/apps64.img --volumen hola.nxe
.\run.ps1 -Architecture x64 -Procesadores 2 -Volumen build/apps64.img
```

En NXK, escribir una orden por línea. El proceso adicional da trabajo a
la segunda CPU. `cpu iniciar` es opcional y se puede repetir.

```text
cpu iniciar
volumen montar
proceso cargar hola.nxe
proceso crear 3
proceso ejecutar
proceso listar
cpu
proceso limpiar
salud
```

La aplicación muestra `Hola desde NXK de 64 bits` y devuelve 42 (0x2A).
`proceso listar` conserva el último procesador lógico, los desalojos, el
número de llamadas y el texto. `cpu` indica el ID físico del AP y los
turnos que completó. En la prueba manual con 64 MiB se recuperaron las
14 páginas privadas de los dos procesos. `-SoloSerie` usa la terminal en
vez de GTK. Escribir cada comando manualmente, la UART puede perder caracteres
al pegar líneas enteras de golpe.

## Contrato de la aplicación

El ensamblador `lenguaje/nxe64.py` acepta una instrucción por línea.
Sin `--volumen` genera solamente el ejecutable. El archivo admite 4096 bytes
en total. El cargador lee una copia verificada por NXFS1 o NXFS2 desde
el esclavo IDE primario y comprueba versión, tamaños y todas las instrucciones.
No se confía en la extensión. La huella de NXFS detecta daños accidentales
y no acredita la autoría. El disco se puede desmontar después de cargar.

| Orden | Acción |
| --- | --- |
| `valor N` | Carga en RAX un entero sin signo de 64 bits. |
| `sumar N` | Suma un inmediato de 32 bits con signo a RAX. |
| `contar N` | Cuenta hacia cero en RCX, con desalojo por reloj. |
| `escribir texto` | Servicio 2, acumula ASCII imprimible hasta 128 bytes por proceso. |
| `pid`, `reloj`, `ceder`, `cpu` | Servicios 0, 1, 3 y 4 respectivamente. |
| `salir` | INT 48 termina el proceso con el valor de RAX. Debe ir al final. |

La CPU ejecuta directamente los bytes verificados. Solo se permiten MOV de
inmediatos a RAX, RCX, RSI o RDI, ADD a RAX, un bucle fijo DEC/JNZ y las
dos puertas. El verificador consume los inmediatos completos, sin permitir
saltos libres. Código RX y datos RW/NX comienzan en 0x8000000000 y
0x8000001000. RDI y RSI iniciales indican la base y longitud de datos.

INT 49 toma el servicio en RAX y devuelve ahí el resultado. Cada servicio
consume un evento y devuelve el control al planificador. El 2 recibe en RDI
y RSI dirección y longitud. El núcleo valida el rango completo en la hoja de
datos y copia por el marco físico del proceso. Devuelve los bytes añadidos.
El texto queda en el proceso hasta su liberación. La cesión devuelve cero.
El reloj cuenta pulsos del PIT del BSP. CPU devuelve 0 o 1 al hacer la llamada,
aunque el proceso pueda migrar después. Un error devuelve UINT64_MAX.
No hay acceso directo de la aplicación a puertos, disco ni punteros del núcleo.

## Reparto y límites

El BSP comprueba ACPI y xAPIC, instala el mapa supervisor de MMIO y envía
INIT y SIPI a un solo ID físico. El trampolín está en una página RX alineada
del núcleo. El trabajador usa su propia TSS, IDT, GDT, pilas con guarda y
temporizador APIC local. Debe recibir dos pulsos antes de admitir trabajo.
El BSP sigue usando el PIT. No se calibra la frecuencia del temporizador local.

El BSP elige hasta dos procesos distintos en orden circular, publica uno y
ejecuta el otro. Una entrega con semántica de liberación y adquisición protege
la transferencia. Cada CPU restaura CR3 antes de devolver el proceso. El BSP
espera confirmación antes de inspeccionar o liberar los mapas. Si no hay
confirmación tras 200 pulsos del BSP, se fuerza una excepción fatal para
evitar reutilizar memoria activa. No hay recuperación de un AP bloqueado
ni vigilancia independiente si se pierde también el PIT.

El grupo sigue en primer plano, con cuatro plazas y dos CPU activas como
máximo. Sin xAPIC compatible o sin tablas ACPI accesibles se conserva una CPU.
Se requiere NX y PIT para ejecutar en CPL3. No se admite x2APIC, paginación
remota concurrente, binarios PE/ELF arbitrarios ni FPU/SIMD de usuario.
La aplicación integrada NXE1 de confianza usa una vía separada.

## Procedencia y comprobaciones

Se amplían el asignador, ACPI/MADT, ATA, NXFS y los puentes C y ensamblador
de NXK. El nuevo emisor en Python usa la biblioteca estándar y el creador
de volúmenes del proyecto. NEXTRY ASM general todavía no genera este perfil.
Sin dependencias externas nuevas ni código de otros núcleos.

```powershell
.\test.ps1 -Architecture x86 -MemoryMatrix -Uefi -RondasEstabilidad 2
.\test.ps1 -Architecture x86 -Uefi
.\test.ps1 -Architecture x64 -MemoryMatrix -Uefi
```

Pasaron en QEMU las matrices BIOS de 32, 64, 128 y 1024 MiB en ambas
arquitecturas, UEFI IA32 y x64, las pruebas x86 de SMP y dos rondas por
perfil de estabilidad. Se repitió la regresión x86 de 64 MiB y UEFI tras
unificar la reserva alternativa de pila. En x64 pasaron GOP y serie, los
casos sin PIT o NX, seis fallos locales y 512 desalojos o más en cuatro procesos.
La imagen normal ocupó 57 360 bytes y la de pruebas 61 456 bytes. Se amplió
el cargador BIOS a tres lecturas de 32 KiB y se igualó el límite de UEFI.

`lenguaje/pruebas_apps_x64.py --uefi` comprobó BIOS con una y dos CPU y UEFI
con cuatro CPU virtuales (dos activas). Verificó turnos, llamadas, mensajes,
PID, resultado de 42, recuperación de páginas y disco intacto. Se rechazaron
entradas ausentes, truncadas, con firma de formato errónea, instrucción no
admitida y huella dañada. Una copia que cruzaba el final de datos devolvió
error. La prueba `lenguaje/pruebas_excepciones_x64.py --uefi` confirmó
el diagnóstico de la guarda en BIOS, UEFI y UEFI de cuatro CPU con la pila
alternativa (RSP 0x71000, CR2 0x70ff8). No se probaron equipos físicos ni se midieron mejoras de rendimiento.
