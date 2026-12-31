# NXK 0.0.75 · Reparto x64
Base 370d5e7. Rama kernel/smp-v075. Contrato interno de Codex.
Hasta ocho procesos y ocho CPU. Cada AP recibe un bloque privado con
guardas, tablas y buzón de un solo productor. El BSP espera la ronda
completa antes de reutilizar procesos.

## Cómo observar el reparto

```powershell
.\build.ps1 -Architecture x64
.\run.ps1 -Architecture x64 -Procesadores 8
```

En la consola de NXK escribe `cpu iniciar`. Ejecuta `proceso crear 5` ocho
veces. Con `proceso ejecutar 8` y `proceso listar` se ve un turno por CPU.
Después usa `proceso ejecutar`, `proceso listar` y `cpu` para consultar
resultados y turnos de cada AP. `proceso limpiar` devuelve las 56 páginas
de los ocho procesos. `salud` conserva las páginas del equipo de CPU.

## Contratos y límites

Se amplían los puentes C de NXK y se reutiliza el trampolín x64 existente.
Sin dependencias externas nuevas. El BSP arranca los AP en serie, con un
destino físico por vez. Los trabajadores solo se admiten tras confirmar sus
pulsos. La consulta CPU de INT 49 devuelve el índice lógico de 0 a 7.
Las ranuras de procesos tienen PID con generación. En cada ronda el BSP
recorre como máximo una vez las ocho ranuras antes de publicar trabajos.
Cada trabajador confirma la restauración de CR3 antes de la ronda siguiente.
El presupuesto cuenta eventos entre todas las CPU. Si se agota, la siguiente
orden conserva el cursor.

Se requiere xAPIC y RAM contigua alineada a 2 MiB. Las reservas de cada AP
son permanentes, incluso ante inicio parcial para evitar la reutilización
de pilas de AP tardíos. Con siete secundarios son 189 páginas (756 KiB).
Se conserva una CPU si no se inicia ningún AP. Por encima de ocho CPU
se limita la admisión. No hay desconexión en caliente ni recuperación
de un AP bloqueado. No se ha medido aceleración ni probado hardware real.

## Resultados en QEMU

- `.\test.ps1 -Architecture x64 -MemoryMatrix -Uefi` pasó BIOS a 32, 64,
  128 y 1024 MiB, UEFI, GOP, casos sin NX o PIT y fallos de guarda.
  Aplicaciones con BIOS de 1, 2, 8 y 9 CPU y UEFI de 4 y 8. Con nueve
  se activaron ocho. Se comprobó la reserva por AP y el retorno de la
  memoria de usuario, el rechazo del noveno proceso, los presupuestos
  de ocho y tres eventos y los ocho resultados privados.
- La prueba adicional `probar(3)` de `lenguaje/pruebas_apps_x64.py` pasó
  con BIOS y reparto desigual.
- `.\test.ps1 -Architecture x86 -Uefi` pasó BIOS clásica y PAE de 64 MiB,
  autoprueba UEFI IA32, consola y rechazo de imagen dañada.
