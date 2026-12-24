# Mods de arquivos: trocar recursos do jogo sem recompilar

Vale para a versão instalada pelo Builder. Não edite `arquivos.manifest` nem `disc.manifest`: um arquivo de mod não passa
pela conferência de tamanho e SHA-256 dos dados do disco. Para desfazer, apague o arquivo do mod.

## Onde colocar

As pastas ficam ao lado do `HeadHunter.exe` (crie as que não existirem):

| Pasta | O que troca | Nome |
|---|---|---|
| `mods\assets\<caminho do disco>` | qualquer arquivo de `data\disc`: pacotes `.AHF`, textos `.CSV`, sons `.ADP` | o mesmo caminho e nome do original, por exemplo `mods\assets\AHFDATA\ANGELA_F1.AHF` |
| `mods\assets\_DISCO2\<caminho do disco>` | o mesmo, só enquanto o jogo está no disco 2 | por exemplo `mods\assets\_DISCO2\AHFDATA\HIGHPOLY.AHF` |
| `mods\<pacote>\` | textos do jogo em outro idioma, sem trocar arquivo do disco | [abaixo](#traduzir-os-textos-do-jogo) |
| `mods\video` | filmes e legendas de filmes | `docs/MODS-VIDEO.md` |

- O arquivo pode ter **tamanho diferente** do original.
- Maiúsculas e minúsculas não importam.
- Um arquivo que não corresponde a nenhum recurso do jogo impede a abertura, com o caminho na mensagem: é quase sempre
  um nome ou uma pasta errada. `LEIA-ME` e `README` na raiz da pasta são ignorados.

## Disco 1 e disco 2

A instalação junta os dois discos e guarda uma vez só o que é igual neles. Um arquivo em `mods\assets` vale nos dois
discos. Se o seu mod tem versões diferentes por disco, ponha a do disco 1 em `mods\assets` e a do disco 2 em
`mods\assets\_DISCO2`, com o mesmo caminho. Quando o próprio jogo já tem uma versão só do disco 2, a de `mods\assets` não a
troca: use `_DISCO2`. Isso exige a instalação com os dois discos.

## Traduzir os textos do jogo

Um pacote é uma pasta em `mods\` com dois arquivos de texto UTF-8. Os que acompanham o Builder (`mods\textos-pt-br` e outros)
servem de modelo:

```
mods\textos-xx\mod.toml
mods\textos-xx\textos\pt-BR.tsv
```

```toml
formato    = 1
id         = "textos-xx"            # igual ao nome da pasta
nome       = "Minha tradução"
versao     = "1.0.0"
prioridade = 20                     # o maior vence; os do Builder usam 10
idiomas    = ["pt-BR"]
jogo       = ["MK-5104150 V1.006"]
provisorio = false                  # true: aparece como não revisado
```

Cada linha do `.tsv` é `<chave><TAB><tradução>`: a chave é o hash do texto original (16 dígitos), `\n` quebra a linha e `#` começa
um comentário. Para corrigir uma frase sem mexer no pacote do Builder, faça outro com prioridade maior e só aquela linha: o resto
continua vindo do de menor prioridade. Atualizar o jogo substitui os pacotes do Builder e preserva os seus.

- Os idiomas aceitos são `pt-BR`, `ru`, `ja` e `zh-CN`, os que o menu oferece e o disco não tem.
- Legendas: até duas linhas de 127 bytes (cada letra japonesa ou chinesa conta dois). `;`, `{` e `"` são comandos do jogo: uma
  tradução que muda a quantidade deles é recusada, e aquele texto fica em inglês.
- Nomes de itens: até 31 bytes.
- Letras que a fonte do jogo não tem são desenhadas com as fontes do Windows.

## Limites conhecidos

- Um `.AHF` é trocado inteiro: ainda não dá para trocar só um texto ou uma textura de dentro dele.
- Os `.4XM` não são lidos durante o jogo: um filme trocado em `mods\assets\MOVIES` não aparece. Use `mods\video`.
- Sons muito maiores dentro de um `.AHF` podem impedir o carregamento de parte da área. Visto num teste com 82 sons
  aumentados; a causa não foi apurada. Texturas maiores funcionaram no mesmo teste.
- Pacotes com dublagem por idioma ainda não existem (`docs/planos/HH19-PLANO.md`, seção 5.6). Textos dentro de texturas não mudam.

Um `.AHF` alterado contém dados do jogo: não o publique junto deste projeto (`LEGAL.md`).

Sons e dublagem: `docs/MODS-AUDIO.md`.
