# Protección de ejecución por página en x86

Rama `kernel/paginacion-nx-v045`, base `e665d29`. Alcance: inicialización de
paginación, mapas privados, rutas CPL3, diagnóstico y pruebas.

## Contrato

Arranque BIOS x86 de 32 bits. Cuando el procesador anuncia PAE, MSR y NX,
el kernel activa PAE y NXE en el primer encendido de la paginación. Los
procesadores que carecen de esas capacidades usan la paginación clásica.
Ambos modos conservan CR3 del kernel, las direcciones de la ABI NXE2 y un
mapa supervisor de identidad hasta 1 GiB. Los espacios privados conservan
tres páginas de tablas, una de código y una de pila, más sus datos opcionales.

En PAE, la página de código de CPL3 admite ejecución y lectura. Pila y
datos llevan NX, incluso si los datos se vuelven de solo lectura. Se conserva
el límite del segmento CS en ambos modos. Las tablas se instalan antes de
publicar el espacio y las entradas modificadas invalidan su traducción.
La política de las regiones de laboratorio usadas por el kernel sigue
siendo independiente de las páginas CPL3.

La raíz del kernel se mantiene en 0x200000. PAE usa tres tablas de 4 KiB
para mapear los primeros 6 MiB y entradas de 2 MiB, supervisoras y NX,
para el resto del GiB. Conserva el requisito histórico de RAM E820 para
la región reservada. PAE se usa para habilitar NX con las direcciones
actuales de 32 bits. La memoria asignable sigue limitada a 1 GiB.

`mem` muestra el modo. `test.ps1 -Architecture x86 -MemoryMatrix` prueba
la misma imagen con y sin PAE/NX. `-X86Paging Legacy` o `-X86Paging Pae`
seleccionan una sola ruta.

Referencia técnica para el puente C: capítulo 4 del [manual IA-32 de Intel](https://cdrdv2-public.intel.com/922486/325384-092-sdm-vol-3abcd.pdf).

## Pruebas

- La matriz BIOS x86 arrancó con 32, 64, 128 y 1024 MiB en cada modo.
  Los modelos QEMU Atom N270 y Pentium III también pasaron con 64 MiB.
  La regresión x64 pasó con 64 MiB.
- `lenguaje/pruebas_excepciones.py --nx` confirmó que QEMU generó un
  fallo de página de ejecución al iniciar código CPL3 en una página
  presente marcada NX. La dirección del fallo coincidió con la primera
  instrucción del programa.
- En ambos modos también pasaron la transición CPL3 a CPL0 y los rechazos
  de una instrucción privilegiada y una escritura en código supervisor.
- Con PAE activo pasaron las pruebas de procesos, permisos de páginas,
  búferes y lecturas NXFS diferidas. Las pruebas internas comprobaron
  CR4/EFER, aislamiento y reutilización de páginas físicas fragmentadas.

Falta verificar esta entrega en la ASUS física.
