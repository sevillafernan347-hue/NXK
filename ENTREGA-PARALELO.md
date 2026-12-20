# Paralelismo x86 en la rama kernel/madt-inicial

Base 521a111. Alcance para la imagen BIOS de laboratorio de Codex.
Probar todos los AP xAPIC de una máquina de 2 a 8 CPU. Reservar en la prueba
0x40000..0x5bfff para siete pilas con guarda, sin alterar el mapa habitual.
Añadir GDT y TSS individuales, IPI de trabajo 0xf2 y un buzón por CPU.
Contrato interno C de envío, ejecución y recogida por turno. Sin cambios
en NXE, ABI de usuario ni en el planificador de la imagen normal.

## Implementación y límites

- El puente de ensamblador de prueba recibe INIT/SIPI. Cada AP consume
  una única cima de pila mediante su ID físico de CPUID. La GDT inicial
  es común. Cada AP instala su GDT y TSS y verifica GDTR y TR. Se conserva
  la IDT compartida. No se ensayan cambios de privilegio.
- El vector 14 admite únicamente la lectura deliberada en la sonda, con
  error cero y CR2 coincidente. Se repite con el CR3 privado y el del
  núcleo. Una guarda no puede recuperar por sí sola una pila agotada.
- El BSP prueba una cancelación conjunta antes de cuatro invalidaciones
  por AP. Se exige observar el marco nuevo desde todos los secundarios.
- El puente C de lib/trabajo_smp.h permite un trabajo pendiente por CPU.
  El cerrojo protege el cambio de estado y se libera antes de ejecutar.
  El turno es local al buzón, no se reutiliza tras agotarse y no constituye
  una capacidad de usuario. El consumidor comprueba el buzón con IF a cero,
  duerme con STI/HLT y ejecuta la función con interrupciones habilitadas.
  La IPI solo despierta. Sin cancelación, migración ni prioridades.
- Cada ronda reserva una página real por CPU, comprueba que llega a cero,
  escribe 1024 palabras, lee la del vecino y espera a todos antes de liberar.
  La cuenta de páginas libres debe volver al valor anterior en cada ronda.
- Los límites 2..8 solo se aplican al laboratorio. La imagen ordinaria
  sigue usando el BSP. Pendiente validar hardware físico y la entrada SMP
  desde UEFI. Sin dependencias adicionales. Referencia de arquitectura
  [Intel SDM, volúmenes 2 y 3](https://www.intel.com/content/www/us/en/developer/articles/technical/intel-sdm.html).

## Verificación

Pasaron `test.ps1 -Architecture x86 -MemoryMatrix -Uefi` y
`test.ps1 -Architecture x64 -Uefi` en Windows con Zig y QEMU.

- BIOS x86 clásica y PAE en 32, 64, 128 y 1024 MiB, límites E820,
  BIOS x64 a 64 MiB y UEFI IA32 y x64 a 64 y 1024 MiB. Pasaron también
  rechazo de imagen dañada, GOP x64 y consola serie sin GOP.
- Laboratorio QEMU BIOS x86 a 64 MiB con 2, 4, 6 y 8 CPU en ambos modos.
  Con dos sockets de tres núcleos, el último ID físico fue 6. Pasaron
  las sondas de guarda, TLB y 16 rondas por configuración (640 ciclos
  de reserva, lectura cruzada y liberación). Rechazos previstos con
  1 y 9 CPU antes de iniciar secundarios.
- En Windows pasaron 4096 trabajos con cuatro emisores sobre un buzón,
  128 rondas de TLB y 7200 ciclos del asignador con seis hilos.
