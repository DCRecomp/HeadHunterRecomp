// SPDX-License-Identifier: MIT
// HH19 (idiomas): os textos do jogo traduzidos por pacotes de mods. O jogo le os textos de arquivos do disco (Latin-1); a
// traducao troca cada UNIDADE (a fala de uma legenda, a celula de um CSV, o paragrafo ou a linha de um documento) pela do
// pacote. A chave da unidade e o hash do texto original (unit_key): o pacote nunca carrega o texto do jogo, e uma unidade
// sem traducao fica como no disco. Formato do arquivo do pacote (textos/<idioma>.tsv, UTF-8):
//   <16 hex da chave><TAB><traducao>      \n = quebra de linha, \t = tabulacao, \\ = barra; '#' no inicio = comentario
#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace hh::native::localization {

std::string    unit_key(std::string_view latin1);  // FNV-1a de 64 bits, 16 hex; quebras de linha como \n
std::u32string utf8_to_u32(std::string_view s);    // s bem formado (valid_utf8)

struct TextPack {
    std::unordered_map<std::string, std::u32string> texts;
    std::vector<std::string>                        problems;
    std::set<char32_t>                              chars() const;  // todos os caracteres usados
};
// Junta o arquivo ao pacote; uma chave que ja existe fica (os pacotes sao lidos do mais para o menos prioritario).
bool load_text_pack(const std::filesystem::path& file, TextPack& pack, std::string* error);

// Como o jogo le cada arquivo de texto.
enum class TextFile : uint8_t {
    None,        // nao e um texto traduzivel (creditos, outros recursos)
    Csv0,        // CSV com um idioma por coluna, o ingles na primeira
    Csv1,        // CSV com a chave na primeira coluna e o ingles na segunda
    Inventory,   // como o Csv0, com o nome limitado a 31 bytes no jogo
    Subtitles,   // ;MM:SS; e a fala
    Document,    // paragrafos e linhas
};
// Pelo caminho que o jogo pede (Locale\English\... e Locale\*.csv; maiusculas e barras indiferentes).
TextFile text_file_kind(std::string_view gamePath);

// U+200B no resultado: a linha pode quebrar ali (so com `breaks`: linguas sem espaco entre as palavras, nos textos longos
// que o proprio jogo quebra).
struct TranslateOptions {
    bool breaks = false;
    // devolve false se o texto codificado nao cabe em `limit` bytes (a unidade fica no original)
    std::function<bool(std::u32string_view text, size_t limit)> fits;
};
struct TranslatedFile {
    std::u32string text;
    uint32_t       units = 0, translated = 0, rejected = 0;
    std::vector<std::string> missing;  // chaves sem traducao (diagnostico)
};
TranslatedFile translate_file(TextFile kind, std::string_view latin1, const TextPack& pack, const TranslateOptions& o);

} // namespace hh::native::localization
