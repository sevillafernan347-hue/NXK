# NXK 0.0.79 · Memoria sobre 16 GiB y relevo de la consola

## Contrato registrado antes del desarrollo

Base `88a1979`. Rama `kernel/relevo-v079`. Implementación propia de Codex.

- `lib/limite_ram.h`, `lib/paginas.h`, `lib/smp64.h`, gestor de procesos
  y pruebas de páginas. Ventana x64 de 32 GiB con PCI excluido. Reubicar
  las copias de despacho y la página virtual xAPIC. Verificar los mapas
  y las reservas sin ampliar el límite de memoria baja de 8 MiB.
- `kernel/smp64.c`, `main.c`, `reloj64.c`, `excepciones64.c` y
  `procesos64.c`. Un único AP puede asumir el monitor si el BSP permanece
  sin respuesta en un punto explícito de reposo. La cesión es atómica
  e irreversible hasta reiniciar. Fuera del reposo no se transfieren
  recursos ni operaciones. Conservar los contextos CPL3 y el IPC,
  con reloj local y ejecución en una sola CPU en modo de recuperación.
- `build.ps1`, `run.ps1`, `test.ps1` y pruebas QEMU. Aislar la inyección
  en una imagen de laboratorio. Mantener ABI de usuario y ruta x86.
  Puentes C sin código ni dependencias de otros proyectos.

## Memoria y compatibilidad

La ventana de direcciones físicas x64 termina en 0x800000000, sin incluir
ese byte. No equivale a 32 GiB disponibles. Se excluyen los primeros
8 MiB, el intervalo PCI de 3 a 4 GiB, los huecos y las reservas del
firmware. El límite de RAM asignable queda por debajo de 31 GiB. El
[mapa de memoria](MAPA-MEMORIA.md) detalla las direcciones. Los dos mapas
de bits ocupan ahora toda la reserva de 6 a 8 MiB. Ampliarlos de nuevo
requiere reubicarlos. La ruta x86 conserva sus propios límites.

La raíz y las seis páginas restantes de cada proceso se buscan primero
a partir de 16 GiB. Si faltan marcos se prueba desde 8, 4 y 1 GiB y luego
en el resto de RAM asignable. Solo la falta de marcos autoriza el siguiente
intento. El gestor confirma toda la lista antes de actualizar sus mapas.
El número de banco en `proceso listar` identifica la raíz, sin prometer
que todas las páginas de la lista pertenezcan al mismo banco.

## Qué ocurre si no responde la CPU de arranque

1. `cpu iniciar` habilita los secundarios disponibles. Mientras el BSP
   espera una orden con la línea vacía, sin operación en curso, publica
   una generación de reposo con interrupciones enmascaradas. Al despertar
   recupera la propiedad antes de atender la IRQ o de volver al sondeo.
2. Si el PIT no cambia, cada AP cuenta pulsos locales. A los 100 se
   arbitra la IPI de rescate ya existente. A los 200 se registra una
   demora sin acuse y se observa la generación de reposo. A los 300
   solo un AP disponible puede adquirir esa misma generación mediante
   intercambio atómico. Ni la demora por sí sola ni una espera anterior
   dan permiso para continuar. Un cambio del PIT reinicia la observación.
3. El ganador sale de la IRQ y usa su propia pila y sus tablas de
   excepciones. Los otros AP disponibles se detienen. Si el BSP vuelve,
   queda detenido antes de modificar el reloj o reanudar la consola.
   Un AP ya aislado conserva las reglas de cuarentena de 0.0.77.
4. `cpu` identifica al titular y `tiempo` informa pulsos locales xAPIC.
   El contador continúa sin convertir la pausa en tiempo transcurrido.
   No se presupone una frecuencia de 100 Hz para el temporizador local.
   `salud` valida las tablas del AP, reloj, procesos, páginas y guardas.
5. `help` enumera las órdenes disponibles. Se puede ejecutar, crear,
   enlazar y liberar procesos en RAM. El titular ejecuta un proceso a la
   vez con su propio índice de CPU. El acceso al disco, la carga de
   aplicaciones nuevas y el reinicio de AP permanecen deshabilitados.

**Límites.** La transferencia solo es válida en el punto explícito de
reposo. Se necesita un AP sano con temporizador local. Si el BSP se detiene
durante una operación o con una línea incompleta, NXK no puede asumir que
sea seguro retomar el trabajo. No hay migración de instrucciones en curso,
reparación de la CPU, segundo relevo ni retorno a SMP sin reiniciar.
Un fallo que inmovilice también el bus, la memoria o todos los AP queda
fuera de este mecanismo.

## Reproducción

```powershell
.\test.ps1 -Architecture x64 -MemoryMatrix -Uefi -MemoriaAlta
.\test.ps1 -Architecture x86 -MemoryMatrix -Uefi -RondasEstabilidad 2
.\tools\python\python.exe -X utf8 lenguaje/pruebas_dependencias.py
```

`-MemoriaAlta` añade una VM de 17 408 MiB y requiere memoria virtual
suficiente en el anfitrión. El resto de la matriz puede ejecutarse sin
ese modificador. La inyección de bloqueos se compila exclusivamente con
`-PruebaRelevo` en `build/x64-relevo` y usa discos temporales con instantáneas.

## Resultados observados

- Arranque BIOS x64 en QEMU con 32, 64, 128, 1024, 1152, 2560, 3072,
  5120, 9216 y 17408 MiB. Autopruebas UEFI x64 con 64, 5120, 9216 y
  17408 MiB. En 17408 MiB por BIOS se contaron 4 454 368 marcos libres
  de 4 KiB al arrancar. La prueba normal comprobó ocho raíces en el
  banco 16 y la recuperación de las 56 páginas al limpiar el grupo.
- En el anfitrión x64, seis hilos completaron 7200 ciclos de reserva y
  liberación sobre 16 GiB. Un mapa sintético comprobó el recorte a la última
  página de 32 GiB y el rechazo de metadatos incompletos. Una reserva
  virtual en el anfitrión permitió además escribir sus 4096 bytes, comprobar
  el borrado al liberar y volver a reservar esa página. No se probó una
  VM con 32 GiB de RAM ni hardware físico.
- BIOS x86 con 32, 64, 128 y 1024 MiB tanto en paginación clásica como
  PAE. Arranque UEFI IA32, laboratorio SMP y TLB, dos rondas de estabilidad
  por combinación BIOS/UEFI y clásica/PAE, y dependencias CPL3 superadas.
- En BIOS y UEFI x64 con 17 408 MiB y cuatro CPU pasaron las pruebas IPC
  NX64, incluidas colas llenas, plazos, revocación de enlaces y PID obsoletos.
  En BIOS y UEFI con 18 432 MiB y ocho CPU se verificó también la ejecución
  de aplicaciones externas y el reparto de procesos en la imagen normal
  con `probar(8,mib=18432)` y `probar(8,True,mib=18432)`.
- Se verificaron la salida GOP, el teclado PS/2 sin serie, la consola
  serie sin GOP y el rechazo del núcleo dañado por el cargador UEFI.

La imagen de excepción 314 registró el fallo de pila en IST sin
reanudar en BIOS y UEFI, incluida la pila alternativa de UEFI con cuatro
CPU. La imagen normal también pasó las pruebas sin NX y sin PIT en BIOS.

### Bloqueos inyectados en QEMU

| Firmware | MiB | CPU de la VM | Caso | AP que tomó la consola en esta ejecución |
| --- | ---: | ---: | --- | ---: |
| BIOS | 17408 | 4 | Ocupado y después detenido en reposo | 2 |
| BIOS | 64 | 2 | Regreso tardío | 1 |
| UEFI | 17408 | 4 | Regreso tardío | 3 |
| UEFI | 512 | 4 | Ocupado y después detenido en reposo | 3 |
| BIOS | 128 | 8 | Ocupado y después detenido en reposo | 3 |
| UEFI | 256 | 8 | Regreso tardío | 7 |

La elección depende del orden de llegada. Los cuatro primeros casos se
incluyen en la matriz x64 con `-Uefi -MemoriaAlta`. Los dos últimos se
ejecutaron con `probar(8,relevo="relevo",mib=128)` y
`probar(8,True,relevo="tardia",mib=256)` de `pruebas_apps_x64.py`.

La prueba dejó un mensaje con valor 42 en la cola antes del bloqueo.
El AP conservó el remitente, completó las aplicaciones, atendió una
recepción que venció por plazo, ejecutó un proceso nuevo con desalojo
y recuperó las páginas hasta volver al diagnóstico inicial. El monitor
rechazó reactivar CPU, montar el volumen y cargar desde disco.

En el caso ocupado, el BSP mantuvo las interrupciones desactivadas hasta
que un AP rechazó el relevo, retomó el control y conservó la cola. En el
caso permanente, el BSP quedó en `cli; hlt`. En el caso tardío se permitió
que volviera a recibir interrupciones después de la elección y se verificó
su detención. Ninguna prueba simula la destrucción física de un procesador.

El núcleo normal x64 ocupa 69 648 bytes y el de inyección 73 744. Se
comprobó que las órdenes de inyección solo aparecen en el binario de
laboratorio, fuera de la imagen normal y la de excepción 314.
