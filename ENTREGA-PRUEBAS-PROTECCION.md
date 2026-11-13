# Pruebas externas de proteccion de memoria

Base ac7a1ac, rama pruebas/proteccion-v026. Archivo previsto:
lenguaje/pruebas_proteccion_procesos.py. Contrato aprobado por integracion
en ENTREGA-PROTECCION-PAGINAS.md antes de implementar.

La prueba reutiliza Codigo/Maquina y solo crea discos NXFS nuevos con snapshots.
No modifica fuentes del kernel ni construye imagenes mientras otra tarea compila.
Se verificaran rangos, CPU, lectura/escritura de servicios, buffers IPC retenidos,
consola, NEXTRY, aislamiento y recuperacion de recursos.

Estado inicial: pendiente de imagen normal integrada v0.0.26 para ejecutar.
