# Tablas privadas bajo demanda · NXK 0.0.59

Base `16b1110` en `kernel/memoria-demanda-v059`. Implementación propia en
los puentes C de espacios, paginación y páginas físicas de NXK, con pruebas
NEXTRY y Python. Se mantienen NXE2, INT 81h, direcciones y cuotas.
Sin dependencias nuevas ni código de otros proyectos.

## Consumo

Marcos de 4 KiB por espacio extendido, sin contar los propios datos.

| Estado | Clásico | PAE con NX |
| --- | ---: | ---: |
| Vacío en 0.0.58 | 6 | 8 |
| Vacío en 0.0.59 | 4 | 5 |
| Una hoja ocupada en 0.0.59 | 5 | 7 |
| Ambas ocupadas en 0.0.59 | 6 | 8 |

Se midió el contador `mem` al ejecutar [tablas_demanda.nxf](lenguaje/ejemplos/tablas_demanda.nxf)
con `proceso cargar-extendido`. Las autopruebas verifican el coste al
cruzar la frontera. Un proceso vacío ahorra 8 KiB en clásico y 12 KiB con
PAE. Al llenar los 512 KiB, el coste de paginación coincide con el anterior.

Una cabecera guarda el número de páginas en un byte. La cola de la última
página indica los bytes válidos, con cero para una página completa. Dos
contadores permiten consultar el uso sin recorrer hasta 128 posiciones.
Comparando el símbolo `espacios` en ambos `build/x86/kernel.elf` normales,
los cuatro espacios pasan de 5392 a 3872 bytes en total. El tamaño de BSS
pasa de 33369 a 31849 bytes. No se midió la velocidad de ejecución.

## Ampliación de la consulta de regiones

Alcance adicional tras la regresión de límites en el runtime. Se reserva
la operación 3 de INT 81h/29 para consultar la capacidad fija del proceso
actual. Se mantienen las operaciones 0, 1 y 2, sus argumentos y resultados.
El runtime anterior permitía que el perfil de 16 KiB intentara leer o
escribir en 0x406000, que es válida para el de 96 KiB. La MMU bloqueaba
el acceso con el vector 14. El nuevo runtime rechaza estas direcciones
con salida 1. Dentro del perfil, una página ausente sigue provocando
el fallo contenido de página.

El arranque de los programas recompilados consulta una vez la capacidad
en páginas (4, 24 o 128) y guarda el resultado en la pila privada, reservando
16 bytes para mantener la alineación. Una cuota menor limita la cantidad
de páginas sin cambiar el intervalo virtual. El kernel valida sus propios
mapas y permisos independientemente de esa copia de usuario. Los binarios
anteriores conservan el runtime que llevaban al compilarlos. En un kernel
anterior que desconoce la consulta se mantiene la validación de 0.0.58.

## Contrato interno

- La reserva adquiere en un lote los datos, las hojas ausentes y el directorio
  adicional de PAE si hace falta. La cuota del programa cuenta solo datos.
  La primera hoja cubre 32 páginas y la segunda 96. El límite es `0x40400000`.
- Al recortar se comprueban huecos y retenciones de IPC. La variante interna
  `nxk_paginas_liberar_mapeadas` valida el lote de marcos antes de ejecutar
  una retirada síncrona sin reentrada ni operaciones falibles. Después borra
  y devuelve el lote. Una validación fallida deja intactas las traducciones.
- Al desaparecer la última página de una hoja se retira la hoja completa.
  PAE devuelve su directorio adicional al retirar ambas. Si cambia la
  estructura activa se recarga CR3. Los cambios individuales de permisos
  o de páginas mantienen la invalidación local por dirección.
- Solo una CPU x86. Antes de SMP hacen falta exclusión mutua y confirmación
  de invalidaciones en las demás CPU. Código y pila siguen en 4 KiB cada uno.
  El perfil ampliado de código y pila requiere revisar el contrato del
  cargador y los segmentos de usuario. x64 conserva su ruta de arranque.

## Validación en QEMU

- `test.ps1 -Architecture x86 -MemoryMatrix -Uefi` pasó ocho arranques BIOS
  con 32, 64, 128 y 1024 MiB en clásico y PAE, ocho casos de límites E820,
  autopruebas UEFI IA32 y consola a 64 y 1024 MiB. Se rechazó una imagen
  corrupta. Pasaron también los ensayos host de ATA, persistencia y NXFS.
- Las autopruebas reservan 128 regiones vecinas, verifican sus límites y
  destruyen el espacio conservando solo la hoja superior. A 32 MiB se fuerza
  falta de marcos al reservar la primera hoja y al crecer hacia la segunda.
  Se comprueban saldo, longitud, datos y ausencia de mapeos parciales.
- `test.ps1 -Architecture x64 -MemoryMiB 64 -Uefi` pasó BIOS, UEFI x64,
  GOP, teclado sin COM1, consola serie sin GOP y rechazo de imagen corrupta.

- `lenguaje/pruebas_memoria_privada.py` pasó en ambos modos con la imagen
  x86 normal a 32 MiB. Incluye regiones de 16 KiB, carga de 70 000 bytes con
  el perfil de 96 KiB y aislamiento de dos procesos con 512 KiB cada uno.
  Se comprobó también una cuota reducida a una página con datos en la
  segunda hoja y retirada de la primera.
- `lenguaje/pruebas_memoria_procesos.py` detectó el acceso a 0x406000 antes
  de corregir el runtime. Tras la corrección pasó en clásico y PAE, con
  casos nuevos para cruces entre perfiles. En PAE pasaron también
  `pruebas_cuotas_procesos.py` y `pruebas_proteccion_procesos.py`.
- Pasaron las pruebas de compilador de memoria, cuotas, protección y búferes.
  El ejemplo NXE2 de ventana extendida compilado con 0.0.58 terminó con
  salida 58 en 0.0.59 y el nuevo terminó con la misma salida en 0.0.58.

Las pruebas virtuales no certifican la ASUS física ni Secure Boot.
