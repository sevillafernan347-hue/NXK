# NXK 0.0.60 · Código multipágina y pila protegida

Base `2d8ea52`. Rama `kernel/memoria-pila-v060`. Implementación propia en
los puentes C del kernel x86 y del runtime, el empaquetador y el enlazador
de aplicaciones de NXK. Sin dependencias nuevas.

## Uso

Desde PowerShell en el repositorio se puede compilar el ejemplo de la
ventana extendida con el nuevo perfil.

```powershell
.\compilar-usuario.ps1 -Nxe3 -Fuente lenguaje/ejemplos/ventana_extendida.nxf -Salida build/ventana.nxe
```

Incluye `ventana.nxe` en el volumen NXFS. Para archivos de más de 4096 bytes
usa NXFS2. El generador `lenguaje/crear_volumen.py` lo elige automáticamente.
En la consola x86 de NXK ejecuta `volumen montar` y
`proceso cargar-extendido ventana.nxe`. Usa `usuario listar` para consultar
el número de páginas de código y pila y las dos guardas del proceso.
Con `proceso paso ID` se avanza un turno y con `proceso liberar ID` se
devuelven los recursos. Sustituye ID por el número que imprime la carga.

## Contrato

| Propiedad | NXE2 por omisión | NXE3 con `-Nxe3` |
| --- | --- | --- |
| Código y constantes | 1 a 4032 bytes | 1 a 16 320 bytes |
| Inicio de código | 0x400000 | 0x400000 |
| Pila | 4 KiB | 16 KiB |
| ESP inicial | 0x402000 | 0x409000 |
| Guardas de pila ausentes | Ninguna específica | 0x404000 y 0x409000 |
| Datos privados | 16, 96 o 512 KiB | 512 KiB |

NXE3 conserva la cabecera de 64 bytes, la arquitectura x86, el desplazamiento
de entrada cero y los servicios de usuario. En el offset 4 cambia la versión
a 3 y en el 24 se declara el máximo conjunto de código y pila, 32768 bytes.
Solo el proceso gestionado del perfil extendido acepta NXE3. La ejecución
síncrona y los demás perfiles continúan aceptando NXE2.

El cargador comprueba cabecera, longitud, campos reservados y huella FNV
del contenido antes de publicar el espacio. La huella detecta alteraciones
accidentales y no acredita la autoría del programa. En archivos grandes
lee por tramos a marcos físicos independientes, ya limpios. Si el último
tramo falla o se agotan los cuatro espacios, devuelve los marcos adquiridos.

CS termina en la última página de código, de solo lectura. La pila RW ocupa
[0x405000, 0x409000) y lleva NX con PAE. El runtime reserva 16 bytes en la
cima para conservar el perfil y la alineación. La reanudación valida EIP y
ESP por espacio. Los servicios verifican los rangos antes de copiar. Las
guardas no consumen marcos y pertenecen al mapa privado. El contador de
`mem` sigue midiendo las guardas del heap del kernel.

El coste con cuatro páginas de código y sin datos es de 10 marcos en
clásico y 11 con PAE. La destrucción admite un lote de hasta 142 marcos
con 128 páginas de datos, dos hojas altas y el directorio PAE adicional.
Una instrucción que accede a una guarda provoca el vector 14 en ese proceso.
Una reserva que salta la guarda sin tocarla requiere comprobaciones
adicionales en el compilador. La pila tiene tamaño fijo y se trabaja con
una CPU. El arranque x64 conserva su alcance anterior.

## Verificación en QEMU

- `test.ps1 -Architecture x86 -MemoryMatrix -Uefi` pasó los ocho arranques BIOS
  de 32, 64, 128 y 1024 MiB en clásico y PAE, los límites E820, la autoprueba
  IA32 y la consola UEFI de 64 y 1024 MiB. Se rechazó una imagen corrupta.
  La marca `NXK: GUARDAS NXE3 OK` exige fallos reales desde CPL3 en ambas
  guardas, validación del contexto, copias entre páginas y devolución del
  espacio con las 128 páginas de datos reservadas.
- `test.ps1 -Architecture x64 -MemoryMiB 64 -Uefi` pasó BIOS y UEFI x64,
  incluidos GOP, PS/2 sin COM1, serie sin GOP y rechazo de corrupción.
- `lenguaje/pruebas_memoria_privada.py` pasó en clásico y PAE. Incluye
  [pruebas NXE3](lenguaje/pruebas_pila_protegida.py) con cuatro procesos,
  un programa NEXTRY de 10 464 bytes de carga, el límite de 16 320 bytes,
  cesión en la cuarta página de código, aislamiento de pilas, protección RO,
  rechazos de formato, un quinto proceso rechazado y saldo final de memoria.
- Pasaron las tres pruebas de `pruebas_nxe_usuario.py`, las regresiones
  `pruebas_memoria_procesos.py` y `pruebas_proteccion_procesos.py` con PAE,
  el caso 414 de transición CPL3 a CPL0 y la ejecución de `ventana.nxe`
  compilado con 0.0.59. Las pruebas virtuales no certifican hardware físico.

La primera imagen de pruebas excedió el límite BIOS. El enlace x86 ahora
descarta funciones sin referencias y conserva explícitamente las raíces de
NEXTRY ASM. Se verificaron símbolos y binarios enlazados. La imagen final
ocupa 114 700 bytes en pruebas y 98 316 en uso normal, por debajo del máximo
de 122 880 bytes.
