# NXK 0.0.69 · Pilas de procesadores secundarios

Base 36f7a06dc1c86759d70d441bd03322efb8afa760. Rama kernel/pilas-v069.
Alcance de integración interna x86 en lib/paginacion.h, kernel/paginacion.c
y kernel/main.c. Sustituir las pilas bajas del laboratorio por reservas
del gestor físico. Reservar cuatro páginas por secundario, una de guarda,
más una tabla para PAE. Preparación exclusiva del BSP antes de las raíces
privadas y el arranque de secundarios. Añadir una consulta reversible de
disponibilidad en la consola ordinaria. Sin cambios a la ABI.
Actualizar pruebas/tlb_smp.c, boot/uefi.c, lenguaje/pruebas_acpi.py,
lenguaje/pruebas_tlb_smp.py, lib/version.h y documentación de la entrega.

## Uso y límites

En x86, ejecutar `cpu` y después `cpu pilas`. El segundo comando comprueba
la reserva para todos los secundarios detectados, hasta siete. Solo consulta
disponibilidad en ese instante. No garantiza un arranque posterior. Si no
hay topología ACPI o solo hay una CPU, no toca el gestor.

El puente C de paginación ofrece dos operaciones internas. El sondeo reserva,
valida y devuelve el bloque sin cambiar entradas activas. La instalación,
exclusiva del laboratorio, requiere interrupciones desactivadas y la raíz
del núcleo. Debe preceder a los mapas privados que heredan las guardas.
No se necesita invalidación remota en esta fase. Se recarga CR3 local.

Cada secundario necesita 16 KiB contiguos, con 12 KiB útiles y una guarda
inferior de 4 KiB. El bloque completo se alinea a la siguiente potencia de
dos en páginas para no atravesar un límite de 2 MiB. La alineación puede
impedir la reserva en RAM fragmentada. Con PAE se añade una página para
dividir la entrada grande en 512 hojas manteniendo NX. En paginación clásica
se usa la tabla existente. Los marcos pertenecen al arranque incluso si un
AP llega tarde. No se liberan mientras pueda utilizarlos un secundario.

UEFI IA32 de laboratorio reserva únicamente dos páginas bajas adicionales
para la ventana APIC y el arranque SIPI. Las pilas se asignan tras salir
del firmware, con el mismo gestor que en BIOS. El planificador normal sigue
en una CPU. La guarda detecta accesos a esa página una vez activa la
paginación. Atender un fallo con ESP agotado requiere otra pila de emergencia.

Implementación propia sobre los gestores existentes, sin dependencias
externas nuevas. Para migrar el puente a NEXTRY faltan primitivas de
control de CR3 y publicación de entradas PAE con orden garantizado.

## Validación en QEMU

- `test.ps1 -Architecture x86 -MemoryMatrix -Uefi -RondasEstabilidad 2`
  superó BIOS con 32, 64, 128 y 1024 MiB en clásica y PAE+NX, límites
  E820, UEFI IA32, topología y pruebas de TLB entre hilos. Se repitió
  `cpu pilas` dos veces en cada caso de consola, con 1, 2, 4, 8 y 9 CPU
  y sin ACPI. Se corrigió un nombre local que ocultaba la función de salida
  al compilar el laboratorio. Se reanudaron las dos etapas finales por separado.
- `lenguaje/pruebas_tlb_smp.py --uefi` pasó 15 escenarios BIOS y 6 UEFI IA32,
  incluido el rechazo de nueve CPU. En los 18 con secundarios se comprobaron
  reserva agotada, reintento, doble instalación, consumo y permisos de las
  512 páginas del entorno. Se ejercitaron guardas, TLB, AP tardíos y CPL3.
- `lenguaje/pruebas_estabilidad.py --rondas 2 --uefi` pasó los cuatro perfiles.
  `lenguaje/pruebas_dependencias.py` pasó las pruebas IPC y NEXTRY.
- `test.ps1 -Architecture x64 -Uefi` pasó BIOS, UEFI x64 y salida GOP.
  No se ensayó hardware físico.
