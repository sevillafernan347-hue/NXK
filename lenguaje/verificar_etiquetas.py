"""Auditar el índice NXK y las etiquetas de origin sin modificar Git."""
from pathlib import Path
import re
import subprocess

RAIZ = Path(__file__).resolve().parents[1]


def git(*args):
    return subprocess.check_output(["git", *args], cwd=RAIZ).decode("utf-8").strip()


def verificar(ultima, indice, locales, remotas):
    errores = []
    for numero in range(1, ultima+1):
        tag = f"v0.0.{numero}"
        ref = "refs/tags/"+tag
        enlace = f"[{tag}](https://github.com/sevillafernan347-hue/NXK/tree/{tag})"
        if indice.count(enlace) != 1:
            errores.append(f"{tag}: revisar enlace en VERSIONES.md")
        if ref not in remotas:
            errores.append(f"{tag}: falta en origin")
        elif ref not in locales:
            errores.append(f"{tag}: falta localmente, consulta git fetch origin --tags")
        elif remotas[ref] != locales[ref]:
            errores.append(f"{tag}: objetos locales y remotos distintos")
    return errores


def main():
    cabecera = (RAIZ/"lib/version.h").read_text(encoding="utf-8")
    version = re.search(r'^#define NXK_VERSION "0\.0\.([1-9]\d*)"$', cabecera, re.M)
    if not version:
        raise SystemExit("Versión de NXK desconocida. Revisar lib/version.h")
    ultima = int(version[1])
    indice = (RAIZ/"VERSIONES.md").read_text(encoding="utf-8")
    locales = dict(linea.split() for linea in git(
        "for-each-ref", "--format=%(refname) %(objectname)", "refs/tags").splitlines())
    remotas = {ref: objeto for objeto, ref in (linea.split() for linea in git(
        "ls-remote", "--refs", "--tags", "origin").splitlines())}
    errores = verificar(ultima, indice, locales, remotas)
    if errores:
        raise SystemExit("\n".join(errores))
    print(f"NXK: {ultima} etiquetas consecutivas verificadas en origin y VERSIONES.md")


if __name__ == "__main__":
    main()
