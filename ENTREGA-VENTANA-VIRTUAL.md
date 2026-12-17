# Ventana privada con varias tablas

Base c31a69f. Rama `kernel/memoria-tablas-v058`.

NXK 0.0.58 añade el perfil optativo `proceso cargar-extendido nombre.nxe`,
con una cuota de **128 páginas de datos (512 KiB)**. La ventana empieza en
`0x403e0000` y termina antes de `0x40460000`. Cruza `0x40400000`, que es un
límite de tabla tanto con paginación clásica como con PAE. Al colocarla por
encima del primer GiB, se preservan los alias físicos que el kernel usa para
acceder a las páginas de los procesos.

El código y la pila conservan sus direcciones y ocupan una página cada uno.
Los perfiles de 16 y 96 KiB siguen usando datos a partir de `0x402000`.
El formato NXE2 y los números de servicio siguen siendo los mismos. Para
trabajar con punteros de la ventana alta desde NEXTRY, se usa el runtime de
esta versión al compilar la aplicación.

## Coste y protección

| Perfil | Páginas base en clásico | Páginas base con PAE | Datos máximos |
| --- | ---: | ---: | ---: |
| Normal | 4 | 5 | 4 páginas |
| Amplio | 4 | 5 | 24 páginas |
| Extendido | 6 | 8 | 128 páginas |

La creación adquiere todas las páginas base en un lote. PAE emplea un
directorio adicional para la ventana en el segundo GiB. Las páginas de
datos se asignan bajo demanda. La destrucción valida y devuelve hasta
136 marcos juntos. Las regiones pueden crecer o reducirse a través de la
frontera de tabla. Los huecos de la ventana alta están ausentes y los
permisos se comprueban en cada página. PAE conserva NX en ambas tablas.

Las tablas del perfil extendido se instalan al crear el proceso. Los
metadatos estáticos permiten contabilizar hasta 128 páginas por cada uno de
los cuatro espacios. Este cambio amplía el perfil CPL3 x86.

## Ejemplo

Compilar una aplicación NXE2 con `compilar-usuario.ps1`, agregarla a la imagen
NXFS y montarla en NXK. El ejemplo amplía una región de 128 a 512 KiB, escribe
a ambos lados del límite de tabla, aplica RO, reduce la región y comprueba
que las páginas que recupera están en cero.
[Ejemplo NEXTRY](lenguaje/ejemplos/ventana_extendida.nxf).

## Pruebas ejecutadas

- `test.ps1 -Architecture x86 -MemoryMatrix -Uefi` pasó ocho arranques BIOS,
  a 32, 64, 128 y 1024 MiB, con paginación clásica y PAE. Pasaron los casos
  E820 y el arranque UEFI IA32 a 64 MiB y 1 GiB. Las autopruebas comprobaron
  que los respaldos usan dos tablas distintas, que ambas conservan NX con
  PAE y que el recorte retira la traducción de la segunda tabla. Frente a
  memoria física insuficiente, la creación mantuvo el contador y el slot.
- `test.ps1 -Architecture x64 -MemoryMiB 64 -Uefi` pasó BIOS x64 y UEFI x64,
  incluida la consola GOP, el teclado sin COM1 y el arranque con consola serie.
- `lenguaje/pruebas_ventana_extendida.py` pasó a 32 MiB en clásico y PAE.
  Dos procesos conservaron datos distintos en las mismas direcciones
  virtuales, devolvieron los 128 marcos cada uno y recuperaron el nivel de
  memoria libre inicial. También pasaron los ejemplos de regiones de 16 KiB
  y datos amplios de 96 KiB.
- Se ejecutó un NXE2 compilado con NXK 0.0.57 en el perfil normal de 0.0.58.
