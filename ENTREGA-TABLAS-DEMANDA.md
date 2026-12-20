# Tablas privadas bajo demanda

Base 16b1110. Rama kernel/memoria-demanda-v059.

Alcance previsto en kernel/espacios.c, kernel/paginacion.c y lib/paginacion.h.
En kernel/paginas.c y lib/paginas.h se añade una variante interna de
liberación con retirada de mapeos entre la validación y el borrado.
Actualizar la prueba de fragmentación, el ejemplo y la prueba de ventana
extendida, lib/version.h y los documentos de estado y memoria.

Contrato interno propuesto para una CPU x86. Publicar juntas las dos hojas
opcionales de datos y su directorio PAE al cambiar la topología, incluso en
el mapa activo. Retirar las traducciones antes de devolver los marcos.
Conservar las direcciones, las cuotas, NXE2 y los servicios de usuario.
