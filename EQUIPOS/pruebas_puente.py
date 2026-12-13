"""Regresión del puente con bandejas desechables y un commit real de NXK."""
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import puente


class PuentePruebas(unittest.TestCase):
    def test_intercambio_y_revision(self):
        with TemporaryDirectory() as temporal:
            raiz = Path(temporal)
            respuesta = raiz / "propuesta.diff"
            respuesta.write_text("diff --git a/kernel/main.c b/kernel/main.c\n", encoding="utf-8")
            salida = StringIO()
            with patch.multiple(puente, ENTRADA=raiz, SALIDA=raiz), redirect_stdout(salida):
                puente.preparar("NXK-003")
                paquete = (raiz / "NXK-003.md").read_text(encoding="utf-8")
                self.assertIn("kernel/procesos.c", paquete)
                with self.assertRaises(FileExistsError):
                    puente.preparar("NXK-003")
                with self.assertRaises(ValueError):
                    puente.preparar("../NXK-003")
                with self.assertRaises(ValueError):
                    puente.importar("NXK-003", "GEMINI", respuesta)
                puente.importar("NXK-003", "CODEX", respuesta)
                id_entrega = salida.getvalue().splitlines()[-1]
                with self.assertRaises(FileExistsError):
                    puente.importar("NXK-003", "CODEX", respuesta)
                puente.listar("GEMINI")
                self.assertEqual(salida.getvalue().splitlines()[-1], id_entrega)
                puente.listar("CODEX")
                self.assertIn("CODEX pendiente", salida.getvalue())
                with self.assertRaises(ValueError):
                    puente.registrar_estado(id_entrega, "aprobada", "pruebas", True)
                puente.registrar_estado(id_entrega, "en_revision", "base comprobada", False)
                with self.assertRaises(ValueError):
                    puente.registrar_estado(id_entrega, "aprobada", "pruebas", False)
                puente.registrar_estado(id_entrega, "aprobada", "pruebas aprobadas", True)
                _, registro = puente.leer_entrega(id_entrega)
                self.assertEqual([e["estado"] for e in registro["estados"]],
                                 ["pendiente", "en_revision", "aprobada"])
                self.assertEqual(registro["contenido"], respuesta.read_bytes().decode("utf-8"))

    def test_rechaza_archivos_invalidos(self):
        with TemporaryDirectory() as temporal:
            ruta = Path(temporal) / "entrada.md"
            for datos in (b"", b"\0", b"\xff", b"a" * (puente.MAX_BYTES + 1)):
                ruta.write_bytes(datos)
                with self.assertRaises(ValueError):
                    puente.importar("NXK-003", "CODEX", ruta)


if __name__ == "__main__":
    unittest.main()
