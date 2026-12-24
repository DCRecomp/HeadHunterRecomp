// SPDX-License-Identifier: MIT
// idioma.toml, ao lado do HeadHunter.exe: o idioma escolhido no menu do jogo. `jogo` e um dos idiomas de
// kGameLanguages (textos e menus; a dublagem e sempre em ingles). A linha de comando (--idioma) vence o arquivo, so naquela execucao.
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
    const char* pack = "";  // idioma do pacote de mods (BCP-47); vazio = vem no disco
};
// O jogo so distingue os quatro primeiros (f_8C07B670): japones e italiano caem no ingles. Os outros sao pacotes de mods
// (textos/<pack>.tsv); sem o pacote o jogo fica em ingles, com o motivo no log.
inline constexpr GameLanguage kGameLanguages[] = {
    {"en", "English", 0},
    {"de", "Deutsch", 2},
    {"fr", "Fran\xC3\xA7" "ais", 3},
    {"es", "Espa\xC3\xB1ol", 4},
    {"pt-br", "Portugu\xC3\xAAs (Brasil)", 0, "pt-BR"},
    {"ru", "\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9", 0, "ru"},
    {"ja", "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E", 0, "ja"},
    {"zh", "\xE4\xB8\xAD\xE6\x96\x87", 0, "zh-CN"}};

constexpr const char* language_tag(const GameLanguage& l) { return *l.pack ? l.pack : l.code; }  // BCP-47

// Indice em kGameLanguages; vazio = codigo desconhecido.
std::optional<size_t> find_game_language(std::string_view code);
std::string           game_language_codes(std::string_view separator);  // "en|de|...", para o uso e os avisos
// Pela lingua do sistema ("pt", "pt-BR", "zh"): o primeiro idioma dessa lingua.
std::optional<size_t> language_for_locale(std::string_view locale);

inline constexpr const wchar_t* kLanguageFile = L"idioma.toml";

// Arquivo ausente: vazio. Ilegivel ou com valor invalido: vazio, com o motivo em *warning.
std::optional<size_t> read_game_language(const std::filesystem::path& dir, std::string* warning);
// Troca so a chave `jogo`; um arquivo que nao e TOML nao e tocado.
bool save_game_language(const std::filesystem::path& dir, size_t index, std::string* error);

// A gravacao da campanha guarda o idioma (muda o que o jogo carrega): comentario "idioma <codigo>", so fora do ingles.
std::string           language_comment(size_t index);           // "" = ingles
std::optional<size_t> recorded_language(const std::string& recording);  // vazio = codigo desconhecido; sem comentario = ingles

} // namespace hh
