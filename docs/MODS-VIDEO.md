# Mods de filmes e legendas (HH12)

O Builder converte os filmes `.4XM` do disco para MP4, e o jogo toca os MP4. Para trocar um filme, ponha o arquivo em
`mods\video`, ao lado do `HeadHunter.exe`:

| Arquivo | Efeito |
|---|---|
| `<NOME>.mp4` (por exemplo `SCENE20.mp4`) | troca o filme de mesmo nome; H.264 com áudio AAC, como os do Builder |
| `<NOME>.D2.mp4` | só para um filme que tem versão própria no disco 2 (no jogo original, `SCENE0`) |
| `<NOME>.<idioma>.srt` ou `.vtt` (por exemplo `SCENE20.pt-BR.srt`) | acrescenta legendas; não exige trocar o filme |

O nome é o do filme do disco, sem a extensão. A lista está em `data\video\manifest.toml`.

- **Um idioma por vez:** o jogo ainda não tem escolha de idioma das legendas. Com vários idiomas para o mesmo filme, a
  ordem é `pt-BR`, `pt`, `en` e depois o primeiro por nome.
- **`manifest.toml` (opcional):** em `mods\video`, com `[[filme]]`, `original`, `arquivo` e `legendas`, quando os nomes não
  seguem a regra acima. Os caminhos têm de ficar dentro da pasta.
- Um caminho que sai da pasta, por link ou por `..`, é recusado.

Só use filmes e legendas que você pode usar; não publique filmes do jogo (`LEGAL.md`).
