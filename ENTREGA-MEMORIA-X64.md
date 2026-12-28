# NXK 0.0.70 · Memoria física x64

Base d8f3564, rama kernel/memoria-x64-v070. Integración de Codex.
Contrato interno de boot/boot.S y boot/uefi.c con el gestor físico.
Mapa en 0x5000 como IA32, hasta 32 entradas, sin tocar GOP. Ventana de
8 MiB a 1 GiB. Protección de memoria y diagnóstico en modo largo.
Sin cambios a NXE ni a las llamadas de usuario. Alcance en kernel/main.c,
paginacion.c, paginas.c, ram.c, pruebas_paginas.c, lib, test.ps1 y pruebas UEFI.

## Implementación

BIOS lee entradas E820 de 20 bytes y exige el fin de lista. UEFI reserva
la zona de tablas y los 64 KiB de mapas de bits antes de salir del firmware.
En cada intento de salida, el cargador x64 describe las dos reservas propias
de 1..2 MiB y 0x600000..0x610000 y la RAM convencional utilizable de 8 MiB
a 1 GiB. Rechaza solapamientos con el vídeo activo. El resumen de UEFI
solo incluye las regiones descritas. El mapa BIOS permite contar hasta
4 GiB, independientemente del tope de asignación.

El gestor compartido asigna y limpia marcos de 4 KiB, bloques alineados y
listas. Comprueba la dirección completa de un puntero antes de reducirla
a un índice. El cerrojo guarda IF con las instrucciones de modo largo.
La consola `mem` distingue memoria descrita y páginas libres. `salud`
comprueba CR3, WP, tablas bajas, permisos y contadores del gestor.

En modo largo, NXK valida la jerarquía de arranque y divide la primera
región de 2 MiB en hojas de 4 KiB. La página cero queda ausente. El texto
y las constantes del núcleo son de solo lectura, con CR0.WP activo.
Las demás regiones del primer GiB usan hojas supervisoras de 2 MiB.
Se mantienen los atributos de caché de vídeo. El mapa identidad proporciona
direcciones al núcleo, pero solo el gestor decide qué RAM se puede entregar.

Cuando hay NX se impide ejecutar la pila, el heap y las páginas asignables.
La ventana NXE1 de 128 KiB en 0x180000 permanece escribible y ejecutable
por el formato actual. Solo se deben ejecutar aplicaciones de confianza.
No hay aislamiento de procesos, recuperación de excepciones ni SMP en x64.
Las protecciones se comprobaron leyendo las tablas, sin provocar un fallo
fatal de escritura o ejecución. Pendiente la IDT con pilas de emergencia.

Se amplían los puentes de NXK en C y ensamblador. Para migrarlos a NEXTRY
se necesitan instrucciones de modo largo para registros de control y MSR.
Sin dependencias nuevas. Se mantienen el contrato E820 de NXK y el formato
de descriptores del [cargador UEFI del proyecto](ENTREGA-UEFI-X64-GOP.md).

## Validación en QEMU

- `test.ps1 -Architecture x64 -MemoryMatrix -Uefi` pasó en BIOS con 32,
  64, 128 y 1024 MiB. Con 1024 MiB el gestor anunció 260064 páginas libres.
  Se probaron preinicio, liberación doble, dirección por encima de 4 GiB,
  lista duplicada, alineación, borrado al reutilizar y contadores finales.
- La consola BIOS normal pasó con 32 MiB sin NX y 1152 MiB con NX. En el
  segundo caso describió más de 1 GiB y limitó el gestor a 260096 marcos.
- UEFI x64 superó autopruebas a 64 MiB, consola a 64 y 1024 MiB,
  rechazo de carga dañada, GOP, PS/2 sin COM1 y serie sin GOP. Al cambiar
  los dispositivos varió un dígito del recuento de RAM en la pantalla de
  arranque. Se trasladó la consulta exacta a `mem` y `salud` en UEFI normal.
  La comparación completa de imágenes pasó al repetir la batería.
- `test.ps1 -Architecture x86 -MemoryMatrix -Uefi` pasó las ocho combinaciones
  BIOS, límites E820, UEFI IA32, pruebas de hilos y 21 escenarios del
  laboratorio de CPU. No se probaron equipos físicos.
