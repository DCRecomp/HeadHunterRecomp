# Head Hunter Recompiled

<a href="https://recomplauncher.com/game/headhunterrecomp"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

Head Hunter (Sega Dreamcast) rodando **nativo no Windows**, sem emulador.

O código do jogo é convertido do processador do Dreamcast (SH-4) para C++ e compilado no seu computador a partir dos
**seus próprios discos**. Este repositório **não contém o jogo** nem nenhum arquivo dele (veja `LEGAL.md`).

> **Estado: pré-lançamento (beta de testes).** O jogo abre, roda o menu, os filmes, o som e a primeira área jogável.
> O resto da campanha ainda não foi verificado do início ao fim. É aí que você ajuda.

*English summary at the end.*

---

## Como testar, passo a passo

### 1. O que você precisa

| Item | Obrigatório? | Observação |
|---|---|---|
| Windows 10 ou 11, 64 bits | sim | Linux ainda não (planejado) |
| Os **dois discos** de Head Hunter em `.cdi` | sim | versão **MK-5104150 V1.006**. O Builder confere os discos e recusa outra versão |
| [Visual Studio Build Tools](https://visualstudio.microsoft.com/visual-cpp-build-tools/) 2022 ou 2026 | sim | na instalação, marque **"Desenvolvimento para desktop com C++"**. O jogo é compilado na sua máquina |
| [FFmpeg](https://ffmpeg.org/download.html) no `PATH` | não | sem ele, o jogo é instalado **sem os filmes** (o Builder avisa no fim; instale e gere de novo) |
| Placa de vídeo com Vulkan | recomendado | sem Vulkan, o jogo desenha por software (mais lento) |
| Espaço em disco | sim | a instalação pronta ocupa cerca de 3 GB, e a compilação usa espaço extra durante o processo |

No Windows "N" (edição europeia sem mídia), instale o *Media Feature Pack*: sem ele os filmes não são convertidos.

### 2. Baixe o Builder

Na página [Releases](https://github.com/DCRecomp/HeadHunterRecomp/releases), baixe o
`HeadHunter-Builder-v<versão>-...zip` mais recente e descompacte numa pasta qualquer.

### 3. Gere o jogo

1. Abra **`HeadHunter-Recompiler.exe`**.
2. Escolha o disco 1, o disco 2 e a pasta onde o jogo vai ser instalado.
3. Espere terminar. O Builder extrai e confere os discos, gera o C++, compila e instala. Na máquina de
   desenvolvimento leva cerca de 7 minutos; numa máquina mais simples pode levar bem mais.

Depois disso o jogo **não precisa mais dos discos**. Os dois discos ficam na mesma instalação: ao terminar o disco 1, o
jogo segue para o disco 2 sem pedir troca.

> Prefere linha de comando? `hh-builder.exe` faz a mesma coisa (rode sem argumentos para ver o uso).
> Usa o [RecompLauncher](https://recomplauncher.com)? Instale pela
> [página do jogo](https://recomplauncher.com/game/headhunterrecomp): o launcher pede os dois discos e faz tudo isso
> sozinho (a partir da v0.12.0, o zip traz o `recomplauncher.json`).

### 4. Jogue

Abra **`HeadHunter.exe`** na pasta de instalação. **F10**, **ESC** ou **Back/View** no
controle pausa o jogo e abre o menu, que também tem a opção de sair.

| Dreamcast | Teclado | Controle (posição Xbox) |
|---|---|---|
| Direcional | setas | direcional |
| Analógico | I / J / K / L | analógico esquerdo |
| A / B / X / Y | Z / X / A / S | A / B / X / Y |
| Gatilhos L / R | Q / W | LT / RT |
| Start | Enter | Start |

- **Menu do jogo (F10):** modo de tela, V-Sync, resolução interna, idioma, teclas e botões do controle. O jogo fica em pausa enquanto
  ele está aberto. Use setas, direcional ou mouse. Tudo vale na hora, menos a resolução interna e o idioma, que valem na próxima abertura.
- **Trocar teclas e botões:** no menu, ou editando `controles.toml` na pasta do jogo (ali também dá para ligar duas teclas à
  mesma ação e mudar os analógicos). F5, F10 e ESC são do próprio programa. Exemplo:
  ```toml
  [teclado]
  A = ["SPACE", "Z"]   # A no espaço ou no Z
  [controle]
  A = "b"
  ```
- **Resolução interna (até 4K):** no menu, ou abrindo o jogo com `HeadHunter.exe --resolucao 1080`. Aceita `480` (a original, o
  padrão), `720`, `960`, `1080`, `1440` e `2160` (ou `4k`). A imagem continua em 4:3 (2160 desenha 2880x2160) e exige
  placa com Vulkan. No RecompLauncher, a opção é *Internal resolution*, nas configurações do jogo.
- **Tela cheia e V-Sync:** no menu, ou `--tela-cheia` / `--janela` e `--com-vsync` / `--sem-vsync`. O menu e o RecompLauncher
  gravam em `graficos.toml`; uma opção na linha de comando vence o arquivo, só naquela vez. Valem em qualquer resolução e
  combinam com as outras opções (no RecompLauncher: *Window mode* e *V-Sync*).
- **Idioma do jogo:** inglês, alemão, francês e espanhol vêm nos seus discos. Português do Brasil, russo, japonês e chinês
  simplificado vêm com o Builder e foram **traduzidos por IA, sem revisão de falante nativo**. As vozes são sempre em inglês, e
  os textos que são imagem (placas, partes do painel) não mudam. No menu, ou `HeadHunter.exe --idioma pt-br` (`en`, `de`, `fr`,
  `es`, `pt-br`, `ru`, `ja`, `zh`). Fica em `idioma.toml`; no RecompLauncher, *Game language*. O menu do programa usa o mesmo
  idioma; sem escolha, o do Windows.
  Os quatro idiomas traduzidos entraram na v0.16.0; a campanha completa neles ainda não foi verificada.
- **Saves:** `Documentos\DC-Recomp\Head Hunter\saves`. Eles sobrevivem a reinstalar ou atualizar o jogo.

---

## O que testar

O que mais ajuda agora:

1. **Jogar o mais longe possível**, de preferência até os créditos, e dizer onde parou.
2. **A passagem do disco 1 para o disco 2** (o fim do disco 1, o save e o começo do disco 2).
3. **Carregar um save** do disco 2 pelo menu.
4. Filmes, som, falas e legendas fora de sincronia ou faltando.
5. Gráficos errados (texturas, transparências, objetos sumindo) comparados com o Dreamcast.
6. Controles: teclado, controle de Xbox/PlayStation, conectar e desconectar no meio do jogo.
7. Travamentos, quedas e lentidão, com o modelo da sua placa de vídeo.

### Problemas conhecidos

- **v0.11.0:** o jogo pode ficar parado na tela "INSERT DISC 2" no fim do disco 1, e o LOAD de um save do disco 2 não
  funciona. **Corrigido na v0.12.0**: use a versão mais recente.
- **v0.12.1 e anteriores:** o jogo para depois do primeiro túnel, ao chegar à mansão. **Corrigido na v0.13.0** na nossa
  reprodução; se ainda parar, grave com o F5 e abra uma issue.
- **RecompLauncher, ao passar para a v0.14.0:** as três opções de vídeo voltam ao padrão uma vez, porque agora usam o mesmo arquivo
  do menu do jogo. Quem jogava em 4K precisa escolher de novo.
- **Vídeo integrado (sem placa separada):** fogo e fumaça densos ainda podem engasgar. A v0.16.1 deixou esses trechos mais leves, com a
  imagem igual, mas numa Radeon integrada mais fraca que a Vega 8 o fogo ainda não chega à velocidade cheia. Se engasgar na sua, grave o
  trecho com o F5 e abra uma issue.
- **Radeon integrada:** às vezes o jogo perde a placa de vídeo numa troca de cena e pode fechar. Já acontecia antes da v0.16.1 e foi visto
  mais com o OBS ou o RivaTuner abertos; a causa ainda não foi provada. Fechar esses programas pode ajudar.
- Os nossos testes são feitos numa NVIDIA RTX 5080 e numa Radeon integrada simples. Numa AMD (Ryzen 7 5700G com Radeon Vega 8), um jogador
  confirmou na v0.15.0 a passagem por North District, Dinofuel e Factory Area e o uso de mods nos dois discos, e na v0.16.0 o radar e o
  som. Na v0.16.2, confirmou os nomes do mapa. A v0.16.3 ainda não foi testada na Vega 8.
  Relatos de placas AMD, Intel e NVIDIA mais simples ajudam muito.
- O menu ainda não tem proporção 16:9 (o jogo é 4:3) nem limite de FPS (o jogo roda sempre a 59,94).
- **Traduções:** o alemão, o francês e o espanhol do disco têm avisos que passam da borda da tela, como no original. Achou um erro
  numa das traduções por IA? Abra uma issue com uma captura da tela.
- **Mapa da cidade em português e russo:** na v0.16.0 e na v0.16.1, os nomes dos lugares viravam traços. **Corrigido na v0.16.2.** Os nomes
  aparecem em inglês em todos os idiomas novos, porque fazem parte do desenho do mapa.
- **Botões de zoom do mapa em português e russo:** até a v0.16.2, os textos encostavam no botão A ou o cobriam. **Corrigido na v0.16.3**, que
  mostra `＋` e `−` grandes no lugar das palavras. Em russo, o título "Fortune Hill" também foi traduzido, mas ainda não foi
  visto na própria Fortune Hill.
- **Japonês e chinês:** na v0.16.0 e na v0.16.1, o jogo parava ao carregar um save no L.E.I.L.A. Office. **Corrigido na v0.16.2.**
- A tela de carregamento antes da cena de abertura não aparece (a carga é instantânea).
- Só Windows por enquanto.

---

## Como relatar um problema

Abra uma [issue](https://github.com/DCRecomp/HeadHunterRecomp/issues) com:

- a versão (o conteúdo do `VERSAO.txt` da pasta do jogo);
- Windows, processador e placa de vídeo;
- **onde** no jogo aconteceu (disco, área, cena) e **o que** você fez antes;
- o que aconteceu e o que deveria acontecer;
- se o **Builder** falhou: o arquivo `builder.log`, que fica na pasta `.hh-build` dentro da pasta de saída.

**Melhor ainda, grave o problema com o F5:**

1. No jogo, chegue perto do ponto do problema e aperte **F5**. Aparece `GRAVANDO RELATORIO` no canto da janela.
2. Repita o que dá errado e aperte **F5** de novo. Se o jogo parar com erro ou for fechado antes, o relatório é salvo
   sozinho.
3. Anexe na issue o `HeadHunter-report-<data>-<hora>.zip` de `Documentos\DC-Recomp\Head Hunter\reports`.

O arquivo tem a versão, o Windows, o processador e a placa de vídeo, as opções, os tempos de quadro e do áudio (desde 10
segundos antes do F5), onde o jogo está, os botões apertados desde a abertura, as mensagens de erro e uma captura da tela.
Nada é enviado pela internet, o nome do usuário do Windows sai dos caminhos e nem os saves nem os arquivos do jogo entram.
O F5 é reservado: não funciona como tecla no `controles.toml`.

**Não anexe** os discos `.cdi`, a pasta `data` nem o `HeadHunter.exe` gerado: eles contêm material do jogo e não podem
ser distribuídos.

---

## Estado do projeto

| Parte | Situação |
|---|---|
| Extração dos discos, tradução SH-4 → C++, Builder | pronto |
| Arquivos, tempo, controles, saves, filmes, render Vulkan e áudio nativos | pronto |
| Hardware do Dreamcast fora do executável do jogo | pronto |
| Código do jogo passando para C++ nativo legível (sem a "máquina SH-4" por baixo) | em andamento |
| Campanha completa verificada nos dois discos | em andamento: precisa ser jogada e gravada |
| Linux | planejado |
| Menu de configurações e oito idiomas nos textos (quatro do disco e quatro traduzidos por IA, sem revisão) | pronto |
| Edição *Remastered* (widescreen, 60 imagens por segundo, texturas HD) | planejado |
| Trocar arquivos do jogo e filmes por versões suas (`mods\assets`, `mods\video`; guia em `docs/MODS.md`) | pronto |
| API de mods e projeto C++ editável | planejado |
| Versão 1.0 | planejado |

Detalhes: `STATUS.md` (estado oficial) e `ROADMAP.md` (plano completo).

---

## Para desenvolvedores

```powershell
cmake --preset vs                 # ou msvc-release/clang-release no Developer Prompt (Ninja)
cmake --build --preset vs-release
ctest --preset vs-release
```

| Pasta | Conteúdo |
|---|---|
| `app/` | executável do jogo |
| `builder/` | Recompiler, Developer e `hh-builder` |
| `translator/` | decodificador SH-4, análise e gerador de C++ |
| `native/` | sistemas definitivos (render, áudio, entrada, saves, lógica elevada) |
| `runtime/`, `transitional/`, `legacy/` | camadas temporárias da migração |
| `config/` | endereços, fronteiras e metadados por disco |
| `tools/`, `tests/` | ferramentas de análise, distribuição e testes |

Documentos: `ARCHITECTURE.md` (arquitetura), `AGENTS.md` (regras para agentes de IA), `docs/planos/` e
`docs/relatorios/` (planos e relatórios por etapa), `docs/LICENCAS.md` (licenças de terceiros).
Contribuições seguem as regras de `LEGAL.md`: nada de bytes, imagens ou dados do jogo no repositório.

---

## English summary

Head Hunter (Sega Dreamcast) running **natively on Windows**, with no emulator. The SH-4 game code is translated to C++
and compiled on your PC from **your own discs**. This repository contains no game data.

**To test:** you need Windows 10/11 x64, both Head Hunter discs as `.cdi` (MK-5104150 V1.006),
[Visual Studio Build Tools](https://visualstudio.microsoft.com/visual-cpp-build-tools/) with *Desktop development with
C++*, and optionally [FFmpeg](https://ffmpeg.org/download.html) on `PATH` (without it, the movies are left out).
Download the Builder zip from [Releases](https://github.com/DCRecomp/HeadHunterRecomp/releases), run
`HeadHunter-Recompiler.exe`, pick both discs and an output folder, then start `HeadHunter.exe`.

Default keys: arrows = D-pad, I/J/K/L = analog stick, Z/X/A/S = A/B/X/Y, Q/W = L/R triggers, Enter = Start. Esc, F10 or Back on the controller opens the options menu, where you can also change the game's text to German, French or Spanish.
Saves go to `Documents\DC-Recomp\Head Hunter\saves`.

Please play as far as you can, especially the disc 1 → disc 2 transition, and report problems in
[Issues](https://github.com/DCRecomp/HeadHunterRecomp/issues) with your `VERSAO.txt`, your hardware, and where in the game
it happened. **Best of all, record it:** press **F5** shortly before the problem, reproduce it, and press **F5** again (if the game
stops or is closed, the report is saved by itself). Attach `HeadHunter-report-<date>-<time>.zip` from
`Documents\DC-Recomp\Head Hunter\reports`: version, hardware, options, frame and audio timings, where the game is, button
presses, error messages and one screenshot. Nothing is sent over the internet and your Windows user name is removed from
paths. Never attach disc images or the generated `data` folder.

License: MIT (`LICENSE`).
