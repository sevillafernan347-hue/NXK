# NXK 0.0.63 · Sincronización de espacios y TLB

Base `5923cd5`. Rama `kernel/memoria-tlb-v063`. Se conservan NXE2, NXE3,
la ABI de usuario y los tamaños del cargador. El arranque normal mantiene
una CPU. Una imagen BIOS independiente usa dos CPU x86 en QEMU para
ejecutar el protocolo completo con interrupciones entre procesadores (IPI).

## Protección de los mapas

`kernel/espacios.c` toma un cerrojo común para los cuatro espacios privados.
Cubre creación y destrucción, activación de CR3, consultas, permisos,
cambios de pila, regiones y copias. Validar y copiar forman una sola
operación bajo el cerrojo. Los resultados de una consulta son instantáneas
y no conceden una referencia permanente a los marcos físicos.

Las operaciones compuestas usan funciones internas para evitar tomar dos
veces el mismo cerrojo. Al consultar una retención IPC se compara el ID
completo del proceso con una generación de espacio ya verificada. El
planificador y los registros de procesos siguen a cargo de una CPU.

El orden es tomar el cerrojo de espacios, obtener confirmación remota si
corresponde y después tomar el cerrojo físico. No se espera una IPI con el
cerrojo físico tomado. El receptor necesita una pila del núcleo accesible
en ambas raíces y no toma ninguno de los dos cerrojos.

## Invalidación remota antes de reutilizar memoria

1. `nxk_tlb_conectar` registra al arrancar la función de índice de CPU y la
   de envío de IPI. El límite de la máscara es 32 índices lógicos. Una vez
   usado el gestor no se permite sustituir la configuración. Sin conexión
   solo debe arrancar la CPU principal.
2. `nxk_tlb_cambiar` comprueba que el registro local coincide con el
   seguimiento de raíces. Cambia CR3 y actualiza el registro bajo el cerrojo.
   No se permite destruir una raíz presente en ninguna CPU registrada.
3. `nxk_tlb_apartar` envía una solicitud únicamente a las otras CPU que
   usan la raíz. El receptor comprueba su CR3, carga el del núcleo y
   confirma de forma atómica. Las páginas privadas no son globales y
   estos modos x86 no usan PCID. El cambio completo de CR3 descarta las
   traducciones privadas y permite renovar el PDPT en PAE.
4. Si falta alguna confirmación al agotar el número de iteraciones, el
   emisor cancela antes de cambiar entradas o devolver marcos. El plazo
   no depende de interrupciones del PIT. Un aviso sin solicitud vigente
   no concede permiso ni confirma una raíz incorrecta.
5. Con todas las demás CPU fuera del mapa, el emisor cambia las entradas,
   invalida las traducciones locales y devuelve los marcos. Al salir,
   incluso por error, publica los cambios y libera a los receptores.
   Cada receptor recarga su CR3 privado antes de continuar. Durante la
   pausa se conserva su registro de uso para impedir la destrucción.

El protocolo presupone índices únicos y estables y un envío no bloqueante.
Una CPU ocupada con interrupciones desactivadas puede provocar un rechazo
conservador. La política es conservar los marcos aunque la operación falle.
No hay desconexión en caliente. No se coordinan aquí los cambios globales
del mapa del núcleo, el cargador antiguo temporal ni el planificador SMP.

## Reproducción

Desde la raíz, con las herramientas locales del proyecto en Windows:

```powershell
.\test.ps1 -Architecture x86 -MemoryMatrix -Uefi
.\test.ps1 -Architecture x64 -Uefi
.\tools\python\python.exe -X utf8 lenguaje/pruebas_memoria_privada.py
```

La matriz x86 ejecuta los dos ensayos siguientes al terminar de compilar
la imagen normal. Se pueden repetir por separado.

- `lenguaje/pruebas_tlb_hilos.py` enlaza `kernel/tlb.c` con hilos de
  Windows. Cada hilo usa un registro de prueba y los avisos usan eventos.
  Comprueba dos receptores de la misma raíz, un tercero en otra raíz, el
  índice 31, índices inválidos, falta de respuesta, CR3 inesperado,
  cancelación, llegada tardía y 128 rondas de publicación.
- `lenguaje/pruebas_tlb_smp.py` reutiliza los objetos normales x86 y el
  sector BIOS de NEXTRY ASM. Enlaza una entrada independiente, la GDT
  secundaria y un manejador de IPI en `pruebas/tlb_ap.S`. La imagen de
  laboratorio de `build/tlb-smp` solo se arranca con QEMU pc, dos CPU
  y 64 MiB. No se debe instalar en un equipo físico.

## Resultados

| Caso | Observación |
| --- | --- |
| BIOS de laboratorio, clásico y PAE+NX | Cinco ejecuciones consecutivas por modo. En cada una hubo cuatro IPI confirmadas y una tardía. |
| Raíz remota activa | Se rechazó la destrucción desde la primera CPU. La segunda leyó la marca original. |
| IPI retrasada con interrupciones enmascaradas en la segunda CPU | La liberación devolvió error. Se conservaron la entrada, la marca y el recuento de RAM. El receptor descartó el aviso tardío. |
| Protección, retirada, nueva reserva y copia | La misma dirección virtual recibió otro marco físico. La segunda CPU leyó la marca nueva. Al salir se recuperaron todos los marcos. |
| BIOS habitual x86 | Ocho arranques con 32, 64, 128 y 1024 MiB en clásico y PAE+NX. Cuatro mapas, 32 cambios y cero reconstrucciones. Ocho casos E820 con respuestas esperadas. |
| BIOS x64, UEFI IA32 y UEFI x64 | Arranque y autopruebas correctos. UEFI con 64 y 1024 MiB y rechazo de imágenes dañadas. En x64 se verificaron GOP, teclado sin COM1 y consola sin GOP. |
| Regresión x86 | Ventana extendida, regiones, datos amplios, pila fija y dinámica en ambos modos. Memoria de procesos, protección y dependencias IPC en PAE+NX. |

## Alcance y procedencia

El laboratorio configura dos xAPIC con identificadores 0 y 1, vector
0xf1 y una página de arranque secundaria en 0x8000. Estas direcciones
solo se usan en el ensayo. Antes de activar varias CPU en la distribución
se necesitan detección de topología, estado de ejecución por CPU y
sincronización de procesos. No se probó hardware físico ni SMP bajo UEFI.

Código propio, con los puentes C y ensamblador de prueba señalados. Sin
dependencias externas nuevas. Referencias técnicas de Intel para CR3,
paginación, APIC e inicio de procesadores en el
[manual de sistemas, volumen 3](https://www.intel.com/content/www/us/en/developer/articles/technical/intel-sdm.html)
y la [especificación MP, apéndice B.4](https://pdos.csail.mit.edu/6.828/2008/readings/ia32/MPspec.pdf#page=77).
