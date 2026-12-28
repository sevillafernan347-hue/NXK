# NXK 0.0.71 · Excepciones en modo largo

Base aae2344. Rama kernel/excepciones-x64-v071. Integración de Codex.

Contrato interno entre kernel/excepciones64.S, kernel/excepciones64.c y
lib/excepciones64.h. Instalar IDT, GDT, TSS y cinco pilas IST en la imagen
del BSP antes de proteger la memoria. Conservar selectores de entrada
BIOS y UEFI. Usar guardas en la BSS y en la base de la pila de arranque.
Normalizar el marco de 64 bits con vector y error. Solo las autopruebas
pueden retornar de excepciones previstas. Sin cambios a NXE ni a x86.
Integración en kernel/main.c, kernel/excepciones.c, kernel/paginacion.c,
build.ps1, test.ps1, lenguaje/pruebas_arranque_uefi.py, pruebas, versión y
documentación. Referencia técnica de arquitectura en el volumen 3 del
[manual de Intel](https://www.intel.com/content/www/us/en/developer/articles/technical/intel-sdm.html).
No se incorpora código ni dependencias externas.

## Comportamiento

BIOS conserva CS 0x18 y UEFI CS 0x08. Se instala una GDT con ambos
selectores, el de datos y el descriptor de TSS. Tras cargar TR, la página
que contiene GDT, IDT y TSS queda protegida por CR0.WP y, si existe, NX.
Se instalan puertas de interrupción de privilegio cero para los vectores
0..31. Las interrupciones externas permanecen desactivadas.

| IST | Casos |
| --- | --- |
| 1 | Excepciones ordinarias |
| 2 | Fallo de página |
| 3 | Doble fallo |
| 4 | Interrupción no enmascarable |
| 5 | Error de máquina |

Cada IST usa 8 KiB por encima de su guarda de 4 KiB. Otra guarda protege
la base de la pila normal. El puente guarda los 15 registros generales
distintos de RSP y entrega a C un marco de 176 bytes con vector, error,
RIP, CS, RFLAGS, RSP y SS. Captura CR2 antes de llamar al manejador.
El diagnóstico fatal evita reentrar en la consola si falla el informe.
La imagen ordinaria se detiene y carece de la vía de retorno de prueba.

Las sondas se compilan solo con `NXK_TEST`. La recuperación exige el orden,
vector, error, RIP, CS, registro testigo, posición en la IST y, ante fallo
de página, CR2 esperados. Se comprueban INT3, instrucción inválida,
selector inválido, página nula, escritura sobre texto, agotamiento de pila,
escritura sobre la IDT y, con NX, ejecución prohibida en el heap.
El retorno por IRETQ queda limitado a estas sondas.

## Límites

`salud` comprueba descriptores, pilas y mapa del BSP. No se ha probado la
entrega real de doble fallo, NMI ni error de máquina. No hay IRQ externas,
recuperación de procesos x64 ni pilas de otras CPU en esta variante.
Una guarda protege su página y no impide saltos por encima de ella.
Los puentes C y ASM se conservan hasta disponer de estructuras empaquetadas,
registros de 64 bits, LTR, LIDT e IRETQ en la cadena NEXTRY.

## Validación en QEMU

- `test.ps1 -Architecture x64 -MemoryMatrix -Uefi` pasó BIOS con 32, 64,
  128 y 1024 MiB, autoprueba UEFI con 64 MiB y consolas UEFI con 64 y
  1024 MiB. Pasaron la comparación de pantalla GOP, el teclado sin COM1,
  la consola serie sin GOP y el rechazo de carga dañada.
- Pasaron las siete sondas sin NX y las ocho con NX. La consola normal
  verificó seis guardas con 32 MiB sin NX y 1152 MiB con NX.
- En la imagen separada de fallo 314, BIOS y UEFI notificaron el vector
  14, error 2, RSP 0x81000 y CR2 0x80ff8. La salida de prueba de QEMU
  fue 37 sin volver a consola. El ELF ordinario no incluye nxk_sondas64.
- `test.ps1 -Architecture x86 -MemoryMatrix -Uefi` pasó los ocho perfiles
  BIOS, límites E820, UEFI IA32 y el laboratorio de 21 escenarios SMP.
  Sin validación física.
