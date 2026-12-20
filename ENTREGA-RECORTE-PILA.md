# NXK 0.0.62 · Recuperación de pila en ejecución

Base `c40f269`. Rama `kernel/memoria-recorte-v062`. Se conserva el formato
NXE3 dinámico de 0.0.61. El recorte es voluntario. Una cesión de CPU no
indica que las variables de una función hayan dejado de estar vivas.

## Uso desde NEXTRY

```powershell
.\compilar-usuario.ps1 -PilaDinamica -Fuente lenguaje/ejemplos/recorte_pila.nxf -Salida build/corto.nxe
```

Tras incluir `corto.nxe` en NXFS, usar `volumen montar` y
`proceso cargar-extendido corto.nxe`. Ejecutar `proceso paso ID` dos veces
con el identificador recibido. El ejemplo cabe en una página, devuelve
cero al recortar y termina con 58. `usuario listar` muestra la ocupación
actual y `proceso liberar ID` devuelve el resto.

Usar `entero paginas = recortar_pila()` tras regresar de una función que
usó mucha pila. Al hacerlo, el proceso declara descartables los datos de
las páginas completas bajo su pila activa. Ningún puntero a esos datos
debe usarse después. Guardar datos persistentes en una región privada.

## Contrato y orden de devolución

1. INT 81h con EAX=29, EBX=4 y ECX=EDX=0. El puente C toma el ESP del
   marco de la CPU. Valida los selectores, el espacio activo y su raíz.
   El retorno es el número de páginas devueltas (0 a 15) o `0xffffffff`
   si la petición se rechaza, incluso en los perfiles de pila fija.
2. Conservar el intervalo desde ESP menos 32 bytes hasta el tope, con
   al menos una página. Redondear hacia abajo a 4096 bytes. Comprobar la
   tabla privada, los marcos, sus permisos y las retenciones del proceso.
3. Validar el lote físico completo bajo el cerrojo. Retirar las entradas
   de página e invalidar la TLB local antes de borrar el contenido y
   publicar los marcos libres. Las guardas permanentes se mantienen.
4. La siguiente ampliación exige una escritura contigua válida igual
   que en 0.0.61. El proceso recibe páginas limpias.

## Preparación para varias CPU

El asignador usa un cerrojo de 32 bits con intercambio atómico, espera
con `pause` y liberación con orden de publicación. En el núcleo guarda
el estado de interrupciones locales, las deshabilita antes de adquirir y
restaura IF si estaba activo, también en errores. Cubre los mapas físicos,
la pista de búsqueda, los contadores y el diagnóstico. La retirada de un
lote no puede volver a llamar al asignador ni dormir.

La ejecución de procesos sigue en una CPU. La raíz activa requiere un
único propietario. Antes de habilitar SMP se necesitan control de vida de
los espacios, estado por CPU y confirmación de invalidaciones remotas
antes de reutilizar marcos. Queda medir la latencia de las secciones con
interrupciones bloqueadas durante borrados grandes y diagnósticos.

## Pruebas realizadas

- `.\test.ps1 -Architecture x86 -MemoryMatrix -Uefi`. Ocho arranques BIOS
  en clásico y PAE+NX con 32, 64, 128 y 1024 MiB y ocho límites E820 con
  respuestas esperadas. UEFI IA32 con autoprueba de devolución y crecimiento.
  Consola con 64 y 1024 MiB y rechazo de la imagen dañada.
- `.\test.ps1 -Architecture x64 -Uefi`. BIOS en modo largo, UEFI x64,
  imagen dañada rechazada, GOP, teclado sin COM1 y consola serie sin GOP.
  Las pruebas de x64 cubren el arranque. El recorte se ejecuta en x86.
- `lenguaje/pruebas_pila_dinamica.py`. Dos procesos pasaron de 16 a 4,
  3, 1 y 16 páginas. Se comprobaron los límites de 31 y 32 bytes, el
  rechazo de argumentos inválidos y pilas fijas, la lectura fallida
  inmediatamente después del recorte y el contenido limpio al volver a
  crecer. Una función compilada con 24 KiB locales mantuvo sus siete
  páginas mientras estaba activa, devolvió seis al regresar y terminó con
  123. El caso de 72 KiB llegó a la guarda inferior.
- Regresión de ventana extendida, regiones, datos amplios y pilas fijas
  en ambos modos. Memoria, protección de procesos y dependencias IPC con
  PAE+NX. Pasaron 77 pruebas del compilador y cuatro de empaquetado NXE.
- `lenguaje/pruebas_paginas_hilos.py`. Diez ejecuciones consecutivas con
  seis hilos nativos de Windows y 7200 ciclos por ejecución. Reservas
  individuales, bloques, listas, rechazo de duplicados y diagnóstico.
  En cada ejecución se recuperaron los 64 marcos. Se compiló el asignador
  real con mapas en memoria del proceso anfitrión y sin instrucciones
  privilegiadas. Esta prueba no ejecuta NXK en varias CPU.

Implementación propia sobre el código de NXK con el compilador, Zig, QEMU
y firmware ya usados por el proyecto. Sin dependencias externas nuevas.
Sin validación en hardware físico.
