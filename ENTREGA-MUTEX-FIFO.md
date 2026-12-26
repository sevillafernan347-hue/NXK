# NXK 0.0.67 · Orden de espera de los mutex

Base 0049257dfe550fd267dd7ea9ae266afa47c2983a de main.
Rama kernel/planificador-v067. Alcance del puente C del planificador x86
en kernel/planificador.c, kernel/mutex.c, lib/mutex.h y kernel/main.c.
Mantener la ABI y los códigos de resultado. Reservar el siguiente turno
por orden de llegada, con cancelación, vencimiento, abandono y reparación.
Validar en las autopruebas y en lenguaje/pruebas_planificador.py y
lenguaje/pruebas_estabilidad.py. Actualizar lib/version.h y las guías.

## Qué cambia

En la versión anterior, liberar un mutex despertaba a todos los que
esperaban. La tarea que acababa de liberarlo podía tomarlo otra vez antes
de ceder. Ahora, si alguien espera, solo la primera tarea recibe el turno.
La tarea anterior tiene que ponerse al final si quiere volver a entrar.
Un intento con plazo cero devuelve 1 cuando existe una reserva.

La reserva se distingue de la propiedad. Hasta que el primer participante
retoma la ejecución, el propietario puede valer cero y el contador de esperas
seguir siendo positivo. En ese intervalo se rechaza la destrucción. Cancelar
al primer participante entrega la reserva al siguiente. Cancelar a otro
conserva el orden del resto. La salida de una tarea propietaria sigue
marcando el mutex como abandonado. Si se libera sin reparar, todos los
participantes pendientes reciben el error -5 al reanudarse.

Al vencer el plazo el planificador marca la tarea como lista. Al reanudar,
si es la primera y el mutex ya está libre, prima la adquisición como en la
versión anterior. En otro caso la tarea sale de la cola y devuelve 1.
Un error terminal tiene precedencia. El detector de ciclos sigue consultando
al dueño real. El participante con reserva está listo para ejecutarse.

## Coste y alcance

Se guardan ocho identificadores de tarea con generación y un contador
por mutex. Son 36 bytes adicionales por objeto y 288 bytes para toda la
tabla x86. La retirada desplaza como máximo siete identificadores.
No hay asignaciones dinámicas en la cola. Se mantienen las firmas y los
resultados anteriores, el cambio de contexto NEXTRY ASM y la ABI de usuario.
La organización sigue en el puente C de una CPU, fuera de interrupciones.
Una tarea que nunca ceda el control aún puede detener el progreso. Este
cambio no habilita el planificador en múltiples CPU ni afecta a semáforos.

## Reproducir en la consola x86

- `mutex` ejecuta cuatro vueltas de ocho tareas. Comprueba el orden de las
  32 entradas y cuenta una toma inicial libre y 31 esperas sin vencimientos.
- `mutex cola` prepara tres esperas detrás de un dueño que se cancela.
  En una prueba cancela la primera reserva, repara y confirma que no se
  puede saltar el turno. En otra deja el recurso irrecuperable y exige
  que los otros dos participantes reciban -5. Si ya hay tareas registradas,
  la demostración se rechaza antes de crear o ejecutar ninguna.
- `mutex recuperar` mantiene la demostración previa de reparación.

## Pruebas y mediciones de esta entrega

- Las ocho combinaciones BIOS x86 de 32, 64, 128 y 1024 MiB, con paginación
  clásica y PAE/NX, emitieron `MUTEX FIFO OK` y `BOOT PASS`. El script
  `test.ps1` exige el nuevo marcador. La imagen de autoprueba ocupa
  121480 bytes de los 122880 disponibles. La imagen normal usa 111448 bytes
  de núcleo. Conviene vigilar el margen de la imagen de autoprueba.
- La misma imagen de autoprueba BIOS arrancó con los modelos QEMU
  `pentium3` y `coreduo` a 1024 MiB. El primero eligió paginación clásica
  y el segundo PAE/NX. Ambos completaron las pruebas de mutex.
- `python lenguaje/pruebas_planificador.py` pasó con 32 MiB. Incluye el
  rechazo de la demostración con ocho tareas activas y doce ejecuciones
  completas de `mutex cola`. El resumen final no contiene tareas registradas.
- El tamaño del símbolo `mutexes` en planificador.o pasó de 192 bytes en
  0.0.66 a 480 en 0.0.67. Esta comparación mide almacenamiento estático.
  No se midió la latencia de adquisición.
- `test.ps1 -Architecture x64 -Uefi` completó las pruebas de regresión de
  BIOS, UEFI x64, GOP y consola serie. La implementación FIFO se limita a x86.
- `test.ps1 -Architecture x86 -MemoryMatrix -Uefi -RondasEstabilidad 6`
  superó BIOS y UEFI IA32 en ambos modos de paginación, seis rondas por
  configuración después del calentamiento. La carga incluye el orden de
  mutex, la cancelación y la recuperación. La regresión también ejecutó
  el laboratorio SMP con hasta ocho CPU, separado de este planificador.
- Prueba adicional en la imagen normal, BIOS x86, Pentium III emulado
  y 1024 MiB. Tras una vuelta de calentamiento se repitieron 100 veces
  `mutex`, `mutex cola`, `mutex recuperar` y `salud`. Se conservaron
  260064 páginas libres, 102464 bytes usados de heap y ocho guardas,
  sin tareas registradas al final.

Implementación original sobre el código del proyecto, sin dependencias
nuevas. No se probaron equipos físicos ni contención entre CPU reales.
Pendiente evaluar la sincronización del planificador antes de admitir
más de una CPU en el núcleo normal.
