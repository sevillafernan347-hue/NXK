# NXK 0.0.61 · Pila dinámica de usuario

Base `34c1b06`, rama `kernel/memoria-pila-v061`. El cambio afecta a procesos
gestionados en x86 de 32 bits. El perfil es opcional para conservar las
pilas fijas de NXE2 y NXE3 y la posición de los datos del runtime.

## Uso

```powershell
.\compilar-usuario.ps1 -PilaDinamica -Fuente lenguaje/ejemplos/ventana_extendida.nxf -Salida build/ejemplo.nxe
```

Incluir `ejemplo.nxe` en el volumen NXFS. En la consola, ejecutar
`volumen montar`, `proceso cargar-extendido ejemplo.nxe` y `usuario listar`.
Usar `proceso paso ID` dos veces con el identificador devuelto. El ejemplo
cede y después termina con código 58. Liberarlo con `proceso liberar ID`.
El programa de ejemplo sirve para comprobar la carga. La prueba
`lenguaje/pruebas_pila_dinamica.py` también genera programas que fuerzan
el crecimiento y los fallos.

## Contrato

| Perfil | Campo de memoria en offset 24 | Pila inicial | Máximo de pila |
| --- | ---: | ---: | ---: |
| NXE2 | 8192 | 4 KiB | 4 KiB |
| NXE3 fijo (`-Nxe3`) | 32768 | 16 KiB | 16 KiB |
| NXE3 dinámico (`-PilaDinamica`) | 81920 | 4 KiB | 64 KiB |

El campo indica la capacidad conjunta de código y pila. El perfil dinámico
mantiene los 16 KiB de imagen NXE3 y la ventana separada de 512 KiB de datos.
La pila desciende desde `0x415000` hasta `0x405000`. Las páginas de
`0x404000` y `0x415000` permanecen ausentes. La asignación inicial ahorra
tres marcos de pila frente al perfil NXE3 fijo. Solo se devuelven al destruir
el espacio, incluidas las páginas que crecieron durante su ejecución.

- El compilador de usuario sondea los marcos grandes de página en página.
  Se usa el compilador Clang de Zig que ya incluye el entorno de NXK.
- La entrada NEXTRY ASM conserva registros y segmentos. El puente C comprueba
  el vector 14, error 6 (escritura de usuario a página ausente), los selectores,
  el proceso activo, CR3 y la página inmediatamente inferior a la pila.
  ESP debe estar en esa página o hasta 32 bytes por encima del borde.
  El acceso puede bajar como máximo 32 bytes desde ESP para admitir PUSHAD.
- Solo después de instalar un marco limpio de 4 KiB con escritura y NX
  cuando hay PAE+NX se actualiza el borde. IRET reintenta la instrucción.
  Un fallo de asignación conserva el mapa anterior. Los demás fallos
  siguen el tratamiento de excepciones existente.
- El proceso puede ceder con ESP en la página contigua antes de escribir.
  Las llamadas que validan búferes solo aceptan páginas ya asignadas.

## Verificación en QEMU

| Prueba | Resultado |
| --- | --- |
| `.\test.ps1 -Architecture x86 -MemoryMatrix -Uefi` | BIOS clásico y PAE+NX con 32, 64, 128 y 1024 MiB. Ocho límites E820 con el resultado esperado. UEFI IA32 con autopruebas, consola y rechazo de imagen alterada. |
| `.\test.ps1 -Architecture x64 -Uefi` | BIOS en modo largo, UEFI x64 con 64 y 1024 MiB, rechazo de imagen alterada, GOP, teclado sin COM1 y consola sin GOP. |
| `lenguaje/pruebas_memoria_privada.py` | Cinco suites en cada modo x86. Dos espacios crecieron por separado de 1 a 2 y 16 páginas. Los seis accesos inválidos se contuvieron sin asignar páginas. |
| Marcos locales compilados | 24 KiB ocuparon siete páginas de pila en total. Con 72 KiB se alcanzó la guarda inferior y el otro proceso completó su ejecución. |
| Autoprueba de pila en x86 | Sin RAM libre se rechazó el crecimiento sin alterar el borde. Tras recuperar RAM se verificaron las 15 ampliaciones y la devolución completa. |
| `pruebas_excepciones.py` | Once casos, incluidos doble fallo, transición de privilegio y NX. |
| `pruebas_memoria_procesos.py` y `pruebas_proteccion_procesos.py` | Aislamiento, límites y liberación correctos con PAE+NX. |
| `pruebas_nxe_usuario.py` y dos binarios de 0.0.60 | Cuatro pruebas de empaquetado. NXE2 y NXE3 fijo anteriores terminaron con 58 y 61 y recuperaron sus marcos. |

## Límites

Los sondeos se incorporan al recompilar. Mover ESP por sí solo no provoca
un fallo de página. Las guardas no interceptan un puntero arbitrario que
apunte a otra región válida del mismo proceso. Las pruebas de x64 son de
arranque. No se ha verificado hardware físico ni Secure Boot. El crecimiento
asume una CPU y una puerta de excepción con interrupciones deshabilitadas.
Antes de admitir varias CPU queda sincronizar el asignador y las traducciones.
No se incorporaron dependencias nuevas ni código de otros núcleos.
