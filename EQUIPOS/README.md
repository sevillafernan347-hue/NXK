# NXK AI Bridge

El puente funciona localmente con Python 3.8 o posterior y Git. Usa la consola
desde la raíz de NXK. Si usas el Python del proyecto, sustituye `python` por
`.\tools\python\python.exe`.

1. Consulta [tareas](TAREAS.md), [contratos](CONTRATOS.md) y
   [estado](ESTADO.md). Usa una copia independiente por componente.
2. Genera el paquete: `python EQUIPOS/puente.py preparar NXK-003`.
   Abre el Markdown local en `DEEPSEEK/ENTRADA` y revísalo antes de compartir.
   Enumera las rutas del commit, sin incluir el contenido de los archivos.
   Comparte solo los fragmentos públicos estrictamente necesarios.
3. En el chat de DeepSeek, adjunta el Markdown y usa
   [las instrucciones de investigación](DEEPSEEK.md). Si eliges el modo de
   razonamiento disponible en tu cuenta, la entrega sigue siendo manual.
4. Guarda la respuesta como Markdown o parche UTF-8. Regístrala con
   `python EQUIPOS/puente.py importar NXK-003 CODEX "ruta\respuesta.md"`.
   El comando devuelve un ID. El destino debe coincidir con el catálogo.
5. Ejecuta `python EQUIPOS/puente.py listar --destino CODEX` y
   `python EQUIPOS/puente.py ver ID_ENTREGA`. Gemini usa el filtro `GEMINI`.
6. Usa `python EQUIPOS/puente.py estado ID_ENTREGA en_revision --evidencia "base revisada"`.
   Tras la revisión, registra `rechazada` o `aprobada`. Para aprobar, añade
   `--propietario` únicamente si el dueño autorizó esa entrega e incluye las
   pruebas en `--evidencia`. Este registro local no reemplaza las reglas de GitHub.

Cada paquete contiene ID, base, problema, archivos relevantes, interfaces,
restricciones y aceptación. Una entrega registrada conserva el texto, la huella
SHA-256 del archivo original y su historial. Los paquetes y las respuestas
quedan excluidos de Git. El programa no ejecuta ni aplica contenido importado,
ni usa la red. Lee [integración](INTEGRACION/README.md) antes de aplicar un diff.

Para Gemini, usa una copia propia y el flujo de [contribución](../COLABORACION.md).
Antigravity y las opciones de la cuenta Google se configuran en la cuenta del
propietario. El puente funciona con Markdown y diffs independientemente del
modelo o del plan; no requiere acceso a cuentas ni suscripciones adicionales.
