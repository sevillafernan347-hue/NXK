# Core de proteccion privada

Base ac7a1ac. Tarea: implementar el contrato aprobado por integracion en
ENTREGA-PROTECCION-PAGINAS.md de la copia principal. Archivos previstos:
lib/espacios.h y kernel/espacios.c. No modifica ABI NXE ni mapas virtuales.

Tras revision con integracion, las marcas RO ocupan un bitmap uint16 global:
un bit por pagina de cada uno de los cuatro slots. No mezcla direcciones
fisicas y permisos ni amplia las estructuras publicas. Las PTE se reconstruyen
desde estos metadatos al activar; cada reserva nueva limpia su bit y queda RW.

Validacion local: build.ps1 x86 normal compila con -Werror,77836B.
test.ps1 x64 supera arranque64MiB y reconstruye imagen normal24584B.
git diff --check limpio. La matriz x86 no pudo arrancar la imagenTEST:
el enlace con -Os cruza el limite128KiB. Integracion aplicara -Oz a la imagen
de pruebas completa y ejecutara la matriz con el contrato y pruebas integrados.
No se alteraron limites del cargador ni se retiraron aserciones.

Prueba interna nueva: escritura kernel cruzada RW/RO rechazada sin cambiar
la mitad RW; lectura conservada, consulta con salida intacta al error,
rechazo atomico de hueco/bandera, PTE RO tras activar, contexto ajeno
rechazado, reapertura y reciclaje en cero/RW. Destruir un espacio RO conserva
la prueba de recuperacion de paginas. Estas aserciones esperan ejecucion x86.
