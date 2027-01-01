# NXK 0.0.78 · RAM sobre 8 GiB y vigilancia de la CPU principal

## Contrato antes del desarrollo

Base `4fcf968` en `kernel/vigilancia-v078`. Implementación propia de Codex.

- `lib/limite_ram.h`, `paginas.h` y `smp64.h`, paginación y procesos
  x64. Ampliar la ventana física a 16 GiB. Mantener PCI, GOP y las
  reservas de firmware. Desplazar la ventana virtual del xAPIC y las
  copias de despacho para no solaparlas con los nuevos directorios.
- `kernel/smp64.c`, `reloj64.c`, `procesos64.c` y `main.c`.
  Detectar el estancamiento del reloj de la CPU principal con temporizadores
  locales de CPU secundarias. Solicitar un único rescate por IPI dirigido y
  comprobar su procedencia y vigencia. Reanudar el reloj únicamente
  en la CPU principal. Nunca migrar ni repetir un contexto bloqueado.
- Pruebas del asignador y de bloqueos, scripts de QEMU, versión y
  documentación. Conservar ABI NX64 y ruta x86. Puentes C propios,
  sin incorporar dependencias ni código de otros núcleos.

## Direcciones físicas y reservas

El límite de x64 es `0x400000000`, exclusivo. Se conservan los primeros
8 MiB y el hueco de dispositivos de 3 a 4 GiB. Descontando las reservas,
el máximo asignable es inferior a 15 GiB. Solo se prestan páginas que
el firmware declara útiles. El cargador UEFI toma el tamaño de los mapas
de `lib/limite_ram.h`, igual que el núcleo. La reserva de los dos mapas
suma 1 MiB. Las direcciones y los directorios figuran en el
[mapa de memoria](MAPA-MEMORIA.md).

Al crear un proceso se solicitan sus siete marcos a partir de 8 GiB.
Si faltan, el asignador prueba desde 4 GiB, desde 1 GiB y finalmente
en toda la RAM gestionada. Las solicitudes son indivisibles. La consola
`proceso listar` identifica con `banco 8` una raíz de paginación entre
8 y 9 GiB. El código, los datos y la pila permanecen aislados en CPL3.

Los recuentos de x64 agrupan ocho bits cuando el byte corresponde a un
tramo uniforme. En el diagnóstico, si hay una página prestada o el tramo
es mixto, se examina cada bit para comprobar contradicciones y los límites
de cada bloque. Se mantiene el recorrido original en x86.

## Vigilancia y recuperación del reloj principal

Después de `cpu iniciar`, cada procesador secundario (AP) con temporizador
local operativo observa el último pulso del PIT recibido por la CPU de
arranque (BSP). El contador se reinicia al detectar progreso.

1. Tras 100 pulsos locales sin avance del PIT, un AP publica el instante
   observado mediante una operación atómica y solicita una interrupción
   dirigida al BSP. Los AP no escriben los puertos del PIT ni toman el
   contexto del BSP. El envío no espera dentro de una interrupción.
2. El BSP comprueba el vector 45, el marco, el registro de servicio del
   xAPIC y la vigencia del aviso. La ruta de IRQ13 del PIC sigue separada.
   Una llamada por software o una solicitud de otro instante no rearma
   el PIT. Se conserva el acuse para impedir rearmes simultáneos.
3. Con el PIT inicializado y el resto de las IRQ enmascaradas, el BSP
   restablece el canal 0 y permite IRQ0. Si ejecutaba código de usuario,
   puede guardar el contexto y volver al planificador. La interrupción de
   rescate no añade tiempo ficticio al reloj ni vuelve a lanzar el proceso.
4. A los 200 pulsos locales sin respuesta se registra la demora. Si hubo
   acuse pero sigue sin avanzar el PIT, se permite un nuevo intento.
   `cpu` muestra `BSP rearmes PIT` y `avisos sin respuesta`. Los pulsos
   locales no equivalen a un plazo calibrado en segundos.

### Límites

Se requiere que al menos un AP ejecute el observador. Cuando la CPU
principal tiene las interrupciones inhibidas, la solicitud puede quedar
pendiente. El equipo de prueba vuelve a habilitarlas explícitamente para
comprobar la entrega tardía. No se fuerza una NMI ni se cede la propiedad
del núcleo. Un bloqueo permanente del BSP, la pérdida simultánea de todos
los relojes o un bucle del núcleo con el PIT aún operativo quedan fuera de
esta recuperación. Un rearme contabiliza el intento, no garantiza por sí
solo que el hardware vuelva a emitir pulsos.

## Reproducción

Desde la raíz de NXK en PowerShell, con las herramientas del proyecto y
memoria virtual suficiente en el anfitrión para las máquinas de 9 GiB.

```powershell
.\test.ps1 -Architecture x64 -MemoryMatrix -Uefi
.\test.ps1 -Architecture x86 -MemoryMatrix -Uefi -RondasEstabilidad 2
.\tools\python\python.exe -X utf8 lenguaje/pruebas_dependencias.py
.\run.ps1 -Architecture x64 -Procesadores 4 -MemoryMiB 9216
```

En la imagen normal se puede comprobar el banco asignado y el estado
del reloj con estas órdenes.

```text
cpu iniciar
mem
proceso crear 3
proceso crear 3
proceso ejecutar
proceso listar
proceso limpiar
cpu
salud
```

La inyección se compila solo en la imagen de pruebas. Con cuatro CPU se
prueban una llamada por software al vector 45, una IPI real atrasada,
la pérdida de IRQ0 durante un proceso que no cede, el desalojo único,
la finalización del proceso con el resultado esperado y el aviso tardío
con interrupciones inhibidas. Se comprueban también la reasignación y
la cuarentena de los AP de la versión anterior.

Referencia técnica del hardware x86, [manuales de Intel, volumen 3A](https://www.intel.com/content/www/us/en/developer/articles/technical/intel-sdm.html).
Se mantuvieron los controladores propios del proyecto y la ABI de las
aplicaciones. No se incorporaron recursos ni bibliotecas de terceros.

## Comprobaciones de memoria

QEMU con máquina `pc`, procesador `qemu64`, TCG, BIOS y disco de prueba
en modo instantánea. Se exigieron salida 33, `PAGINAS OK` y `BOOT PASS`.

| RAM de la VM | Páginas libres de 4 KiB al arrancar |
| --- | ---: |
| 8192 MiB | 2 095 072 |
| 9216 MiB | 2 357 216 |
| 12288 MiB | 3 143 648 |
| 15360 MiB | 3 930 080 |
| 16384 MiB | 3 930 080 |

El recuento estable en las dos últimas configuraciones comprueba el recorte
a la ventana de direcciones. Para la configuración de 16384 MiB se invocó
QEMU directamente. Los scripts admiten hasta 15360 MiB de RAM virtual en
x64. Se verificaron escritura, lectura, borrado y doble liberación en los
bancos disponibles, no una inspección de todos los bytes de la máquina.

La prueba nativa de Windows x64 reservó páginas por encima de 8 GiB
en su propio espacio. Verificó reservas de un byte, mapas fragmentados,
exclusión de PCI, rechazo de direcciones truncadas y el uso concurrente
del asignador con seis hilos, 7200 ciclos y 64 marcos libres al terminar.

## Resultados de arranque y recuperación

- BIOS x64 con una o cuatro CPU, según el caso, pasó la matriz de
  32, 64, 128, 1024, 1152, 2560, 3072, 5120 y 9216 MiB. UEFI x64 pasó
  las autopruebas con cuatro CPU y 64, 5120 y 9216 MiB.
- Se exigieron las marcas `BSP VIGILANCIA OK`, `AP IPI REASIGNACION OK`
  y `AP CUARENTENA CR3 OK` en las pruebas de cuatro CPU. Se repitió la
  inyección en BIOS con 32, 128, 1024 y 4096 MiB. Cada máquina completó
  BOOT PASS y devolvió el código 33.
- En las imágenes normales de BIOS y UEFI con ocho CPU y 10240 MiB,
  las aplicaciones de IPC se ejecutaron con raíces en el banco 8.
  Al finalizar no se habían registrado rearmes del PIT ni avisos sin
  respuesta. También se verificaron GOP, consola sin COM1, arranque sin
  GOP y rechazo de un núcleo alterado.
- El recorrido completo de x64 también pasó las pruebas de IPC con
  cuatro CPU y 9216 MiB en ambos firmwares, la consola sin PIT, las
  sondas sin NX y el fallo controlado de pila con registro en IST.
- La regresión x86 pasó BIOS clásica y PAE con 32, 64, 128 y 1024 MiB,
  UEFI IA32, pruebas de almacenamiento, laboratorio SMP y dos rondas de
  estabilidad por combinación de firmware y paginación. Las pruebas
  de dependencias cubrieron IPC anterior, plazos, cancelación, ciclos,
  NEXTRY y discos sin modificaciones.

Las imágenes x64 contienen 65 552 bytes de núcleo normal y 73 744 de
prueba. Los arranques y bloqueos se ensayaron en QEMU. No se realizaron
pruebas físicas ni se comprobó una avería eléctrica de la CPU.
