# NXK 0.0.72 · Reloj y tareas en modo largo

Base b8eea18. Rama kernel/reloj-x64-v072. Integración de Codex.
Contrato del BSP x64 en kernel/excepciones64.c, excepciones64.S,
reloj64.c, excepciones.c, lib/excepciones64.h y kernel/main.c.
Instalar los vectores PIC antes de proteger la IDT. Reservar IST6 y su
guarda. Solo habilitar IRQ0. Conservar la API de ticks de 32 bits para
los plazos y mantener una cuenta de 64 bits para la consola.

Adaptar el planificador cooperativo existente y sus pruebas en
kernel/planificador.c, tareas.c, mutex.c, semaforos.c, tareas64.S y
paginacion.c. Mantener la ABI de 32 bits. Integrar build.ps1, test.ps1,
pruebas de consola y UEFI, versión y documentos. Sin cambios de NXE.

## Cómo probarlo en la consola

1. Ejecuta `tiempo` dos veces. El contador de 64 bits debe avanzar.
2. Ejecuta `tareas preparar`, `tareas turno` y `tareas listar` para ver
   la primera activación. Usa `tareas ejecutar` y después `tareas limpiar`.
3. Prueba `tareas ocho`, `tareas flujo`, `tareas resultados`, `mutex cola`
   y `semaforos`. Al terminar, `tareas resumen` permite distinguir las
   pilas conservadas de las tareas que siguen registradas.
4. Comprueba `salud`. En x64 hay siete guardas iniciales y quince tras usar
   todas las ranuras. Repetir los ejercicios reutiliza las mismas pilas.

## Diseño

La IDT del procesador de arranque se amplía a 48 puertas de privilegio
cero antes de proteger la página de descriptores. Los vectores 0..31
mantienen su tratamiento de excepción. Los vectores 32..47 usan IST6,
guardan los registros enteros y retornan por IRETQ. El manejador valida
el marco, consulta la línea en servicio y no imprime ni reserva memoria.
Solo se desenmascara IRQ0. El controlador envía una confirmación específica
al PIC una vez atendida la línea. Si se presenta una interrupción espuria
del esclavo solo confirma la cascada cuando está en servicio.

El canal 0 del PIT usa el modo 2 con divisor 11932, unos 100 pulsos por
segundo en un PC compatible. El contador mide pulsos recibidos. No es un
reloj de pared. La API de 32 bits mantiene la aritmética modular de los
plazos existentes. El código de arranque exige tres pulsos antes de usar
HLT en reposo. El límite de sondeo es un número de iteraciones y su duración
varía con el procesador. Sin reloj se enmascara el PIC, se mantiene la
consola por sondeo y se rechaza la creación antes de reservar memoria.

El planificador comparte el orden circular y los contratos de x86.
El puente de modo largo conserva RBP, RBX y R12..R15 de la ABI System V.
La pila arranca con la alineación de entrada de una función C. La IRQ del
reloj usa otra pila y no cambia de tarea. Los cambios de contexto se hacen
al ceder, dormir, esperar o finalizar. Los mensajes son de tareas del
núcleo. Estas rutinas son de confianza y comparten memoria en CPL0.
No se ha añadido aislamiento de usuario, desalojo ni ejecución simultánea
en varios núcleos x64.

Las pilas x64 se reservan bajo demanda en el heap, a razón de 16 KiB por
ranura, con 8 KiB útiles. Se conserva la reserva tras liberar el identificador.
Se comprueban marca, puntero y guarda antes y después de cada cambio. El
gestor mantiene un mapa de las guardas de heap y verifica cada hoja en
`salud`. Para respetar el límite BIOS de 56 KiB, x64 optimiza para tamaño
y descarta secciones sin referencias en ambos enlaces.

## Procedencia y límites

Código propio sobre el planificador y los puentes de NXK. Se mantiene
NEXTRY ASM para x86. La transición x64 usa ensamblador y C hasta contar
con soporte nativo de registros de modo largo y retorno de IRQ en NEXTRY.
No se agregaron dependencias. Referencias de hardware consultadas en las
fichas de Intel del [8259A](https://www.scs.stanford.edu/17wi-cs140/pintos/specs/8259A.pdf)
y el [8254](https://www.scs.stanford.edu/14wi-cs140/pintos/specs/8254.pdf).

El funcionamiento requiere la ruta PIC y PIT del PC para tareas con plazo.
Falta una fuente de tiempo independiente que detecte si el PIT deja de
funcionar después del arranque. Las demás IRQ permanecen enmascaradas.
El teclado y COM1 siguen leyéndose por sondeo. No se ha medido consumo
eléctrico ni se ha validado en una máquina física.

## Validación en QEMU

- `test.ps1 -Architecture x64 -MemoryMatrix -Uefi` pasó los arranques BIOS
  con 32, 64, 128 y 1024 MiB y la autoprueba UEFI con 64 MiB. Se comprobó
  el avance del contador con HLT, la conservación de R10, IF y DF y el
  rechazo de pulsos ficticios al invocar las puertas 32, 39 y 47 sin
  petición del PIC. Esto comprueba el camino sin petición en servicio,
  sin reproducir la carrera eléctrica de una IRQ espuria.
- El planificador pasó sus pruebas de orden, límites de pila y generación,
  turno, cancelación, reutilización, plazos, mensajes, espera de resultados,
  ciclos de dependencia, semáforos y recuperación de mutex. La consola BIOS
  se ejercitó con 32 MiB sin NX y 1152 MiB con NX. Se verificaron el resumen
  de 131072 bytes para ocho pilas y la estabilidad de `salud` al repetir.
- Con `pc,pit=off` y 64 MiB se comprobó la continuidad del sondeo, el aviso
  de reloj inactivo y el rechazo de tareas sin reservar pilas.
- En UEFI x64 se ejecutó `tareas ocho` entre dos consultas de salud. Pasaron
  la carga normal con 64 y 1024 MiB, la carga dañada, el desplazamiento GOP,
  PS/2 sin puerto serie y la consola sin GOP. La imagen separada de fallo
  de pila se detuvo en BIOS y UEFI con el diagnóstico previsto.
- Los binarios normales de BIOS y UEFI coinciden por arquitectura. El núcleo
  x64 mide 45072 bytes y la imagen normal no incluye las sondas de prueba.
- `test.ps1 -Architecture x86 -MemoryMatrix -Uefi` pasó los ocho perfiles BIOS,
  los límites E820, UEFI IA32, las pruebas entre hilos y los 21 escenarios
  del laboratorio SMP. Se ejecutaron además dos rondas por perfil de
  `pruebas_estabilidad.py` en BIOS y UEFI IA32 con paginación clásica y PAE+NX.
