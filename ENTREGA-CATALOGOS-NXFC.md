# Catálogos recuperables NXFC1

Base `4941710`, rama `kernel/nxfs-catalogos-v054`. Diseño propio basado en el lector y
el empaquetador NXFS2 del proyecto. La implementación añade un formato optativo de solo lectura
para BIOS x86, con una firma distinta de las imágenes NXFS y de NXPD1.

## Contrato propuesto antes de la implementación

- Sector de 512 bytes, enteros de 32 bits en orden little endian. LBA 0 lleva la firma
  ASCII NXFC, versión 1 en +4 y número exacto de sectores del disco en +8.
  Bytes 12..507 a cero. Los últimos cuatro bytes contienen FNV-1a de los primeros 508,
  igual que en los dos sectores de catálogo. Se necesitan al menos tres sectores.
- LBA 1 y 2 contienen catálogos independientes con firma NXCB, versión de las entradas
  NXFS2 en +4, cantidad en +8 y generación sin signo de 32 bits en +12 (1..4294967295).
  Las ocho entradas y sus índices de huellas siguen NXFS2. Datos e índices empiezan
  a partir de LBA 3. Cada catálogo se valida entero antes de compararlo.
- Se elige la generación válida mayor sin aritmética circular. Un empate entre
  generaciones válidas impide el montaje. Si solo uno es válido se permite leer y
  se informa si el otro dio error de E/S o tenía estructura inválida.
- La selección no verifica por anticipado el contenido de archivos. Las lecturas
  mantienen la comprobación NXFS2. Ambas generaciones pueden referirse a los mismos
  datos inmutables. El formato permite un catálogo vacío.
- Un montaje fallido retira el catálogo anterior. Consultar el estado no usa ATA.
  Esta etapa no actualiza catálogos desde el kernel.

Archivos previstos: `kernel/volumen.c`, `lib/volumen.h`, consola x86, empaquetador
`lenguaje/crear_volumen.py`, pruebas de volumen host y QEMU, versión y documentación.

## Recuperación manual propuesta

Si ambos catálogos son válidos y tienen generaciones distintas, la consola permite
montar expresamente el anterior. Esto permite recuperar un archivo cuya versión
reciente tenga datos dañados. Se valida la lectura en el catálogo escogido.
Cuando solo sobrevive un catálogo, se puede montar por la vía normal. La
operación manual requiere conocer el orden de dos generaciones válidas.
El empaquetador permite incluir archivos anteriores distintos en la imagen nueva.

## Uso

Desde la raíz del repositorio, este comando crea un disco nuevo con dos versiones
del mismo archivo. Las entradas `--archivo` y `--anterior` se pueden repetir.

```powershell
.\tools\python\python.exe lenguaje\crear_volumen.py build\catalogos.img --catalogo-doble --archivo texto.txt=README.md --anterior texto.txt=PLAN-8-SESIONES.md
```

Conecta la imagen como esclavo del IDE primario de la VM x86. Después ejecuta estas órdenes en NXK.

```text
volumen montar
volumen leer texto.txt
volumen montar anterior
volumen leer texto.txt
volumen montar
```

Si se omite `--anterior`, ambos catálogos apuntan a los mismos datos. Si se
proporcionan archivos anteriores, el creador reserva extensiones separadas y
comprueba el límite total de 128 MiB. El empaquetador abre la salida en modo
exclusivo. Los volúmenes NXFS1 y NXFS2 se siguen creando por defecto.

La cabecera de identificación en LBA 0 es única y debe estar íntegra. Los fallos
permanentes del canal ATA pueden alcanzar ambos catálogos. Las huellas detectan
corrupción accidental. La recuperación de contenido requiere que sus propios
sectores y su índice sean legibles.

La lectura y el montaje siguen en el puente C de almacenamiento. El formato
reutiliza las entradas, los índices y la verificación NXFS2 del repositorio.
El siguiente paso es asignar extensiones nuevas y probar la publicación de un
catálogo desde NXK frente a interrupciones de energía y confirmaciones inciertas.

## Verificación de 0.0.54

Pasaron los ocho arranques BIOS x86 en QEMU con 32, 64, 128 y 1024 MiB en
paginación clásica y PAE, el arranque x64 con 64 MiB y las regresiones host.
La consola pasó 29 casos, incluidos dos errores ATA inyectados con blkdebug.
La prueba CPL3 leyó ambas generaciones y el proceso NXFS2 leyó 70.000 bytes.
VirtualBox con IDE PIIX4 y 64 MiB leyó los 70.000 bytes de la generación actual
y el contenido de la anterior. Once imágenes NXFS1/2 coincidieron byte por byte
con el empaquetador de la versión anterior.
