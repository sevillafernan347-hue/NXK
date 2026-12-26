# NXK 0.0.68 · Distribución de trabajos entre CPU

Base d60f479265fbf954bb721dda8f090e1c320a8805 de main.
Rama kernel/planificador-v068. Implementación en lib/trabajo_smp.h,
pruebas/tlb_smp.c, pruebas/trabajo_hilos.c y lenguaje/pruebas_tlb_smp.py.
Distribución circular por afinidad dentro del conjunto admitido, cancelación
de trabajo pendiente por turno y comprobación de exclusión entre consumidores.
En kernel/main.c y lenguaje/pruebas_acpi.py, consulta de topología en x86.
Actualizar lib/version.h y documentación. Contrato interno del puente C,
sin cambiar la ABI de usuario ni habilitar AP en el arranque ordinario.

## En la consola

La orden `cpu` muestra la cantidad de CPU lógicas detectadas al arrancar
y sus identificadores APIC. Usa la copia de la MADT guardada antes de
habilitar la paginación. Si ACPI no está disponible, lo indica sin inventar
identificadores. El planificador de tareas de la imagen normal sigue usando
el procesador de arranque. El reparto entre secundarios se prueba en una
imagen separada de BIOS y UEFI IA32.

## Contrato interno del laboratorio

1. Tras cerrar la admisión se fija una tabla de 1 a 32 buzones, una máscara
   de CPU admitidas y un cursor inicialmente en cero. La posición del bit
   es el índice lógico de NXK. Los identificadores APIC pueden tener huecos.
2. `nxk_trabajo_repartir` recorre una vez la intersección de afinidad y
   admisión a partir del cursor. Omite buzones ocupados o con turno agotado.
   Devuelve 1 con CPU y turno si logra reservar, 0 si no encuentra destino
   y -1 ante un contrato inválido. Solo el éxito modifica el cursor y la
   salida. El emisor envía la interrupción al terminar el reparto.
3. El orden de adquisición es el cerrojo del reparto y luego uno de buzón.
   Nunca se espera un resultado ni se ejecuta el trabajo dentro de ellos.
   La pareja CPU y turno identifica el encargo dentro de la tabla.
4. `nxk_trabajo_cancelar` exige el buzón y el turno original. Un 1 retira el
   trabajo pendiente y permite liberar su contexto. Un 0 significa que la
   CPU ya lo tomó o terminó y aún se debe recoger. Un -1 indica un turno
   inválido o ya retirado. Ningún plazo por sí solo autoriza liberar memoria.
5. Si se cancela entre el sondeo y la toma, el consumidor vuelve al bucle.
   La interrupción puede llegar tarde. Solo la transición protegida de
   pendiente a ejecutando permite llamar a la función. Los turnos agotados
   no vuelven a cero y los argumentos se limpian al retirar el trabajo.

Los lotes de memoria usan todas las CPU admitidas, incluido el procesador
de arranque. El trabajo de cada participante reserva una página, escribe
1024 palabras, comprueba la página vecina y devuelve su marco. Las sondas
de espacio de usuario usan afinidad de una sola CPU para respetar su TSS.
Se conservan la validación de permisos y la invalidación remota de la TLB.

## Alcance

El código es propio del proyecto y reutiliza los cerrojos y buzones de NXK,
sin dependencias nuevas. No migra tareas en ejecución, no recupera una CPU
que se detenga dentro de un trabajo y no inicia secundarios en la imagen
normal. El máximo de esta imagen de laboratorio sigue siendo ocho CPU.
Quedan pendientes hardware físico y ejecución SMP x64.

## Verificación de la entrega

- `test.ps1 -Architecture x86 -MemoryMatrix -Uefi -RondasEstabilidad 2`
  superó las ocho combinaciones de BIOS con 32, 64, 128 y 1024 MiB,
  autopruebas y consola UEFI IA32, ACPI y pruebas de hilos de la TLB.
  Se verificó `cpu` con una, dos y cuatro CPU y con ACPI desactivado.
  La compilación del laboratorio se interrumpió por una llave adicional
  en pruebas/tlb_smp.c. Se corrigió y se ejecutaron por separado las dos
  fases restantes con las mismas imágenes del núcleo normal.
- `python lenguaje/pruebas_tlb_smp.py --uefi` completó 20 casos con reparto
  en QEMU, 14 BIOS y 6 UEFI IA32. Cada caso ejecutó 16 rondas de memoria.
  Se probaron entre una y ocho CPU, seis escenarios con ausencias inducidas
  y, aparte, el rechazo previsto de una topología con nueve CPU.
- La prueba nativa con cuatro emisores registró 2492 ejecuciones y 1604
  cancelaciones en la última pasada. La división depende de la planificación.
  Se exige resolver cada uno de los 4096 trabajos exactamente una vez.
  También pasaron las pruebas de afinidad, turno obsoleto, agotamiento
  y reparto circular con índices dispersos, incluido el 31.
- `python lenguaje/pruebas_estabilidad.py --rondas 2 --uefi` superó
  ocho rondas en total en BIOS y UEFI IA32, clásica y PAE/NX.
- `test.ps1 -Architecture x64 -Uefi` superó las regresiones BIOS,
  UEFI x64 y GOP. Los cambios del reparto se probaron en x86.
