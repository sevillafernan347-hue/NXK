# NXK 0.0.73 · Procesos x64 con desalojo

Base 3c0e418. Rama kernel/usuario-x64-v073. Integración de Codex.
Contrato interno en lib/procesos64.h y lib/excepciones64.h. El BSP ejecuta
programas integrados de 64 bits en CPL3 con raíz privada, guardas, NX y
salida por INT 48. IRQ0 entrega el control al planificador cada pulso.
Conservar la ABI x86, las tareas cooperativas y NXE1. Rechazar CPL3 sin NX
o sin reloj. Solo una CPU. No cargar binarios externos en esta etapa.

## Ejecución y ciclo de vida

- `proceso crear N` prepara el programa integrado para 1 a 128 pulsos. Hay
  cuatro plazas de siete páginas cada una, incluidas las tablas. El PID
  combina índice y generación de 24 bits. Al agotarla se retira la plaza.
- `proceso ejecutar [presupuesto]` inicia el reparto circular en primer plano.
  Un evento es un desalojo real, una salida o un fallo. El presupuesto
  admite 1 a 1024 eventos, por defecto 1024. El cursor persiste al volver a
  la consola. Las tareas cooperativas del núcleo siguen en su propio grupo.
- `proceso listar` muestra estado, desalojos y resultado o vector.
  `proceso liberar ID` y `proceso cancelar ID` eliminan una plaza, incluso
  si está lista. `proceso limpiar` libera todas. Las demostraciones se
  rechazan si hay procesos registrados para conservar su estado.
- `proceso demo` y `usuario fallos` comprueban dos procesos simultáneamente
  residentes y devuelven sus páginas al finalizar.

## Arquitectura y procedencia

El puente C de `kernel/procesos64.c` reutiliza el asignador de NXK.
El [mapa privado](MAPA-MEMORIA.md) deja el núcleo en supervisor. Antes de
cada lote y desde `salud` se revisan los permisos, los marcos repetidos y
las entradas que deben quedar vacías. El planificador conserva el marco
de registros en el núcleo y cambia CR3 al entrar y salir. La única puerta
DPL3 es `int 48` para terminar con el resultado en RAX. Las IRQ espurias
no consumen turno. El retorno del núcleo restaura CR0 y CR3 con IF apagado.

Los puentes de ensamblador en `kernel/excepciones64.S` y
`kernel/usuario64.S` implementan las transiciones IRETQ y programas de
prueba en modo largo, pendientes de soporte en NEXTRY ASM. Son cambios
propios sobre NXK, sin importar bibliotecas ni código de terceros.
Los procesos escriben sellos diferentes en las mismas direcciones
virtuales de datos y pila. El bucle no cede la CPU. El núcleo publica los
desalojos en datos y el programa comprueba sus sellos antes de salir.

No hay cargador de aplicaciones externas x64 ni ABI pública nueva.
NXE1 sigue siendo código de confianza. La FPU y SIMD de usuario quedan
bloqueadas por CR0.TS. No hay planificación x64 en CPU secundarias ni
vigilancia independiente si el PIT deja de funcionar durante un turno.
El presupuesto limita eventos, no segundos.

## Pruebas en QEMU

```powershell
.\test.ps1 -Architecture x64 -MemoryMatrix -Uefi
.\test.ps1 -Architecture x86 -MemoryMatrix -Uefi -RondasEstabilidad 2
.\tools\python\python.exe -X utf8 lenguaje/pruebas_dependencias.py
```

- x64 pasó BIOS con 32, 64, 128 y 1024 MiB y UEFI con autoprueba, consola,
  GOP, serie y rechazo de imagen dañada. La imagen de prueba ocupó
  57 360 bytes, 16 por encima del límite anterior. Se ajustaron BIOS
  (120 sectores), UEFI y empaquetado a 60 KiB. Imagen normal de 49 168 bytes.
- Se verificaron seis excepciones locales con un segundo proceso sano.
  Lectura supervisora, escritura en código, ejecución en datos y acceso a la
  guarda produjeron #PF. CLI y la puerta de IRQ0 desde CPL3 produjeron #GP.
  La imagen de prueba también rechazó una guarda presente antes del despacho.
  Un fallo de pila del propio núcleo sigue deteniendo la CPU con diagnóstico
  por IST en BIOS y UEFI.
- BIOS sin NX o sin PIT mantuvo la consola y rechazó los procesos. Con NX y
  1152 MiB se probaron capacidad, límites de entrada, identificadores caducados,
  liberación y recuperación de las 28 páginas. Se mantiene el tope físico de 1 GiB.
- Cuatro procesos de 128 pulsos pasaron cuatro lotes de 127 eventos y un
  lote final. Se verificó el reparto exacto tras cada pausa, al menos 512
  desalojos en total, cuatro resultados distintos y la recuperación de memoria.
- x86 pasó las ocho combinaciones BIOS de memoria y paginación, UEFI IA32,
  el laboratorio SMP, dos rondas por perfil de estabilidad y la regresión
  de dependencias de procesos. No se realizaron pruebas en equipos físicos.
