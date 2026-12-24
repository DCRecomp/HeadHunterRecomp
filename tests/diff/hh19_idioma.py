#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""HH19: os idiomas que ja vem no disco (hh-run --idioma), no roteiro newgame_area1 ate o aviso do cartao de memoria.

Confere: sem opcao = --idioma en (as mesmas imagens); de, fr e es dao, cada um, uma imagem diferente do aviso; nenhum
arquivo falta. Uso: hh19_idioma.py <hh-run> <roteiro>. HH_DATA_DIR e a pasta privada; sem ela sai com 77 (SKIP).
"""
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

AVISO = 1300  # VBlank com o aviso do cartao de memoria na tela


def main():
    exe, script = sys.argv[1:3]
    data = os.environ.get('HH_DATA_UNICO') or os.environ.get('HH_DATA_DIR')
    if not data:
        print('HH_DATA_DIR ausente')
        return 77
    env = dict(os.environ, HH_INPUT_SCRIPT=script)

    def run(lang):
        cmd = [exe, '--data', data, '--vblanks', str(AVISO + 1), '--rtc', '1700000000', '--every', '100']
        r = subprocess.run(cmd + (['--idioma', lang] if lang else []), env=env, capture_output=True, text=True,
                           encoding='utf-8', errors='replace', timeout=600)
        return r.returncode, r.stdout + r.stderr

    langs = (None, 'en', 'de', 'fr', 'es')
    with ThreadPoolExecutor(3) as pool:
        results = dict(zip(langs, pool.map(run, langs)))
    frames = {}
    for lang, (code, out) in results.items():
        frames[lang] = re.findall(r'^quadro (\d+): (\S+ hash \w+)', out, re.M)
        if code or not frames[lang] or int(frames[lang][-1][0]) != AVISO:
            print(f'FALHA: {lang}: codigo {code}\n{out[-1500:]}')
            return 1
        if ', 0 nao encontrados' not in out:
            print(f'FALHA: {lang}: arquivo nao encontrado (ou sem o resumo do provedor nativo)')
            return 1
    if frames[None] != frames['en']:
        print('FALHA: --idioma en mudou as imagens')
        return 1
    avisos = {lang: frames[lang][-1][1] for lang in ('en', 'de', 'fr', 'es')}
    if len(set(avisos.values())) != 4:
        print(f'FALHA: avisos iguais entre idiomas: {avisos}')
        return 1
    r = subprocess.run([exe, '--data', data, '--idioma', 'it'], env=env, capture_output=True, timeout=60)
    if r.returncode != 2:
        print(f'FALHA: --idioma it nao foi recusado ({r.returncode})')
        return 1
    print('ok: 4 idiomas, avisos distintos; ingles igual ao de sempre')
    return 0


if __name__ == '__main__':
    sys.exit(main())
