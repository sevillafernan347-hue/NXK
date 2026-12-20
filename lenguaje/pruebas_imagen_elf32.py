"""Casos negativos para el empaquetado de los segmentos de arranque."""
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parent))
from imagen_elf32 import imagen

class Enlace(unittest.TestCase):
    def setUp(self):
        self.elf=bytearray(128)
        self.elf[:6]=b"\x7fELF\x01\x01"
        struct.pack_into("<II",self.elf,24,0x10000,52)
        struct.pack_into("<HH",self.elf,42,32,2)
        struct.pack_into("<8I",self.elf,52,1,116,0x10000,0x10000,8,8,5,4)
        struct.pack_into("<8I",self.elf,84,1,124,0x11000,0x10010,4,16,6,4)
        self.elf[116:]=b"ENTRADA!NXK!"

    def test_traslado(self):
        self.assertEqual(imagen(self.elf),b"ENTRADA!"+bytes(8)+b"NXK!")

    def test_truncado(self):
        for n in range(len(self.elf)):
            with self.assertRaises(ValueError):
                imagen(self.elf[:n])

    def test_fuera_de_limites(self):
        for pos,valor in ((24,0),(28,0xffffffff),(42,0),(76,7),(96,0x10004),
                          (96,0x2dfff),(92,0x40000),(104,3),(108,7)):
            copia=self.elf.copy()
            struct.pack_into("<I",copia,pos,valor)
            with self.subTest(pos=pos,valor=valor),self.assertRaises(ValueError):
                imagen(copia)

if __name__=="__main__":
    unittest.main()
