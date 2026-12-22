# SPDX-License-Identifier: MIT
"""A ultima mensagem do programa chega sempre a quem le a saida (app/saida.h).

  hh_saida_final.py <hh-run> [<HeadHunter>]

Repete uma recusa imediata (pasta de dados inexistente) e exige, em todas as repeticoes, codigo 1 e a mensagem PARADA.
Antes da descarga no fim do main, cerca de 1 em cada 10 saia muda. Nao precisa dos dados do jogo.
"""
import os
import subprocess
import sys
import tempfile

RUNS = 150


def main():
    failed = 0
    with tempfile.TemporaryDirectory(prefix='hh_saida_') as tmp:
        missing = os.path.join(tmp, 'nao-existe')
        cases = [('hh-run', [sys.argv[1], '--data', missing, '--vblanks', '1'])]
        if len(sys.argv) > 2:
            cases.append(('HeadHunter', [sys.argv[2], '--verify-data', '--data', missing]))
        for name, cmd in cases:
            silent = wrong = 0
            for _ in range(RUNS):
                p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=60)
                wrong += p.returncode != 1
                silent += b'PARADA' not in p.stdout
            ok = not silent and not wrong
            failed += not ok
            print('[%s] %s: %d execucoes, %d sem a mensagem, %d com outro codigo'
                  % (' ok ' if ok else 'FALHA', name, RUNS, silent, wrong), flush=True)
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
