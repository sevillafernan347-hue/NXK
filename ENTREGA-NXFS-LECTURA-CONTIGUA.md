# Lectura contigua de NXFS2

Base `e18105f`, rama `kernel/nxfs-mutaciones-v048`. La aplicación recibe un
máximo de 256 bytes por llamada y ATA lee sectores de 512. El objetivo es usar
ambas mitades del sector ya verificado entre peticiones consecutivas del mismo
proceso, archivo y revisión. Se conservan las dos áreas de transferencia que ya
usa el lector y la ABI de NXE2.

Archivos previstos: controlador `kernel/volumen.c`, pruebas de volumen con
disco simulado, prueba de proceso en QEMU y registro de resultados. Las pruebas
cuentan transferencias de datos, verifican el contenido y cubren el cambio
de lector, el fin de archivo, los errores y el cruce de sectores de índice.

## Resultados

- El kernel arrancó en QEMU x86 con paginación clásica y PAE a 32, 64, 128
  y 1.024 MiB. Los límites de las reservas E820 produjeron los rechazos y
  arranques previstos. La regresión x64 arrancó con 64 MiB.
- En un archivo de 70.000 bytes leído en tramos de 256, el controlador pidió
  274 sectores de datos en la base y 137 en esta rama. Se contó cada lectura
  de datos en el mismo disco simulado. La medida excluye el índice y no mide
  tiempo. Una petición por otro proceso o revisión exige una lectura nueva.
- La prueba de cabecera recorre 4.096 cambios individuales de bit y 1.024
  combinaciones de semilla fija. El montaje aceptó 198 casos. Una cabecera
  válida aún puede tener datos dañados, por lo que se verifica cada entrada.
  El ejecutable host usa UBSan con trampas. No se pudo validar ASan en Windows.
- En QEMU x86 con 32 MiB un programa NEXTRY leyó los 70.000 bytes en nueve
  presupuestos del planificador de 128 pasos y terminó con salida 0.
  La prueba compara todos los bytes y ejecuta además los diez casos anteriores.
- En VirtualBox 7.2.22, BIOS, IDE PIIX4 y 64 MiB, la consola montó el
  volumen, verificó su índice y sus datos y devolvió el patrón completo.
  La comparación exige un único salto de línea final. Se retiró la VM de
  pruebas del registro de VirtualBox. Sus archivos quedan en `build/`.

Para repetir, ejecutar `test.ps1 -Architecture x86 -MemoryMatrix`, después
`tools/python/python.exe lenguaje/pruebas_usuario_volumen.py` y
`tools/python/python.exe lenguaje/pruebas_nxfs_virtualbox.py`. La última
prueba requiere VirtualBox y la imagen x86 normal. El controlador sigue en
C y la aplicación de prueba se compila con NEXTRY. El próximo hito es admitir
regiones privadas de datos mayores que las cuatro páginas actuales.
