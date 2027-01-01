# Cambios por versión

El detalle de todos los cambios permanece en el historial Git y los documentos
de entrega. Las etiquetas no reemplazan los commits intermedios.

## v0.0.81 · Recuperación durante rondas paralelas en x64

- El sucesor recoge los resultados pendientes, conserva el presupuesto
  restante y procesa en orden los mensajes de los procesos supervivientes.
- El núcleo distingue un turno interrumpido de una espera de resultados.
  Conserva los turnos ya terminados si el BSP se detiene durante la espera.
- [Pruebas de BIOS y UEFI con verificación opcional en Blood](ENTREGA-RONDAS-X64.md).

## v0.0.80 · Continuidad del planificador x64 tras perder la CPU de arranque

- El nuevo titular puede seguir distribuyendo turnos entre los AP sanos.
- La espera IPC conserva sus plazos y el presupuesto aún disponible.
- Un turno solitario interrumpido queda aislado. Sus siete marcos solo
  pueden volver al asignador tras confirmar el cambio de raíz del BSP.
- [Alcance y pruebas de recuperación](ENTREGA-CONTINUIDAD-X64.md).

## v0.0.79 · Memoria sobre 16 GiB y relevo de la CPU principal

- Ventana física x64 de 32 GiB y preferencia por el banco de 16 GiB
  para las páginas de procesos, con reserva alternativa en equipos pequeños.
- Tras una IPI sin respuesta y solo en reposo de consola, un AP puede
  continuar con su reloj local, los procesos y los mensajes IPC en RAM.
- [Límites, pruebas de bloqueo y matriz de memoria](ENTREGA-RELEVO-X64.md).

## v0.0.78 · RAM sobre 8 GiB y vigilancia del reloj principal

- La ventana física de x64 llega a 16 GiB. Los procesos intentan reservar
  sus siete marcos desde 8 GiB cuando hay memoria suficiente.
- Las CPU secundarias detectan la falta de pulsos del PIT y envían una
  interrupción a la principal. La consola informa los rearmes y las
  demoras. [Condiciones de recuperación y pruebas](ENTREGA-VIGILANCIA-X64.md).

## v0.0.77 · Memoria física alta y CPU sin respuesta

- Direcciones de 64 bits para los marcos x64. La ventana llega a 8 GiB,
  excluye el intervalo PCI y separa la página virtual del xAPIC.
- El planificador conserva los marcos del proceso interrumpido si el AP
  no confirma su salida. Los recupera tras el acuse, sin aplicar el
  resultado tardío. [Pruebas y límites](ENTREGA-RAM-CUARENTENA-X64.md).

## v0.0.76 · Comunicación y recuperación de procesos x64

- Cuatro servicios para envío autorizado, recepción con plazo y consulta
  de remitente y estado. Dos ejemplos NX64 para probarlos.
- Ventana física de 3 GiB en BIOS y UEFI x64. Las raíces, el código,
  los datos y la pila de usuario pueden residir por encima de 1 GiB.
- Reasignación de turnos sin recoger y rescate por IPI de un secundario
  que pierde su reloj. [Contrato, pruebas y límites](ENTREGA-IPC-RAM-X64.md).

## v0.0.75 · Reparto x64 entre ocho CPU

- Hasta ocho procesos y siete trabajadores secundarios con contador de turnos
  individual. El presupuesto de ejecución se reparte entre todas las CPU.
- Pilas privadas con guardas y una página de tablas protegida por AP.
  [Arranque, pruebas y límites](ENTREGA-SMP-X64.md).

## v0.0.74 · Aplicaciones externas y dos CPU en x64

- El nuevo perfil NX64 de NXE se carga desde un volumen NXFS1 o NXFS2 de
  lectura. Un verificador valida el repertorio nativo antes de entrar en CPL3.
- INT 49 permite consultar PID, ticks y CPU, escribir en la salida privada
  y ceder el turno. INT 48 conserva la salida de 64 bits.
- `cpu iniciar` activa un trabajador xAPIC con temporizador, TSS y pilas
  independientes. Si UEFI ya ocupa la pila original se reserva una alternativa.
- [Guía de uso, pruebas y límites](ENTREGA-APPS-X64.md).

## v0.0.73 · Procesos de usuario en x64

- Hasta cuatro procesos integrados con espacios privados y desalojo por IRQ0.
  `proceso ejecutar` alterna los procesos listos en la CPU de arranque.
- Salida de 64 bits, retención de resultados y liberación por PID con generación.
  `usuario fallos` verifica seis errores locales con otro proceso en ejecución.
- `salud` comprueba también los mapas privados. BIOS y UEFI x64 admiten una
  imagen de hasta 60 KiB. [Contrato y límites](ENTREGA-USUARIO-X64.md).

## v0.0.72 · Temporizador y tareas del núcleo en x64

- IRQ0 con retorno por IRETQ y pila de interrupciones protegida. El comando
  `tiempo` muestra el contador de 64 bits. Sin pulsos al arrancar, la
  consola sigue disponible por sondeo.
- Hasta ocho tareas cooperativas con guardas reutilizables, mensajes FIFO,
  plazos, semáforos y mutex. El planificador es común con x86.
- `tareas resumen` informa del tamaño reservado según la arquitectura.
- [Alcance, comandos y pruebas](ENTREGA-RELOJ-X64.md).

## v0.0.71 · Excepciones y pilas de emergencia en x64

- IDT de 32 vectores, TSS y GDT del procesador de arranque en una página
  protegida contra escritura. Cinco pilas IST y seis guardas, incluida la
  de la pila principal.
- Diagnóstico fatal con registros de 64 bits. `salud` comprueba las tablas.
- Sondas recuperables solo en autopruebas e imagen independiente para
  comprobar la detención por agotamiento de pila.
- [Contrato y pruebas](ENTREGA-EXCEPCIONES-X64.md).

## v0.0.70 · Gestión de RAM y permisos en x64

- BIOS entrega E820 y UEFI x64 traduce la RAM convencional al mapa de NXK.
- El gestor de 4 KiB administra RAM disponible entre 8 MiB y 1 GiB. Los
  comandos `mem` y `salud` consultan el estado en modo largo.
- Página nula ausente, código del núcleo de solo lectura, CR0.WP activo
  y NX en memoria de datos cuando la CPU lo admite.
- [Alcance, excepciones y pruebas](ENTREGA-MEMORIA-X64.md).

## v0.0.69 · Pilas dinámicas en el laboratorio SMP

- El gestor físico reserva 12 KiB útiles y una guarda de 4 KiB por CPU
  secundaria. En PAE se divide una sola página grande, conservando NX.
- UEFI IA32 de laboratorio reduce de 30 a 2 páginas la reserva baja adicional.
- La consola x86 incorpora `cpu pilas` para comprobar la disponibilidad
  de memoria sin iniciar AP ni conservar la reserva.
- [Contrato y pruebas](ENTREGA-PILAS-AP.md).

## v0.0.68 · Afinidad y cancelación de trabajos en el laboratorio SMP

- `cpu` muestra en la consola x86 los identificadores APIC detectados
  al arrancar y la cantidad de CPU que usa el planificador normal.
- En el laboratorio x86, los trabajos se asignan en orden circular y se
  pueden cancelar mientras sigan pendientes. El motor omite las CPU
  ausentes, ocupadas o excluidas por afinidad.
- [Contrato, pruebas y límites](ENTREGA-REPARTO-SMP.md).

## v0.0.67 · Espera ordenada de mutex en x86

- Liberar un mutex reserva el turno para la primera tarea en espera.
  Si se cancela, la reserva pasa a la siguiente sin perder el estado de abandono.
- La consola incluye `mutex cola` para verificar la cancelación de una reserva
  y la notificación de errores a todas las tareas afectadas.
- [Pruebas, memoria y restricciones](ENTREGA-MUTEX-FIFO.md).

## v0.0.66 · Recuperación individual y turnos cooperativos en x86

- Listado de archivos y tamaños por generación NXPD1 y recuperación bajo
  un nombre libre en RAM. Ninguna de las dos operaciones escribe en el disco.
- El planificador puede volver al llamador tras un número de activaciones
  o cuando todas las tareas estén bloqueadas. Las pruebas de sincronización
  conservan sus verificaciones de estado sin depender del primer pulso del PIT.
- [Uso, pruebas y límites](ENTREGA-RECUPERACION-SELECTIVA.md).

## v0.0.65 · Reparación de copias NXPD1 en x86

- Comparación de archivos por nombre y contenido binario sin escribir.
- Reparación explícita desde una sola copia válida sin tocar la RAM del usuario.
- Anulación verificada de cabeceras inválidas antes de reutilizar un banco.
- [Pruebas de interrupción, reinicio y estabilidad](ENTREGA-ESTABILIDAD-V065.md).

## v0.0.64 · Estabilidad, arranque y recuperación de archivos

- [NXPD1](ENTREGA-PERSISTENCIA.md) verifica los sectores antes de confirmar,
  identifica primeros guardados interrumpidos y permite consultar y cargar
  la generación anterior sin escribir en disco.
- [Diagnóstico de memoria](ENTREGA-ESTABILIDAD-X86.md), resistencia de
  consola y rechazo de órdenes truncadas.
- [Detección ACPI](ENTREGA-MADT.md) y [laboratorio SMP](ENTREGA-PARALELO.md)
  con memoria privada CPL3 en BIOS y UEFI IA32.

## v0.0.63 · Sincronización de mapas privados x86

El núcleo registra el CR3 de cada CPU y protege los cambios del mapa y su
liberación. En el laboratorio BIOS, dos CPU virtuales intercambian
interrupciones para retirar y volver a asignar una página. Si una CPU no
confirma que ha dejado de usar el mapa, se cancela la devolución.
[Resultados y límites](ENTREGA-SINCRONIZACION-TLB.md).

## v0.0.62 · Recuperación de pila en ejecución

`recortar_pila()` permite devolver páginas de pila NXE3 después de salir
de una función. El asignador de marcos usa un cerrojo atómico. Se mantienen
las pilas fijas y la ejecución del kernel en una CPU.
[Resultados y límites](ENTREGA-RECORTE-PILA.md).

## v0.0.61 · Pila dinámica x86

El perfil opcional `-PilaDinamica` amplía la pila NXE3 de 4 a 64 KiB por
demanda. La entrada de excepciones permite reintentar escrituras válidas
y el compilador comprueba los marcos grandes página a página.
[Contrato y pruebas](ENTREGA-PILA-DINAMICA.md).

## v0.0.60 · Código multipágina y pila protegida

NXE3 añade una pila privada de 16 KiB y dos guardas al perfil extendido de
procesos x86. El kernel valida los límites al reanudar cada turno. NXE2
conserva sus direcciones. [Uso y pruebas](ENTREGA-PILA-PROTEGIDA.md).

## v0.0.59 · Memoria de procesos bajo demanda

El perfil extendido reserva y devuelve las tablas junto con sus datos.
La contabilidad de cuota usa dos contadores y las cabeceras de región
ocupan un byte por posición. NEXTRY comprueba las direcciones de enteros
contra la capacidad del perfil asignado. [Detalles y pruebas](ENTREGA-TABLAS-DEMANDA.md).

## v0.0.58 · Ventana extendida de datos privados

`proceso cargar-extendido` habilita dos tablas de datos y una cuota de 512 KiB
por proceso x86. [Diseño y pruebas](ENTREGA-VENTANA-VIRTUAL.md).

## v0.0.57 · Regiones privadas redimensionables

NEXTRY puede reservar, consultar y redimensionar regiones de datos en bytes.
El crecimiento conserva la dirección y los permisos de las páginas existentes.
[Uso y pruebas](ENTREGA-REGIONES-PRIVADAS.md).

## v0.0.56 · Arranque UEFI x64 y consola GOP

El firmware x64 puede cargar NXK por BOOTX64.EFI. El kernel dibuja su consola
en GOP tras tomar el control del equipo. [Pruebas y alcance](ENTREGA-UEFI-X64-GOP.md).

## v0.0.55 · Arranque UEFI IA32

El núcleo x86 arranca desde una aplicación EFI y recupera cambios de la clave
del mapa del firmware. La verificación CRC-32 usa una tabla de 64 bytes.
[Compilación, mediciones y pruebas](ENTREGA-ARRANQUE-UEFI.md).

## v0.0.54 · Recuperación de catálogos NXFC1

El kernel x86 elige entre dos catálogos de archivos y permite abrir la generación
anterior desde la consola. El empaquetador puede incluir dos versiones distintas
de un archivo en una imagen nueva. [Uso y pruebas](ENTREGA-CATALOGOS-NXFC.md).

## v0.0.48 · Lectura contigua de NXFS2

El proceso reutiliza el último sector verificado al pedir el tramo siguiente.
La consola agrega el salto de línea al final del archivo. La verificación
explícita vuelve a comprobar todo el índice del disco, incluido su relleno.
[Mediciones y pruebas](ENTREGA-NXFS-LECTURA-CONTIGUA.md).

## v0.0.47 · Lectura de archivos NXFS2 extensos

- Se agrega NXFS2 con huellas por sector; NXFS1 conserva su formato y límite.
- El montaje valida los límites del disco y rechaza intervalos solapados.
- Las lecturas parciales, diferidas y `visitar` usan ventanas acotadas de 4 KiB.
- Se corrige un ocultamiento de variable que podía copiar más bytes que la capacidad pedida en lecturas diferidas entre sectores.
- El generador conserva NXFS1 en imágenes pequeñas y selecciona NXFS2 si algún archivo supera 4 KiB; limita la imagen a 128 MiB.
- Pruebas host cubren 70.000 bytes, tabla de varios sectores, límites y corrupción; QEMU cubre una app CPL3 que lee 10.000 bytes.
- [Formato, resultados y pendientes](ENTREGA-NXFS-EXTENSO.md).

## v0.0.46 · Memoria de procesos entre turnos (rama local)

- Las reservas físicas dispersas se publican como un lote completo.
- Los procesos conservan su mapa privado y ven las guardas del heap del kernel.
- En x86 clásico, cuatro procesos ocupan 16 páginas básicas. Con PAE ocupan 20.
- El arranque comprueba el intervalo E820 de las tablas del modo elegido.
- [Mediciones y pruebas](ENTREGA-MEMORIA-TURNOS.md).

## v0.0.45 · Paginación PAE y protección NX

- El arranque x86 detecta PAE, MSR y NX. Con soporte activa esas
  protecciones. En los demás procesadores usa paginación clásica.
- Los mapas CPL3 marcan pila y datos como no ejecutables con NX.
  Conservan sus direcciones y su presupuesto de páginas.
- `mem` muestra el modo activo. La matriz de QEMU comprueba ambos modos.
- [Contrato y pruebas](ENTREGA-PAGINACION-NX.md).

## v0.0.44 · Endurecimiento de la ejecución de usuario

- El segmento CS de CPL3 termina en la página de código. Al entrar en
  modo usuario se bloquea el uso de registros extendidos y se restaura
  CR0 al volver al kernel.
- Las lecturas completas de NXFS gestionadas se planifican por pasos,
  con un chequeo de capacidad previo. Los cargadores de demostración
  rechazan entradas nulas.
- [Hallazgos, alcance y pruebas](ENTREGA-SEGURIDAD-CPL3.md).

## v0.0.43 · Lecturas ATA por pasos

- NXFS gestionado puede repartir entre turnos la espera de un mismo
  sector. El controlador conserva sus fases y plazos.
- Las órdenes canceladas se drenan sin copiar el sector. Un fallo con
  el canal todavía ocupado requiere reinicio antes de otra orden.
- `proceso ejecutar N` admite de 1 a 1024 turnos o pasos sin procesos
  listos. `discos estado` indica lecturas en curso o descartadas.
- [Contrato y pruebas](ENTREGA-ATA-COOPERATIVA.md).

## v0.0.42 · Lecturas NXFS diferidas para procesos

- Un proceso que solicita datos de NXFS puede esperar mientras avanzan otros
  procesos. El kernel lee un sector por paso y verifica el archivo antes
  de entregar el tramo a la aplicación.
- El destino permanece reservado hasta completar o cancelar la petición.
  Se vuelven a comprobar los permisos y la vigencia del montaje.
- [Contrato y pruebas](ENTREGA-LECTURA-DIFERIDA.md).

## v0.0.41 · Verificación NXFS entre turnos

- El kernel puede verificar un archivo leyendo un sector después de cada
  turno CPL3. La consola permite iniciarlo, avanzar, consultar y cancelar.
- La tarea usa un sector de pila y acumula la huella hasta el final.
  Termina ante una lectura fallida, una huella incorrecta o un cambio de volumen.
- [Contrato y pruebas](ENTREGA-VERIFICACION-TURNOS.md).

## v0.0.40 · Recuperación del canal IDE

- `discos reiniciar` emite SRST con esperas PIT y comprueba el estado,
  diagnóstico y firma del disco maestro.
- El reinicio invalida las capacidades de ambas unidades. NXFS descarta su
  catálogo y su copia de lectura cuando cambia la generación del canal.
- Se conserva el diagnóstico anterior de cada unidad. La recuperación no
  reintenta escrituras. Consulta [la guía y las pruebas](ENTREGA-REINICIO-ATA.md).

## v0.0.39 · Plazos de espera ATA

- ATA limita el tiempo de espera por fase con el reloj PIT. Conserva el
  límite de sondeos como respaldo y da más tiempo al cierre de FLUSH CACHE.
- `discos estado` informa cuál de los límites se alcanzó. Ambos conservan
  el código de error -4 y los datos de diagnóstico.
- [Contrato y pruebas](ENTREGA-PLAZOS-ATA.md).

## v0.0.38 · Verificación de NXFS

- `volumen verificar` comprueba la huella de cada archivo en disco y muestra
  un resultado por nombre y un resumen.
- Distingue fallos de lectura, huellas incorrectas y falta de memoria.
  Usa el buffer compartido de 4 KiB y continúa si un archivo falla.
- El [índice de versiones](VERSIONES.md) enlaza los commits, etiquetas y guías.
- [Contrato y pruebas de la verificación](ENTREGA-VERIFICAR-NXFS.md).

## 0.0.37 · Estado y desmontaje de NXFS

- La consola consulta el estado y la cantidad de archivos de NXFS. Un volumen
  montado sin entradas se distingue de uno desmontado.
- Desmontar descarta el catalogo y la lectura secuencial. Las consultas y
  el desmontaje funcionan sin enviar ordenes ATA. Se puede montar de nuevo.
- Contrato y pruebas en [ENTREGA-CICLO-VOLUMEN.md](ENTREGA-CICLO-VOLUMEN.md).

## 0.0.36 · Auditoría de procedencia

- Auditoria de procedencia: la fuente 5x7 sin bocetos ni atribucion fue
  sustituida por matrices alfanumericas nuevas 3x5 centradas en la celda.
- El mapa de teclado permanece: es una traduccion de make codes Set 1 cuya
  correspondencia exige el protocolo/documentacion PC/AT; se cita su fuente.
- No hay indicios de importacion de implementaciones o recursos externos en
  los fragmentos revisados. La licencia del codigo NXK aun no esta definida.
- Compilacion, captura y pruebas de consola MINI NXK en QEMU x86. Ver
  AUDITORIA-PROCEDENCIA.md.

## v0.0.35

- `archivo info nombre` consulta en RAM origen y longitud de un archivo
  visible. RAM tiene prioridad y se conserva la salida al rechazar la API.
- `copiar` consulta el nombre de destino antes de leer el origen. Los
  destinos NXFS ocupados se conservan aunque falle su huella de contenido.
  Elimina un buffer de 256 bytes de la pila de copia.
- Puentes C. Contrato y comprobaciones en ENTREGA-METADATOS-ARCHIVOS.md.

## v0.0.34

- NEXTRY en CPL3 muestra archivos NXFS completos de 4 KiB. NXFS conserva
  la copia verificada en su buffer para el siguiente tramo contiguo.
- La copia se verifica de nuevo al empezar, saltar tramos o cambiar de
  archivo. ATA invalida la copia al reidentificar o intentar escribir al
  esclavo. Se mantiene la ABI de usuario.
- La demo sincronica `usuario nextry` conserva un limite PIT de 100 ticks
  para dar margen a la salida por consola. Procesos gestionados: diez ticks.
- Las pruebas host comprueban 16 tramos con ocho lecturas de sector,
  invalidacion de la copia y destino intacto ante error.
  Ver ENTREGA-LECTURA-SECUENCIAL.md.

## v0.0.33

- Mostrar NXFS verifica una lectura completa y comparte el buffer de 4 KiB.
  La consola elimina una reserva duplicada y la ruta de NEXTRY dentro del
  kernel evita releer el archivo por cada tramo de 256 bytes.
- Los sectores llegan directamente al buffer de verificacion. El ultimo
  sector cabe completo y la huella solo cubre los bytes del archivo.
- 18 escenarios NXFS, 38 verificaciones de persistencia, 134 comprobaciones
  ATA y arranque QEMU x86 (32, 64, 128 y 1024 MiB) y x64 (64 MiB).
  Ver ENTREGA-LECTURA-NXFS.md.

## v0.0.32

- IDENTIFY comprueba el estado de la unidad seleccionada antes de enviar
  parametros. Un ERR residual aislado permite una orden nueva cuando BSY
  y DRQ estan despejados. Un fallo DF sigue bloqueando el comando.
- NXFS1 rechaza campos reservados y relleno distintos de cero aunque la
  huella coincida. Las imagenes del generador oficial se siguen montando.
- Imagen integrada verificada en QEMU x86 con 32, 64, 128 y 1024 MiB y
  x64 con 64 MiB. Pasaron 134 comprobaciones ATA, la consola de discos,
  16 escenarios NXFS y 38 resultados de persistencia.
- Cambios en puentes C. Ver ENTREGA-ATA-PREPARACION.md y ENTREGA-VOLUMEN-NXFS.md.

## v0.0.31

- API kernel nxk_ata_consultar y comando discos estado: ultima operacion por
  unidad, LBA, fase, comando emitido, resultado, Status, Error y sondeos.
- Consulta sin I/O; argumentos invalidos conservan evidencia. Operacion nueva
  reemplaza el registro de esa unidad y limpia errores anteriores.
- Registro Error solo se captura con BSY=DRQ=0 y ERR=1. La consola distingue
  ABRT y, para READ emitido, IDNF/UNC; conserva tambien el valor hexadecimal.
- Unificacion de esperas ATA sin cambiar su politica ni limites. Proteccion
  del maestro, LBA28 y destino intacto al fallar conservados.
- Pruebas host ampliadas a117; consola QEMU con consultas repetidas, matriz
  x86 y x64 (incluido rechazo del API sin tocar salida);38 verificaciones de
  persistencia superadas. Ver entrega detallada.
- Puente C,72 B de registros, sin heap ni ABI usuario nueva. No recupera/reset
  el disco ni reintenta escrituras. ENTREGA-ATA-DIAGNOSTICO.md.

## v0.0.30

- READ exige canal sin BSY/DRQ antes de emitir el comando y despues del sector.
  IDENTIFY comprueba tambien el cierre; mantiene distintos los errores de
  ausencia, dispositivo y espera agotada antes de publicar capacidad/modelo.
- Pausa mediante cuatro lecturas de estado alternativo tras recibir datos.
  Destino intacto al fallar; maestro protegido y direccion LBA28 conservados.
- Prueba host compila el controlador real con puertos simulados: 66
  comprobaciones superadas. Integrada en test.ps1 x86, sin puertos fisicos.
- Matriz x86 32/64/128/1024 MiB, x64 64 MiB y 38 resultados de persistencia
  superados. Ocho comprobaciones fallaban con el comportamiento anterior.
- Puente C, sin cambio de ABI ni regiones; no incluye reset, IRQ ATA o DMA.
  Contrato, reproduccion y limites: ENTREGA-ATA-ESTADOS.md.

## v0.0.29

- Las cinco paginas base de cada espacio privado pueden ser fisicamente
  independientes. Crear ya no exige un bloque continuo; al faltar RAM devuelve
  todas las temporales sin publicar el slot ni consumir generacion.
- Liberacion kernel de listas de 1..32 paginas con copia local y validacion
  completa previa. Destruir espacios y liberar lotes privados la reutilizan;
  una pagina invalida al final no provoca una liberacion parcial.
- Pruebas con cinco huecos aislados, rollback con 0..4, CR3 real, permisos,
  datos RO, reciclaje y recursos recuperados. Matriz x86 y regresion x64 pasaron.
- Regresiones externas de memoria, buffers, proteccion y lotes superadas;
  aplicaciones CPL3/NEXTRY, recursos recuperados y discos intactos.
- Mismas direcciones virtuales y ABI NXE; 64 B adicionales de registros del
  pool, sin heap ni nuevas regiones fijas. Puente C, una CPU, sin SMP.
- Contrato y evidencias: ENTREGA-ESPACIOS-FRAGMENTADOS.md.

## v0.0.28

- API interna de diagnostico fisico: total inicial, paginas libres, prestadas,
  excluidas posteriormente, mayor bloque continuo y cantidad de bloques libres.
- Recorre mapas y contrasta contadores; rechaza incoherencias sin publicar
  una salida parcial. Consulta sin asignaciones ni cambios del gestor.
- Pruebas de fragmentacion, reservas fallidas, corrupcion controlada, mapa vacio,
  limite de 1 GiB y agotamiento/recuperacion. Matriz x86 y regresion x64 superadas.
- Regresion externa de memoria privada CPL3 superada, con recursos recuperados.
- Puente C, una CPU y consulta explicita fuera de IRQ; sin compactacion ni
  llamada de usuario nueva. Contrato en ENTREGA-DIAGNOSTICO-MEMORIA.md.

## v0.0.27

- Filtro saliente monotono de hasta cuatro IDs completos, sin transferir
  permisos a otro proceso al reciclar slots. Revocar envios pendientes devuelve
  -5 sin encolar ni conservar dependencias falsas. Origen kernel0 conservado.
- INT81/27, NEXTRY limitar_destinos y consola proceso destinos; listas completas
  validadas antes de aplicar. Consulta y contadores visibles por proceso.
- MINI NXK grafico optativo: fuente propia, framebuffer VGA, terminal real,
  teclado y scroll. VER-MINI-NXK.cmd abre QEMU; salida build/x86-interfaz.
- 100 pruebas compilador, matriz x86 y regresion x64; pruebas de destinos y
  de interfaz con captura, teclado PS2, archivos, NEXTRY y procesos.
- Puentes C; paneles fijos sin raton/gestor de ventanas. Sin porcentaje de Windows.

## v0.0.26

- Proteccion RO/RW de rangos de datos privados y consulta por pagina; persiste
  al reactivar y limpia permisos al reciclar. Validacion atomica y TLB actualizado.
- Copias y servicios FS/IPC respetan RO antes de escribir o consumir mensajes.
  Los buffers IPC pendientes no pueden perder escritura, incluso tras el plazo.
- Servicios25/26, NEXTRY proteger_paginas/escritura_pagina, consola y editor;
  ejemplo comentado y diagnostico de fallos CPU contenido.
- Reserva de imagen+BSS x86 ampliada a192KiB tras revisar solapamientos; el
  archivo BIOS conserva120KiB. Mapa de memoria y barreras de linker probadas.
- 95 pruebas compilador, matriz QEMU x86 y regresion x64 superadas; pruebas
  externas de proteccion, memoria, buffers y lotes con recursos/discos estables.
- Imagen x86 normal77836B/test106508B; x64 normal24584B/test28680B.
- Puentes C, una CPU, sin NX ni memoria compartida. Detalles y comandos:
  ENTREGA-PROTECCION-PAGINAS.md y MAPA-MEMORIA.md.

## v0.0.25

- Reservas1..4 de paginas privadas con VA contigua y rollback si falta RAM.
  Cuota y fragmentacion se comprueban antes de publicar paginas.
- Liberacion de rangos valida todos los miembros y retenciones antes de retirar
  uno; las API individuales reutilizan el mismo motor.
- Servicios23/24, NEXTRY reservar_paginas/liberar_paginas, ejemplo y editor.
- 90 pruebas compilador, matriz x86 32/64/128/1024MiB y x64 64MiB superadas.
- Agotamiento real en32MiB, rechazo atomico por IPC y prueba externa de lotes,
  cuotas, huecos, aislamiento, cancelacion, limpieza y NEXTRY superados.
- Regresiones de memoria y cuotas superadas; recursos y discos estables.
- Funciones de prueba optimizadas para tamano conservan todas sus aserciones
  y limites BIOS. Sin heap nuevo, swap ni asignacion por bytes.
- Detalles: ENTREGA-PAGINAS-LOTES.md.

## v0.0.24

- Cuotas de paginas de datos por espacio, inicial4, solo reducciones0..4.
  Rechazar un limite inferior al uso no libera ni modifica datos. Liberar
  paginas no recupera cuota; una generacion nueva comienza4.
- Servicios21/22, consola proceso memoria ID LIMITE y cuota_datos en listar.
- NEXTRY limitar_memoria/cuota_memoria(), ejemplo y editor actualizados.
- 85 pruebas compilador, matriz x86 32/64/128/1024MiB y regresion x64 superadas.
- Prueba externa de cuatro cuotas distintas, limites, IPC pendiente, consola,
  cancelacion, reciclaje y NEXTRY. Regresiones memoria/archivos superadas.
- Sin cambios en ABI1 NXE2 ni reserva anticipada de paginas. Puentes C;
  detalles y limites en ENTREGA-CUOTAS-MEMORIA.md.

## v0.0.23

- Nuevo comando proceso archivos ID lista, hasta cuatro nombres separados por
  comas. Sin lista retira todo acceso. Permite confinar antes del primer turno.
- Analizador acotado de ID/nombres; errores de sintaxis no aplican filtros.
- Conserva reduccion irreversible, rechazo de terminales e IDs obsoletos.
- Prueba externa ampliada con configuracion del operador y rechazos sin efectos.
- No cambia ABI, servicios ni capacidades del compilador. Puente C de consola.
- Contrato y evidencia: ENTREGA-CONSOLA-ARCHIVOS.md.

## v0.0.22

- Lista de hasta cuatro nombres de archivo por proceso. Sin filtro al crear;
  despues de activarlo solo se aceptan subconjuntos. Lista vacia irreversible.
- Servicio INT81/20 y API kernel validan tabla completa, nombres y duplicados
  antes de modificar la politica. Nombres exactos y copias internas canonicas.
- FS2..8 exige permisos generales y filtro por nombre. Copiar/renombrar exige
  ambos nombres antes de consultar o modificar archivos; denegacion devuelve-5.
- NEXTRY limitar_archivos con0..4 textos, ejemplo comentado y editor. Cancelar
  conserva el filtro; una generacion nueva comienza sin restricciones.
- proceso listar muestra si el filtro esta activo y cuantos nombres conserva.
- 80 pruebas compilador, matriz QEMU x86 32/64/128/1024MiB y regresion x64
  superadas. Prueba externa de limites, huecos, subconjuntos, permisos, FS2..8,
  aislamiento, IDs y ejemplo real superada; memoria/discos estables.
- Regresiones de buffers, permisos, dependencias, resumen y22 escenarios
  NXE2 desde disco superadas.
- Registro temporal de rondas en pila de la prueba libera BSS sin eliminar
  aserciones ni cambiar las pilas de tareas; limite de arranque conservado.
- Puentes C; filtro por nombres en FS compartido, sin usuarios/propietarios ni
  ACL por objeto. Detalle: ENTREGA-ARCHIVOS-PROCESOS.md.

## v0.0.21

- Servicios de salida, archivos y buffers IPC en paginas de datos privadas.
  Validacion completa de rangos, cruces y respaldos antes de copiar o consumir.
- Retencion de paginas de recepcion/FIN pendiente: liberar individualmente
  devuelve-5, incluso tras vencer el plazo hasta despachar. Cancelar/consumir
  retira la retencion; destruir el receptor sigue recuperando sus recursos.
- Cinco expresiones NEXTRY para leer/guardar archivos, mostrar bytes, recibir
  mensajes y esperar resultados en memoria. Estados manejables, dos ejemplos,
  editor y ocho pruebas nuevas de aridad/tipos.
- 72 pruebas de compilador, matriz QEMU x86 32/64/128/1024MiB y x64 64MiB
  superadas. Prueba externa de FS1..8, cruces/huecos, permisos, esperas,
  plazos, resultados y limpieza sin efectos parciales ni cambios en discos.
- Regresiones de memoria dinamica, permisos, dependencias y22 escenarios
  NXE2 desde disco superadas.
- Minimizacion de funciones de prueba y kernel_main x64 conserva los limites
  BIOS sin retirar aserciones. README normalizado a UTF-8.
- Experimental, cuatro procesos, una CPU y puentes C; no agrega E/S asincrona
  de dispositivos ni mensajes de bloques. Ver ENTREGA-BUFFERS-PROCESOS.md.

## v0.0.20

- Hasta cuatro paginas privadas de datos por espacio, reservadas bajo demanda
  y puestas en cero. Las mismas direcciones virtuales usan respaldos distintos.
- INT81/18 reserva y19 libera para el proceso actual. Cupo4, direcciones
  exactas y TLB actualizados; rutas antiguas sin PCB rechazan las extensiones.
- Las paginas sobreviven a cesion/preempcion y se recuperan al liberar el
  proceso, incluso tras fallo o cancelacion. Terminar conserva el diagnostico.
- Copias kernel entre paginas fisicas no contiguas con validacion completa:
  un hueco rechaza todo el rango sin copiar parcialmente.
- NEXTRY reservar_pagina(), liberar_pagina(), leer_entero() y escribir_entero;
  ejemplo comentado, editor y validacion de tipos/alineacion/rangos.
- 64 pruebas compilador; matriz QEMU x86 32/64/128/1024 MiB y regresion x64
  superadas. Aislamiento, limpieza, cupos, fallos contenidos y recursos estables.
- Regresiones de permisos, resumen, dependencias, ejecucion privada y22 casos
  NXE2 desde disco superadas; discos originales intactos.
- Puentes C; datos limitados a16KiB, sin malloc por bytes ni NX. Los buffers
  de archivos/mensajes siguen en codigo/pila. Detalle: ENTREGA-MEMORIA-PROCESOS.md.

## v0.0.19

- Cuatro permisos por proceso: salida, leer archivos, modificarlos y enviar
  mensajes. Defaults15 conserva apps anteriores; solo se pueden quitar bits.
- Consulta y reduccion en INT81/16..17, consola proceso permisos ID MASCARA.
  Mascara0 e idempotencia validas; escalacion, bits desconocidos e IDs viejos
  rechazados. Cancelar conserva mascara; nueva generacion empieza15.
- Servicios de archivos/salida comprueban permiso antes de copiar o modificar;
  copiar exige lectura+modificacion. IPC inmediato y pendiente valida permiso.
- Revocar un envio suspendido lo despierta sin entregar ni formar ciclos falsos.
- NEXTRY restringir_permisos y permisos_actuales(), ejemplo real y editor.
- 56 pruebas compilador; matriz x86 32/64/128/1024 MiB y regresion x64 superadas.
  Pruebas de denegacion sin efectos, subconjuntos, revocacion, IDs y memoria.
- Regresiones resumen, dependencias, IPC y22NXE2 superadas; discos intactos.
- Permisos por operacion, sin usuarios/ACL por archivo ni proteccion de rutas
  antiguas sin PCB. Detalle: ENTREGA-PERMISOS-PROCESOS.md.

## v0.0.18

- API y comando proceso resumen: estados almacenados, pendientes/finalizados,
  mensajes en cola y observadores de resultados. Sin asignar heap ni depurar PCB.
- Omite IDs obsoletos; errores conservan salida. Libre no garantiza un espacio
  disponible, porque el pool tambien admite espacios sin PCB.
- Matriz x86 32/64/128/1024 MiB y regresion x64 superadas. Pruebas de estados
  mixtos, referencias, cola terminal, consultas repetidas y plazos sin despertar.
- Regresion completa de dependencias/NEXTRY superada; recursos y discos estables.
- Detalle: ENTREGA-RESUMEN-PROCESOS.md.

## v0.0.17

- Envio CPL3 con espera de espacio, plazo original y valor retenido en el PCB.
- Observacion de resultados con varios esperadores, copia completa del registro
  y retencion del ID protegida tambien frente a la API antigua de espacios.
- Estados8/9, referencias, contadores y cancelacion de las nuevas esperas.
- Detector acotado de ciclos FIN/ENVIO, incluidos los creados por rellenar una
  cola despues de despertar. Rebloqueo sin turno CPU extra si se pierde el hueco.
- NEXTRY enviar_esperando, esperar_proceso y finalizar codigo. Tres ejemplos
  comentados, editor y comando proceso dependencias con pruebas de arranque.
- 48 pruebas del compilador y matriz QEMU x86 32/64/128/1024 MiB superadas;
  regresion x64 64 MiB y demostracion repetida con recursos estables.
- Prueba externa: FIFO/backpressure, plazos, registros/banderas, limites,
  referencias, fallos/cancelacion, IDs reciclados y ciclos de dos/tres procesos.
  Tres ejemplos reales juntos verifican12mensajes, suma78 y salidas42/42/0.
- Regresiones de IPC, procesos, ejecucion privada, dormir, preempcion, consola,
  tareas y22casos NXE2 superadas. Discos virtuales originales intactos.
- Limites y pasos de uso: ENTREGA-DEPENDENCIAS-PROCESOS.md.

## v0.0.16

- FIFO4 de mensajes por proceso, valor uint32 y remitente real con ID completo.
- Recepcion no bloqueante o con plazo, estado6, copia completa antes de consumir.
- Cancelacion estado7 de listos/dormidos/esperadores; ID retenido hasta liberar.
- INT81/11..13 opcionales y NEXTRY enviar_mensaje/recibir_mensaje/proceso_actual().
- Contadores, comandos consola, dos ejemplos y soporte del editor actualizado.
- 36 pruebas del compilador; QEMU verifica FIFO/full, origen entre dos procesos,
  punteros/plazos invalidos, GPR/CF/DF, vencimiento, cancelacion e IDs antiguos.
- Matriz x86 32/64/128/1024 MiB y regresion x64 64 MiB superadas. Regresiones
  de dormir, procesos, preempcion y 22 casos NXE2 superadas; memoria estable
  y discos virtuales originales intactos. No equivale a ausencia de errores.
- Detalle y limites: ENTREGA-MENSAJES-PROCESOS.md. El historial se conserva.

## v0.0.15

- Estado DORMIDO, plazos modulares y retorno inmediato si todos esperan.
- Servicio opcional INT81/10 conserva registros y calcula plazo al pedir dormir.
- Orden NEXTRY dormir expresion, cero como cesion y limites validados.
- Demo/pruebas de reanudacion, otra app avanzando, maximo, errores y reciclaje.
- Matriz x86, regresion x64 y24pruebas del compilador superadas.

## v0.0.14

- El PIT suspende y permite reanudar procesos CPL3 al agotar10 ticks por turno.
- EAX original y marco completo conservados; motivo quantum distinto de ceder.
- Contador de preempciones, rondas acotadas y demo proceso preempcion.
- Prueba de GPR/ESP/DF/FS/GS, progreso de otra app y memoria estable.
- Ejemplo NEXTRY sin ceder; tests de bucle sin bloqueo, segmentos nulos y legacy.
- Matriz x86, regresion x64, procesos, ejecucion privada, consola/tareas y22NXE2.

## v0.0.13

- Cuatro PCB cooperativos con registros, EIP/ESP y segmentos conservados al ceder.
- Nuevo retorno CPL3 en NEXTRY ASM, con validacion de marco y EFLAGS seguros.
- Rondas con presupuesto, estados, diagnosticos, IDs generacionales y liberacion.
- Comandos proceso y orden NEXTRY ceder mediante INT81/9 opcional.
- Contexto FPU aun no soportado: bloqueado durante los procesos con TS+MP.
- Pruebas de GPR/CF/DF/ESP, segmentos nulos, marco invalido, FPU y NEXTRY.
- Matriz x86, regresion x64,23pruebas compilador, ejecucion privada y22NXE2.

## v0.0.12

- Ejecucion CPL3 sincronica en espacios retenidos, con pila propia conservada.
- Carga NXE2 validada sin ejecutar; comparte validacion con el cargador anterior.
- Comandos usuario cargar/listar/turno/liberar y demo usuario espacios.
- Restaura CR3, TSS y puertas de interrupcion tras salida, fallo o limite PIT.
- Pruebas de cuatro apps, datos separados, escritura RO, bucle, EAX alto y limpieza.
- Matriz x86, regresion x64, prueba externa de turnos, consola/planificador
  y22casos NXE2 superados.

## v0.0.11

- Copias acotadas entre buffers kernel y espacios privados: lectura codigo/pila,
  escritura solo pila, rechazo sin copia parcial y comprobaciones sin overflow.
- Pruebas de aislamiento entre espacios, fronteras y contexto; x86 32MiB superado.

## v0.0.10

- Pool x86 de cuatro espacios privados con IDs de generacion y cinco paginas cada uno.
- Codigo RO y pila RW en las mismas VA con respaldo fisico independiente.
- Alternancia de CR3, retorno al mapa kernel y liberacion de paginas; comando espacios.
- Refresco de guardas al activar y rechazo de modificar guardas desde CR3 privado.
- Matriz x86, regresion x64, consola/planificador y 22 NXE2 superados.
- Gestor de memoria preparatorio; procesos CPL3 simultaneos siguen pendientes.

## v0.0.9

- Busqueda de dispositivos PCI por clase con salida intacta si no hay coincidencia.
- Comandos `pci red` y `pci almacenamiento`; pruebas de limites y contraste QMP.
- Arranque x86 de 32 MiB y dos topologias PCI verificados.

## v0.0.8

- NEXTRY ASM normaliza segmentos al entrar por excepcion y antes de salida INT80.
- Paginacion acepta mapa RAM contiguo fragmentado y rechaza reinicializacion.
- Inventario PCI de solo lectura, con funcion multiple, puentes y limite seguro.
- Seis nuevos casos NXE2 de segmentos nulos y pruebas PCI contra QMP.
- Matriz x86 32/64/128/1024 MiB, regresion x64 64 MiB, 22 NXE2,
  consola, planificador y persistencia superados.

## v0.0.7

- Guardar y recuperar archivos RAM entre reinicios mediante instantaneas NXPD1.
- Dos bancos con generacion/checksums y confirmacion despues de sincronizar datos.
- ATA PIO escritura/FLUSH restringidos al esclavo identificado; arranque protegido.
- Importacion RAM valida toda la imagen antes de publicar, con relleno canonico.
- Generador de disco nuevo y opcion run.ps1 -Persistencia; comandos en consola.
- Pruebas de reinicio, cortes simulados, corrupcion, vacio, binario y limites.
- Guia de uso/formato y listado honesto de capacidades pendientes.
- Matriz x86, regresion x64, consola, nueve NXFS y dieciseis NXE2 superados.

## v0.0.6

- El gestor une regiones de RAM contiguas o solapadas antes de identificar
  paginas completas; conserva prioridad de reservas y valida los metadatos.
- La memoria descrita por BIOS evita duplicar solapamientos y descuenta reservas.
- Nueva API kernel para recortar y ampliar archivos RAM, con relleno de ceros.
- Pruebas de mapas fragmentados/desordenados y limites de archivos en RAM.
- Matriz x86, regresion x64, consola y 16 escenarios NXE2 superados.

## v0.0.5

- Adquirir/publicar varios permisos de semaforo como una operacion indivisible.
- Espera con plazo original, cancelacion sin consumo parcial y suma sin overflow.
- API anterior conserva comportamiento delegando en lotes de una unidad.
- Cinco grupos nuevos de pruebas: contratos, despertares insuficientes, plazo,
  cancelacion y limites uint32; heap/guardas estables.
- Matriz x86 32/64/128/1024 MiB, regresion x64 64 MiB y consola del planificador
  superadas. Sin cambios de ABI NXE ni nuevos objetos dinamicos.

## v0.0.4

- Ocho mutex con propietario, IDs de generacion, plazos y destruccion protegida.
- Deteccion de abandono al terminar/cancelar propietarios; recuperacion explicita
  y estado irrecuperable si se libera sin reparar.
- Detector de ciclos ampliado a propietarios de mutex, envio y finalizacion.
- Comandos mutex y mutex recuperar, con nuevo estado y contador de diagnostico.
- Modulo kernel/mutex.c con pruebas de exclusion, propiedad, cancelacion y ciclos.
- Matriz x86, regresion x64, seis controles de carga, consola, 16 NXE2
  y diez escenarios de excepciones/privilegios superados.

## v0.0.3

- Ocho semaforos contadores kernel: crear, consultar, adquirir con plazo,
  publicar sin desbordar y destruir con proteccion de esperadores.
- IDs con generacion, cancelacion de esperas y nuevo estado/contador de diagnostico.
- Comando semaforos: ocho tareas y 32 operaciones sobre un recurso compartido.
- Arranque NEXTRY ASM por bloques de 32/32/56 KiB: capacidad de imagen 120 KiB,
  reserva total 128 KiB, unidad BIOS preservada entre transferencias.
- Prueba de carga completa con cinco marcadores y corrupciones controladas.
- Matriz x86, regresion x64, consola, 16 NXE2, diez excepciones/privilegios
  y siete pruebas del ensamblador superados.

## v0.0.2

- Numero del kernel unificado en lib/version.h, mostrado al arrancar y con version.
- Consulta global de tareas registradas, pendientes y finalizadas, con desglose
  por estados, reservas de pila y cantidad de mensajes retenidos en buzones.
- Nuevo comando tareas resumen; consulta sin asignar memoria ni alterar tareas.
- Metadatos invalidos se rechazan sin usar estados como indices de escritura.
- Inicio de etiquetas anotadas y notas publicadas para conservar entregas.
- Pruebas x86 32/64/128/1024 MiB, regresion x64, consola y 16 escenarios NXE2.

## v0.0.1 — snapshot 358156c

Primera etiqueta de referencia, asignada a la entrega anterior ya probada.
Incluye todo el trabajo acumulado hasta ese commit:

- Kernel propio x86 BIOS, memoria, paginacion, excepciones y temporizador.
- Aplicaciones NEXTRY protegidas y carga NXE2 desde NXFS de solo lectura.
- Archivos RAM, lectura parcial, copias, agregado y renombrado.
- Ocho tareas cooperativas, buzones, esperas con plazo y resultados compartidos.
- Rechazo de ciclos de dependencia y estadisticas por tarea.

Limites comunes: sistema experimental con puentes C, una CPU y planificador
cooperativo kernel. Sin aplicaciones Windows generales, disco escribible ni
procesos CPL3 simultaneos. Las pruebas virtuales no certifican hardware ASUS.
