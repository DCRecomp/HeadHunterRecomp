// SPDX-License-Identifier: MIT
// idioma.toml, ao lado do HeadHunter.exe: o idioma escolhido no menu do jogo. `jogo` e um dos idiomas que ja vem no disco
// (textos e menus; a dublagem e sempre em ingles). A linha de comando (--idioma) vence o arquivo, so naquela execucao.
#pragma once
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>

namespace hh {

struct GameLanguage {
    const char* code;     // idioma.toml e --idioma
    const char* name;     // no proprio idioma, UTF-8
    uint8_t     console;  // o que a configuracao do Dreamcast responderia; 0 = o de sempre (o jogo usa o ingles)
};
// O jogo so distingue estes quatro (f_8C07B670): japones e italiano caem no ingles.
inline constexpr GameLanguage kGameLanguages[] = {
    {"en", "English", 0}, {"de", "Deutsch", 2}, {"fr", "Fran\xC3\xA7" "ais", 3}, {"es", "Espa\xC3\xB1ol", 4}};

// Indice em kGameLanguages; vazio = codigo desconhecido.
std::optional<size_t> find_game_language(std::string_view code);

inline constexpr const wchar_t* kLanguageFile = L"idioma.toml";

// Arquivo ausente: vazio. Ilegivel ou com valor invalido: vazio, com o motivo em *warning.
std::optional<size_t> read_game_language(const std::filesystem::path& dir, std::string* warning);
// Troca so a chave `jogo`; um arquivo que nao e TOML nao e tocado.
bool save_game_language(const std::filesystem::path& dir, size_t index, std::string* error);

// A gravacao da campanha guarda o idioma (muda o que o jogo carrega): comentario "idioma <codigo>", so fora do ingles.
std::string           language_comment(size_t index);           // "" = ingles
std::optional<size_t> recorded_language(const std::string& recording);  // vazio = codigo desconhecido; sem comentario = ingles

} // namespace hh
