# NXK 0.0.76 · IPC, RAM y recuperación x64

Base f057483. Integración propia de Codex en kernel/ipc-ram-v076.

## Contrato registrado antes de implementar

- lib/paginas.h, kernel/paginas.c, paginacion.c, acpi.c, boot/uefi.c.
  Identidad supervisora hasta 3 GiB en x64. Los mapas físicos ocupan
  0x600000..0x630000. Dos directorios adicionales en la reserva del núcleo.
  Sin cambios de ABI o límites para x86.
- procesos64, main.c y lenguaje/nxe64.py. INT 49 servicios 5 a 8.
  Envío mediante enlace unidireccional del monitor a un PID con generación.
  Buzón de ocho mensajes de 64 bits, recepción con plazo y consulta de
  remitente y estado. Solo el BSP cambia las colas tras confirmar cada ronda.
- smp64, procesos64 y consola. Cancelar encargos aún sin reclamar, pedir
  interrupción de rescate a un AP sin pulsos, retirar del reparto al AP
  afectado. No reciclar una raíz mientras el AP no confirme la salida.
- Versión, documentación, test.ps1 y pruebas QEMU de RAM, IPC y pérdida
  de pulso. No se incorporan dependencias ni código de otros núcleos.

## Prueba manual de los dos programas

Desde la raíz en PowerShell, con las herramientas locales. Los generadores
crean archivos nuevos. Si ya existen, usa otros nombres de salida.

```powershell
.\build.ps1 -Architecture x64
$python = '.\tools\python\python.exe'
& $python lenguaje/nxe64.py lenguaje/ejemplos/emisor64.nxa64 -o build/emisor.nxe
& $python lenguaje/nxe64.py lenguaje/ejemplos/receptor64.nxa64 -o build/receptor.nxe
& $python lenguaje/crear_volumen.py build/ipc.img --archivo a.nxe=build/emisor.nxe --archivo b.nxe=build/receptor.nxe
.\run.ps1 -Architecture x64 -Procesadores 4 -MemoryMiB 1536 -Volumen build/ipc.img
```

En NXK, sustituye 257 y 258 por los PID que devuelva la carga de
`a.nxe` y `b.nxe` respectivamente. Cada reutilización cambia el PID.

```text
cpu iniciar
volumen montar
proceso cargar a.nxe
proceso cargar b.nxe
proceso enlazar 257 258
proceso ejecutar
proceso listar
proceso limpiar
salud
```

El emisor suma 40 y 2 y devuelve cero al entregar. El receptor devuelve
`0x000000000000002A` y muestra el PID de origen. `banco 1` significa que
la raíz de paginación del proceso está entre 1 y 2 GiB.

## ABI NX64 y permisos

Se mantiene NX64 v1 y se amplía el repertorio verificado con `MOV RSI,RAX`.
Los servicios 0 a 4 conservan su contrato. Los nuevos usan `INT 49`
(decimal), con el servicio en RAX. El destino se toma del enlace autorizado
por el monitor. No se aceptan direcciones de usuario ni un PID elegido por
el emisor en la llamada.

| Servicio | Fuente NX64 | Entrada y resultado |
| --- | --- | --- |
| 5 | `enviar` o `enviar N` | RSI contiene el valor de 64 bits calculado o inmediato. RAX devuelve cero al encolar. |
| 6 | `recibir` o `recibir N` | RDI indica de 0 a 100 pulsos PIT. Cero consulta sin esperar. RAX devuelve el mensaje. |
| 7 | `remitente` | RAX devuelve el PID de origen registrado al recibir, inicialmente cero. |
| 8 | `estadoipc` | RAX devuelve el último estado de envío o recepción. |

En 5 y 6, RDX indica éxito (0), vacío (1), lleno (2), sin permiso (3),
plazo vencido (4), destino terminado o caducado (5) o plazo inválido (6).
En error RAX vale `UINT64_MAX`. El mismo valor es un mensaje válido con
estado cero. Los servicios 7 y 8 no consumen mensajes.

Cada proceso externo tiene un buzón FIFO de ocho mensajes y como máximo
un enlace saliente. `proceso enlazar ORIGEN 0` revoca el envío futuro.
Solo se puede autorizar otro proceso externo vivo. Un cambio rechazado
deja intacto el enlace anterior. Los mensajes aceptados sobreviven a la
revocación y la salida del emisor. Liberar al receptor borra su cola.
El planificador resuelve envíos en orden de selección tras la ronda,
luego las recepciones. Para una espera anterior, al vencer el plazo gana
el vencimiento y el mensaje permanece en cola. El presupuesto cuenta
despachos. Si se agota, la consola puede reanudar el grupo y se comprueba
el plazo original. Sin trabajo listo, el BSP espera interrupciones con `hlt`.

## RAM y recuperación

Los dos mapas de páginas suman 192 KiB en x64. El arranque reserva
[los dos directorios adicionales](MAPA-MEMORIA.md) dentro del bloque
del núcleo. Se preservan los atributos de caché de GOP y el acceso
supervisor. El gestor admite páginas útiles completas por debajo de
`0xc0000000`. Cuando el total útil supera 1 GiB se intenta reservar los
siete marcos de cada proceso desde `0x40000000`. Si no caben, se utiliza
el asignador general. El límite físico no implica 3 GiB libres.

El AP debe adquirir el encargo de forma atómica antes de tocar el proceso.
Si tras 100 pulsos PIT de espera el encargo sigue pendiente, el BSP puede
cancelarlo y ejecutarlo una sola vez. Si ya lo adquirió el AP, el BSP
solicita desalojo mediante una IPI dirigida del xAPIC, vector 46 en el AP.
Se verifica la solicitud y el bit de servicio local. El AP restaura CR3
antes de publicar la finalización. El BSP retira del reparto al secundario
afectado sin renumerar los demás. `cpu` informa máscara de retiros,
rescates confirmados y reasignaciones.

Si pasados 200 pulsos sigue tomado el encargo, el núcleo conserva la
parada de emergencia para impedir reutilizar memoria todavía activa.
Se requiere que funcionen el BSP y su PIT. La recuperación no cubre la
pérdida de ambos, un error de máquina ni el reinicio en caliente de un AP.
La inyección de fallos solo se compila en la imagen de pruebas.

Implementación propia sobre el asignador, el planificador y los puentes C
de NXK, más el ensamblador NX64 en Python. No se añadieron dependencias
externas. No se amplió el repertorio del ensamblador de arranque NEXTRY ASM.

## Resultados en QEMU

- `.\test.ps1 -Architecture x64 -MemoryMatrix -Uefi` superada. Imagen
  normal de 61 456 bytes de núcleo y de prueba de 69 648 bytes. BIOS con
  32, 64, 128, 1024, 1152, 2560 y 3072 MiB. En los bancos presentes se
  comprueban tres páginas por banco alto, escritura, lectura, liberación,
  borrado, solapamiento y doble liberación. También pasaron las pruebas
  sin NX y sin PIT, consola UEFI, GOP con y sin COM1, serie sin GOP, rechazo
  de imagen corrupta, excepciones, pilas de emergencia y aplicaciones NX64.
- En BIOS con 1152 MiB y UEFI con 64 MiB, cuatro CPU, la imagen de prueba
  enmascaró el temporizador del AP 1 y dejó sin recoger el encargo del AP 2.
  Se exigieron un rescate IPI, una reasignación, un desalojo por proceso
  en la primera ronda y la continuidad del BSP y del AP 3. Los cuatro
  resultados y la recuperación de páginas se verificaron antes de BOOT PASS.
- `lenguaje/pruebas_apps_x64.py` verificó IPC BIOS con 1 CPU y 1152 MiB,
  UEFI con 4 CPU y 1536 MiB. Ejecuciones adicionales de `probar` con
  `ipc=True` superadas en BIOS con 8 CPU y 3072 MiB y en UEFI con 4 CPU
  y 2560 MiB. Casos de dos emisores, valor máximo, remitente, FIFO llena,
  espera, plazo vencido e inválido, revocación con y sin mensajes, destino
  cancelado y PID reutilizado. Tras limpiar se comparó `salud` con la
  lectura inicial y se verificó que la imagen NXFS permaneciera intacta.
- `.\test.ps1 -Architecture x86 -MemoryMatrix -Uefi -RondasEstabilidad 2`
  superada. Incluyó BIOS clásica y PAE, UEFI IA32, laboratorio SMP, pruebas
  de páginas, ATA y NXFS y dos rondas de estabilidad por configuración.
- `lenguaje/pruebas_dependencias.py` superada en x86, incluidos los casos
  de IPC anterior, ciclos, cancelación, plazos, NEXTRY y discos intactos.

Quedan pendientes las pruebas físicas y los escenarios prolongados bajo
carga. No se ha comprobado cada dirección de RAM ni la recuperación de
un procesador físicamente averiado.
