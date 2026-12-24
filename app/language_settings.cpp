// SPDX-License-Identifier: MIT
#include "language_settings.h"

#include "platform/toml_edit.h"

#include <toml++/toml.hpp>

#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace hh {
namespace {

constexpr std::string_view kComment = "# idioma ";

bool read_text(const fs::path& p, std::string& out, bool& exists) {  // false = existe e nao pode ser lido
    std::error_code ec;
    exists = fs::exists(p, ec);
    if (ec) return false;
    if (!exists) return true;
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return !f.bad();
}

} // namespace

std::optional<size_t> find_game_language(std::string_view code) {
    for (size_t i = 0; i < std::size(kGameLanguages); ++i)
        if (code == kGameLanguages[i].code) return i;
    return std::nullopt;
}

std::string game_language_codes(std::string_view separator) {
    std::string s;
    for (const GameLanguage& l : kGameLanguages) s += (s.empty() ? std::string() : std::string(separator)) + l.code;
    return s;
}

std::optional<size_t> language_for_locale(std::string_view locale) {
    const std::string_view lang = locale.substr(0, locale.find_first_of("-_"));
    for (size_t i = 0; i < std::size(kGameLanguages); ++i)
        if (const std::string_view code = kGameLanguages[i].code; code.substr(0, code.find('-')) == lang) return i;
    return std::nullopt;
}

std::optional<size_t> read_game_language(const fs::path& dir, std::string* warning) {
    auto warn = [&](const std::string& w) {
        if (warning) *warning = w;
        return std::nullopt;
    };
    std::string text;
    bool        exists = false;
    if (!read_text(dir / kLanguageFile, text, exists)) return warn("idioma.toml nao pode ser lido");
    if (!exists) return std::nullopt;
    try {
        const toml::table t = toml::parse(text);
        const toml::node* n = t.get("jogo");
        if (!n) return std::nullopt;
        const auto code  = n->value_exact<std::string>();
        const auto index = code ? find_game_language(*code) : std::nullopt;
        if (!index) return warn("idioma.toml: jogo deve ser um destes: " + game_language_codes(", "));
        return index;
    } catch (const toml::parse_error& e) {
        return warn("idioma.toml ignorado, linha " + std::to_string(e.source().begin.line) + ": " + std::string(e.description()));
    }
}

bool save_game_language(const fs::path& dir, size_t index, std::string* error) {
    std::string text;
    bool        exists = false;
    if (index >= std::size(kGameLanguages) || !read_text(dir / kLanguageFile, text, exists)) {
        if (error) *error = "o arquivo nao pode ser lido";
        return false;
    }
    if (!exists)
        text = std::string("# Head Hunter - idioma (gravado pelo menu do jogo, F10 ou ESC). Apague para voltar ao padrao.\n") +
               "# jogo = textos e menus: " + game_language_codes(", ") + "; vale na proxima abertura\n"
               "# (en, de, fr e es vem no disco; os outros, dos pacotes em mods)\n";
    return native::toml_edit::set_value(text, {}, "jogo", std::string("\"") + kGameLanguages[index].code + "\"", error) &&
           native::toml_edit::write_file(dir / kLanguageFile, text, error);
}

std::string language_comment(size_t index) {
    return index && index < std::size(kGameLanguages) ? std::string("idioma ") + kGameLanguages[index].code : std::string();
}

std::optional<size_t> recorded_language(const std::string& recording) {
    std::istringstream in(recording);
    for (std::string l; std::getline(in, l);) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (l.rfind(kComment, 0) == 0) return find_game_language(std::string_view(l).substr(kComment.size()));
    }
    return 0;
}

} // namespace hh
