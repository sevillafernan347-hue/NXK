# Estado de NXK

Versión de desarrollo 0.0.81. En x64, los temporizadores locales de los
secundarios permiten [vigilar y rearmar el PIT de la CPU principal](ENTREGA-VIGILANCIA-X64.md).
El [relevo de rondas paralelas](ENTREGA-RONDAS-X64.md) permite continuar
si la CPU principal se detiene en CPL3 o esperando un resultado remoto
antes del rescate por IPI. El sucesor conserva los turnos pendientes,
reúne los resultados de los demás núcleos y resuelve IPC en orden. Los
procesos interrumpidos en CPU bloqueadas quedan aislados y sus marcos se
retienen hasta confirmar la salida de CR3. Se conserva el relevo desde
la consola en reposo y desde una espera IPC.
El gestor admite marcos entre 4 y 32 GiB y [mantiene en cuarentena las páginas de un proceso](ENTREGA-RAM-CUARENTENA-X64.md)
si la CPU que lo ejecuta no confirma su salida tras el rescate.

En x64, [los buzones, la memoria alta y el
rescate de CPU secundarias](ENTREGA-IPC-RAM-X64.md) se integran en el
planificador.
En x64 se pueden [cargar programas NX64](ENTREGA-APPS-X64.md)
desde NXFS, llamar a nueve servicios y [ejecutar hasta ocho procesos en paralelo](ENTREGA-SMP-X64.md)
con los secundarios activados. El planificador admite hasta ocho
procesos de usuario en total y conserva el modo de una sola CPU.

En x64 el [planificador de usuario](ENTREGA-USUARIO-X64.md)
alterna hasta ocho procesos en CPL3 con una raíz de paginación
por proceso, una pila privada y un turno por pulso de IRQ0. Requiere NX y PIT.
El grupo se ejecuta en primer plano hasta agotar el presupuesto o terminar.

En x64 el [temporizador y el planificador](ENTREGA-RELOJ-X64.md)
permiten ejecutar hasta ocho tareas cooperativas en la CPU de arranque.
Hay buzones, esperas con plazo, semáforos y mutex.

En modo largo, las [excepciones del BSP](ENTREGA-EXCEPCIONES-X64.md)
usan pilas IST con guarda. Se cubren los vectores 0 a 31. Solo las sondas
de la imagen de pruebas pueden reanudar una excepción interna del núcleo.

El [núcleo x64](ENTREGA-MEMORIA-X64.md)
activa el gestor de páginas físicas en BIOS y UEFI, protege el código
contra escritura y marca la RAM de datos como no ejecutable si hay NX.

El laboratorio x86 reserva una pila con guarda
por CPU secundaria en RAM disponible. La consola normal comprueba la reserva
con [`cpu pilas`](ENTREGA-PILAS-AP.md) e informa la topología con
`cpu`. El [laboratorio SMP](ENTREGA-REPARTO-SMP.md) reparte trabajos
de memoria entre procesadores disponibles y asigna las pruebas de usuario
a las CPU elegidas. Se puede cancelar un trabajo antes de que empiece.

Las tareas cooperativas x86 esperan por
orden de llegada cuando un mutex está ocupado. La cancelación de una tarea
con turno reservado entrega la reserva a la siguiente.
[Alcance y pruebas](ENTREGA-MUTEX-FIFO.md).

En x86 se pueden listar las dos generaciones
de NXPD1 y rescatar un archivo sin sustituir los demás. El planificador
cooperativo admite límites por activaciones además de los plazos por reloj.
[Guía y límites](ENTREGA-RECUPERACION-SELECTIVA.md).

La consola x86 compara RAM con NXPD1,
recupera la generación anterior y reconstruye un respaldo vacío o dañado
a partir de la copia válida. [Pruebas y límites](ENTREGA-ESTABILIDAD-V065.md).
El arranque habitual conserva una CPU.
Las pruebas con hasta ocho CPU son de laboratorio (ENTREGA-PARALELO.md).

Cuatro procesos CPL3 con memoria privada, preempcion,
esperas, mensajes, resultados, permisos y listas de archivos por proceso.
El perfil extendido x86 ofrece 128 páginas privadas en dos tablas de datos.
Las tablas altas y su directorio PAE se reservan y liberan bajo demanda.
En NXE2 el espacio vacío ocupa cuatro marcos en clásico y cinco con PAE,
en los tres perfiles. Ver ENTREGA-TABLAS-DEMANDA.md.
En NXE3 fijo se asignan entre una y cuatro páginas de código, cuatro de pila y
dos guardas sin respaldo. Requiere el perfil extendido y un proceso x86.
Ver ENTREGA-PILA-PROTEGIDA.md.
El perfil NXE3 dinámico asigna entre una y dieciséis páginas de pila.
Solo puede crecer a la página contigua mediante una escritura de usuario.
El proceso puede ceder páginas mediante `recortar_pila()`. El asignador
físico serializa las reservas, devoluciones y consultas. Los espacios privados
comparten un cerrojo. NXK registra las raíces activas por CPU y puede
coordinar su invalidación antes de devolver marcos. Se probó el protocolo
con dos CPU en una imagen BIOS específica. El planificador y el arranque
normal mantienen una CPU. Ver ENTREGA-SINCRONIZACION-TLB.md.
Ver ENTREGA-PILA-DINAMICA.md y ENTREGA-RECORTE-PILA.md.
Ver ENTREGA-VENTANA-VIRTUAL.md.
Los procesos CPL3 administran regiones de datos medidas en bytes.
Ver ENTREGA-REGIONES-PRIVADAS.md.
UEFI IA32 usa el mismo kernel x86 que BIOS. La variante x64 incorpora UEFI y
una consola GOP. Ver ENTREGA-UEFI-X64-GOP.md.
NXFC1 admite dos catálogos de solo lectura, con diagnóstico por banco en x86.
Ver ENTREGA-CATALOGOS-NXFC.md.
NXPD1 separa los fallos antes de publicar de las confirmaciones inciertas.
Ver ENTREGA-PERSISTENCIA-CONFIRMACION.md.
NXFS2 aísla los fallos de precarga y visita archivos cortos en una pasada.
Ver ENTREGA-NXFS-INTEGRIDAD.md.
Datos privados con proteccion RO/RW por pagina y validacion de buffers.
Perfil opcional de 24 páginas (96 KiB), ver ENTREGA-DATOS-AMPLIOS.md.
Canales IPC con cola FIFO, autorización y revocación por objeto.
NXE2 gestionado puede operarlos por INT 0x81/28. Ver ENTREGA-IPC-USUARIO.md.
Ver ENTREGA-IPC-CANALES.md.
Filtro saliente de mensajes por IDs completos y experimento grafico MINI NXK.
Diagnostico kernel de fragmentacion fisica y coherencia de mapas/contadores.
Cada proceso conserva sus tablas entre turnos. El asignador reserva de una
vez las páginas dispersas del espacio o sus datos y valida la lista al destruirlo.
ATA: lectura e identificacion solo publican al cerrar BSY/DRQ, con errores
diferenciados y pruebas de fallos usando el controlador real con puertos simulados.
Diagnostico ATA independiente por unidad: fases, resultado, registros y sondeos;
consulta por API kernel y consola sin I/O. Guia en ENTREGA-ATA-DIAGNOSTICO.md.
Las esperas ATA tienen plazo PIT y límite de sondeos. El diagnóstico
identifica cuál se agotó. Ver ENTREGA-PLAZOS-ATA.md.
El canal IDE primario se puede reiniciar desde la consola. NXFS invalida
su catálogo cuando el canal se reinicia. Ver ENTREGA-REINICIO-ATA.md.
IDENTIFY comprueba reposo antes de emitir. NXFS exige cabeceras canonicas.
Mostrar contenido NXFS reutiliza un buffer y verifica antes de emitir bytes.
Modo usuario y procesos CPL3 muestran archivos NXFS mediante tramos verificados.
La consulta de archivos visibles indica origen y longitud sin usar ATA.
NXFS distingue un volumen montado sin archivos de un volumen desmontado.
El desmontaje invalida el catalogo y los datos que esperaban la siguiente lectura.
`volumen verificar` comprueba los archivos del disco y separa fallos de lectura
de huellas incorrectas. Consulta ENTREGA-VERIFICAR-NXFS.md.
La verificación por turnos procesa un sector entre turnos de procesos CPL3.
La consola permite avanzar a mano, consultar y cancelar la tarea.
Las lecturas NXFS de procesos gestionados también avanzan entre turnos.
El kernel protege las páginas de destino y comprueba la huella completa
antes de entregar bytes. Consulta ENTREGA-LECTURA-DIFERIDA.md.
NXFS2 amplía la lectura de disco por encima de 4 KiB con una tabla de huellas
por sector y ventanas acotadas de 4 KiB. NXFS1 mantiene su límite histórico.
El creador limita las imágenes NXFS2 a 128 MiB; el controlador sigue siendo
de solo lectura. Un proceso CPL3 en QEMU y la consola en VirtualBox leyeron
70.000 bytes. La demo directa `usuario nextry` conserva su
límite temporal de 100 ticks; usa procesos para lecturas largas. Ver
ENTREGA-NXFS-EXTENSO.md.
El controlador ATA conserva las fases de la lectura entre turnos de
procesos. `discos estado` identifica un sector pendiente o descartado.
Consulta ENTREGA-ATA-COOPERATIVA.md.
Toda entrada a CPL3 instala el límite de su página de código y bloquea
los registros extendidos. Las lecturas completas de NXFS en procesos
gestionados pueden ceder igual que las lecturas por tramos.
Consulta ENTREGA-SEGURIDAD-CPL3.md.
El arranque x86 elige PAE con NX cuando el procesador lo permite.
La pila y los datos de CPL3 llevan NX en ese modo. Cada espacio ocupa cuatro
páginas básicas en modo clásico y cinco con PAE, más los datos opcionales.
El arranque valida la RAM de las tablas que instalará. Consulta
[la entrega de memoria](ENTREGA-MEMORIA-TURNOS.md).
Siguientes hitos en PENDIENTES-KERNEL.md.

Auditoria de procedencia: matriz alfanumerica de MINI NXK redibujada para el
proyecto; mapa PS/2 conservado como traduccion de codigos Set 1 documentados.
Evidencias, limites y licencia del proyecto pendientes de definir en
AUDITORIA-PROCEDENCIA.md.

El registro siguiente conserva las etapas anteriores: cada entrada describe
lo disponible en esa entrega, incluidas limitaciones resueltas posteriormente.

Entrega inicial: 31 de octubre de 2026.

- Kernel y cargador de arranque propios en C y ensamblador.
- Variante principal x86 de 32 bits, con cargador BIOS y entrada C propios. Probada en CPU `qemu32` con 32, 64, 128 y 1024 MiB. La variante x64 se conserva.
- Arranque BIOS x86-64 probado en QEMU con 64 MiB de RAM.
- Objetivo de equipos con 1 GB de RAM documentado en `COMPATIBILIDAD.md`. Pruebas de arranque superadas con 32, 64, 128 y 1024 MiB en QEMU; no equivalen a compatibilidad con una ASUS fisica.
- Salida VGA y serie, comandos `help`, `version`, `mem`, `halt` y teclado PS/2 basico por sondeo.
- Asignador incremental de memoria de laboratorio.
- Compilador portatil Zig/Clang y emulador QEMU incluidos.
- Visual Studio Code instalado para el usuario, con extensiones C/C++ y ensamblador.
- Tareas del editor para compilar, ejecutar y comprobar el arranque.
- Biblioteca original: 200 titulos, mayormente en ingles. La seleccion `Biblioteca/Espanol` contiene 10 titulos; completar 200 en espanol, con reparto por tema, sigue pendiente.
- Arranque, entrada, entrada de excepciones, llenado y copia de memoria x86 escritos en NEXTRY ASM. El resto todavia depende principalmente de C; no es un kernel completo en NEXTRY.
- NXK Espanol 0.1: compilador inicial, reglas, pruebas y fuentes `.nxf`.
- Formato ejecutable NXE 1 con cabecera propia, cargador y aplicacion nativa probada en x86 y x64.
- Puente Win32 experimental: un EXE PE32 propio probado en Windows y NXK x86, con GetStdHandle, WriteFile y ExitProcess. No hay compatibilidad general de aplicaciones Windows.

## Comprobaciones realizadas

`test.ps1` arranca una imagen especial y comprueba el marcador `NXK: BOOT PASS` y el codigo de salida del dispositivo de pruebas de QEMU. Se verifico tanto desde PowerShell 7 como desde Windows PowerShell 5, que utilizan los accesos `.cmd`.

Una prueba adicional envio pulsaciones PS/2 mediante el monitor de QEMU y comprobo que `help` devuelve la lista de comandos. Tambien se inspecciono visualmente la ventana del emulador con el arranque de NXK.

Los 200 archivos principales de la biblioteca se comprobaron contra sus hashes SHA-256 y contra el reparto de 20 titulos por tema. No se contaron duplicados binarios como libros distintos.

## Siguiente etapa

Mapa BIOS E820 agregado al arranque NEXTRY ASM x86. `kernel/ram.c` informa
RAM utilizable por debajo de 4 GiB; el comando `mem` la distingue del heap.
Pruebas de deteccion superadas en QEMU con 32, 64, 128 y 1024 MiB.
El mapa ya alimenta un gestor de paginas fisicas x86: reserva/liberacion de 4 KiB,
limite inicial 1 GiB, exclusion de regiones reservadas y proteccion de los primeros
8 MiB. Los metadatos usan 64 KiB en 0x600000, verificados contra el mapa BIOS.
Desde 0.0.70 el arranque x64 también proporciona el mapa y habilita el gestor.
Desde 0.0.79 sus dos mapas de bits ocupan 2 MiB en total.
Pruebas de agotamiento y recuperacion de todas las paginas superadas en las cuatro
configuraciones x86; tambien solapamientos, doble liberacion y direcciones invalidas.
Cada pagina fisica ahora se limpia al reservarla; las pruebas comprueban que los
datos escritos antes de liberarla no aparezcan en su siguiente uso.
El gestor tambien puede excluir rangos de dispositivos o firmware, con pruebas
para rangos parciales, repetidos y que cruzan paginas prestadas.
Sigue pendiente memoria virtual y uso del gestor por tareas. El heap antiguo sigue
siendo incremental; no tiene liberacion. El nuevo gestor es un puente C pendiente
de migrar a NEXTRY. Diagnostico detallado de excepciones implementado en la rama de trabajo.
Lee `COLABORACION.md` para repartir tareas entre cuentas con copias separadas.

Se agregaron comentarios de lectura a los 53 archivos fuente y lanzadores propios.
Consulta `LEER-CODIGO.md` para recorrerlos en orden. `lib/mover32.nxa` implementa
movimiento con solapamiento; sus pruebas cubren 2112 combinaciones por arranque.
Los cargadores NXE y PE32 ahora usan nuestra copia de memoria x86.

Ya existe una IDT inicial x86 que detiene la CPU ante excepciones. Ahora muestra vector, codigo de error, EIP y registros; pruebas provocadas de INT3, instruccion invalida y proteccion general. El prototipo aun no tiene procesos, planificador, sistema de archivos, red, escritorio grafico o soporte para arrancar directamente en una laptop UEFI.

Ultima comprobacion: copia de memoria NEXTRY ASM con longitudes 0, 1, 3, 16, 17 y 256, direcciones desalineadas, retorno del destino, origen intacto y centinelas. Arranque y pruebas superadas en x86 con 32, 64, 128 y 1024 MiB y en x64 con 64 MiB. Esto no garantiza ausencia de errores.

Temporizador inicial x86: PIT ~100 Hz, PIC con IRQ0, contador consultable con
`tiempo`. Pruebas de cinco ticks y retorno IRQ superadas en las cuatro
configuraciones de RAM. Sigue sin planificador. Ver ENTREGA-RELOJ.md.

Entrada IRQ0 migrada a kernel/reloj32.nxa. El ensamblador propio ya permite
recuperar registros generales y retornar de una interrupcion x86.

Demostracion inicial de tareas cooperativas x86 disponible con `tareas`.
Dos pilas privadas, cuatro turnos por tarea y variables locales preservadas.
Cambio de contexto en NEXTRY ASM y organizacion en C; sin preempcion ni
aislamiento. Validacion: ENTREGA-TAREAS.md.

Integracion en main: diagnostico de excepciones, PIT, tareas cooperativas y
validacion PE. El gestor fisico ahora rechaza operaciones antes de inicializar
sus metadatos, evitando accesos a una zona RAM aun no validada. Prueba previa
al inicio y matriz x86 32/64/128/1024 MiB superadas.

Archivos RAM propios disponibles: crear/reemplazar, leer, listar y borrar.
Ocho entradas de 256 bytes, sin persistencia. Ver ENTREGA-ARCHIVOS-RAM.md.

Tareas cooperativas: estado DORMIDA y despertar por plazos PIT, reposo HLT
cuando ninguna esta lista y finalizacion al retornar del trabajo. Demo `tareas`
verificada en matriz x86; sigue sin preempcion ni API general de procesos.

NEXTRY acepta tipos explicitos entero/logico/texto y constantes tipadas.
El modulo kernel/inicio.nxf ya usa declaraciones explicitas. 19 pruebas del
compilador, matriz x86 y regresion x64 superadas. entero sigue siendo uint32
sin signo; los tipos con signo, decimales y enteros largos no estan implementados.
Build y test aceptan -FuenteApp para integrar y probar aplicaciones propias
sin editar fuentes del kernel. Ejemplo tipos.nxf ejecutado en x86 con 64 MiB.
El alias de consola sigue siendo ejecutar hola.nxe. Imagen local x86 actual
contiene tipos.nxf como demostracion. El PDF anterior no incluye esta extension;
la referencia actualizada esta en lenguaje/REGLAS.md.

El gestor fisico x86 reserva y libera bloques contiguos con alineacion en
paginas. Validacion completa antes de liberar, borrado y pruebas negativas.
Ver ENTREGA-BLOQUES-MEMORIA.md y la sincronización añadida en 0.0.62.

Paginacion inicial x86 activada: mapeo identidad 1 GiB, solo supervisor, pagina
cero ausente y codigo/rodata del kernel protegidos con CR0.WP. Diagnostico CR2
para fallos de pagina. No constituye aislamiento de procesos; ver
ENTREGA-PAGINACION.md para pruebas y limites.

Las pilas de las dos tareas x86 ahora tienen pagina de guarda ausente y
reservas reutilizables. Sin pila de emergencia aun; detalles y limites en
ENTREGA-PAGINACION.md.

Guardas: validacion de paginacion activa y heap reservado; contador observable
con mem y pruebas de idempotencia/reutilizacion. Lenguajes del repositorio
actualizados en .gitattributes, README y LENGUAJES.md.

Doble fallo x86: puerta de tarea y TSS de emergencia con pila independiente,
probadas provocando un fallo sobre la guarda con ESP inutilizable. El manejador
informa ESP anterior y detiene el kernel; no recupera procesos. Ver
ENTREGA-EMERGENCIA.md. Sustituye la limitacion previa de ausencia de pila
de emergencia para doble fallo.

Prueba inicial de modo usuario x86: segmentos DPL3, paginas usuario y pila SS0/ESP0. INT 0x80 autorizado; CLI y escritura sobre kernel rechazadas. Solo pruebas fatales; aplicaciones habituales siguen ring0. Ver ENTREGA-MODO-USUARIO.md.

Comando usuario x86: demostracion conocida ring3 termina con codigo 42 y devuelve control al kernel. Repetible sin consumo adicional de heap; permisos de paginas y puerta temporal restaurados. Sin preempcion ni recuperacion de fallos de usuario. Ver ENTREGA-MODO-USUARIO.md.

Recuperacion de la demostracion de usuario: cuatro fallos controlados vuelven al llamador y a consola; comando usuario fallos. Fallos ring0 y doble fallo siguen fatales. Matriz x86, diez escenarios anteriores, regresion x64 y consola automatizada superados. No es aun gestion general de procesos.

Diagnosticos de usuario: historial circular de ocho resultados (salida/vector/error/EIP/CR2), consultable con usuario estado e usuario historial. usuario nulo provoca y contiene un fallo conocido. Pruebas de limpieza, orden y limites del historial, matriz x86, x64 y consola superadas.

Puente de modo usuario migrado de GNU asm a tres fuentes NEXTRY ASM: entrada,
salida y aborto. Simbolos externos resueltos en dos pasadas y verificados.
Pruebas: ENTREGA-USUARIO-NXA.md. TSS/GDT y organizacion siguen en C.

La demostracion de usuario usa directorio y tabla inferior privados (CR3 separado) sin cambiar permisos del mapa kernel. Verifica restauracion y permisos originales tras cada salida. usuario fallos cubre seis casos, incluyendo escritura en tablas privadas y ESP usuario invalido; ambos contenidos. Historial incluye ESP. Matriz x86, x64 y consola superadas. Sigue siendo un unico espacio reutilizable, sin procesos generales ni preempcion. Ver ENTREGA-ESPACIO-USUARIO.md.

Proteccion de la demo: permisos usuario retirados por defecto de mapas heredados y habilitados solo en codigo/pila propios. Prueba normal usa su pila real; se agregan escritura sobre codigo propio y lectura del heap kernel. usuario fallos ejecuta ocho casos. Matriz x86, consola y regresion x64 superadas; aun sin NX ni procesos multiples.

Usuario con IRQ habilitada y limite PIT de diez ticks: usuario bucle recupera
consola sin cooperacion del programa. Sustituye la limitacion previa de IF
apagada durante esta demo. No es planificador preventivo entre procesos.
Construccion verifica bytes NXA enlazados y huellas de incbin. Ver
ENTREGA-LIMITE-USUARIO.md.

Primer servicio retornable usuario INT 0x81: salida de hasta 256 bytes con
validacion del rango y copia kernel. Comando usuario texto. Pruebas positivas,
punteros/longitudes invalidos y llamada desconocida. Cargador x86 ampliado a
48 KiB de imagen; x64 sigue 32 KiB. Ver ENTREGA-SERVICIO-CONSOLA.md.

NEXTRY CPL3: usuario nextry ejecuta fuente .nxf integrada con runtime de usuario,
texto y numeros mediante servicios validados. FuenteUsuario permite elegir
archivo al construir. Codigo de una pagina y pila propia; no cambia NXE ni
carga archivos externos. Ver ENTREGA-NEXTRY-USUARIO.md.

Aplicaciones NEXTRY protegidas pueden guardar, mostrar y borrar archivos RAM
mediante servicios validados. Destinos de lectura limitados a pila escribible.
Compilador con 20 pruebas y ejemplo completo; ver ENTREGA-ARCHIVOS-USUARIO.md.

Controlador ATA PIO de lectura x86: identifica IDE primario y lee sectores
LBA28 con limites, sondeos acotados y buffer temporal. Comando discos.
Validacion en QEMU: ENTREGA-ATA-LECTURA.md. Sin escrituras ni persistencia.

Volumen NXFS1 de solo lectura sobre imagen IDE secundaria: montaje, listado y
lectura hasta 4096 bytes con verificacion de huellas y metadatos. Comandos
volumen montar/listar/leer. Nueve imagenes de prueba superadas. Aun sin guardar
desde NXK al disco. Ver ENTREGA-VOLUMEN-NXFS.md.

NEXTRY protegido puede leer archivos NXFS montados con mostrar_archivo,
prioridad RAM y fallback solo por ausencia. Se verifican corrupcion/capacidad
antes de entregar datos a CPL3. Cinco escenarios dedicados con imagenes intactas
y ejemplo usuario_volumen.nxf. Ver ENTREGA-NEXTRY-LECTURA-NXFS.md.

Lectura parcial: servicio 5 con desplazamiento, validacion de EOF y destino.
mostrar_archivo en NEXTRY protegido muestra hasta 4096 bytes de NXFS usando
bloques de 256. Nueve escenarios, incluyendo patron completo de 4 KiB, mas
pruebas de limites en RAM/servicio. Ver ENTREGA-LECTURA-PARCIAL.md.

Carga NXE2 desde NXFS: ejecutar usuario nombre.nxe valida cabecera/arquitectura/
ABI/tamanos/huella antes de entrar a CPL3. Compilar-usuario genera .nxe separado
con -Salida. Fuente NEXTRY correcta termina con 0, errores con 1; demos puente
conservan 42. Ver lenguaje/FORMATO-NXE-USUARIO.md.

Cierre NXE2: dieciseis escenarios de disco superados, incluyendo registros
iniciales en cero, recargas sin crecimiento de heap y app leyendo datos del
mismo NXFS. Dos pruebas de empaquetador, 20 de lenguaje, siete de ensamblador,
diez escenarios previos de excepciones, matriz x86 y regresion x64 superados.
Imagen demo: build/x86/nxe-disco-pruebas/correcto.img.

NEXTRY protegido incorpora agregar_archivo y renombrar_archivo para RAM, con
validacion de punteros, capacidad y colisiones. Enlace de apps elimina runtime
no utilizado: ejemplo 726 bytes frente a 823 con los mismos objetos sin GC.
21 pruebas de compilador, ocho fuentes negativas, 16 NXE2 y matrices previas
superadas. Ver ENTREGA-ARCHIVOS-USUARIO-AMPLIADOS.md.

Copias visibles a RAM: copiar origen destino permite editar una copia de un
archivo NXFS sin alterar el disco, con limite de 256 bytes y sin reemplazar
destinos existentes. Rechazos no publican entradas parciales. Matriz x86,
nueve escenarios NXFS ampliados y regresion x64 superados. Puente C, sin nueva
instruccion NEXTRY ni escrituras persistentes. Ver ENTREGA-COPIA-ARCHIVOS.md.

La copia ya esta disponible como copiar_archivo en NEXTRY CPL3 y modulo kernel.
Servicio 8 copia ambos nombres a memoria kernel, sin reemplazo ni disco escrito.
Cinco casos de puente, diez escenarios de copia real, 22 pruebas de compilador
y matriz x86/x64 superados. Ver ENTREGA-COPIA-NEXTRY.md.
Cierre: once fuentes negativas y dieciseis escenarios NXE2 superados; ejemplo
independiente copia/edita/borra desde disco y admite tres recargas sin crecer
el heap. La consola general conserva sus pruebas.

Planificador reutilizable x86: ocho tareas kernel con callback/argumento, IDs
con generacion, consulta, ceder/dormir, cancelar/liberar y presupuesto reanudable.
Rondas circulares; pilas con guarda limpiadas al reutilizar; ocho slots reservan
96 KiB una sola vez. Buzones FIFO de cuatro mensajes con origen/valor, prueba
productor-consumidor de 32 mensajes. Consola permite preparar/listar/paso/
ejecutar/cancelar/limpiar, sin perder argumentos entre comandos. Matriz x86,
regresion x64, consola interactiva/general y pruebas de lenguaje/ASM superadas.
Puente C y cambio NEXTRY ASM; cooperativo, una CPU y ring0, sin preempcion ni
procesos usuario concurrentes. Ver ENTREGA-PLANIFICADOR.md.

Espera de mensajes kernel: nuevo estado ESPERANDO, plazo modular y despertar
al enviar; cancelar admite tareas esperando. Timeout conserva salida; mensaje
pendiente tiene prioridad al reanudar. Comando tareas mensajes con 16 envios.
Matriz x86, consola interactiva/general y regresion x64 superadas. Cargador
x86 ampliado a 56 KiB para la imagen de pruebas; reserva RAM sigue 64 KiB.
Detalles y limites: ENTREGA-ESPERA-MENSAJES.md.

Resultados de tareas: finalizar(codigo) y esperar_fin con plazo, varios
observadores, referencias que impiden liberar un destino prematuramente y
rechazo de ciclos. Cancelar despierta observadores y libera dependencias.
Nuevo estado ESPERANDO_FIN; consola muestra resultado/dependencia y comando
tareas resultados. Cadena de ocho tareas con propagacion 100..107 comprobada.
Puente C, cooperativo ring0. Ver ENTREGA-RESULTADOS-TAREAS.md.
Cierre de resultados: matriz x86 32/64/128/1024, regresion x64, consola del
planificador/general y dieciseis escenarios NXE2 superados. Lotes repetidos
mantienen heap y guardas; no cambia el formato de aplicaciones.

Envio con espera de espacio: enviar_esperando conserva el plazo original y
duerme emisores con buzon lleno. Recibir despierta emisores; finalizar/cancelar
el destino tambien los despierta con error. ID completo protege contra envio
a un slot reutilizado. Nuevo estado ESPERANDO_ENVIO y comando tareas flujo.
Pruebas de timeout sin insercion, cancelacion, reutilizacion y dos productores
con 32 valores. Puente C cooperativo ring0. Ver ENTREGA-ENVIO-CON-PLAZO.md.
Cierre envio con plazo: matriz x86 32/64/128/1024, regresion x64 64 MiB,
consola general/planificador y dieciseis escenarios NXE2 superados. Repetir
flujo mantiene heap y guardas; las aplicaciones existentes siguen funcionando.

Detector compartido de ciclos entre esperar_fin y enviar_esperando: rechaza
anillos de envio y dependencias mixtas antes del plazo. Envio agrega -4 por
ciclo; esperar_fin conserva -2. Sin nuevas reservas ni cambios en estados/ABI
CPL3. Comando tareas bloqueos; anillos de dos/ocho y caso mixto con buzones
intactos. Ver ENTREGA-CICLOS-CRUZADOS.md.
Cierre ciclos cruzados: matriz x86 32/64/128/1024, regresion x64, consola
general/planificador y dieciseis escenarios NXE2 superados. Detector sin
asignaciones nuevas; heap y guardas estables al repetir demostraciones.

Metricas por tarea: consulta de turnos, cesiones, dormir, mensajes, bloqueos,
plazos y ciclos. Contadores uint32 saturados, conservados en terminales y
reiniciados por generacion. Comando tareas estadisticas; pruebas de valores
exactos, consulta sin mutacion, ID liberado y saturacion. 320 bytes estaticos,
sin reservas nuevas de heap. Cargador x86 lee ahora 60 KiB, con reserva total
imagen+BSS aun acotada a 64 KiB. Ver ENTREGA-METRICAS-TAREAS.md.
Cierre metricas: matriz x86 32/64/128/1024, regresion x64, consola general/
planificador y dieciseis escenarios NXE2 superados. Contadores iniciales y
terminales comprobados desde consola sin alterar el uso de heap/guardas.

Serie de versiones: v0.0.1 referencia la entrega anterior 358156c y v0.0.2
incorpora version visible unificada (lib/version.h), historial documentado y
resumen global del planificador. tareas resumen informa estados, pendientes,
finalizadas, reservas de pila y mensajes sin asignar heap ni alterar tareas.
Errores de metadatos preservan salida. Ver ENTREGA-RESUMEN-VERSIONES.md,
VERSIONES.md y CAMBIOS.md. Se conserva todo el historial de commits anterior.
Cierre v0.0.2: matriz x86 32/64/128/1024, regresion x64, consola general/
planificador y dieciseis escenarios NXE2 superados. Version y resumen verificados
sin alteracion de las tareas ni del uso de heap/guardas.

NXK v0.0.3: semaforos contadores kernel (ocho objetos) con generacion, plazo,
destruccion protegida y cancelacion de esperadores. Nuevo estado y contador
esperas_semaforo, demo de ocho tareas/32 operaciones. Modulo de pruebas y demo
en kernel/semaforos.c; API lib/semaforos.h. Sin asignaciones nuevas de heap.
Arranque NXA x86 ahora lee 32/32/56 KiB en tres transferencias sin cruzar
frontera fisica de 64 KiB. Imagen maxima 120 KiB y reserva imagen+BSS 128 KiB;
se conservan heap, primeras reservas fisicas y ABI de aplicaciones. Seis casos
de lectura/corrupcion comprueban toda la carga. Ver ENTREGA-SEMAFOROS.md.
Cierre v0.0.3: matriz x86 32/64/128/1024, regresion x64, siete pruebas NXA,
seis casos de lectura completa/corrupcion, consola y 16 NXE2 superados. Diez
escenarios de excepciones/privilegios, incluido doble fallo, superados con el
cargador final. Diez intentos de demo sin slots y posteriores lotes confirman
limpieza de semaforos; heap/guardas estables. Imagen normal 45068 bytes.

NXK v0.0.4: mutex kernel con propietario, plazo, generacion y recuperacion
explicita. Terminar/cancelar abandona todos los mutex propios y despierta
esperadores; adquirir devuelve 2 y exige reparar/consistente. Liberar sin
reparar marca irrecuperable. Nuevo estado/contador de mutex y deteccion de
ciclos con propietarios, envio y finalizacion. Demos mutex / mutex recuperar.
Tabla estatica y sin reservas nuevas de heap. Ver ENTREGA-MUTEX.md.
Cierre v0.0.4: matriz x86 32/64/128/1024, regresion x64, seis controles de
cargador, consola, 16 NXE2 y diez excepciones/privilegios superados. Se verifican
propietario con dos mutex cancelado, reparacion valida, objeto irrecuperable,
espera cancelada y ciclos combinados. Demos repetidas mantienen heap/guardas.

NXK v0.0.5: semaforos con adquirir_n/publicar_n, reservas indivisibles de varios
permisos. Insuficiencia, plazo o cancelacion no consumen parcialmente; sumar
comprueba capacidad sin overflow uint32. Funciones previas delegan un permiso.
Sin nuevos estados, reservas de heap ni cambios en ABI NXE. Puente C cooperativo,
una CPU, sin garantia FIFO ni devolucion automatica tras adquirir. Ver
ENTREGA-LOTES-SEMAFOROS.md. Matriz x86 32/64/128/1024 MiB, regresion x64 64 MiB
y consola interactiva del planificador superadas. Cinco grupos de pruebas
adicionales comprueban contratos, espera insuficiente, plazo, cancelacion,
limites e invariantes de memoria. Imagen normal x86 45068 bytes.

NXK v0.0.6: union de RAM BIOS contigua/solapada para paginas y cobertura de
metadatos, con reservas prioritarias; indicador BIOS sin duplicados ni reservas.
Archivos RAM permiten recortar/ampliar con ceros desde API kernel. Pruebas de
mapas desordenados, hueco de un byte, reserva solapada, overflow y limites de
archivos. Puentes C, una CPU; no implica persistencia ni compatibilidad ASUS.
Ver ENTREGA-ROBUSTEZ-MEMORIA.md.
Cierre v0.0.6: matriz x86 QEMU 32/64/128/1024 MiB, regresion x64 64 MiB,
consola general y planificador, y 16 escenarios NXE2 superados. Imagen x86
normal 49164 bytes. La prueba virtual no sustituye ensayos en hardware fisico.

NXK v0.0.7: persistencia inicial NXPD1 para ocho archivos RAM de 256 bytes.
ATA PIO escritura y FLUSH solo esclavo; dos bancos con checksum/generacion,
confirmacion al final y recuperacion del anterior. Importacion RAM valida
antes de reemplazar. Herramienta de imagen nueva y run.ps1 -Persistencia.
Puentes C, snapshot explicito, sin FS general ni uso en disco fisico.
Ver ENTREGA-PERSISTENCIA.md y PENDIENTES-KERNEL.md.
Cierre v0.0.7: matriz x86 32/64/128/1024 MiB y regresion x64 64 MiB;
reinicios, 18 cortes de datos simulados, cuatro cabeceras parciales, corrupciones,
limites de generacion, binario256 y restauracion vacia superados. Consola general,
planificador, nueve NXFS y dieciseis NXE2 superados. Generador rechaza reemplazos.
Imagen x86 normal 53260 bytes; imagen de pruebas 73740. Disco de arranque intacto.

NXK v0.0.8: reparada entrada al kernel con segmentos nulos desde CPL3 en
excepciones e INT80. Tablas de paginas aceptan RAM partida y no se reconstruyen
tras activarse. Inventario PCI propio de lectura, 64 registros maximos y conteo
de omitidos. Matriz x86 32/64/128/1024 MiB, regresion x64 y comparacion PCI
contra QMP con puente secundario/multifuncion superadas. Ver
ENTREGA-ESTABILIDAD-PCI.md. Aun faltan drivers PCI, ECAM y procesos separados.
Cierre v0.0.8: matriz x86 32/64/128/1024 MiB y regresion x64 64 MiB,
22 escenarios NXE2 (incluidos seis de segmentos nulos), PCI comparado con QMP
en dos topologias, consola, planificador y persistencia NXPD1 superados.
Imagen normal x86 53260 bytes; pruebas x86 73740. La prueba fisica ASUS
permanece pendiente.

NXK v0.0.9: consulta PCI por clase con estado de salida intacto al fallar;
comandos pci red y pci almacenamiento para identificar futuros controladores.
Arranque QEMU x86 32MiB y filtros frente a QMP en dos topologias superados.
Todavia es inventario, no controladores de red o almacenamiento PCI nuevos.

NXK v0.0.10: pool de cuatro mapas privados x86, cinco paginas fisicas cada uno,
codigo virtual400000RO y pila401000RW con respaldo separado. IDs de generacion,
alternancia CR3 y liberacion total desde mapa kernel. Comando espacios verifica
contenido distinto y paginas devueltas. Guardas se refrescan al activar y solo
se crean desde CR3 kernel. Puente C independiente del runtime CPL3 anterior;
no son procesos concurrentes. Ver ENTREGA-ESPACIOS-PRIVADOS.md.
Matriz x86 32/64/128/1024MiB, regresion x64 64MiB, consola general/planificador
con demos repetidas y22casos NXE2 superados. Imagen normal53260B/pruebas77836B.

NXK v0.0.11: API kernel de copia acotada leer/escribir espacios privados;
escribir solo pila, limites por resta, sin copia parcial al rechazar.
Pruebas de cruce codigo/pila, independencia, overflow/null/contexto y rechazo
sin mutacion. Arranque x86 QEMU32MiB superado. Sin nueva syscall ni proceso.

NXK v0.0.12: pool privado conectado a ejecucion CPL3 sincronica. Hasta cuatro
NXE2 cargados, turnos desde entrada conservando bytes de pila, salida/fallo/PIT
y liberacion explicita. Comandos usuario cargar/listar/turno/liberar/espacios.
Restauracion de CR3/TSS/IDT; resultado.fallo distingue EAX normal alto.
Validador NXE2 compartido mantiene ruta anterior. Pila kernel4KiB reutilizable,
buffers de lectura compartidos y paginas devueltas al liberar.
No son procesos concurrentes ni reanudacion CPU; FS y servicios aun comunes.
Ver ENTREGA-EJECUCION-PRIVADA.md.
Cierre v0.0.12: matriz x86 32/64/128/1024MiB y regresion x64 64MiB,
prueba externa de carga/turnos/listado/liberacion con NEXTRY, datos separados,
RO/PIT, limites y memoria estable superadas. Consola general, planificador y
22NXE2 de regresion superados. Imagen normal x86 57356B; pruebas81932B.

NXK v0.0.13: cuatro PCB reanudables sobre espacios privados. INT81/9 conserva
marco CPU; NEXTRY ASM restaura segmentos/GPR/IRET tras validar EIP/ESP/EFLAGS.
Rondas cooperativas con presupuesto, estados, errores de motor, IDs obsoletos
retirados y rechazo de restartlegacy sobre proceso registrado. Comandos proceso
cargar/listar/paso/ejecutar/liberar/demo. NEXTRY ceder con ejemplo y23pruebas.
FPU/MMX/SSE bloqueados por TS+MP en esta ruta; CR0/CR3/TSS/IDT restaurados.
Matriz x86 32/64/128/1024MiB y regresion x64 64MiB superadas. Prueba externa
GPR/CF/DF/ESP, segmentos nulos, FPU, ESP0, rondas, NEXTRY y memoria estable;
ejecucion privada anterior y22NXE2 superados. Imagen normal61452B/pruebas90124B.
Preempcion reanudable, E/S bloqueante, recursos/ACL por proceso y hardware ASUS
siguen pendientes. Ver ENTREGA-PROCESOS-COOPERATIVOS.md.
Cierre: consola general y planificador kernel superados con el nucleo final;
la compilacion x64 mantiene su limite BIOS al excluir comandos CPL3 de32bits.
Las fuentes NXA enlazadas coinciden con sus binarios, incluida reanudacion26B.

NXK v0.0.14: PIT suspende CPL3 gestionado tras10ticks sin cambiar EAX y guarda
marco para reanudar. Motivo quantum separado de cesion; contador preempciones.
Proceso preempcion verifica un bucle sin ceder y progreso de otra app, GPR/ESP,
DF/FS/GS y limpieza. Ejemplo NEXTRY proceso_ocupado.nxf; prueba externa con
rondas acotadas, NEXTRY, UD2 y segmentos nulos. Legacy mantiene fallo32.
Matriz x86 32/64/128/1024MiB y regresion x64 64MiB superadas; procesos, espacios
privados, consola, tareas y22NXE2 superados. Imagen x86 normal61452B/pruebas90124B.
No preempta kernel/syscalls, sin SMP ni E/S bloqueante por proceso; ASUS pendiente.
Ver ENTREGA-PREEMPCION.md.

NXK v0.0.15: procesos DORMIDO5 con plazo modular y refresco al consultar o
planificar. INT81/10 calcula deadline aparte sin alterar EBX; EAX0 alcontinuar.
NEXTRY dormir expresion,0 como ceder, limite7fffffff, rutas sin soporte fallan.
Contadores dormidas/despertar; ejecutar retorna2 si solo duermen, sin bloquear
consola. Liberar cancela espera e IDs viejos no despiertan nuevos slots.
Matriz x86 32/64/128/1024MiB y regresion x64 64MiB superadas. Pruebas de NEXTRY,
registros, ausencia de turnos dormido, limites, wrap, reciclaje y memoria estable.
24pruebas compilador superadas. Imagen normal65548B/pruebas94220B.
Pendientes IPC y E/S de dispositivos; reloj32bits con horizonte modular acotado.
Ver ENTREGA-DORMIR-PROCESOS.md.
Cierre: prueba externa de dormir superada, junto a procesos/preempcion y22casos
NXE2 anteriores. Sin escrituras a discos originales durante las pruebas.

NXK v0.0.16: tres funciones nuevas de procesos CPL3. FIFO4 de registros
{origen,valor}, remitente de turno autenticado e IDs completos; recepcion con
consulta0 o plazo acotado, estado6 y entrega antes de retirar; cancelacion7
limpia cola y espera, retiene diagnostico/memoria hasta liberar. Extensiones
INT81/11..13, sin cambiar cabecera ni ABI1. NEXTRY enviar_mensaje,
recibir_mensaje y proceso_actual(); ejemplos y editor actualizados.
QEMU IPC comprueba FIFO/cola llena,0/MAX, origen entre dos apps, espera sin
turnos, timeout/buffer intacto, mensaje disponible tras plazo, GPR/CF/DF,
contratos de memoria/plazo, cancelacion, reciclaje y API legacy. Pruebas de
cancelacion DORMIDO agregadas al arranque. Memoria estable y discos intactos.
36pruebas compilador; matriz x86 32/64/128/1024MiB, x64 64MiB y regresiones
dormir/procesos/preempcion/22NXE2 superadas. Imagen normal65548B/pruebas94220B.
Puentes C y una CPU; cuatro procesos y cuatro mensajes uint32 por cola,
sin espera de espacio al enviar, permisos, E/S dispositivos ni certificacion
ASUS. Ver ENTREGA-MENSAJES-PROCESOS.md y PENDIENTES-KERNEL.md.

NXK v0.0.17: envio con espera de espacio y observacion de resultados entre
procesos. Estados8ENVIO/9FIN, plazos, valores/destinos retenidos en PCB,
salidas8bytes copiadas antes de retirar referencias. Dos observadores pueden
recibir el mismo resultado; liberar por proceso o espacio devuelve-5 mientras
quede una espera FIN. Cancelar/fallar/destruir observador retira referencias.
Detector acotado de ciclos FIN/ENVIO al registrar y al despachar, incluido
ciclo posterior al relleno por un tercero; rebloqueo sin turnos extra si otro
emisor toma el hueco. Contadores esperando/esperas_envio/esperas_fin/ciclos.
Servicios INT81/14..15 opcionales; NEXTRY enviar_esperando, esperar_proceso,
finalizar codigo y tres ejemplos. Comando proceso dependencias verifica
resultado42, retencion por ambas API y limpieza, repetido tres veces en test.
48pruebas compilador; matriz x86 32/64/128/1024MiB y x64 64MiB superadas.
Prueba externa cubre plazos, GPR/CF/DF, limites, referencias multiples,
fallos/cancelacion, IDs obsoletos, ciclos FIN2/3, ENVIO, mixtos y dinamicos.
Productor/consumidor/observador reales:12mensajes, suma78, salidas42/42/0.
Regresiones IPC, procesos, ejecucion privada, dormir, preempcion, consola,
tareas y22NXE2 superadas. Memoria estable y discos originales intactos.
Imagen normal69644B/pruebas98316B. Puentes C, una CPU, sin ACL, E/S de
dispositivos ni certificacion ASUS; detector no infiere protocolos implicitos.
Ver ENTREGA-DEPENDENCIAS-PROCESOS.md y PENDIENTES-KERNEL.md.

NXK v0.0.18: API y consola proceso resumen sin ejecutar ni despertar procesos.
Cuenta estados almacenados, pendientes/finalizados, mensajes y referencias FIN;
omite PCB con ID obsoleto sin modificarlos. Salida intacta al rechazar metadatos.
Matriz x86 32/64/128/1024MiB y regresion x64 superadas. Prueba externa de
estados mixtos, cola, referencias, plazos sin refrescar, memoria/historial
estables e IDs antiguos superada; tambien regresion completa de dependencias.
Imagen normal69644B/pruebas102412B. Ver ENTREGA-RESUMEN-PROCESOS.md.

NXK v0.0.19: permisos por operacion en PCB, defaults15, reduccion monotona y
mascara0 valida. Bits salida1/lectura2/modificacion4/envio8; servicios1..8
comprueban antes de copiar o alterar archivos. Copia exige lectura+modificacion.
IPC11/14 y despacho pendiente retornan-5 si falta permiso; revocacion despierta
sin enviar ni formar dependencia bloqueante. Cancelar conserva mascara;
nuevoID vuelve15. INT81/16..17 y NEXTRY restringir_permisos/permisos_actuales().
Consola proceso permisos ID MASCARA y mascara en listar; ejemplo comentado.
56pruebas compilador, matriz x86 32/64/128/1024MiB y x64 64MiB superadas.
Pruebas negativas de FS/salida/IPC sin efectos, consulta0, subconjuntos,
escalacion rechazada, revocacion en espera, ciclos, IDs y ejemplo real superadas.
Regresiones resumen/dependencias/IPC/22NXE2 superadas. Memoria y discos estables.
Imagen normal73740B/pruebas102412B. Sin ACL por archivo, usuarios ni proteccion
de rutas antiguas no gestionadas; puente C y una CPU. ASUS fisica pendiente.
Ver ENTREGA-PERMISOS-PROCESOS.md.

NXK v0.0.20: hasta cuatro paginas de datos privadas bajo demanda por espacio.
Reserva/liberacion INT81/18..19 para proceso actual; cuota16KiB, cero al
entregar, huecos sin permiso usuario y TLB invalidado al cambiar mapa activo.
Activar/reanudar conserva respaldos. Liberar proceso devuelve datos y cinco
paginas base; cancelar/terminar conserva recursos hasta liberar.
Copias kernel admiten datos no contiguos, validan todos los respaldos antes
de copiar y rechazan huecos sin modificacion parcial. usuario listar muestra
paginas_datos. NEXTRY reservar_pagina/liberar_pagina/leer_entero/escribir_entero,
ejemplo real y ocho pruebas nuevas:64 del compilador superadas.
Matriz x86 32/64/128/1024MiB y x64 64MiB superadas. Prueba externa de cupo,
limites, cero completo, aislamiento, GPR/CF/DF, preempcion y fallos contenidos;
regresiones de permisos/resumen/dependencias/ejecucion privada y22NXE2 superadas.
Imagen normal73740B/pruebas102412B. Limite de arranque128KiB conservado.
Puentes C, cuatro espacios, una CPU, sin malloc por bytes ni NX. Los servicios
de archivos/IPC conservan buffers codigo/pila. ASUS fisica pendiente.
Ver ENTREGA-MEMORIA-PROCESOS.md.

NXK v0.0.21: los servicios1..8,12 y15 aceptan buffers en datos privados de
procesos gestionados. Validador comun verifica rango y todos los respaldos
antes de copiar, modificar archivos o consumir mensajes. Codigo solo lectura;
pila/datos escribibles. Nombres y buffers pueden cruzar paginas respaldadas.
Recepcion y FIN retienen ambas paginas de un registro cruzado: API liberar
individual devuelve-5 hasta consumir/cancelar/retirar la espera, incluso
LISTO tras plazo. Destruir receptor devuelve reservas; objetivos FIN protegidos.
Cinco intrinsecos NEXTRY con estados manejables; ejemplos buffer_archivos y
memoria_mensajes. 72pruebas compilador, matriz x86 32/64/128/1024MiB y x64
64MiB superadas. Prueba externa de FS, huecos sin efectos, permisos, recepcion,
resultados inmediatos/suspendidos/plazos, limpieza y ejemplos reales superada.
Regresiones de memoria, permisos, dependencias y22NXE2 superadas; discos intactos.
Imagen x86 normal73740B/test102412B; x64 normal24584B/test28680B. minsize
local para pruebas/kernel_main x64 conserva limites sin retirar aserciones.
Cuatro procesos, una CPU, puentes C; E/S dispositivos y hardware ASUS pendientes.
Ver ENTREGA-BUFFERS-PROCESOS.md.

NXK v0.0.22: lista por proceso de hasta cuatro nombres exactos de archivo.
Primera lista activa filtro; despues solo subconjuntos y0niega todos. INT81/20
valida tabla/nombres completos y rechaza duplicados sin modificar politica.
FS2..8 comprueba permisos generales antes de punteros y nombres permitidos
antes de datos/FS; copiar/renombrar requiere ambos. Denegacion-5, contrato-1.
NEXTRY limitar_archivos, ejemplo, editor y diagnostico de filtro/cantidad.
Cancelacion conserva politica; nuevoID vuelve sin filtro. 80pruebas compilador,
matriz x86 32/64/128/1024MiB y x64 64MiB superadas. Prueba externa de tablas
RO/cruzadas/huecos, limites, subconjuntos/0, FS2..8, aislamiento y ejemplo real
superada; heap/paginas/discos estables. Sin cambios en cabecera NXE2 ABI1.
Regresiones de buffers, permisos, dependencias, resumen y22NXE2 superadas.
Imagen x86 normal73740B/test102412B; x64 normal24584B/test28680B. Registro de
rondas ahora local al llamador de prueba, conservando128KiB y las aserciones.
Filtro de nombres, sin usuarios/propietarios/ACL de objeto; puentes C, una CPU.
Ver ENTREGA-ARCHIVOS-PROCESOS.md.

NXK v0.0.23: consola proceso archivos ID lista permite confinar antes del
primer turno. Hasta cuatro nombres por comas; sin lista niega todos. Errores
de sintaxis no cambian politica; conserva subconjuntos y validacion de ID.
Matriz x86 32/64/128/1024MiB, x64 64MiB y prueba externa completa de archivos
por proceso superadas. Memoria/discos estables. Puente C; ABI sin cambios.
Ver ENTREGA-CONSOLA-ARCHIVOS.md.

NXK v0.0.24: cuota de paginas de datos por espacio, inicial4, solo reducciones.
Rechaza limite inferior al uso sin retirar datos; liberar no recupera cuota.
Generacion nueva vuelve4. INT81/21 reduce y22 consulta; legacy no soportado.
NEXTRY limitar_memoria/cuota_memoria(), consola proceso memoria ID LIMITE,
cuota_datos en usuario listar. Metadatos compactos16bits para cuatro cuotas.
85pruebas compilador, matriz x86 32/64/128/1024MiB y x64 64MiB superadas.
Prueba externa de cuotas distintas, consola, permisos0, datos conservados,
espera IPC, cancelacion, IDs y NEXTRY superada. Regresiones memoria y archivos
superadas, recursos y discos estables. Imagen x86 normal77836B/test102412B;
x64 normal24584B/test28680B. Puentes C, sin reserva anticipada de RAM ni swap.
Ver ENTREGA-CUOTAS-MEMORIA.md.

NXK v0.0.25: reservar/liberar1..4 paginas privadas en lote, VA contigua y
respaldos independientes en cero. Cuota y rango comprobados antes de adquirir;
falta de RAM devuelve temporales sin publicar PTE. Liberar valida todos los
miembros y retenciones antes de retirar uno. Las API individuales delegan.
INT81/23..24 y NEXTRY reservar_paginas/liberar_paginas, ejemplo comentado.
90pruebas compilador y matriz x86 32/64/128/1024MiB superadas; x64 64MiB
superada. Agotamiento real con una pagina disponible probado en32MiB; rechazo
de rango con segunda pagina retenida por IPC conserva ambas. Prueba externa
de huecos, cuotas, aislamiento, cancelacion, limpieza y NEXTRY superada.
Regresiones de memoria y cuotas superadas; memoria y discos estables.
Imagen x86 normal77836B/test102412B; x64 normal24584B/test28680B. Puentes C,
cuatro paginas maximas, una CPU, sin asignacion por bytes ni memoria compartida.
Ver ENTREGA-PAGINAS-LOTES.md.
