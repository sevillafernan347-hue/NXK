# Diagnóstico y resistencia x86

Continuación desde 3884a74. Verificar los datos del banco inactivo antes
de publicar la cabecera en kernel/persistencia.c. Ampliar las pruebas de
pruebas/persistencia_confirmacion.c. Sin cambios de formato ni ABI.

Base a4ec65c, rama kernel/estabilidad-x86. Alcance de Codex antes de editar:
kernel/paginacion.c y lib/paginacion.h para comprobar la raíz de kernel,
las guardas y los permisos. kernel/main.c para consultar el estado en consola.
lenguaje/pruebas_estabilidad.py y test.ps1 para ejercicios repetidos de
recuperación en QEMU. Sin cambios en NXE ni en la ABI. Contrato C interno
de diagnóstico desde la consola x86, de solo lectura y fuera de IRQ.

## Uso

En la consola de la imagen normal de 32 bits, escribir `salud`.
La consulta no asigna páginas ni cambia permisos. Recorre el mapa de
páginas físicas bajo el cerrojo del asignador. Se ejecuta bajo demanda,
fuera de IRQ, porque ese recorrido tiene coste proporcional al mapa.

- `SALUD OK` incluye páginas libres, prestadas, excluidas, número de tramos
  libres, longitud del mayor tramo en páginas, bytes de heap y guardas.
- `SALUD ERROR mapas` distingue control de CPU (1), jerarquía baja (2),
  página nula o identidad y permisos del núcleo (3) y guardas del heap (4).
  Se comprueban PG, WP, CR3, modo PAE y, cuando corresponde, NXE.
  En QEMU se observó 0x201021 para la entrada del PDPT. El diagnóstico
  admite el bit de acceso sin enmascarar la dirección del directorio.
- `SALUD ERROR heap` indica un cursor fuera del límite. El diagnóstico
  físico anterior de NXK aporta los errores de `paginas`. Ningún resultado
  garantiza que las demás estructuras estén libres de corrupción.
- Se conservan 128 bits independientes para cotejar cada guarda del heap.
  Se rechazan tablas inesperadas antes de modificar la hoja. La autoprueba
  altera y restaura un bit del registro auxiliar, sin quitar permisos reales.
- El límite de la consola es 79 caracteres. Si lo supera, descarta hasta
  el fin de línea, incluso si llegan retrocesos. CRLF genera una sola orden.

## Reproducción

```powershell
.\test.ps1 -Architecture x86 -MemoryMatrix -Uefi -RondasEstabilidad 5
.\tools\python\python.exe lenguaje/pruebas_estabilidad.py --uefi --rondas 10 --arranques 2
```

La primera orden compila. La segunda reutiliza la imagen normal. Se usa
QEMU con instantáneas, firmware temporal y registros separados por ejecución
en `build/x86/estabilidad-*/`. Un JSON conserva huellas SHA-256, modo, RAM,
rondas completadas, tiempos, línea base y errores. Se actualiza al iniciar,
al fijar la base, cada diez rondas y al terminar. Al primer fallo se detiene
la serie. El límite es 30 segundos por arranque y 12 por orden.

Cada arranque verifica el límite de escritura en RAM y la conservación
del archivo tras dos órdenes demasiado largas. Cada ronda exige respuestas
nuevas tras fallos CPL3, bucle interrumpido, retorno normal, ID desbordado,
preempción, dependencias, canales, recuperación de mutex y semáforos.
Se comparan los cinco indicadores físicos desde el inicio. El primer uso
de las tareas reserva pilas permanentes. A partir de ahí también deben
permanecer constantes el heap y las guardas. Los contadores agregados
no prueban la identidad de cada marco ni detectan todas las fugas.

Cambios propios de NXK sobre sus interfaces y herramientas existentes.
Sin dependencias adicionales. No se prueba aquí la tolerancia a cortes
de energía, el funcionamiento durante días ni una laptop física.

## Evidencia en QEMU

- Los dos comandos anteriores pasaron. Cuatro arranques por cinco rondas
  más ocho por diez suman 12 arranques y 100 rondas medidas. Se excluyen
  las 12 rondas iniciales. En cada ronda medida el kernel informó de
  nueve casos de usuario contenidos. Los siete indicadores se mantuvieron
  iguales a la referencia de cada máquina. Tras crear la tabla de archivos
  y las pilas de tareas, el heap ocupó 141600 bytes y hubo ocho guardas.
- Pasaron BIOS x86 clásica y PAE con 32/64/128/1024 MiB, UEFI IA32,
  regresiones de almacenamiento, E820 y laboratorio SMP BIOS/UEFI.
  Pasó también `test.ps1 -Architecture x64 -Uefi`, incluida la consola GOP.
  En x64 se verificó por serie el rechazo de líneas largas y la indicación
  de que salud requiere x86 de 32 bits.
- La primera versión del diagnóstico dio un falso positivo en PAE.
  Tras acotar la máscara del PDPT se repitieron las pruebas en ambos modos.

## Verificación de escritura NXPD1

Tras la primera barrera se releen los ocho sectores del banco de destino.
Una diferencia, incluso en el relleno, o un error de lectura devuelve -4
sin emitir la cabecera. Se reutiliza el búfer de 512 bytes. Son ocho
lecturas adicionales en un guardado correcto. La caché del dispositivo
puede responder a la lectura, por lo que se conservan ambas barreras y
la comprobación posterior. No se garantiza durabilidad en hardware físico.
Si se corta el primer guardado antes de confirmar una copia y quedan datos
parciales, se rechaza el medio ambiguo sin reformatearlo automáticamente.

Pasaron pruebas_persistencia_host.py (dos bancos por ocho sectores por
tres fallos, con vuelta a la copia anterior y reintento), test.ps1
-Architecture x86 -Uefi (BIOS clásica y PAE a 64 MiB y UEFI IA32 a
64 y 1024 MiB) y las 38 comprobaciones de pruebas_persistencia.py
en QEMU con discos desechables, incluido el disco de arranque intacto.
