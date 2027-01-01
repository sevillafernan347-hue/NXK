# NXK 0.0.81 · Relevo con varios procesos en ejecución

## Propuesta registrada antes de editar

Base `41c1698` en `kernel/rondas-v081`. Implementación propia de Codex.

- `kernel/procesos64.c` y `lib/procesos64.h`. Registrar el orden de la
  ronda, las asignaciones, el primer resultado pendiente y el presupuesto
  en memoria del núcleo. Un único titular confirma resultados e IPC.
- `kernel/smp64.c` y `lib/smp64.h`. Permitir el relevo durante CPL3 y
  en las esperas seguras de trabajadores. Verificar la copia de despacho
  del AP elegido y respetar las barreras de publicación y cuarentena.
- `kernel/main.c` y `lenguaje/pruebas_apps_x64.py`. Inyectar fallos solo
  en el laboratorio. Comprobar procesos, plazos, mensajes y marcos en
  BIOS y UEFI, con pérdida permanente, retorno tardío y otro AP ocupado.
- `lib/version.h` y documentación. Verificar además la regresión x86 y
  los registros con Blood 0.0.30 en el anfitrión. Se conserva la ABI NX64.
- `pruebas/blood`. Prueba opcional en código fuente que lee los dos
  registros de QEMU. El compilador, su almacén y el binario son locales.

## Cómo se reconstruye una ronda

En [0.0.80](ENTREGA-CONTINUIDAD-X64.md) el orden de ejecución y las
asignaciones de CPU quedaban en la pila local del planificador. Ahora
existe un registro fijo de hasta ocho procesos en memoria supervisora.
Solo el titular modifica el registro. Los trabajadores escriben en sus
copias de despacho y publican la devolución después de restaurar CR3.

1. El titular elige los procesos, asigna una copia a cada AP y descuenta
   una vez los eventos enviados. Guarda el saldo, el orden, el primer
   resultado pendiente y el proceso local antes de abrir la cesión.
2. Si el BSP deja de responder, los plazos y la elección atómica de
   [0.0.79](ENTREGA-RELEVO-X64.md) siguen vigentes. Para ganar, el AP
   tiene que haber devuelto su propio encargo. Usa su pila de núcleo.
3. Si el BSP estaba en CPL3, el sucesor aísla ese PID y retiene sus
   siete marcos. Si el BSP ya había terminado su turno y esperaba a
   un trabajador, el sucesor conserva el resultado local y todos los
   resultados recogidos antes de la espera. Un BSP que vuelve tarde
   abandona la raíz privada y queda detenido. Su confirmación permite
   devolver los marcos al gestor.
4. El sucesor recorre los encargos restantes en el orden original.
   Verifica la copia asignada antes de recoger cada devolución, incluida
   la suya. La espera de un AP todavía activo comienza con un nuevo plazo
   local de supervisión. Un encargo cancelado antes de la adquisición
   puede reasignarse. La CPU que ya lo adquirió debe confirmar la salida
   o pasar a cuarentena junto con su proceso.
5. Tras cerrar todos los turnos, el titular resuelve una vez los envíos
   y después las recepciones. Solo entonces reutiliza las copias, revisa
   las tablas de memoria y continúa con los eventos que queden.

## Condiciones y límites

El relevo requiere un AP que termine su turno y siga recibiendo pulsos
locales. La cesión es válida en la entrada de usuario y en la espera
de un AP antes de enviar una IPI de rescate. Durante la publicación,
la copia de resultados, una IPI de rescate en curso, la modificación de
mapas, las operaciones de disco y la resolución de IPC, el titular retiene
el control. Queda pendiente recuperar esas operaciones y sustituir a un
segundo titular. El reloj local cuenta pulsos sin calibración en segundos.
Se mantiene el monitor restringido hasta reiniciar.

## Reproducción en PowerShell

Desde la raíz del proyecto con las herramientas habituales de NXK.
Cada comando de pruebas debe terminar correctamente antes de revisar
los registros. Las redirecciones crean los archivos que lee Blood.

```powershell
New-Item -ItemType Directory -Path build -Force | Out-Null
.\test.ps1 -Architecture x86 -MemoryMatrix -Uefi -RondasEstabilidad 2 -LimiteArranqueSegundos 90 *> build/x86.log
.\test.ps1 -Architecture x64 -MemoryMatrix -Uefi -LimiteArranqueSegundos 90 *> build/x64.log
.\tools\python\python.exe -X utf8 lenguaje/pruebas_dependencias.py
Push-Location pruebas/blood
blood test
blood check
blood lint
blood build -o ../../build/validar_rondas.exe
Pop-Location
.\tools\python\python.exe -X utf8 pruebas/blood/verificar.py
```

La prueba opcional del anfitrión usa Blood 0.0.30 y su biblioteca estándar
del paquete instalado, con licencia MIT según su archivo `LICENSE`.
[Proyecto Blood](https://github.com/anomalyco/blood). NXK se compila con
su cadena habitual. El verificador exige una línea por caso y firmware,
los valores esperados de aislamiento y memoria, la recepción de 42 con
cola vacía y los marcadores de arranque, aplicaciones, IPC, IST y estabilidad.
`verificar.py` llama al binario con los registros originales y después con
copias alteradas en una carpeta temporal dentro de `build`. Las
pruebas de Python consultan los PID, CPU, contadores de turnos, remitente
y marcos del invitado. Las inyecciones solo aparecen en la imagen de
laboratorio `-PruebaRelevo` y se usan discos temporales con instantáneas.

## Resultados en QEMU

Estos cuatro casos pasaron tanto en BIOS como en UEFI x64 con 128 MiB.
La última columna cuenta los marcos que siguen en cuarentena después
de limpiar los procesos. Cada proceso aislado conserva su identificador
hasta la limpieza.

| Momento del bloqueo | CPU virtuales | Procesos aislados | Marcos retenidos |
| --- | ---: | ---: | ---: |
| CPU principal en un turno de usuario | 4 | 1 | 7 |
| La CPU principal vuelve tarde y confirma la salida | 4 | 1 | 0 |
| CPU principal esperando un resultado de otro núcleo | 4 | 0 | 0 |
| Se detienen la CPU principal y un secundario | 8 | 2 | 14 |

En los ocho ensayos todos los procesos restantes terminaron. El receptor
obtuvo 42 del PID esperado y su cola quedó vacía. Tras limpiar y reutilizar
una ranura, el identificador anterior fue rechazado y un proceso nuevo pudo
terminar. La inyección se rechazó con menos de cuatro procesos listos.

Con 17 GiB se repitieron el bloqueo doble en BIOS y el retorno tardío
en UEFI. Ambos produjeron los mismos resultados que con 128 MiB. Se
comprobó la asignación de los procesos en el banco de 16 GiB. Para repetir
estos dos casos tras la compilación x64, ejecutar por separado en PowerShell.

```powershell
.\tools\python\python.exe -X utf8 -c "import sys; sys.path.insert(0,'lenguaje'); from pruebas_apps_x64 import probar; probar(8,False,relevo='ronda doble',mib=17408)"
.\tools\python\python.exe -X utf8 -c "import sys; sys.path.insert(0,'lenguaje'); from pruebas_apps_x64 import probar; probar(4,True,relevo='ronda tardia',mib=17408)"
```

### Regresión y controles negativos

- `test.ps1` terminó con código 0 en ambas arquitecturas. En x86 se
  probaron 32, 64, 128 y 1024 MiB en BIOS con paginación clásica y PAE,
  UEFI IA32, pruebas SMP con 2, 4 y 8 CPU y dos rondas de estabilidad
  por cada combinación de firmware y paginación.
- En x64 pasaron nueve tamaños de RAM en BIOS entre 32 y 9216 MiB y las
  autopruebas UEFI con 64, 5120 y 9216 MiB. También pasaron GOP, PS/2,
  las aplicaciones NX64, el IPC con 9 GiB en ambos firmwares, los ensayos
  de relevo anteriores y la captura de fallos de pila en IST.
- `pruebas_dependencias.py` pasó las pruebas de FIFO, cancelación,
  plazos, reutilización de identificadores y NEXTRY. Las imágenes de
  disco de las pruebas se conservaron intactas.
- Blood pasó sus dos pruebas unitarias, `check`, `lint` y la compilación
  del verificador. Este aceptó los registros de los 21 arranques de
  las matrices, ocho ensayos de relevo paralelo y cuatro grupos de
  estabilidad. Rechazó las 15 variantes con omisiones, duplicados,
  valores incorrectos o trazas de error.
- La imagen normal y la de excepciones quedaron sin los comandos de
  inyección de las rondas. Los fallos se indujeron en QEMU. Sigue
  pendiente la validación en equipos físicos.
