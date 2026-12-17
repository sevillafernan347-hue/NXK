# Regiones privadas de tamaño variable

Base 2b6d177. Rama kernel/memoria-regiones-v057. Se añade una API de
regiones de datos medidas en bytes para procesos CPL3 x86, accesible por
el servicio nuevo INT 81h/29 y el compilador NEXTRY. La cabecera NXE2,
la ventana privada y las cuotas de 4 y 24 páginas se conservan.

El crecimiento debe mantener la dirección base, la parte ya inicializada
y los permisos existentes. Consume páginas físicas bajo demanda. El
encogimiento devuelve páginas y limpia la cola parcial. El tamaño cero
libera la región. La API de páginas antigua conserva sus reservas y
rechaza liberar un rango que atraviese una región administrada por bytes.

Archivos previstos: espacios privados, despacho de servicios, runtime
NEXTRY, ejemplo y pruebas NXE2, versión y documentación.

## Contrato desde NEXTRY

- `reservar_region(bytes)` devuelve la base o cero. La reserva es válida hasta
  la cuota de datos del proceso. Las páginas iniciales son RW y están en cero.
- `tamano_region(base)` devuelve la longitud lógica en bytes. Devuelve cero si
  la base exacta ya no corresponde a una región propia.
- `redimensionar_region(base, bytes)` devuelve cero al aplicar el cambio.
  El tamaño cero libera la región. El crecimiento requiere páginas virtuales
  libres justo después de la región. Las páginas físicas pueden estar dispersas.
- Si la operación se rechaza, el tamaño, los datos y los permisos se conservan.
  Los errores de redimensionado son -1 para entradas inválidas, -2 para cuota
  insuficiente o crecimiento bloqueado, -3 para un contexto incorrecto,
  -4 para un fallo del asignador físico y -5 para una página retenida por E/S
  o por una espera IPC.
- Las llamadas al kernel comprueban el límite en bytes de la última página.
  La CPU aplica protección por página de 4 KiB. Un acceso directo de la
  aplicación a su propia página puede alcanzar su relleno. El kernel borra
  el relleno que podría reaparecer al ampliar la región.

La cuota es de 16 KiB por defecto y 96 KiB con `proceso cargar-amplio`.
Los permisos RO/RW se mantienen por página. Los datos siguen marcados NX
cuando la CPU y el modo PAE permiten esa protección. El ejemplo se ejecuta
como NXE2 gestionado.
[Programa de ejemplo](lenguaje/ejemplos/region_privada.nxf).

El asignador de tramos recorre ahora la ventana de datos una vez al buscar
páginas consecutivas. Las regiones pueden coexistir con las reservas por páginas.
Cada espacio adquiere 144 bytes de metadatos estáticos para longitudes y colas.
La API de regiones está disponible para CPL3 x86. El puente de memoria sigue
en C y la interfaz utilizable por aplicaciones forma parte de NEXTRY.

## Resultados

- Dos aplicaciones NXE2 en QEMU de 32 MiB pasaron con paginación clásica y
  PAE con NX. El ejemplo comprueba aislamiento, crecimiento bloqueado por
  regiones vecinas, límites de búfer, permisos RO, puesta a cero y devolución
  de páginas. Las dos máquinas recuperaron 6.112 páginas libres.
- La autoprueba del kernel comprobó que reducir una región con una salida
  IPC retenida falla sin cambiar su longitud. Tras retirar la espera pudo
  recortarla y liberar toda la región.
- Pasaron la prueba existente del perfil de 96 KiB, la lectura de 70.000 bytes
  desde NXFS2 y 13 comprobaciones existentes del compilador de memoria.
- Pasaron los ocho arranques BIOS x86 a 32, 64, 128 y 1024 MiB, E820 y la
  autoprueba UEFI IA32. BIOS x64 y las pruebas de arranque UEFI x64 con y sin
  GOP también pasaron. UEFI IA32 y x64 llegaron a la consola con 64 MiB y 1 GiB.
