# NXK 0.0.80 · Continuidad de los procesos en x64

## Propuesta de integración previa a los cambios

Base `a58e46a`. Rama `kernel/continuidad-v080`. Trabajo propio de Codex.

- `kernel/smp64.c` y `lib/smp64.h`. Mantener los AP sanos disponibles
  tras perder el BSP. Excluir al titular de los encargos remotos. Ampliar
  la cesión atómica al planificador en puntos explícitamente seguros.
- `kernel/procesos64.c`, `lib/procesos64.h` y `kernel/main.c`. Reanudar el
  presupuesto restante en espera IPC. En un despacho solitario del BSP
  separar la entrada de usuario del registro compartido, aislar el
  proceso afectado y retener sus marcos hasta confirmar la salida de CR3.
  Sin relevo durante una operación de disco, un cambio de mapas, la
  resolución de IPC ni una ronda con varios procesos en vuelo.
- `lenguaje/pruebas_apps_x64.py`, `lib/version.h` y documentación. Verificar
  la ruta con BIOS, UEFI, bloqueo definitivo y retorno tardío. Conservar
  las pruebas x86 y el ABI de usuario. Mantener la inyección exclusivamente
  en la imagen de laboratorio. Sin dependencias nuevas ni código externo.

### Ampliación de validación antes de editar `test.ps1`

Tras dos esperas agotadas en BIOS x86 de 1024 MiB se propone registrar
la duración de cada autoprueba de QEMU y permitir que el operador fije
un plazo explícito para el proceso anfitrión. Se conservan el valor
predeterminado de 30 segundos y todas las aserciones del invitado.

## Qué cambia desde 0.0.79

El [relevo de consola](ENTREGA-RELEVO-X64.md) anterior detenía los demás
procesadores secundarios (AP). Ahora, si se pierde la CPU de arranque
(BSP), un único AP toma el monitor y el reloj. El resto de AP disponibles
puede seguir recibiendo trabajo. Se conservan sus números y las retiradas
anteriores. El bit 0 de las máscaras de retiro y cuarentena identifica al
BSP. La máscara activa contiene al titular y a sus trabajadores. El titular
queda fuera de la lista de destinos remotos.

El observador conserva la IPI de rescate y los tres plazos de 0.0.79.
La elección requiere la misma generación de cesión que el AP observó
después de la demora. Un cambio de generación invalida esa observación.
Una CPU retirada nunca vuelve a recibir encargos. Si otro AP falla antes
de adquirir uno, solo puede repetirlo el titular actual. Si ya lo había
adquirido, se mantienen las reglas de aislamiento de 0.0.77.

## Qué puede continuar

| Punto de bloqueo del BSP | Acción del nuevo titular |
| --- | --- |
| Consola vacía en reposo | Abrir el monitor restringido en su propia pila |
| Recepción IPC sin ningún proceso listo | Retomar el planificador con el presupuesto restante y los plazos originales |
| Turno de usuario sin otros despachos en curso | Aislar el PID interrumpido, retener sus marcos y continuar con el presupuesto que quede |
| Escritura en curso, varias CPU ejecutando una ronda o sección crítica | Mantener el control en el BSP, sin transferir el trabajo |

El contador global continúa con pulsos locales xAPIC. La pausa sin pulsos
no se convierte en tiempo de pared. Al elegir un grupo de procesos ya se
ha descontado su presupuesto. Un turno interrumpido no lo recibe dos veces.

### Integridad de la memoria y los mensajes

Antes de entrar en CPL3 en solitario, el BSP deja en su propia pila la
copia del marco desde la que el ensamblador restaura los registros. El
planificador publica el registro del proceso y el presupuesto antes de
abrir la cesión con interrupciones desactivadas. Las entradas de usuario
deben recuperar esa cesión antes de leer o modificar el registro compartido
o tramitar un servicio. Si la IRQ permite volver al mismo usuario, el BSP
publica una nueva generación.

Si ganó un AP, el PID afectado queda como `aislado`, sin buzón ni permisos
de envío. La memoria privada pudo cambiar, por lo que nunca se repite
la última instrucción. Los buzones de los otros procesos conservan sus
mensajes confirmados. Una petición del proceso aislado que no llegó a
tramitarse no se entrega. El nuevo titular no lee las tablas privadas de
la CPU ausente.

Si el BSP vuelve tarde, restaura CR3 con la raíz del núcleo, publica la
confirmación y queda detenido sin volver al usuario. Solo entonces puede
el titular liberar las siete páginas retenidas. Si el BSP nunca vuelve,
se puede liberar el registro del PID y reutilizar su ranura con una nueva
generación, pero esas siete páginas siguen reservadas hasta reiniciar.
`cpu` informa de la confirmación, el titular, las máscaras y las
reasignaciones. `salud` comprueba las páginas y las tablas del titular.

## Límites y procedencia

Se requiere un secundario disponible y un temporizador local operativo.
No se intenta transferir el control del nuevo titular a una tercera CPU.
El acceso a disco sigue bloqueado en el monitor de recuperación. Un fallo
eléctrico, de bus o de todos los núcleos no está cubierto. Quedan pendientes
la recuperación de rondas paralelas en curso y la calibración del reloj.
Los cambios son puentes C propios de NXK, con pruebas en Python. Se usan los
contratos existentes de CPL3, xAPIC e IPC, sin importar implementaciones
de otros sistemas ni cambiar el formato NX64.

## Validación reproducible

```powershell
.\test.ps1 -Architecture x64 -MemoryMatrix -Uefi
.\test.ps1 -Architecture x86 -MemoryMatrix -Uefi -RondasEstabilidad 2 -LimiteArranqueSegundos 90
```

Las pruebas de continuidad emplean imágenes de NXFS de ocho archivos en
instantáneas de QEMU. El programa de recepción usa un plazo de 100 pulsos
para forzar la espera del planificador. El resto de pruebas conserva sus
plazos cortos. Se inyecta el bloqueo en el primer evento real procedente
de CPL3, con CR3 de usuario todavía activo. Es una inyección controlada
en el emulador. No se ha ensayado con una CPU físicamente averiada.

### Duración de las autopruebas x86

Dos ejecuciones del caso clásico de 1024 MiB superaron los 30 s en el
anfitrión de desarrollo. Para separar un bloqueo del invitado de un plazo
insuficiente, se ejecutaron las dos imágenes de prueba en QEMU TCG con
el mismo modelo de CPU y un plazo de diagnóstico de 100 s. El proceso de
0.0.80 tardó 37,5 s y el de 0.0.79 tardó 39,6 s. Ambos terminaron con
`NXK: BOOT PASS` y código 33. Son muestras individuales de la autoprueba
completa, no una medición de velocidad del arranque normal. El plazo
opcional de `test.ps1` solo controla la espera de QEMU BIOS en el anfitrión.
El valor habitual sigue siendo 30 s y los plazos internos no cambian.

## Resultados en QEMU

- BIOS x64 con 32 a 9216 MiB y autopruebas UEFI x64 con 64, 5120 y 9216
  MiB. Pasaron las pruebas de CPL3, NX64, IPC, relojes, AP, excepciones e
  IST. Se verificaron GOP, PS/2 y consola serie. El asignador del
  anfitrión superó 7200 ciclos con seis hilos y reutilizó la última
  página de su ventana de 32 GiB.
- En BIOS y UEFI se comprobaron tanto el relevo con la consola en reposo
  como el rechazo durante una orden ocupada, la espera IPC, el bloqueo
  durante un turno solitario y el regreso tardío del BSP. Los procesos
  volvieron a repartirse entre los núcleos disponibles. Las pruebas de
  bloqueo y de retiro de un segundo AP incluyeron una VM UEFI de ocho CPU.
- En las pruebas de continuidad con 17 GiB y cuatro CPU, BIOS conservó
  siete páginas tras detener al BSP y reasignó el trabajo de otro AP al
  nuevo titular. UEFI liberó las siete páginas después de confirmar el
  retorno tardío. Se ejecutaron por separado con los casos proceso y
  retorno de la matriz x64 opcional de memoria alta.
- BIOS x86 con 32, 64, 128 y 1024 MiB en modos clásico y PAE, arranque UEFI
  IA32 y dos rondas de estabilidad por combinación de firmware y modo.
  Pasaron también las pruebas SMP de invalidación de TLB, aislamiento
  CPL3 y recuperación del asignador.
  Pasaron las pruebas CPL3 de plazos, cancelación y orden FIFO.
