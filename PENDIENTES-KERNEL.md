# Trabajo restante del kernel

**Estabilidad x86.** [Diagnóstico y pruebas de resistencia](ENTREGA-ESTABILIDAD-X86.md).
Pendientes las series de varias horas, los cortes controlados de escritura
y la validación en hardware físico.

**Arranque.** NXK 0.0.56 añade UEFI x64 y consola GOP al arranque BIOS e IA32.
Quedan la validación con firmware físico, la ampliación de formatos y direcciones
GOP y la prueba con Secure Boot firmado.
[Casos de prueba y límites](ENTREGA-UEFI-X64-GOP.md).

**Modo largo.** [Memoria física x64](ENTREGA-RELEVO-X64.md) hasta
32 GiB con el intervalo PCI excluido. La [IDT x64 y las pilas IST](ENTREGA-EXCEPCIONES-X64.md) cubren
excepciones en la CPU de arranque. Falta probar el doble fallo, NMI y
errores de máquina en escenarios controlados. Ya funcionan [IRQ0 y las
tareas cooperativas](ENTREGA-RELOJ-X64.md). Los AP detectan la pérdida de pulsos del PIT
y solicitan su rearme. En reposo de consola el relevo puede continuar con
pulsos xAPIC locales. Falta una fuente de tiempo alternativa calibrada.
Los [procesos x64 en CPL3](ENTREGA-USUARIO-X64.md) ya tienen desalojo en el BSP.
El [perfil NX64](ENTREGA-APPS-X64.md) ofrece segmentos separados, servicios
y [hasta siete AP con trabajo por rondas](ENTREGA-SMP-X64.md). Los buzones
escalares ya permiten recibir con plazo. Falta añadir espera de envío
y transferencia de recursos, guardar contexto extendido y calibrar el
reloj local. El rescate por IPI requiere un AP que aún atienda interrupciones.
Si el AP no responde, ya se puede aislar su proceso y continuar en las CPU
sanas. El [relevo del BSP](ENTREGA-RONDAS-X64.md) cubre la consola
en reposo, la espera IPC, la ejecución de usuario en rondas individuales
y paralelas y la espera previa al rescate de un AP. Quedan la recuperación
durante una IPI de rescate en curso o una sección crítica, el relevo
de un segundo titular, el reinicio seguro de una CPU y la invalidación
remota antes de modificar raíces activas. Superar 32 GiB exige reubicar
los mapas físicos.
ACPI todavía requiere tablas en la memoria baja.

**Memoria y CPU.** NXK 0.0.63 coordina los mapas privados y prueba la
invalidación remota con dos CPU en una imagen BIOS de laboratorio. Para
llevarla al arranque normal, la rama [MADT](ENTREGA-MADT.md) ya enumera
procesadores lógicos en BIOS x86 y UEFI IA32. Identifica la CPU de arranque
en modo xAPIC y contrasta la dirección física con el registro de la CPU.
El [laboratorio paralelo](ENTREGA-PARALELO.md) prepara pilas protegidas,
GDT, TSS y buzones para los secundarios en BIOS y UEFI IA32. Ejecuta
sondas CPL3 con mapas independientes y permite continuar si faltan AP
al cerrar la admisión. El [reparto por afinidad](ENTREGA-REPARTO-SMP.md)
permite elegir entre los procesadores admitidos y cancelar trabajos pendientes
en el laboratorio. Las [pilas dinámicas](ENTREGA-PILAS-AP.md) ya tienen
guarda y reserva por grupo. Falta poder atender excepciones con la pila
agotada y recuperar el fallo de un AP admitido antes de integrar el
arranque de AP en la imagen normal. Sincronizar el planificador y las retenciones IPC antes
de ejecutar procesos en paralelo. Medir latencia bajo contención y evaluar
la invalidación de mapas compartidos del núcleo.
[Diseño y pruebas](ENTREGA-SINCRONIZACION-TLB.md).

En v0.0.54 se pueden leer dos generaciones de catálogo NXFC1. El siguiente
hito de almacenamiento es reservar extensiones para una actualización conservando
las de ambas generaciones y probar cuándo se pueden reutilizar tras una interrupción.
[Contrato del formato](ENTREGA-CATALOGOS-NXFC.md).

La tabla siguiente registra la base v0.0.48.

| Área | Estado comprobado | Siguiente evidencia necesaria |
| --- | --- | --- |
| Memoria, procesos y planificación | Páginas físicas, espacios CPL3, permisos RO/RW, NX, preempción y mapas persistentes entre turnos | Varias tablas de hojas, más recursos por proceso y sincronización probada antes de SMP |
| Sistemas de archivos y controladores | RAMFS, NXFS1 y NXFS2 de solo lectura; NXFS2 verifica por sector y procesa archivos mayores de 4 KiB en ventanas acotadas; ATA PIO cooperativo y PCI | Directorios, varios volúmenes, escritura NXFS y más controladores; ampliar la matriz VirtualBox |
| Seguridad, estabilidad y originalidad | Aislamiento CPL3, límites de segmento, permisos por página y comprobación de rangos, solapamientos, relleno y huellas; fallos ATA host en tabla/datos y regresiones QEMU | Fuzzing de tablas y cabeceras, fallos ATA en cada fase, prueba física en ASUS y auditoría de procedencia continua |
| Rendimiento y optimización | QEMU cuantifica reservas y preparación de mapas; ambos mapas de procesos arrancan en VirtualBox | Perfiles de planificador y E/S. Medir latencia y memoria antes de optimizar |

Los espacios privados conservan su mapa durante los cambios de turno.
Antes de habilitar otra CPU se necesitan exclusión mutua para el asignador,
invalidación de traducciones en otras CPU y una prueba simultánea de cambio
de permisos, liberación y reactivación. También falta probar guardas y
mapas de firmware en la ASUS física.

Existe un filtro saliente por IDs completos; faltan canales con identidad y
permisos independientes de los procesos. MINI NXK tiene paneles graficos fijos
y terminal con teclado; faltan raton, ventanas y aplicaciones graficas.

ATA valida inicio y cierre de lectura/IDENTIFY. Sus plazos usan el reloj PIT
y el límite de sondeos sigue activo. `discos estado` consulta la fase y el
límite alcanzado sin acceder al disco. El canal primario se puede reiniciar
manualmente. Las lecturas NXFS gestionadas avanzan por sondeos acotados.
La transferencia de 256 palabras y las operaciones de consola siguen
siendo síncronas. Quedan pendientes IRQ, DMA y AHCI. Un fallo al escribir
no revierte bytes enviados al disco.

El siguiente bloque propuesto es espera de dispositivos, recursos por proceso
y permisos por canal/objeto. Los permisos generales y filtros por nombre ya existen. IPC de valores uint32 ya espera espacio al enviar y permite
observar resultados; faltan canales con permisos y transferencia de datos
mayores. El detector cubre dependencias explicitas al registrarlas y despacharlas,
no todos los bloqueos de un programa. La preempcion CPL3 ya existe; el kernel sigue
cooperativo.

## Camino hacia VerseOS, VirtualBox y DOOM 1993

| Prioridad | Área | Hito que desbloquea el siguiente paso |
| --- | --- | --- |
| 1 | Memoria y procesos | Ejecutables y regiones privadas con longitud variable, permisos por página y límites medidos en 32 MiB. El espacio actual limita el código a 4 KiB y los datos a 16 KiB. |
| 2 | Archivos y controladores | NXFS2 ya lee archivos mayores de 4 KiB. Falta una imagen WAD libre de prueba y ampliar la memoria privada para cargar datos grandes. |
| 3 | Seguridad y estabilidad | ABI de servicios CPL3 versionada, verificación de límites de archivos y aislamiento de errores durante cargas grandes. |
| 4 | Video y rendimiento | Modo VGA 13h con escritura de píxeles acotada, entrada de teclado con eventos y temporizador de cuadros medido. |
| 5 | Compatibilidad | Probar VirtualBox con PAE realmente ausente de CPUID, además de PAE/NX y NX oculto; registrar BIOS, IDE, VGA y CPU x86 por versión. Después, ejecutar una aplicación gráfica propia antes de adaptar un juego. |

NXK ya usa modo VGA 13h para MINI NXK, pero solo ofrece una interfaz fija.
La rama pasó dos arranques en VirtualBox 7.2.22 con BIOS, IDE PIIX4, una CPU y
64 MiB: PAE/NX en `build/vbox-v046-check/serial.log` y paginación clásica con
NX oculto en CPUID en `build/vbox-v046-classic-mask/serial.log`. La segunda
prueba aún expone PAE; falta probarlo ausente de CPUID y probar el equipo ASUS
físico. La matriz de memoria y los perfiles Atom N270/Pentium III se ejecutaron
en QEMU. DOOM 1993 todavía no se puede ejecutar: hace falta una adaptación de
su código y ABI para NXE2, además de memoria, entrada, gráficos y acceso al
WAD. No se incorporará código propietario o extraído del juego. Se puede
validar el cargador futuro con un WAD libre que permita su uso.

VirtualBox con IDE PIIX4 montó NXFS2 y su consola devolvió 70.000 bytes
exactos. En QEMU se comprobó la lectura desde un proceso. Quedan pendientes
la ASUS física y ampliar la ventana virtual de los procesos NXE2.

Cada entrega debe incluir pruebas negativas y conservar aplicaciones anteriores.
No se habilita una capacidad solo por agregar su nombre al listado.
