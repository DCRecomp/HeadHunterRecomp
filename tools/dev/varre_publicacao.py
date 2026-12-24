"""Antes de publicar: varre cada commit de <faixa> (ex.: origin/main..HEAD) procurando textos do jogo (as frases dos pacotes
LOCAIS de mods-padrao/, que ficam fora do git, e os originais de --originais), caminhos proibidos, segredos e arquivos
grandes. Sai com 1 se achar algo e com 2 se nao houver frases para comparar. Adaptado do recomp-BStinger (MIT).

    python tools/dev/varre_publicacao.py origin/main..HEAD [--originais <pasta com .TXT/.CSV extraidos>] [--sem-textos]
"""
import argparse
import re
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
PROIBIDOS = re.compile(r"(\.(cdi|gdi|chd|iso|vms|vmu|ahf|adp|4xm|pvr)$|dc_boot|dc_flash|^(game-data|generated|analysis|snapshots|"
                       r"reviews|icone-local|tmp)/|^mods-padrao/[^/]+/)", re.I)
# os prefixos montados em partes: a propria linha nao pode parecer um segredo para esta varredura
SEGREDO = re.compile("(" + "|".join(["gh" + "p_[A-Za-z0-9]{20,}", "github" + "_pat_", "sk" + "-[A-Za-z0-9]{20,}",
                                     "AK" + "IA[0-9A-Z]{16}", "-----BEGIN [A-Z ]*PRIV" + "ATE KEY"]) + ")")
CJK = re.compile("[\u3040-\u30ff\u4e00-\u9fff]")


def git(*a):
    r = subprocess.run(["git", "-C", str(REPO), *a], capture_output=True)
    if r.returncode:
        sys.exit("git %s: %s" % (a[0], r.stderr.decode("utf-8", "replace")))
    return r.stdout.decode("utf-8", "replace")


def pedacos(texto):
    """Frases longas o bastante para nao baterem com texto comum do projeto (24 letras; 10 em japones e chines)."""
    for frase in re.split(r"(?<=[.!?\u3002\uff01\uff1f])\s*", " ".join(texto.replace("\\n", " ").replace('"', " ").split())):
        if len(frase) >= (10 if CJK.search(frase) else 24):
            yield frase.lower()


def frases(originais):
    out = set()
    for f in (REPO / "mods-padrao").glob("*/textos/*.tsv"):
        for linha in f.read_text(encoding="utf-8").splitlines():
            if "\t" in linha and not linha.startswith("#"):
                out.update(pedacos(linha.split("\t", 1)[1]))
    if originais:
        for f in Path(originais).rglob("*"):
            if f.suffix.lower() in (".txt", ".csv"):
                for linha in f.read_text(encoding="latin-1").splitlines():
                    for celula in linha.split(";"):
                        out.update(pedacos(celula))
    return out


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser()
    ap.add_argument("faixa")
    ap.add_argument("--originais")
    ap.add_argument("--sem-textos", action="store_true", help="so caminhos, segredos e tamanhos")
    a = ap.parse_args()
    fs = set() if a.sem_textos else frases(a.originais)
    print("frases de referencia:", len(fs))
    if not fs and not a.sem_textos:
        print("sem frases para comparar: faltam os pacotes locais em mods-padrao/ (ou use --sem-textos)")
        return 2
    commits, achados = git("rev-list", "--reverse", a.faixa).split(), 0

    def achou(tipo, c, texto):
        nonlocal achados
        achados += 1
        print("  [%s] %s: %s" % (tipo, c[:8], texto))

    for c in commits:
        for l in git("diff-tree", "-r", "--root", "--no-commit-id", "--diff-filter=AMR", c).splitlines():
            meta, path = l.split("\t")[0].split(), l.split("\t")[-1]
            if PROIBIDOS.search(path):
                achou("caminho", c, path)
            if meta[1] != "160000" and int(git("cat-file", "-s", meta[3])) > 2_000_000:
                achou("grande", c, path)
        arq, novo = "mensagem", git("log", "-1", "--format=%B", c)
        linhas = ["+" + x for x in novo.splitlines()] + git("show", "--format=", "-U0", "--text", "--no-renames", c).splitlines()
        for l in linhas:
            if l.startswith("+++ "):
                arq = l[6:]
            elif l.startswith("+"):
                if SEGREDO.search(l):
                    achou("segredo?", c, arq)
                s = " ".join(l[1:].lower().split())
                f = next((f for f in fs if f in s), None)
                if f:
                    achou("texto do jogo", c, "%s: %s" % (arq, f[:70]))
    print("commits: %d, achados: %d" % (len(commits), achados))
    return 1 if achados else 0


if __name__ == "__main__":
    sys.exit(main())
