// SPDX-License-Identifier: MIT
#include "platform/toml_edit.h"

#include <toml++/toml.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <system_error>

namespace fs = std::filesystem;

namespace hh::native::toml_edit {
namespace {

std::string lower(std::string_view s) {
    std::string out(s);
    for (char& ch : out) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

// Posicao no texto de uma linha e coluna do toml++ (a partir de 1; a coluna conta caracteres, nao bytes).
size_t offset_of(const std::string& t, toml::source_position p) {
    size_t i = t.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    for (uint32_t line = 1; line < p.line && i < t.size(); ++i)
        if (t[i] == '\n') ++line;
    for (uint32_t col = 1; col < p.column && i < t.size(); ++col) {
        ++i;
        while (i < t.size() && (static_cast<unsigned char>(t[i]) & 0xC0) == 0x80) ++i;
    }
    return i;
}

size_t line_start(const std::string& t, size_t i) {
    const size_t n = i ? t.rfind('\n', i - 1) : std::string::npos;
    return n == std::string::npos ? 0 : n + 1;
}

toml::table* find_table(toml::table& doc, const std::vector<std::string>& path, bool create) {
    toml::table* t = &doc;
    for (const std::string& name : path) {
        toml::table* next = nullptr;
        for (auto&& [k, n] : *t)
            if (lower(k.str()) == lower(name)) next = n.as_table();
        if (!next && create && !t->contains(name)) next = t->insert(name, toml::table{}).first->second.as_table();
        if (!next) return nullptr;
        t = next;
    }
    return t;
}

std::string header(const std::vector<std::string>& path) {
    std::string h = "[";
    for (size_t i = 0; i < path.size(); ++i) {
        const bool bare = std::all_of(path[i].begin(), path[i].end(), [](unsigned char ch) { return std::isalpha(ch) || ch == '_'; });
        h += (i ? "." : "") + (bare ? path[i] : "\"" + path[i] + "\"");
    }
    return h + "]";
}

bool fail(std::string* error, const std::string& why) {
    if (error) *error = why;
    return false;
}

} // namespace

bool set_value(std::string& text, const std::vector<std::string>& path, const std::string& key, const std::string& value,
               std::string* error) {
    try {
        toml::table       want  = toml::parse(text);
        const toml::table fresh = toml::parse("v = " + value);
        std::string       out   = text;
        const std::string nl    = text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
        toml::table*      t     = find_table(want, path, false);

        // a chave como esta escrita no arquivo (pode haver mais de uma grafia: as duas mudam)
        std::vector<std::pair<std::string, toml::source_region>> found;
        if (t)
            for (auto&& [k, n] : *t)
                if (lower(k.str()) == lower(key)) found.push_back({std::string(k.str()), n.source()});
        std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) {  // do fim para o comeco: as posicoes valem
            return std::pair(a.second.begin.line, a.second.begin.column) > std::pair(b.second.begin.line, b.second.begin.column);
        });
        for (const auto& [name, src] : found) {
            const size_t a = offset_of(out, src.begin), b = offset_of(out, src.end);
            if (b <= a) return fail(error, "posicao de " + name + " nao encontrada");
            out.replace(a, b - a, value);
            t->insert_or_assign(name, *fresh.get("v"));
        }
        if (found.empty()) {
            const std::string line = key + " = " + value + nl;
            auto              append = [&](const std::string& s) {
                if (!out.empty() && out.back() != '\n') out += nl;
                out += s;
            };
            if (path.empty()) {  // raiz: antes da primeira secao
                size_t at = std::string::npos;
                for (auto&& [k, n] : want)
                    if (n.is_table() && !n.as_table()->is_inline()) at = std::min(at, line_start(out, offset_of(out, n.source().begin)));
                if (at == std::string::npos) append(line);
                else out.insert(at, line);
            } else if (t) {  // logo depois do cabecalho da secao
                size_t at = out.find('\n', offset_of(out, t->source().begin));
                if (at == std::string::npos) append(line);
                else out.insert(at + 1, line);
            } else append(nl + header(path) + nl + line);
            t = find_table(want, path, true);
            if (!t) return fail(error, "a secao " + header(path) + " nao pode ser criada");
            t->insert_or_assign(key, *fresh.get("v"));
        }
        if (toml::parse(out) != want) return fail(error, "o arquivo tem um formato que o menu nao sabe mudar");
        text = std::move(out);
        return true;
    } catch (const toml::parse_error& e) {
        return fail(error, "linha " + std::to_string(e.source().begin.line) + ": " + std::string(e.description()));
    }
}

bool write_file(const fs::path& path, const std::string& text, std::string* error) {
    fs::path tmp = path;
    tmp += L".tmp";
    std::error_code ec;
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << text;
        out.close();
        if (!out) {
            fs::remove(tmp, ec);
            return fail(error, "sem permissao ou sem espaco para gravar");
        }
    }
    fs::rename(tmp, path, ec);
    if (!ec) return true;
    std::error_code ignore;
    fs::remove(tmp, ignore);
    return fail(error, "nao foi possivel trocar o arquivo (erro " + std::to_string(ec.value()) + ")");
}

} // namespace hh::native::toml_edit
