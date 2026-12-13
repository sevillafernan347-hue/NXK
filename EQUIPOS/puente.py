"""Prepara tareas y registra propuestas locales sin ejecutar ni aplicar su contenido."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import subprocess
import sys

EQUIPOS = Path(__file__).resolve().parent
RAIZ = EQUIPOS.parent
ENTRADA = EQUIPOS / "DEEPSEEK" / "ENTRADA"
SALIDA = EQUIPOS / "DEEPSEEK" / "SALIDA"
MAX_BYTES = 512 * 1024
DESTINOS = ("CODEX", "GEMINI")
TRANSICIONES = {
    "pendiente": ("en_revision",),
    "en_revision": ("aprobada", "rechazada"),
    "aprobada": (),
    "rechazada": (),
}


def git(*args):
    proceso = subprocess.run(["git", *args], cwd=RAIZ, capture_output=True, check=False)
    if proceso.returncode:
        raise ValueError("Git no pudo verificar el commit base o sus archivos.")
    return proceso.stdout.decode("utf-8")


def cargar_tarea(id_tarea):
    if not re.fullmatch(r"NXK-[0-9]{3}", id_tarea):
        raise ValueError("Usa un identificador como NXK-003.")
    tareas = json.loads((EQUIPOS / "tareas.json").read_text(encoding="utf-8"))
    if id_tarea not in tareas:
        raise ValueError("La tarea no figura en EQUIPOS/tareas.json.")
    tarea = tareas[id_tarea]
    base = tarea["base"]
    if not re.fullmatch(r"[0-9a-f]{40}", base):
        raise ValueError("El catálogo requiere el SHA completo del commit base.")
    git("rev-parse", "--verify", base + "^{commit}")
    existentes = set(git("ls-tree", "-r", "--name-only", "-z", base).split("\0"))
    for nombre in tarea["archivos"]:
        ruta = PurePosixPath(nombre)
        if (ruta.is_absolute() or ".." in ruta.parts or nombre not in existentes
                or not re.fullmatch(r"(kernel|lib|lenguaje)/[a-zA-Z0-9_./-]+", nombre)
                or ruta.suffix not in {".c", ".h", ".py", ".nxf", ".md"}):
            raise ValueError(f"Archivo fuera del alcance o ausente del commit: {nombre}")
    return tarea


def escribir_nuevo(ruta, contenido):
    with ruta.open("x", encoding="utf-8", newline="\n") as archivo:
        archivo.write(contenido)


def preparar(id_tarea):
    tarea = cargar_tarea(id_tarea)
    secciones = [("Commit base", tarea["base"]), ("Problema técnico", tarea["problema"]),
                 ("Archivos relevantes", "\n".join(f"- `{p}`" for p in tarea["archivos"])),
                 ("Interfaces existentes", tarea["interfaces"]), ("Restricciones", tarea["restricciones"]),
                 ("Criterios de aceptación", tarea["aceptacion"])]
    paquete = f"# Tarea {id_tarea}\n\n" + "\n\n".join(f"## {h}\n\n{t}" for h, t in secciones) + "\n"
    ruta = ENTRADA / f"{id_tarea}.md"
    escribir_nuevo(ruta, paquete)
    print(ruta)


def importar(id_tarea, destinatario, ruta):
    tarea = cargar_tarea(id_tarea)
    if destinatario != tarea["destinatario"]:
        raise ValueError("El destinatario no coincide con la asignación de la tarea.")
    extension = ruta.suffix.lower()
    if extension not in (".md", ".patch", ".diff") or not ruta.is_file():
        raise ValueError("Entrega un archivo Markdown o un parche existente.")
    with ruta.open("rb") as archivo:
        datos = archivo.read(MAX_BYTES + 1)
    if not datos or len(datos) > MAX_BYTES or b"\0" in datos:
        raise ValueError("La entrega debe ser texto no vacío de hasta 512 KiB.")
    contenido = datos.decode("utf-8-sig")
    huella = hashlib.sha256(datos).hexdigest()
    registro = {"tarea": id_tarea, "base": tarea["base"], "destinatario": destinatario,
                "formato": extension, "sha256_original": huella, "contenido": contenido,
                "estados": [{"estado": "pendiente"}]}
    id_entrega = f"{id_tarea}-{huella[:16]}"
    escribir_nuevo(SALIDA / f"{id_entrega}.json", json.dumps(registro, ensure_ascii=False, indent=2) + "\n")
    print(id_entrega)


def leer_entrega(id_entrega):
    if not re.fullmatch(r"NXK-[0-9]{3}-[0-9a-f]{16}", id_entrega):
        raise ValueError("Usa el identificador devuelto por importar.")
    ruta = SALIDA / (id_entrega + ".json")
    return ruta, json.loads(ruta.read_text(encoding="utf-8"))


def listar(destinatario):
    for ruta in sorted(SALIDA.glob("NXK-*.json")):
        _, entrega = leer_entrega(ruta.stem)
        if destinatario is None or entrega["destinatario"] == destinatario:
            print(ruta.stem, entrega["destinatario"], entrega["estados"][-1]["estado"])


def registrar_estado(id_entrega, nuevo, evidencia, propietario):
    ruta, _ = leer_entrega(id_entrega)
    temporal = ruta.with_suffix(".tmp")
    archivo = temporal.open("x", encoding="utf-8", newline="\n")
    try:
        with archivo:
            # La creación exclusiva serializa los cambios sobre esta entrega.
            _, entrega = leer_entrega(id_entrega)
            anterior = entrega["estados"][-1]["estado"]
            if nuevo not in TRANSICIONES[anterior]:
                raise ValueError(f"Transición inválida: {anterior} a {nuevo}.")
            if not evidencia.strip() or (nuevo == "aprobada" and not propietario):
                raise ValueError("Registra evidencia y, para aprobar, confirma la aprobación del propietario.")
            entrega["estados"].append({"estado": nuevo, "evidencia": evidencia, "propietario": propietario})
            json.dump(entrega, archivo, ensure_ascii=False, indent=2)
            archivo.write("\n")
        temporal.replace(ruta)
    finally:
        temporal.unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    comandos = parser.add_subparsers(dest="accion", required=True)
    comandos.add_parser("preparar").add_argument("tarea")
    ingreso = comandos.add_parser("importar")
    ingreso.add_argument("tarea")
    ingreso.add_argument("destino", choices=DESTINOS)
    ingreso.add_argument("archivo", type=Path)
    comandos.add_parser("listar").add_argument("--destino", choices=DESTINOS)
    comandos.add_parser("ver").add_argument("entrega")
    estado = comandos.add_parser("estado")
    estado.add_argument("entrega")
    estado.add_argument("nuevo", choices=("en_revision", "aprobada", "rechazada"))
    estado.add_argument("--evidencia", required=True)
    estado.add_argument("--propietario", action="store_true")
    args = parser.parse_args()
    try:
        if args.accion == "preparar":
            preparar(args.tarea)
        elif args.accion == "importar":
            importar(args.tarea, args.destino, args.archivo)
        elif args.accion == "listar":
            listar(args.destino)
        elif args.accion == "ver":
            _, entrega = leer_entrega(args.entrega)
            # JSON escapa caracteres de control de un archivo externo.
            print(json.dumps(entrega, ensure_ascii=True, indent=2))
        else:
            registrar_estado(args.entrega, args.nuevo, args.evidencia, args.propietario)
    except (OSError, ValueError, KeyError) as error:
        print(f"Puente NXK: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
