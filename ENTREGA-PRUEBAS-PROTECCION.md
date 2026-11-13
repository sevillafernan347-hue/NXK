# Pruebas externas de proteccion de memoria

Base ac7a1ac, rama pruebas/proteccion-v026. Archivo previsto:
lenguaje/pruebas_proteccion_procesos.py. Contrato aprobado por integracion
en ENTREGA-PROTECCION-PAGINAS.md antes de implementar.

La prueba reutiliza Codigo/Maquina y solo crea discos NXFS nuevos con snapshots.
No modifica fuentes del kernel ni construye imagenes mientras otra tarea compila.
Se verificaran rangos, CPU, lectura/escritura de servicios, buffers IPC retenidos,
consola, NEXTRY, aislamiento y recuperacion de recursos.

Ejecucion completada el12 de noviembre de2026 contra la imagen normal
integrada en main: tools/python/python.exe lenguaje/pruebas_proteccion_procesos.py,
salida0 y marcador PROTECCION OK. No se modifico el script despues de ejecutar.

Dos instancias QEMU qemu32 con32MiB y discos snapshot verificaron:
- Rangos y consultas invalidas; rechazo atomico ante huecos y limites.
- RO persistente tras ceder; PF14/error7/direccion00402000 por escritura CPU.
- Reabrir RW, aislamiento entre procesos y reservas nuevas RW en cero.
- Leer datos RO para salida/guardado; escritura FS rechazada sin copia parcial.
- Recepcion con destino RO rechazada sin consumir mensaje; FIN sin efectos.
- Retenciones de recepcion/FIN en dos paginas, con una tercera pagina anterior
  no retenida: el rechazo del rango conserva tambien el primer permiso.
- Retencion LISTO tras plazo, conservar RW, cancelacion y retirada de referencias.
- Consola positiva y negativa, argumentos incompletos/exceso/overflow, ID obsoleto.
- Ejemplo NEXTRY real, servicios ausentes en ruta legacy y error del runtime.
- Heap, paginas y discos originales recuperados/intactos; procesos de prueba cerrados.
