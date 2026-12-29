# HH19 — Relatório (em andamento)

A HH19 **não está concluída**. Este arquivo registra cada subetapa entregue. Plano: `docs/planos/HH19-PLANO.md`.

## Idioma do jogo (textos que já vêm no disco)

Data: 2026-12-24.

**Resultado:** o jogador escolhe inglês, alemão, francês ou espanhol no menu (F10), no RecompLauncher ou com `--idioma`.
Vale na próxima abertura. As vozes continuam em inglês, as únicas do disco.

- **Como o jogo escolhe:** no início ele pergunta o idioma do console (`f_8C15E6B8`). Com a configuração do usuário em branco
  na flash, a resposta sai do 4º algarismo das propriedades de fábrica (`0x8C000073`, ASCII), que o serviço nativo do sistema
  preenche no SYSINFO INIT. `f_8C07B670` só distingue inglês, alemão, francês e espanhol: japonês e italiano caem no inglês.
- **Inglês não muda nada:** o byte continua `0xFF`, como antes; imagens e RAM iguais às de sempre.
- **Arquivo:** `idioma.toml`, chave `jogo`. Valor inválido: aviso e inglês. `--headless` ignora o arquivo.
- **Gravação da campanha:** fora do inglês, a gravação leva a linha `# idioma <código>`, e `--reproduzir` usa esse idioma. Em
  inglês o formato não muda.

| Prova | Resultado |
|---|---|
| `hh19_idioma_do_console_so_muda_um_byte` | só `0x8C000073` muda; sem escolha, `0xFF` |
| `hh19_idioma` (com dados) | 4 idiomas, 4 imagens diferentes; sem opção = `en`; `--idioma it` recusado; nenhum arquivo ausente |
| Rota `newgame_area1`, 4.600 VBlanks, 4 idiomas | menus traduzidos (conferidos nas imagens) e chegada à primeira área nos quatro |
| `hh_menu_tests`, `hh_menu_window_tests`, `hh18_recomplauncher` | menu, arquivo, gravação e launcher |

**Sem cobertura:**
- O resto da campanha em alemão, francês e espanhol. O disco tem 7 arquivos de texto a menos nesses idiomas que em inglês; não
  se sabe se o jogo os pede.
- Alguns avisos longos passam da borda da tela (visto no aviso do cartão de memória). O texto e a posição são do próprio jogo.
- As outras línguas pedidas (português, russo, japonês e chinês) estão na seção seguinte.

## Traduções: português do Brasil, russo, japonês e chinês simplificado

Data: 2026-12-24.

**Resultado:** o menu oferece oito idiomas para os textos do jogo: os quatro do disco e quatro por pacotes de texto. O menu do
programa também está nos oito. **As quatro traduções foram feitas por IA e nenhum falante nativo as revisou**; o menu diz isso.

**Regra legal:** a do Blue Stinger. Os pacotes ficam fora do git e vão só no ZIP do Builder (`make_builder.ps1 -Traducoes`), que os
instala em `mods\textos-*`. Eles levam a tradução e um hash no lugar do original. `tools/dev/varre_publicacao.py` confere os
commits antes de publicar.

**Como funciona:**
- `native/localization` lê os pacotes, troca cada frase pelo hash do original e codifica as letras no conjunto de 8 bits do jogo.
  Japonês e chinês usam dois bytes por letra.
- `transitional/traducao_adapter.cpp` entra em seis funções do jogo: abrir, ler, fechar e medir arquivo, carregar fonte e desenhar
  letra. Em inglês e nos idiomas do disco nada é instalado.
- A letra que a fonte do jogo não tem é desenhada com as fontes do Windows numa página maior da mesma textura.
- O leitor de legendas do jogo (`8C0E38A4`) copia cada linha para 128 bytes na pilha, sem conferir, e interpreta `;`, `{` e `"`.
  Uma tradução com `;` a mais parou o jogo no VBlank 99 durante o desenvolvimento. Hoje a tradução que passa do limite ou muda
  esses sinais é recusada e a frase fica em inglês.
- As legendas de filmes trocados por mods seguem o idioma escolhido, depois inglês e português.

| Pacote | Frases traduzidas, de 2.009 |
|---|---|
| português do Brasil | 1.975 |
| russo, japonês | 1.973 |
| chinês simplificado | 1.972 |

O resto são nomes, siglas e números iguais em todos os idiomas. `CREDITS.TXT` fica em inglês de propósito.

**Achado corrigido:** o render por software, usado quando não há Vulkan, recusava textura acima de 1024 e parava o jogo em
japonês (VBlank 1.102). Agora amostra potências de dois até 4096, com teste.

| Prova | Resultado |
|---|---|
| `hh_hh19_idiomas_tests` (pacote, codificação, fonte, leitor de legendas) | 9 de 9 |
| `hh_menu_tests`, `hh_menu_window_tests` | 14 e 4; as frases do menu cabem nos oito idiomas |
| `hh19_software_desenha_textura_acima_de_1024` | textura de até 4096 no render por software |
| Rota `newgame_area1` com Vulkan | português e japonês até o VBlank 6.500; russo e chinês até 3.200; sem parada |
| Rota com o render por software | japonês e chinês até 2.400; russo até 1.500; sem parada |
| Legendas do filme `SCENE01_06` | as 60 frases trocadas; a primeira legenda conferida na tela nos quatro idiomas |
| `hh19_builder_installs_default_mods` | o Builder copia os pacotes para `mods\` |
| Builder montado com `-Traducoes`, instalando dos dois CDIs | instalou e verificou 304 arquivos; os quatro pacotes em `mods\textos-*`; o jogo instalado abriu em português e japonês |
| `varre_publicacao.py` nos commits do PR | nenhuma das 9.697 frases originais; o negativo (frase plantada) é acusado |

**Sem cobertura:**
- O resto da campanha em qualquer dos oito idiomas: textos longos podem cortar ou passar da borda. Dos filmes, só a primeira
  legenda do `SCENE01_06` foi vista na tela.
- Os textos que são imagem (placas, partes do painel, tela de título) não mudam.
- Os rótulos menores ficam difíceis de ler em japonês e chinês, e as letras desses idiomas têm todas a mesma largura.
- O aviso do F5 fica em português ou inglês, e as mensagens de erro dos controles, em português.
- Fora do Windows não há desenho das letras novas (HH20).

## Nomes do mapa da cidade nas traduções (issue 9)

**Causa:** os nomes dos lugares no mapa (`MAP`) não passam pelas funções de texto. São modelos 3D do disco com as palavras em inglês e UVs fixas na textura
de uma fonte do jogo. A tradução troca essa textura por uma folha de 2 a 16 vezes o tamanho, com a original no canto, e só as UVs da tabela da fonte eram
divididas. Os modelos liam uma área maior da folha: sobravam traços. Não faltava letra cirílica.

**Correção:** as UVs do jogo ficam como no disco, na tabela e nos modelos, e as letras novas passam de 1. O renderizador (Vulkan e software) divide as UVs de
cada desenho que usa a folha (`ReplacementTexture::tiles`). Texturas em alta resolução dos mods, sem esse campo, não mudam.

**Segundo achado, corrigido:** em japonês e chinês o jogo parava ao carregar um save no L.E.I.L.A. Office (leitura desalinhada em `8C123804`). O CSV das áreas é
guardado pelo hash dos 10 primeiros bytes da chave, com sinal (`8C07B048`). O espaço da chave em inglês saía como 0xA0, o hash ficava negativo e o jogo
escrevia antes da tabela, por cima da lista de memória livre. As chaves agora saem com os bytes do disco.

| Prova (rota: save no L.E.I.L.A. Office, `START`, mapa da cidade; VBlank 4.600) | Resultado |
|---|---|
| Russo e português | antes traços; depois os três nomes legíveis. Fora do mapa, os quadros são iguais aos de antes |
| Japonês e chinês | antes parada no VBlank 3.422; depois sem parada e os três nomes legíveis |
| Inglês, alemão, francês e espanhol | 92 quadros iguais antes e depois |
| Render por software, em russo | nomes legíveis |
| `idiomas_font_keeps_original_uvs`, `idiomas_csv_key_keeps_the_disc_bytes`, `hh19_folha_de_fonte_mantem_as_uvs_do_jogo` | passam; com as correções desfeitas, falham |

**Limites:** os nomes ficam em inglês, como em alemão e francês no disco; traduzi-los pede trocar os modelos. Os mapas das
outras áreas não foram vistos.

### Botões do mapa e título "Fortune Hill" (issue 9, pacotes 0.1.1)

No jogo, X aproxima e A afasta. O espaço ao lado de cada botão comporta duas ou três letras ("IN", "OUT" em inglês).

| Idioma | Antes | Agora |
|---|---|---|
| Russo | `ВНУТРЬ` cobria quase todo o botão A e `НАРУЖУ` saía da moldura | `＋` e `−` |
| Português (Brasil) | `MAIS` encostava no A e `MENOS` tocava a moldura | `＋` e `−` |
| Japonês e chinês | cabem, sem sobreposição | iguais |

Opções vistas em russo: `+` e `-` da fonte do jogo cabem, mas o `-` é quase um ponto; `ПРИБ.` e `ОТДЛ.` ainda cobrem parte do A. `＋` (U+FF0B) e
`−` (U+2212) das fontes do Windows cabem, mas têm 7 e 6 pixels de largura em 480p: o dono do servidor achou pequenos.

**Sinais maiores:** `font_extension` desenha `＋` e `−` como barras, sem fonte do sistema: 4 pixels da fonte a mais que as maiúsculas, traço de um quarto do
tamanho e a mesma largura nos dois. No mapa em 480p são 11 x 11 pixels com traço de 3 (as letras de `MAIS` têm 8 de altura). O centro sobe um pixel da fonte
para chegar perto do centro do botão; fica 2 pixels abaixo dele em 480p, porque a célula da letra não vai mais alto. Os pacotes não mudam.

**Risco na tela de carregar:** `╋` e `━` deixavam um risco de 7 pixels sob o título. Eles são mais altos que a linha, e a folha era desenhada sem cortar cada
letra na sua célula: a sobra entrava na letra da prateleira vizinha. Agora cada letra é cortada na célula. Com o pacote de `╋` e `━`, os 69 quadros até o VBlank
3.450 são iguais aos de antes dos sinais; sem o corte, `idiomas_font_glyph_stays_in_its_cell` falha.

"Fortune Hill" não tinha tradução em russo e ficava em inglês. Agora é `Фортуна Хилл`, transliterado como os outros nomes próprios.

**Prova:** 100 quadros por idioma, antes e depois, na rota do L.E.I.L.A. Office. Em russo e português só muda a área dos dois botões no mapa; em japonês e chinês
nada muda. Os sinais foram vistos em 480p e 1080p, apagados e acesos. **Não visto:** o título na própria Fortune
Hill (o texto foi conferido na mesma caixa, com um pacote de teste) e a outra tela que usa os textos `IN` e `OUT`.
