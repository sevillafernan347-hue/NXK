# NXK y NEXTRY

Versión de desarrollo **0.0.81** · [Versiones e historial](VERSIONES.md) ·
[Cambios por entrega](CAMBIOS.md)

Dos aplicaciones NX64 ya pueden [intercambiar mensajes en modo usuario](ENTREGA-IPC-RAM-X64.md).
El monitor autoriza el envío con `proceso enlazar ORIGEN DESTINO`.
En [x64 con memoria sobre 16 GiB](ENTREGA-RELEVO-X64.md), el planificador
prefiere los marcos altos para las aplicaciones. Con `cpu iniciar`, los
procesadores secundarios también vigilan el reloj de la CPU principal.
Si deja de avanzar, le solicitan que restablezca el temporizador. `cpu`
muestra los rearmes, los avisos sin respuesta y las CPU retiradas con
[páginas en cuarentena](ENTREGA-RAM-CUARENTENA-X64.md).

Un núcleo secundario puede tomar el control si la CPU de arranque se
bloquea durante un turno de usuario, incluso con varios procesos en
ejecución. También puede hacerlo en reposo de consola, en espera IPC o
mientras el planificador espera a otro núcleo antes del rescate por IPI.
El sucesor recoge los resultados pendientes y procesa los mensajes una
sola vez. Los turnos interrumpidos en CPU bloqueadas quedan aislados.
[Condiciones del relevo y pruebas](ENTREGA-RONDAS-X64.md).
En recuperación, `cpu` muestra el nuevo titular y las CPU retiradas,
`proceso listar` identifica el PID aislado y `help` enumera las órdenes
permitidas. El disco permanece bloqueado hasta reiniciar.

En x64 ya puedes [preparar una aplicación externa y ejecutarla en QEMU](ENTREGA-APPS-X64.md).
El ejemplo [hola64.nxa64](lenguaje/ejemplos/hola64.nxa64) escribe un mensaje,
cede la CPU y devuelve 42. `cpu iniciar` permite usar [hasta ocho CPU
virtuales con xAPIC](ENTREGA-SMP-X64.md). `cpu` informa los turnos por AP.

En x64, `proceso demo` ejecuta dos [procesos aislados](ENTREGA-USUARIO-X64.md)
en modo usuario. Para observar el reparto automático de CPU con NX y reloj,
escribe estas órdenes una por una en la consola del núcleo.

```text
proceso crear 3
proceso crear 5
proceso ejecutar 2
proceso listar
proceso ejecutar
proceso listar
proceso limpiar
```

La primera lista muestra un desalojo por proceso. La segunda muestra los
resultados. `proceso limpiar` libera el grupo, incluidos los pendientes.
El reparto es automático durante `proceso ejecutar`. El grupo admite ocho procesos.

En x64 puedes comprobar el [reloj y el planificador](ENTREGA-RELOJ-X64.md)
con `tiempo`, `tareas ocho` y `tareas resumen`. Las tareas del núcleo
ceden voluntariamente la CPU. Si falta el temporizador, la consola mantiene
el sondeo y no se reservan pilas nuevas para tareas.

En x64, `salud` también verifica las [tablas de excepciones](ENTREGA-EXCEPCIONES-X64.md).
Un fallo inesperado del núcleo detiene la CPU e informa del vector, error y registros.
Las pilas de emergencia permiten emitir el diagnóstico al agotar la pila principal.

En [x64](ENTREGA-MEMORIA-X64.md), `mem` muestra la memoria disponible y
`salud` revisa la paginación y las cuentas del gestor físico. El límite de
direcciones físicas es de 32 GiB en x64 y 1 GiB en x86. NXK x64 reserva
el intervalo de 3 a 4 GiB para dispositivos y respeta las reservas del
firmware. El máximo asignable queda por debajo de 31 GiB. `proceso listar`
indica en qué banco de 1 GiB reside la raíz de cada proceso x64.

En la consola x86, `cpu` muestra las CPU que detectó el firmware y cuántas
usa el planificador. La imagen normal utiliza una. Con `cpu pilas` puedes
comprobar si hay RAM para [las pilas de las CPU secundarias](ENTREGA-PILAS-AP.md).
La consulta devuelve la memoria sin iniciar esas CPU. En el laboratorio,
[el reparto de trabajos](ENTREGA-REPARTO-SMP.md) permite seleccionar las
CPU admitidas y cancelar un encargo antes de que se ejecute.

En x86, los mutex del kernel reservan el siguiente turno por orden de
llegada. Prueba `mutex` y `mutex cola` en la consola.
[Cómo funciona la cola y qué ocurre si se cancela una tarea](ENTREGA-MUTEX-FIFO.md).

En x86, `persistencia listar anterior` muestra la copia previa.
`persistencia recuperar anterior nota rescate` trae solo el archivo
`nota` bajo el nombre libre `rescate`. La orden `tareas turno` ejecuta
hasta una activación del planificador cooperativo.
[Guía y pruebas](ENTREGA-RECUPERACION-SELECTIVA.md).

En x86, `persistencia comparar` cuenta las diferencias entre RAM y disco.
`persistencia reparar` recupera la redundancia desde la única copia válida,
sin guardar ni descartar los cambios en RAM. [Pruebas de recuperación](ENTREGA-ESTABILIDAD-V065.md).

`persistencia estado` muestra las generaciones de NXPD1 sin
escribir. `persistencia cargar anterior` **reemplaza los archivos en RAM**
con la segunda copia válida. [Uso y precauciones](ENTREGA-PERSISTENCIA.md).
La orden `salud` comprueba memoria y guardas.
[Pruebas de resistencia](ENTREGA-ESTABILIDAD-X86.md).

La versión 0.0.63 protege los espacios privados y registra en qué CPU están
activos. La prueba BIOS de dos CPU en QEMU verifica la invalidación remota
de la TLB. El arranque normal sigue usando una CPU.
[Cómo ejecutar la prueba](ENTREGA-SINCRONIZACION-TLB.md).

En x86, `compilar-usuario.ps1 -PilaDinamica` crea un NXE3 cuya pila empieza
en **4 KiB** y crece hasta **64 KiB**. El comando `usuario listar` muestra
las páginas asignadas. [Cómo probarlo](ENTREGA-PILA-DINAMICA.md).
Desde 0.0.62, `recortar_pila()` puede devolver páginas a la RAM sin terminar
el proceso. [Uso y condiciones](ENTREGA-RECORTE-PILA.md).

NXE3 permite programas x86 de hasta **16.320 bytes** y pilas de **16 KiB**
con dos páginas de guarda. Usa `compilar-usuario.ps1 -Nxe3` y carga el
archivo con `proceso cargar-extendido`. NXE2 sigue siendo el formato
predeterminado. [Ejemplo y pruebas](ENTREGA-PILA-PROTEGIDA.md).

El perfil optativo `proceso cargar-extendido nombre.nxe` ofrece **512 KiB**
de datos privados repartidos en dos tablas de páginas. El kernel asigna
cada tabla al reservar su primer dato y la devuelve cuando se vacía.
[Consumo por proceso y pruebas](ENTREGA-TABLAS-DEMANDA.md).
[Ventana extendida y ejemplo](ENTREGA-VENTANA-VIRTUAL.md).

Los procesos NEXTRY en x86 pueden reservar y redimensionar regiones privadas
en bytes. Al recortarlas, el kernel limpia los bytes retirados y devuelve las
páginas sobrantes. [Ejemplo y pruebas](ENTREGA-REGIONES-PRIVADAS.md).

NXK arranca por BIOS y UEFI en x86 y x64. La variante UEFI x64 muestra la
consola sobre el framebuffer GOP y conserva la salida serie.
[Compilación y pruebas de UEFI x64](ENTREGA-UEFI-X64-GOP.md).

Las imágenes opcionales NXFC1 conservan dos catálogos de archivos. En x86,
`volumen estado` indica el banco elegido y si se pudo validar el otro.
[Crear una imagen y probar la recuperación](ENTREGA-CATALOGOS-NXFC.md).

El comando `persistencia resolver` comprueba guardados NXPD1 inciertos.
[Contrato y pruebas](ENTREGA-PERSISTENCIA-CONFIRMACION.md).

NXFS2 conserva las lecturas sanas si falla un sector de precarga.
[Revisión y pruebas](ENTREGA-NXFS-INTEGRIDAD.md).

Las aplicaciones NEXTRY NXE2 pueden crear y usar canales IPC.
[Contrato y ejemplos](ENTREGA-IPC-USUARIO.md).

El comando `proceso canales` comprueba las colas internas con permisos por objeto.
[Diseño y alcance](ENTREGA-IPC-CANALES.md).

El perfil opcional de NXE2 ofrece 96 KiB de datos privados por proceso.
[Uso y pruebas](ENTREGA-DATOS-AMPLIOS.md).

Un proceso NXE2 leyó 70.000 bytes en QEMU con 32 MiB de RAM. La consola
leyó el mismo tamaño en VirtualBox con 64 MiB. [Pruebas de NXFS2](ENTREGA-NXFS-LECTURA-CONTIGUA.md).

Los procesos x86 conservan sus tablas entre turnos. Cada proceso usa cuatro
páginas físicas de base en modo clásico y cinco con PAE. La reserva de datos
y la creación de procesos buscan el lote completo antes de ocupar RAM.
Consulta [las mediciones y pruebas de arranque](ENTREGA-MEMORIA-TURNOS.md).

NXFS2 admite archivos mayores de 4 KiB y los verifica por sectores usando
ventanas de 4 KiB. Las aplicaciones cargadas como procesos CPL3 pueden leerlos
en varios turnos; NXFS1 conserva su formato anterior. Consulta
[el formato, las pruebas y sus límites](ENTREGA-NXFS-EXTENSO.md).

En x86 con PAE y NX, la CPU bloquea la ejecución desde la pila y las
páginas de datos de una aplicación. `mem` muestra el modo de paginación
activo. Consulta [el contrato y las pruebas](ENTREGA-PAGINACION-NX.md).

NXK acota el segmento de código de las aplicaciones x86 y bloquea el
estado extendido de CPU en todas las rutas CPL3. Consulta
[la auditoría defensiva y las pruebas](ENTREGA-SEGURIDAD-CPL3.md).

El controlador ATA puede repartir entre turnos la espera de un mismo sector.
`proceso ejecutar N` permite elegir el presupuesto de turnos. Consulta
[cómo funciona y cómo se comprobó](ENTREGA-ATA-COOPERATIVA.md).

Los procesos NEXTRY pueden ceder el turno mientras NXFS lee y verifica un
archivo. El kernel entrega el tramo al reanudar el proceso. Consulta
[el contrato y las pruebas](ENTREGA-LECTURA-DIFERIDA.md).

`volumen iniciar nombre` prepara una verificación NXFS que avanza entre
turnos de procesos. `volumen progreso` muestra cuántos bytes se comprobaron.
Consulta [el uso y las pruebas](ENTREGA-VERIFICACION-TURNOS.md).

`discos reiniciar` recupera el canal IDE primario tras un fallo. NXFS
descarta el catálogo anterior y se vuelve a cargar con `volumen montar`.
Consulta [la recuperación y sus pruebas](ENTREGA-REINICIO-ATA.md).

`discos estado` distingue si una espera ATA agotó el plazo del reloj PIT o
el límite de sondeos. Consulta [los plazos y las pruebas](ENTREGA-PLAZOS-ATA.md).

`volumen verificar` comprueba la integridad de los archivos de NXFS y muestra
un resultado por archivo. Consulta [la guía y las pruebas](ENTREGA-VERIFICAR-NXFS.md).

`volumen estado` indica si NXFS esta montado y cuantos archivos contiene.
`volumen desmontar` retira el catalogo del disco sin afectar los archivos RAM.
Consulta [el ciclo de montaje y desmontaje](ENTREGA-CICLO-VOLUMEN.md).

`archivo info nombre` muestra el tamano en bytes y si el archivo visible
esta en RAM o NXFS. La consulta tambien permite a `copiar` rechazar destinos
existentes sin leer el disco. Consulta [la entrega](ENTREGA-METADATOS-ARCHIVOS.md).

NEXTRY en modo usuario puede mostrar archivos NXFS de 4 KiB. Los tramos
contiguos comparten una copia verificada. Consulta
[la lectura secuencial](ENTREGA-LECTURA-SECUENCIAL.md).

La entrega 0.0.36 registra la auditoria de procedencia de la fuente grafica y
del mapa de teclado, con evidencias, decisiones y limites en
[AUDITORIA-PROCEDENCIA.md](AUDITORIA-PROCEDENCIA.md).

`volumen leer` verifica el archivo NXFS completo con un solo buffer de 4 KiB.
La ruta interna de NEXTRY reutiliza esa lectura para mostrar el archivo.
Consulta [la entrega](ENTREGA-LECTURA-NXFS.md).

ATA verifica que el dispositivo seleccionado este listo antes de identificarlo.
Una orden nueva puede avanzar si el unico error de estado pertenece a una orden
anterior. NXFS valida tambien los campos reservados y el relleno de la cabecera.
Consulta [preparacion ATA](ENTREGA-ATA-PREPARACION.md) y
[volumen NXFS](ENTREGA-VOLUMEN-NXFS.md).

`discos estado` consulta la ultima operacion ATA de cada unidad: comando,
sector, fase, resultado y registros de error validos, sin acceder otra vez al
disco. Consulta [diagnostico y ejemplos](ENTREGA-ATA-DIAGNOSTICO.md).

Las lecturas ATA y la identificacion del disco esperan el cierre completo antes
de publicar resultados. Las pruebas de estados del controlador se ejecutan
automaticamente con `test.ps1 -Architecture x86`.
Consulta [alcance y evidencias](ENTREGA-ATA-ESTADOS.md).

Los espacios privados pueden usar paginas fisicas separadas para sus tablas,
codigo y pila. La creación admite memoria física fragmentada. Consulta [la entrega](ENTREGA-ESPACIOS-FRAGMENTADOS.md).

El gestor fisico incluye una API kernel de diagnostico: paginas libres,
prestadas y excluidas, mayor bloque continuo y comprobacion de coherencia.
Consulta [contrato y pruebas](ENTREGA-DIAGNOSTICO-MEMORIA.md).

**Prueba grafica:** abre `VER-MINI-NXK.cmd -Recompilar`. [MINI NXK](experimentos/mini-so/README.md)
ofrece una pantalla propia y terminal conectada al kernel, dentro de QEMU.
Se controla con teclado; paneles fijos, sin raton ni ventanas movibles.

Los procesos tambien pueden restringir sus destinos de mensajes con
`limitar_destinos` y `proceso destinos ID lista`. Consulta
[contrato y pruebas](ENTREGA-DESTINOS-PROCESOS.md).

Se puede restringir cada proceso a una lista de archivos que
solo puede reducirse. Consulta [contrato y ejemplo](ENTREGA-ARCHIVOS-PROCESOS.md).
Los [buffers privados de archivos y mensajes](ENTREGA-BUFFERS-PROCESOS.md)
siguen disponibles.

La consola permite confinar una aplicacion antes de ejecutarla con
`proceso archivos ID nombre1,nombre2`. Sin lista retira todo acceso.
Consulta [uso y pruebas](ENTREGA-CONSOLA-ARCHIVOS.md).

Cuotas de datos: `proceso memoria ID LIMITE` reduce el maximo de paginas
privadas0..4. NEXTRY ofrece `limitar_memoria` y `cuota_memoria()`.
Consulta [contrato, ejemplo y pruebas](ENTREGA-CUOTAS-MEMORIA.md).

NEXTRY tambien permite reservar rangos completos con `reservar_paginas(n)`
y liberarlos con `liberar_paginas(base,n)`. Consulta [lotes y atomicidad](ENTREGA-PAGINAS-LOTES.md).

La entrega actual agrega proteccion de escritura a los datos privados:
`proteger_paginas(base,n,0)` los vuelve solo lectura y `escritura_pagina(base)`
consulta su permiso. El operador dispone de `proceso proteger ID BASE N ESCRITURA`
con numeros decimales. Consulta [contrato, ejemplo y pruebas](ENTREGA-PROTECCION-PAGINAS.md).

Kernel original experimental para x86 de 32 bits, con objetivo de equipos de
1 GB de RAM. Incluye lenguaje NEXTRY, ensamblador NEXTRY ASM y formato NXE.

Empieza por [LEER-CODIGO.md](LEER-CODIGO.md), [ESTADO.md](ESTADO.md) y
[COLABORACION.md](COLABORACION.md). El codigo tiene comentarios en espanol.
Las propuestas de cambios se reciben mediante issues y pull requests; consulta
[CONTRIBUIR.md](CONTRIBUIR.md).

## Lenguajes utilizados

NEXTRY (`.nxf`), NXJ experimental (`.nxj`) y NEXTRY ASM (`.nxa`) son propios.
El kernel conserva puentes C; los compiladores usan Python y la construccion,
PowerShell y Batch. Consulta el [inventario de fuentes](LENGUAJES.md).
GitHub no admite inventar categorias nuevas mediante .gitattributes: NEXTRY
se documenta aqui; NEXTRY ASM se agrupa como Assembly.

## Aplicacion NEXTRY en modo usuario

`lenguaje/ejemplos/usuario.nxf` ya ejecuta texto, numeros y afirmaciones en CPL3.
En una nueva imagen, usa `usuario nextry`. Para integrar tu propia fuente:
`./build.ps1 -FuenteUsuario mi_programa.nxf`. En VS Code tambien existe la tarea
«NXK: Integrar aplicacion NEXTRY protegida actual» para el archivo abierto.
La app sigue integrada en la imagen, con codigo limitado a 4 KiB y runtime
inicial; consulta [la entrega](ENTREGA-NEXTRY-USUARIO.md).

## Aplicaciones NXE2 desde disco

Ya se puede compilar una fuente NEXTRY a NXE version 2 e incluirla en NXFS,
independientemente del kernel. Tras montar el volumen, usa
`ejecutar usuario disco.nxe`. Consulta [el formato y los pasos](lenguaje/FORMATO-NXE-USUARIO.md).
NXE version 1 conserva su ruta anterior en ring0; no se cambia silenciosamente.

## Copiar un archivo para editarlo

Con NXFS montado, `copiar leeme.txt editable` crea una copia en RAM de hasta
256 bytes. Puedes editarla con `agregar editable texto`. El destino debe ser
nuevo; no se reemplazan archivos existentes. Las copias permanecen en RAM; para conservarlas usa el guardado NXPD1 descrito abajo.
Consulta [la entrega](ENTREGA-COPIA-ARCHIVOS.md).
Desde una app NEXTRY usa `copiar_archivo "leeme.txt", "editable"`; hay un
[ejemplo completo](lenguaje/ejemplos/copiar_volumen.nxf) y
[pruebas del servicio protegido](ENTREGA-COPIA-NEXTRY.md).

## Tareas reutilizables del kernel

El planificador x86 admite ocho tareas cooperativas con argumentos, IDs que
cambian al reutilizar el slot, pilas con guarda y buzones de cuatro mensajes.
Desde la consola: `tareas preparar`, `tareas listar`, `tareas paso`,
`tareas ejecutar` y `tareas limpiar`. `tareas cancelar ID` cancela una tarea
lista o dormida; `tareas ocho` ejecuta la demostracion completa.
Consulta [el funcionamiento y sus limites](ENTREGA-PLANIFICADOR.md).
`tareas mensajes` demuestra espera sin consultas continuas y despertar por
envio o plazo; [detalle de la ampliacion](ENTREGA-ESPERA-MENSAJES.md).

`tareas resultados` demuestra dos tareas esperando el resultado de otra, con
plazo, rechazo de ciclos y proteccion frente a liberacion anticipada.
Consulta [la entrega](ENTREGA-RESULTADOS-TAREAS.md).

`tareas flujo` prueba envio y recepcion con plazo: un buzon lleno puede
bloquear al emisor hasta tener espacio. [Detalle y limites](ENTREGA-ENVIO-CON-PLAZO.md).

`tareas bloqueos` comprueba el rechazo de ciclos entre envio y espera de
finalizacion, incluidos anillos de ocho tareas. [Detalle](ENTREGA-CICLOS-CRUZADOS.md).

`tareas estadisticas` muestra los turnos, mensajes, esperas y plazos de cada
tarea registrada. Los contadores se conservan al terminar y empiezan en cero
al crear otra tarea. [Uso y significado](ENTREGA-METRICAS-TAREAS.md).

`tareas resumen` cuenta tareas pendientes/finalizadas por estado y muestra las
reservas de pila y mensajes en buzones. `version` informa el numero del kernel.

## Sincronizacion con semaforos

`semaforos` ejecuta ocho tareas compartiendo un recurso y verifica 32 operaciones
con cesiones dentro de la seccion protegida. La API kernel ofrece hasta ocho
semaforos contadores con plazo, IDs de generacion y destruccion protegida frente
a esperadores. Los diagnosticos incluyen esperas de semaforo.
Consulta [la entrega y sus limites](ENTREGA-SEMAFOROS.md).
La API tambien permite reservar/publicar lotes completos de permisos sin
reservas parciales; consulta [el contrato de lotes](ENTREGA-LOTES-SEMAFOROS.md).

El arranque NEXTRY ASM x86 admite imagenes de hasta 120 KiB en tres lecturas
sin cruzar fronteras fisicas de 64 KiB; archivo hasta120KiB y reserva de
imagen/variables hasta192KiB desde0x10000. Consulta [mapa actual](MAPA-MEMORIA.md).

## Mutex con propietario

`mutex` verifica ocho tareas y 32 operaciones protegidas. `mutex recuperar`
muestra como detectar un recurso abandonado y repararlo explicitamente antes
de reutilizarlo. La API rechaza liberacion ajena, recursion y ciclos entre
mutex y otras esperas; un recurso liberado sin reparar queda irrecuperable.
Consulta [contrato, pruebas y limites](ENTREGA-MUTEX.md).

## Guardar archivos entre reinicios

`persistencia guardar` captura los archivos RAM en un disco virtual NXPD1;
`persistencia cargar` los recupera y reemplaza la RAM actual. Dos bancos permiten
recuperar la copia anterior cuando la nueva esta incompleta. Hasta ocho archivos
de 256 bytes. Usa `run.ps1 -Persistencia build/x86/datos.img` con una imagen nueva
creada por `lenguaje/crear_persistencia.py`.
Consulta [pasos, formato y limites](ENTREGA-PERSISTENCIA.md) y
[lo que sigue pendiente](PENDIENTES-KERNEL.md).

## Deteccion de dispositivos y estabilidad

`pci` muestra los dispositivos de los buses PCI que el firmware configuro.
`pci red` y `pci almacenamiento` muestran solo esas clases para ayudar a
identificar futuros controladores.
El kernel tambien contiene fallos de aplicaciones que llegan con segmentos
nulos y protege sus tablas de paginas ante un segundo inicio. Consulta
[la entrega y sus pruebas](ENTREGA-ESTABILIDAD-PCI.md).

## Memoria privada para futuros procesos

`espacios` verifica cuatro espacios con codigo y pilas distintos en las mismas
direcciones virtuales; vuelve al mapa kernel y devuelve las paginas usadas.
El pool ya puede ejecutar programas CPL3 por turnos conservando sus datos de
pila. `usuario espacios` verifica fallos contenidos. Para NXE2 de disco usa
`usuario cargar nombre.nxe`, `usuario listar`, `usuario turno ID` y
`usuario liberar ID`. Consulta [la memoria privada](ENTREGA-ESPACIOS-PRIVADOS.md) y
[la ejecucion y sus limites](ENTREGA-EJECUCION-PRIVADA.md).

## Procesos con turnos automaticos y NEXTRY

`proceso demo` comprueba programas que ceden y se reanudan con registros y pila
conservados. Puedes cargar NXE2 con `proceso cargar nombre.nxe`, verlos con
`proceso listar`, ejecutar un turno con `proceso paso ID`, recorrerlos con
`proceso ejecutar` y liberar con `proceso liberar ID`.
NEXTRY incorpora `ceder`; hay un ejemplo comentado en
[lenguaje/ejemplos/proceso.nxf](lenguaje/ejemplos/proceso.nxf).
Consulta [reanudacion y estados](ENTREGA-PROCESOS-COOPERATIVOS.md).
`proceso preempcion` comprueba que un bucle sin ceder permite avanzar a otros
procesos. El temporizador guarda contexto al agotar el turno y lo reanuda en
la siguiente ronda. Consulta [pruebas y limites](ENTREGA-PREEMPCION.md).
NEXTRY tambien permite `dormir 20` para esperar sin consumir turnos;
`proceso dormir` verifica espera y continuacion con datos conservados.
Si todos esperan, la consola regresa y se puede volver a ejecutar despues.
Consulta [la entrega de esperas](ENTREGA-DORMIR-PROCESOS.md).

Los procesos tambien disponen de mensajes FIFO con remitente verificado y
recepcion con plazo. Desde NEXTRY: `enviar_mensaje`, `recibir_mensaje` y
`proceso_actual()`. La consola permite `proceso enviar ID VALOR` y
`proceso cancelar ID`; cancelar conserva el diagnostico hasta liberar.
Consulta [contratos, ejemplos y limites](ENTREGA-MENSAJES-PROCESOS.md).
Desde v0.0.17 `enviar_esperando` permite esperar espacio sin descartar datos,
`esperar_proceso` observa un resultado y `finalizar codigo` termina la app.
El gestor rechaza ciclos de estas dependencias y conserva resultados
hasta entregarlos. `proceso dependencias` verifica una espera desde la consola.
Consulta [ejemplos y contrato de resultados](ENTREGA-DEPENDENCIAS-PROCESOS.md).

## Construir en Windows

Las dependencias externas no se incluyen en Git. Consulta [HERRAMIENTAS.md](HERRAMIENTAS.md)
para versiones y origen: Zig en `tools/zig`, Python en `tools/python` y QEMU
en `tools/qemu`. La laptop original ya las tiene. No copies credenciales al repositorio.

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1 -Architecture x86
powershell -ExecutionPolicy Bypass -File test.ps1 -Architecture x86 -MemoryMatrix
powershell -ExecutionPolicy Bypass -File run.ps1 -Architecture x86
```

El mapa BIOS E820 se recoge en NEXTRY ASM y se consulta mediante un puente C.
La consola informa RAM descrita por BIOS y espacio del heap por separado.
El gestor x86 ya reserva y libera paginas fisicas de 4 KiB hasta 1 GiB.
Cada pagina se pone en cero antes de entregarla a un nuevo usuario.
El mapa BIOS se analiza uniendo regiones de RAM y respetando reservas solapadas;
los archivos RAM se pueden recortar o ampliar con ceros desde la API kernel.
Consulta [la entrega de robustez](ENTREGA-ROBUSTEZ-MEMORIA.md).
Ya hay paginacion inicial, contexto CPL3 reutilizable y archivos RAM. Faltan
esperas de E/S por proceso, un sistema de archivos general y permisos completos.
El compilador genera C; el kernel aun no esta escrito completamente en NEXTRY.
El EXE de demostracion usa solo tres funciones Win32: no hay compatibilidad general.

`Biblioteca`, herramientas y archivos generados se conservan localmente y no
forman parte de este repositorio. No se ha definido una licencia de redistribucion
del codigo propio. Las dependencias conservan sus licencias originales.

`proceso resumen` muestra estados y mensajes sin modificar procesos ni plazos.
Consulta [el contrato](ENTREGA-RESUMEN-PROCESOS.md).

Desde v0.0.19 los procesos pueden renunciar a permisos de salida, archivos e
IPC con `restringir_permisos mascara`; `permisos_actuales()` consulta la mascara.
La consola ofrece `proceso permisos ID MASCARA`; solo puede quitar bits.
Consulta [permisos, ejemplos y alcance](ENTREGA-PERMISOS-PROCESOS.md).
