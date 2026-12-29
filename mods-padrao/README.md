# Traduções que acompanham o Builder (fora do git)

O Builder instala em toda instalação os pacotes que estiverem aqui: `mods-padrao/<id>/mod.toml` vai com a pasta inteira
para `<instalação>\mods\<id>`. Só este README está no repositório: **o conteúdo das pastas não é versionado**
(`.gitignore`), porque é a tradução dos textos de um jogo comercial. É a mesma regra do Blue Stinger (`LEGAL.md`).

| Pacote | Versão | Idioma | Origem |
|---|---|---|---|
| `textos-pt-br` | 0.1.1 | português (Brasil) | IA, sem revisão de falante nativo |
| `textos-ru` | 0.1.1 | russo | IA, sem revisão de falante nativo |
| `textos-ja` | 0.1.0 | japonês | IA, sem revisão de falante nativo |
| `textos-zh-cn` | 0.1.0 | chinês simplificado | IA, sem revisão de falante nativo |

Inglês, alemão, francês e espanhol já vêm nos discos do jogador e não precisam de pacote.

**0.1.1 (issue 9), russo e português:** os botões de zoom do mapa mostram `＋` (X, aproxima) e `−` (A, afasta) no lugar das palavras, que não cabiam. Use
esses sinais, e não o `+` e o `-` da fonte do jogo, que saem com poucos pontos: o jogo desenha `＋` e `−` como barras grossas, maiores que as maiúsculas, em
qualquer pacote de alfabeto latino ou cirílico, com ou sem a fonte do sistema.
Em russo, `Fortune Hill` virou `Фортуна Хилл`.

## Formato

- `mod.toml`: `formato`, `id`, `nome`, `versao`, `prioridade`, `idiomas`, `jogo` e `provisorio = true` enquanto ninguém revisar
  (contrato em `native/localization/mod_packages.h`).
- `textos/<idioma>.tsv`, UTF-8: `<chave><TAB><tradução>`. A chave é um hash do texto original, então o pacote **não leva
  nenhum texto original do jogo** (contrato em `native/localization/game_texts.h`).
- Uma tradução que não cabe no limite do jogo, ou que traz um separador que o leitor dele interpreta, é recusada na hora e
  aquele texto fica em inglês.

## Distribuição

`tools/dist/make_builder.ps1 -Traducoes` leva os pacotes para o kit e os lista no `VERSAO.txt`. Sem a opção, o Builder sai só
com os idiomas do disco.
