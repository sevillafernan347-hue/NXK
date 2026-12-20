# NXK Español 0.1

Lenguaje pequeño para aprender a escribir módulos del núcleo y aplicaciones nativas de NXK. Está implementado: su compilador analiza la fuente, comprueba los tipos y genera C, que Clang/LLD convierte en instrucciones del procesador. La sintaxis no se ejecuta como Python dentro del kernel.

El compilador inicial está escrito en Python y trae su intérprete portátil como herramienta de construcción en Windows. Las aplicaciones compiladas no necesitan ese intérprete.

## Nuestros archivos

| Extensión | Significado |
|---|---|
| `.nxf` | Fuente editable en NXK Español, guardada como UTF-8. |
| `.nxe` | Ejecutable binario nativo de NXK, con cabecera NXE propia. |
| `.exe` | Ejecutable de Windows; lo atiende el puente de compatibilidad, no el cargador NXE. |

El archivo `kernel/inicio.nxf` se integra directamente al núcleo. El archivo `lenguaje/ejemplos/hola.nxf` se compila como aplicación separada `build/x86/hola.nxe`.

## Primer programa

```text
función inicio
    mostrar "Hola desde mi aplicacion"
    variable contador = 0
    repetir 3 veces
        contador = contador + 1
    fin
    número contador
fin
```

`función` también puede escribirse `funcion`, y `número` puede escribirse `numero`. Las dos formas significan lo mismo.

## Reglas básicas

1. Una orden por línea. No se escriben puntos y coma.
2. Los bloques terminan con `fin`; la sangría solo mejora la lectura.
3. Cada archivo tiene exactamente una función `inicio`. Puede declarar otras funciones.
4. Las palabras clave se escriben en minúsculas y distinguen mayúsculas de minúsculas.
5. Los nombres empiezan con una letra o `_`; después admiten letras, números y `_`. Se permiten `ñ` y tildes. No se pueden usar palabras reservadas como nombres.
6. Los comentarios empiezan con `#` y terminan al finalizar la línea.
7. Toda variable y constante se crea con un valor inicial.
8. El tipo se deduce del primer valor y se mantiene. No hay conversiones automáticas entre texto, entero y lógico.
9. Una variable pertenece al bloque donde se declara. No se puede usar después de salir de ese bloque ni redeclarar un nombre que siga visible.
10. Las funciones de esta versión no reciben argumentos ni devuelven valores. `volver` termina la función actual. Las llamadas recursivas se rechazan.

## Valores

| Tipo | Ejemplos | Comportamiento |
|---|---|---|
| Entero | `0`, `42`, `0x3fd` | Sin signo, de 32 bits: de 0 a 4294967295. Igual en NXK x86 y x64. |
| Texto | `"Hola"` | Inmutable, entre comillas dobles. Admite `\n`, `\t`, `\"`, `\\` y escapes Unicode `\uXXXX`. |
| Lógico | `verdadero`, `falso` | Resultado de comparaciones y operaciones lógicas. |

La suma, resta y multiplicación de enteros desbordan módulo 2³²: por ejemplo, `4294967295 + 1` produce cero y `-1` produce 4294967295. No hay números negativos con signo ni decimales en esta versión.

La división entera descarta el resto. Dividir o calcular resto con divisor cero detiene el programa con un mensaje. Un divisor cero literal se rechaza al compilar.

Los textos se guardan en UTF-8. La salida serie conserva esos bytes; el controlador VGA actual todavía no representa correctamente todos los caracteres Unicode. Para los mensajes de las primeras pruebas se emplea texto ASCII.

## Palabras clave y órdenes

| Palabra | Uso |
|---|---|
| `funcion` / `función` | Comenzar una función. |
| `fin` | Cerrar un bloque. |
| `variable` | Declarar un valor modificable: `variable cuenta = 0`. |
| `constante` | Declarar un valor que no se puede reasignar. Su valor inicial puede calcularse al ejecutar. |
| `si`, `sino` | Elegir entre bloques según una condición lógica. |
| `mientras` | Repetir mientras una condición lógica sea verdadera. |
| `repetir`, `veces` | Ejecutar un bloque una cantidad entera de veces. |
| `mostrar` | Escribir un texto y un salto de línea. |
| `numero` / `número` | Escribir un entero y un salto de línea. |
| `llamar` | Invocar una función sin argumentos: `llamar bienvenida`. |
| `volver` | Salir de la función actual. |
| `afirmar` | Exigir una condición lógica; informa la línea y detiene la ejecución si falla. |
| `detener` | Detener la CPU. En este prototipo privilegiado también detiene el kernel. |
| `verdadero`, `falso` | Valores lógicos. |
| `y`, `o`, `no` | Operaciones lógicas. `y` y `o` evalúan con cortocircuito. |
| `y_bits`, `o_bits`, `xor_bits` | Operaciones bit a bit entre enteros. |
| `memoria_usada()` | Bytes usados por el pequeño asignador del kernel, no toda la RAM del equipo. |
| `leer_puerto` | Leer un byte: `leer_puerto estado, 0x3fd`. El destino debe ser una variable entera. |
| `escribir_puerto` | Escribir un byte: `escribir_puerto 0xe9, 65`. |

Los puertos deben estar entre 0 y 65535 y el byte de salida entre 0 y 255; el puente comprueba esos límites. Operar un puerto válido modifica el hardware: estas instrucciones son primitivas privilegiadas para desarrollar controladores.

## Operadores y orden de evaluación

De menor a mayor prioridad:

1. `o`
2. `y`
3. `==`, `!=`
4. `<`, `>`, `<=`, `>=`
5. `o_bits`
6. `xor_bits`
7. `y_bits`
8. `<<`, `>>`
9. `+`, `-`
10. `*`, `/`, `%`
11. `no` y el menos unario

Se pueden usar paréntesis para expresar la intención. Escribe `no (contador == 3)` para negar una comparación. Las comparaciones encadenadas no están admitidas: escribe `a < b y b < c`. La igualdad de textos no está implementada.

Los desplazamientos usan los cinco bits bajos de la cantidad: `1 << 33` equivale a `1 << 1`. Los enteros no se convierten implícitamente en condiciones: escribe `si cuenta != 0`.

`repetir cantidad veces` calcula la cantidad una sola vez al entrar. `mientras` comprueba su condición en cada vuelta. Un bucle infinito puede bloquear el prototipo; todavía no hay un planificador que lo interrumpa.

## Ejemplos de bloques

```text
funcion saludo
    mostrar "Bienvenido a NXK"
fin

funcion inicio
    llamar saludo
    constante limite = 3
    variable cuenta = 0
    mientras cuenta < limite
        numero cuenta
        cuenta = cuenta + 1
    fin
    si cuenta == limite
        mostrar "Terminado"
    sino
        mostrar "Resultado inesperado"
    fin
    afirmar cuenta == 3
fin
```

## Construir y probar

- Ejecuta `CREAR-APP-NXE.cmd` para crear `build/x86/hola.nxe` a partir del ejemplo.
- Ejecuta `COMPILAR-NXK.cmd` para reconstruir el núcleo e incluir esa aplicación de prueba.
- Cierra la ventana anterior y abre `INICIAR-NXK-32.cmd`.
- En NXK escribe `ejecutar hola.nxe` y pulsa Enter.
- `PROBAR-LENGUAJE.cmd` comprueba el compilador. `PROBAR-NXK-32.cmd` comprueba también el módulo del lenguaje, la aplicación NXE y el EXE de prueba dentro del emulador.

La versión inicial solo expone los archivos de ejemplo embebidos durante la construcción. El shell todavía no carga rutas arbitrarias desde un sistema de archivos.

## Alcance de la versión inicial

Esta sintaxis reduce conceptos para nuestras primeras tareas de kernel; que resulte más sencilla que Python depende de la tarea y de quien la use. La implementación actual cubre las reglas de este documento. Estructuras, arrays, parámetros, retorno de valores, módulos importables, gestión de memoria avanzada y compilación directa a código máquina quedan para versiones posteriores.

El código generado conserva una pequeña base C y ensamblador para el arranque y el acceso al procesador. Las aplicaciones NXE actuales se ejecutan con privilegios del kernel, una a la vez, sin aislamiento de procesos. No constituyen todavía una plataforma para ejecutar programas externos desconocidos.

## Control de bucles

`romper` sale del bucle mas cercano. `continuar` salta a su siguiente vuelta.
Solo se admiten dentro de `mientras` o `repetir`, incluso anidados en `si`.
No atraviesan llamadas a funciones. Ejemplo: lenguaje/ejemplos/bucles.nxf.

## Tipos explicitos en espanol

`entero edad = 20`, `logico activo = verdadero` y `texto nombre = "Ana"`
declaran variables con tipo explicito. Tambien se admite `variable entero n = 1`
y `constante entero limite = 3`. El compilador exige que el valor coincida
con el tipo; conserva las declaraciones anteriores por inferencia.
`entero` es sin signo de 32 bits, no equivale al int con signo de C++.
`entero_largo`, `decimal`, `decimal_doble` y `caracter` siguen pendientes.

## Probar tu propia aplicacion en NXK

Desde la carpeta del proyecto: `./build.ps1 -FuenteApp lenguaje/ejemplos/tipos.nxf`.
Despues inicia una nueva ventana con `./run.ps1` y escribe `ejecutar hola.nxe`.
Ese nombre es el alias fijo de la aplicacion embebida: ahora contiene tu fuente.
La imagen ya abierta no cambia. No se cargan rutas arbitrarias en ejecucion.
Para comprobarla automaticamente: `./test.ps1 -FuenteApp lenguaje/ejemplos/tipos.nxf`.
Sin FuenteApp se conserva el ejemplo original. No hace falta editar el kernel.

## Aplicaciones de prueba sin privilegios

`./build.ps1 -FuenteUsuario lenguaje/ejemplos/usuario.nxf` integra una app CPL3.
En una imagen nueva: `usuario nextry`. Diferente de FuenteApp/hola.nxe ring0.
Runtime inicial con mostrar/numero/operaciones/afirmar y limite de una pagina
de codigo. Puertos y memoria_usada no disponibles; detener termina solo la app.
Consultar ENTREGA-NEXTRY-USUARIO.md para limites y comprobaciones.

## Archivos en RAM para aplicaciones protegidas

- `guardar_archivo "nota", "Hola"`: crea o reemplaza texto.
- `mostrar_archivo "nota"`: lee y muestra el contenido.
- `borrar_archivo "nota"`: elimina el archivo.

Argumentos de tipo texto. Disponibles en runtime CPL3 y modulo kernel; no en
ABI NXE 1. Ocho archivos compartidos, nombres hasta 23 caracteres y 256 bytes
por archivo; el wrapper de texto admite hasta 255 bytes. Se pierden al reiniciar.
Errores de archivo terminan la app CPL3 con error. No hay permisos por usuario.
mostrar_archivo ahora recorre NXFS en bloques de 256 hasta 4096 bytes; los
archivos RAM mantienen 256 bytes de capacidad.

Lectura desde volumen: tras `volumen montar`, `mostrar_archivo` busca RAM y,
si el nombre falta, consulta NXFS. Una copia RAM (incluso vacia) tiene prioridad.
Los errores de lectura terminan la app; lectura por partes hasta 4096 bytes de NXFS. Guardar y borrar
solo modifican RAM. Ejemplo protegido: lenguaje/ejemplos/usuario_volumen.nxf.

## Agregar y renombrar archivos RAM

`agregar_archivo "nota", " mas texto"` agrega sin borrar lo anterior y requiere
archivo existente; el total no puede superar 256 bytes.
`renombrar_archivo "nota", "nuevo"` cambia nombre sin reemplazar otro archivo.
Ambas ordenes reciben textos, estan disponibles en CPL3 y modulo kernel, y
no escriben NXFS. Un error termina la aplicacion protegida con codigo 1.

## Copiar archivos desde NEXTRY

`copiar_archivo "origen", "copia"` crea una entrada RAM nueva desde un archivo
visible (RAM primero, NXFS montado si falta). Ambos argumentos son textos.
El limite es 256 bytes, sin truncamiento; admite archivos vacios. No reemplaza
un destino visible existente, ni siquiera uno que viva en disco. Tras copiar
puedes usar `agregar_archivo`, `renombrar_archivo` y `borrar_archivo` sobre la
copia. El original permanece independiente y el volumen sigue sin escrituras.
Un error termina la app CPL3 con codigo 1. Disponible tambien en modulo kernel;
el antiguo runtime NXE1 rechaza esta orden sin cambiar su tabla API.

```text
funcion inicio
    guardar_archivo "nota", "Hola"
    copiar_archivo "nota", "respaldo"
    borrar_archivo "nota"
    mostrar_archivo "respaldo"
fin
```

## Cesion cooperativa

`ceder` ocupa una linea sin argumentos ni parentesis. El compilador genera
`nxk_es_ceder()`. En una aplicacion CPL3 usa INT81 servicio9: exige retorno0 al
reanudar. Requiere la ruta de procesos con contexto CPU conservado; las rutas
anteriores de ejecucion sincronica que no ofrecen reanudacion devuelven error
y el runtime termina con fallo explicito. La ABI NXE1 no ofrece esta operacion.
En codigo kernel, el puente exige una tarea cooperativa actual que pueda ceder.
El ejemplo `lenguaje/ejemplos/proceso.nxf` cede dos veces y despues muestra 42.

Ceder no crea un hilo ni activa preempcion; el programa decide el punto de
cesion y el kernel debe volver a ejecutarlo para que continue.

## Esperar sin sondeo

`dormir expresion` recibe un entero uint32. El valor se mide en ticks PIT
(aproximadamente 100 por segundo), no en milisegundos. El kernel admite
0..0x7fffffff; valores mayores devuelven error y el runtime termina con fallo.
La expresion se calcula una vez al pedir la espera. Cero equivale a `ceder`.

En procesos CPL3 el runtime usa INT81 servicio10 con ticks en EBX y exige
retorno0 al reanudar. Una ruta sin soporte de espera falla explicitamente;
NXE1 no publica este servicio. En una tarea kernel se usa el puente de tareas.
El ejemplo `ejemplos/proceso_dormir.nxf` conserva una variable tras dormir 20,
cede con dormir 0 y despues muestra 42. Dormir no crea hilos ni calcula una fecha
real: utiliza el reloj modular del kernel y requiere volver a planificar el
proceso cuando el plazo haya vencido.

## Mensajes de procesos (v0.0.16)

`proceso_actual()` retorna el ID completo del proceso CPL3 gestionado.
`enviar_mensaje destino, valor` exige dos expresiones enteras y falla si el
destino no acepta el mensaje. No descarta datos cuando la cola esta llena.
`recibir_mensaje valor, origen, resultado, plazo` exige tres variables entero
distintas, modificables y en ambito, mas una expresion entera de plazo.
Resultado0 entrega origen/valor; resultado1 los conserva. Plazo0 consulta;
positivo espera hasta mensaje o vencimiento. Maximo0x7fffffff ticks PIT.
El remitente real lo asigna el kernel; origen0 representa consola/kernel.
Solo ruta `proceso`; no equivale a los buzones de tareas ring0.
Ejemplos: proceso_mensajes.nxf y proceso_receptor.nxf.
Ver ENTREGA-MENSAJES-PROCESOS.md para los contratos y limites completos.

## Dependencias y codigo de salida (v0.0.17)

`enviar_esperando destino, valor, resultado, ticks` espera espacio si la cola
esta llena. Resultado debe ser una variable entero modificable; los otros
argumentos son expresiones enteras. Resultado0 significa enviado; resultado1 significa cola llena o plazo vencido.
`esperar_proceso destino, estado, codigo, resultado, ticks` observa el fin.
Las tres salidas son variables entero modificables y distintas. Retorno0
publica estado/codigo;1 conserva ambas salidas. Plazo0 consulta sin suspender.
Los intervalos positivos tienen el mismo maximo0x7fffffff que dormir.
IDs invalidos, destinos de envio terminales o ciclos hacen fallar el runtime;
no se presentan como plazos vencidos. Varias apps pueden observar un resultado.
`finalizar expresion_entera` termina la app CPL3 con ese codigo uint32 usando
INT80. No retorna a la instruccion siguiente. El retorno normal de inicio
sigue terminando con0. En kernel NEXTRY requiere una tarea actual; NXE1
rechaza finalizar por carecer de retorno no local con codigo.
Ejemplos: proceso_productor.nxf, proceso_consumidor.nxf y proceso_observador.nxf.
Guia completa: ENTREGA-DEPENDENCIAS-PROCESOS.md.

## Permisos de procesos (v0.0.19)

`permisos_actuales()` es una expresion entero sin argumentos: retorna mascara
0..15 del PCB actual. `restringir_permisos expresion_entera` retira bits de esa
mascara. Solo se permite un subconjunto de los permisos actuales; intentar
recuperarlos o usar bits desconocidos produce error del runtime. Mascara0 es
valida. Bits1salida,2leer_archivos,4modificar_archivos,8enviar_mensajes.
Las operaciones prohibidas fallan antes de producir efectos; copiar requiere
lectura y modificacion. Recibir, dormir, esperar resultados y finalizar siguen
disponibles. Solo procesos gestionados: NXE1 y puente kernel fallan explicitamente.
Ejemplo real: ejemplos/proceso_permisos.nxf; contrato en ENTREGA-PERMISOS-PROCESOS.md.

## Paginas privadas de datos (v0.0.20)

`reservar_pagina()` retorna un entero con la direccion de una pagina nueva de
4096 bytes en cero, o cero si no hay memoria o ya se reservaron cuatro paginas.
Cada proceso tiene su propio contenido aunque reciba las mismas direcciones
virtuales. El rango inicial es 0x402000..0x405fff: cuatro paginas de 4096 bytes.
`liberar_pagina(direccion)` retorna0 al liberar la pagina exacta, o0xffffffff
si no estaba reservada o no es una direccion de inicio valida. El tipo entero
es uint32 sin signo: comparar el estado con0xffffffff, no con un tipo negativo.

`leer_entero(direccion)` lee una palabra uint32. La orden
`escribir_entero direccion, valor` escribe una palabra uint32. Ambas exigen
direcciones alineadas a cuatro bytes dentro del rango de datos. El runtime
rechaza otros rangos o desalineaciones; acceder a una pagina sin reservar o
ya liberada provoca un fallo CPL3 contenido. El programa debe conservar sus
direcciones y no usar referencias despues de liberar. No hay seguimiento de
punteros antiguos si se vuelve a reservar la misma direccion.

Estas funciones requieren proceso gestionado (`proceso cargar`). El runtime
NXE1 y el puente kernel fallan explicitamente; la cabecera y ABI NXE no cambian.
La reserva no amplia la pagina de codigo ni la pila. Ejemplo comentado:
`ejemplos/pagina_memoria.nxf`.

## Archivos y mensajes en buffers (v0.0.21)

Estas cinco funciones son expresiones de tipo entero y conservan el estado
devuelto por el kernel para que el programa decida como tratar un error:

- `leer_archivo_en(nombre, direccion, cantidad, desplazamiento)` lee desde un
  archivo visible y devuelve cuantos bytes copio, entre0 y256, o un error.
  Si el archivo está en NXFS, un proceso gestionado cede el turno mientras
  el kernel comprueba el contenido y reanuda la llamada con el resultado.
- `guardar_archivo_desde(nombre, direccion, cantidad)` guarda hasta256bytes
  en un archivo RAM y retorna0 o un error. No requiere terminador de texto.
- `mostrar_memoria(direccion, cantidad)` muestra hasta256bytes y retorna la
  cantidad o un error, sin agregar un salto de linea.
- `recibir_en_memoria(direccion, ticks)` entrega el registro de8bytes
  `{origen, valor}`; retorna0 al entregar,1 si esta vacio o vence, o un error.
- `esperar_en_memoria(destino, direccion, ticks)` entrega `{estado, codigo}`
  de8bytes del otro proceso; retorna0 al entregar,1 al vencer/consultar, o error.

`nombre` exige texto; los demas argumentos exigen entero. Un error-1 se
representa0xffffffff porque entero es uint32; permiso denegado-5 es0xfffffffb.
Servicio no soportado0xfffffffe termina con fallo explicito, no se devuelve
como lectura vacia. El kernel valida rangos completos, permisos y plazos.
Si no hay entrega por consulta/plazo/error, no se publican datos en el destino.

El proceso gestionado puede usar pila o paginas de datos reservadas segun el
servicio; el codigo solo sirve como fuente de lectura, nunca como destino.
Los mensajes/resultados pendientes retienen las paginas del buffer hasta
despacharse o cancelarse. No liberar ni reutilizar direcciones de datos antes
de consumir su resultado. Los ejemplos `buffer_archivos.nxf` y
`memoria_mensajes.nxf` usan paginas privadas; NXE1 falla explicitamente.

## Lista de archivos permitidos (v0.0.22)

`limitar_archivos "propio", "copia"` limita el proceso a esos nombres exactos.
Admite hasta cuatro expresiones de tipo texto, separadas por comas. La orden
`limitar_archivos` sin argumentos impide todo acceso a archivos. Los nombres
deben contener de1 a23bytes; el kernel rechaza duplicados y nombres invalidos.

La primera lista activa el filtro; las siguientes solo pueden conservar o
retirar nombres de la lista actual, nunca agregar otros ni recuperar acceso
general. Cada operacion tambien exige sus permisos globales correspondientes.
Copiar y renombrar requieren que ambos nombres esten permitidos. El filtro
no altera salida, mensajes, memoria ni el permiso global actual.

Un error al limitar termina la aplicacion NEXTRY; no continua fingiendo que
se aplico la restriccion. NXE1 falla explicitamente. La ruta CPL3 usa servicio20
con una tabla de filas de24bytes y cantidad0..4; ABI1 no cambia. Consulta el
ejemplo comentado `ejemplos/proceso_archivos.nxf`.

## Recuperar pila dinámica (v0.0.62)

`entero recuperadas = recortar_pila()` solicita devolver páginas completas
de 4096 bytes bajo la pila activa de un proceso NXE3 con `-PilaDinamica`.
Invocarla tras regresar de una función que ocupe mucha pila y cuando ya no
se necesite el contenido descartado. Devuelve de 0 a 15 páginas o
`0xffffffff` si se rechaza. No cambia la cuota de datos.
Ver `ejemplos/recorte_pila.nxf` y [contrato](../ENTREGA-RECORTE-PILA.md).

## Cuotas de paginas privadas (v0.0.24)

`cuota_memoria()` retorna un entero0..4. `limitar_memoria expresion_entera`
reduce esa cuota; aumentarla o bajarla por debajo de las paginas ya reservadas
termina la app con error, sin cambiar el limite ni liberar datos. El valor
inicial es4 y cada pagina tiene4096bytes; no incluye codigo, pila ni tablas.
Liberar paginas no aumenta el limite. Cuota0 impide toda nueva reserva;
`reservar_pagina()` devuelve0 al agotarla. Las rutas sin soporte fallan
explicitamente. Ejemplo completo: `ejemplos/cuota_memoria.nxf`.

## Rangos de paginas privadas (v0.0.25)

`reservar_paginas(cantidad)` retorna base de1..4 paginas virtuales contiguas,
o0 si no puede completar la peticion. Cada pagina comienza en cero. Respeta
cuota y necesita un rango contiguo libre; tener huecos separados no basta.
`liberar_paginas(base,cantidad)` retorna0 o0xffffffff al rechazar el rango;
0xfffffffb identifica una retencion IPC. Un error de rango/hueco/retencion
no libera parcialmente. Sin identidad de bloque: se pueden liberar juntas
paginas contiguas reservadas por llamadas diferentes. La cantidad0 es invalida.
Ambas son expresiones entero. Rutas antiguas sin soporte fallan explicitamente.
Ejemplo: `ejemplos/paginas_lote.nxf`.

## Destinos de mensajes (v0.0.27)

`limitar_destinos id1, id2` acepta0..4 expresiones entero. La primera lista
activa el filtro; las siguientes solo retiran IDs. Sin argumentos prohibe todo
envio. Se exige ademas el permiso general de enviar. Un ID incluye generacion:
reutilizar el slot no autoriza a su nuevo ocupante. No retiene destinatarios ni
borra mensajes encolados; no restringe recepcion ni espera de resultados.
Un rechazo o servicio ausente termina la app explicitamente. Ejemplo comentado:
`ejemplos/destinos_mensajes.nxf`.

## Proteccion de escritura (v0.0.26)

`proteger_paginas(base,cantidad,escritura)` cambia datos privados reservados:
0 solo lectura,1 lectura/escritura. La base debe estar alineada a4096 y la
cantidad ser1..4. Retorna0 exito,0xffffffff contrato o0xfffffffb si al retirar
escritura encuentra un buffer IPC retenido. Valida todo antes de cambiar nada.
`escritura_pagina(base)` consulta una pagina:0 RO,1 RW o0xffffffff si no existe
o la direccion es invalida. Ambas expresiones retornan entero; la bandera es
un entero0/1. No afectan codigo/pila ni retiran la capacidad de leer datos.

Se conserva el contenido y la proteccion tras ceder/dormir/preempcion. Una
reserva nueva comienza RW y en cero. Los servicios que escriben en memoria
rechazan un destino RO antes de copiar o consumir mensajes. Leer y guardar
archivos desde datos RO sigue permitido. Escribir directamente en RO produce
un fallo de pagina que termina la aplicacion. RO no impide ejecutar: NX sigue
pendiente. Rutas sin soporte fallan explicitamente. Ejemplo comentado:
`ejemplos/proteccion_memoria.nxf`.

## Canales IPC privados (v0.0.51)

Disponibles en procesos NXE2 gestionados. Son expresiones de tipo entero:

- `crear_canal()` devuelve un ID, o cero al agotar el cupo de un canal por proceso.
- `autorizar_canal(canal, emisor, permiso)` concede envío al ID completo de
  un proceso con `1` y lo revoca con `0`. Solo el propietario puede autorizar.
- `enviar_canal(canal, valor)` encola un entero si el emisor está autorizado.
- `recibir_canal(canal, direccion)` copia ID de origen y valor, dos enteros
  consecutivos, en un rango propio escribible. Solo el propietario recibe.
- `cerrar_canal(canal)` invalida el canal y descarta su cola. Solo el propietario
  puede cerrar.

Las operaciones salvo crear devuelven `0` al completar, `1` si la operación
no puede progresar, `0xffffffff` por ID o argumentos inválidos y
`0xfffffffb` por permisos. Las colas son FIFO de cuatro mensajes.
Revocar no borra los mensajes ya aceptados. Para pasar el ID a otro proceso
se puede usar `enviar_mensaje`. Consulta [el contrato](../ENTREGA-IPC-USUARIO.md)
y [el ejemplo de recepción](ejemplos/canal_receptor.nxf).
