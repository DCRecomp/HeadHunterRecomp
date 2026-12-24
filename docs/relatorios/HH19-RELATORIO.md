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
- As outras línguas pedidas (português, russo, japonês e chinês) e as legendas dos filmes entram em outra subetapa.
