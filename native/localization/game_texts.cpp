// SPDX-License-Identifier: MIT
#include "localization/game_texts.h"

#include "localization/locale.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>

namespace hh::native::localization {
namespace {

constexpr size_t kInventoryName = 31, kCell = 511, kLine = 1024, kSubtitleLine = 127;

bool blank(std::string_view s) { return s.find_first_not_of(" \t\v\f") == std::string_view::npos; }

// uma unidade tem ao menos duas letras seguidas (numeros, separadores e codigos soltos nao sao texto)
bool has_words(std::string_view s) {
    int run = 0;
    for (unsigned char c : s) {
        run = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ? run + 1 : 0;
        if (run == 2) return true;
    }
    return false;
}

std::u32string widen(std::string_view latin1) {
    std::u32string w;
    for (unsigned char c : latin1) w += char32_t(c);
    return w;
}

bool cjk(char32_t c) { return (c >= 0x2E80 && c < 0xA000) || (c >= 0xAC00 && c < 0xD7B0) || (c >= 0xF900 && c < 0xFB00) || (c >= 0xFF00 && c < 0xFFF0); }
// nao comeca linha / nao termina linha
bool closes(char32_t c) { return std::u32string_view(U"、。，．・：；？！）」』】〕〉》”’ーぁぃぅぇぉっゃゅょァィゥェォッャュョ…～,.!?:;)").find(c) != std::u32string_view::npos; }
bool opens(char32_t c) { return std::u32string_view(U"（「『【〔〈《“‘(").find(c) != std::u32string_view::npos; }

// pontos de quebra para o laco do jogo (corta na ultima quebra que cabe e mede tudo a cada tentativa: poucos pontos)
std::u32string with_breaks(const std::u32string& s) {
    std::u32string out;
    int            since = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        out += s[i], ++since;
        if (s[i] == U' ' || s[i] == U'\n') {
            if (s[i] == U' ') out += U'\u200B';
            since = 0;
            continue;
        }
        if (i + 1 >= s.size() || s[i + 1] == U' ' || s[i + 1] == U'\n' || opens(s[i]) || closes(s[i + 1])) continue;
        if ((cjk(s[i]) || cjk(s[i + 1])) && (since >= 3 || closes(s[i]))) out += U'\u200B', since = 0;
    }
    return out;
}

class Translator {
public:
    Translator(TextFile kind, const TextPack& p, const TranslateOptions& o) : kind_(kind), p_(p), o_(o) {}
    TranslatedFile out;

    const std::u32string* find(std::string_view unit) const {
        const auto it = p_.texts.find(unit_key(unit));
        return it == p_.texts.end() ? nullptr : &it->second;
    }
    void raw(std::string_view latin1, bool wraps = false) {
        const std::u32string w = widen(latin1);
        out.text += wraps && o_.breaks ? with_breaks(w) : w;
    }
    // A chave que o jogo procura, byte a byte como no disco: com letras de dois bytes o espaco visivel e outro codigo (0xA0),
    // e o hash do jogo, com sinal, escrevia antes da propria tabela (o jogo parava). U+200B e o espaco 0x20 do CodePage.
    void key(std::string_view latin1) {
        std::u32string w = widen(latin1);
        if (o_.breaks) std::replace(w.begin(), w.end(), U' ', U'\u200B');
        out.text += w;
    }
    // a unidade traduzida ou o original
    void unit(std::string_view s, size_t limit, bool wraps = false) {
        if (!has_words(s)) return raw(s, wraps);
        ++out.units;
        const std::u32string* t = find(s);
        if (!t) {
            out.missing.push_back(unit_key(s));
            return raw(s, wraps);
        }
        if (!safe(s, *t) || (o_.fits && !o_.fits(*t, limit))) {
            ++out.rejected;
            return raw(s, wraps);
        }
        ++out.translated;
        out.text += wraps && o_.breaks ? with_breaks(*t) : *t;
    }

    // O leitor do jogo nao confere nada: um ';' numa legenda vira uma marca de tempo e ele escreve por cima da propria
    // pilha (o jogo parava). O texto traduzido nao pode trazer separadores que o original nao tem.
    bool safe(std::string_view s, const std::u32string& t) const {
        if (kind_ == TextFile::Document) return true;
        for (char c : {';', '"', '{'})
            if (std::count(t.begin(), t.end(), char32_t(c)) != std::count(s.begin(), s.end(), c)) return false;
        if (kind_ != TextFile::Subtitles) return t.find(U'\n') == std::u32string::npos;
        for (size_t i = 0; i <= t.size();) {  // cada linha da legenda cabe em 128 bytes da pilha do leitor
            const size_t e = std::min(t.find(U'\n', i), t.size());
            if (o_.fits && !o_.fits(std::u32string_view(t).substr(i, e - i), kSubtitleLine)) return false;
            i = e + 1;
        }
        return true;
    }

    void csv(std::string_view s, size_t column, size_t limit) {
        size_t i = 0;
        while (i < s.size()) {  // uma linha por vez
            const size_t e    = std::min(s.find('\n', i), s.size());
            size_t       cell = i;
            for (size_t col = 0; cell <= e; ++col) {
                const size_t end = std::min(s.find(';', cell), e);
                std::string_view v = s.substr(cell, end - cell);
                if (col == column) {
                    // aspas da celula ficam fora da unidade
                    const bool q0 = !v.empty() && v.front() == '"', q1 = v.size() > size_t(q0) && v.back() == '"';
                    if (q0) out.text += U'"', v.remove_prefix(1);
                    if (q1) v.remove_suffix(1);
                    unit(v, limit);
                    if (q1) out.text += U'"';
                } else if (kind_ == TextFile::Csv1 && col == 0) {
                    key(v);
                } else {
                    raw(v);
                }
                if (end < e) out.text += U';';
                cell = end + 1;
                if (end == e) break;
            }
            if (e < s.size()) out.text += U'\n';
            i = e + 1;
        }
    }

    // ;MM:SS; seguido da fala, ate a proxima marca no comeco de uma linha
    void subtitles(std::string_view s) {
        size_t i = 0;
        while (i < s.size()) {
            const size_t m = mark(s, i);
            if (!m) {  // antes da primeira marca
                const size_t e = std::min(s.find('\n', i), s.size() - 1) + 1;
                raw(s.substr(i, e - i));
                i = e;
                continue;
            }
            raw(s.substr(i, m));
            size_t e = i + m;
            while (e < s.size()) {
                const size_t n = s.find('\n', e);
                if (n == std::string_view::npos) { e = s.size(); break; }
                e = n + 1;
                if (e < s.size() && mark(s, e)) break;
            }
            std::string_view text = s.substr(i + m, e - i - m);
            const size_t     last = text.find_last_not_of("\n ");
            const size_t     len  = last == std::string_view::npos ? 0 : last + 1;
            unit(text.substr(0, len), kLine);
            raw(text.substr(len));
            i = e;
        }
    }

    // paragrafos (linhas seguidas sem linha em branco): o paragrafo inteiro, se o pacote o tem; senao, linha a linha
    void document(std::string_view s) {
        size_t i = 0;
        while (i < s.size()) {
            size_t e = i, n = 0;
            std::vector<std::string_view> lines;
            while (e < s.size()) {
                n = std::min(s.find('\n', e), s.size());
                if (blank(s.substr(e, n - e))) break;
                lines.push_back(s.substr(e, n - e));
                e = n + 1;
            }
            if (lines.empty()) {
                raw(s.substr(i, n - i));
                if (n < s.size()) out.text += U'\n';
                i = n + 1;
                continue;
            }
            const size_t           end = size_t(lines.back().data() + lines.back().size() - s.data());
            const std::string_view par = s.substr(i, end - i);
            if (lines.size() > 1 && find(par)) {
                unit(par, 8000);
            } else {
                for (size_t k = 0; k < lines.size(); ++k) {
                    const size_t len = lines[k].find_last_not_of(" \t") + 1;
                    unit(lines[k].substr(0, len), 8000, true);
                    raw(lines[k].substr(len));
                    if (k + 1 < lines.size()) out.text += U'\n';
                }
            }
            if (end < s.size()) out.text += U'\n';
            i = end + 1;
        }
    }

private:
    // tamanho de ";MM:SS;" em i, 0 = nao e marca
    static size_t mark(std::string_view s, size_t i) {
        auto   digit = [&](size_t k) { return k < s.size() && s[k] >= '0' && s[k] <= '9'; };
        size_t k     = i;
        if (k >= s.size() || s[k] != ';' || !digit(++k)) return 0;
        while (digit(k)) ++k;
        if (k >= s.size() || s[k] != ':' || !digit(++k)) return 0;
        while (digit(k)) ++k;
        return k < s.size() && s[k] == ';' ? k + 1 - i : 0;
    }
    const TextFile          kind_;
    const TextPack&         p_;
    const TranslateOptions& o_;
};

} // namespace

std::string unit_key(std::string_view latin1) {
    uint64_t h = 0xCBF29CE484222325ull;
    for (size_t i = 0; i < latin1.size(); ++i) {
        if (latin1[i] == '\r') continue;
        h = (h ^ uint8_t(latin1[i])) * 0x100000001B3ull;
    }
    char b[17];
    std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(h));
    return b;
}

std::u32string utf8_to_u32(std::string_view s) {
    std::u32string out;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const int           n = c < 0x80 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
        char32_t            v = n == 0 ? c : c & (0x3F >> n);
        for (int k = 1; k <= n && i + size_t(k) < s.size(); ++k) v = (v << 6) | (static_cast<unsigned char>(s[i + size_t(k)]) & 0x3F);
        out += v;
        i += size_t(n) + 1;
    }
    return out;
}

std::set<char32_t> TextPack::chars() const {
    std::set<char32_t> s;
    for (const auto& [k, t] : texts) s.insert(t.begin(), t.end());
    return s;
}

bool load_text_pack(const std::filesystem::path& file, TextPack& pack, std::string* error) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        if (error) *error = "nao abre";
        return false;
    }
    const std::string all((std::istreambuf_iterator<char>(in)), {});
    std::string_view  s(all);
    if (s.substr(0, 3) == "\xEF\xBB\xBF") s.remove_prefix(3);
    if (!valid_utf8(s)) {
        if (error) *error = "nao e UTF-8";
        return false;
    }
    size_t no = 0;
    for (size_t i = 0; i < s.size();) {
        const size_t     e = std::min(s.find('\n', i), s.size());
        std::string_view l = s.substr(i, e - i);
        i                  = e + 1, ++no;
        if (!l.empty() && l.back() == '\r') l.remove_suffix(1);
        if (l.empty() || l.front() == '#') continue;
        if (l.size() < 18 || l[16] != '\t' || l.substr(0, 16).find_first_not_of("0123456789abcdef") != std::string_view::npos) {
            pack.problems.push_back("linha " + std::to_string(no) + ": esperado <chave><TAB><texto>");
            continue;
        }
        std::string t;
        for (size_t k = 17; k < l.size(); ++k) {
            if (l[k] != '\\' || k + 1 >= l.size()) { t += l[k]; continue; }
            const char c = l[++k];
            t += c == 'n' ? "\n" : c == 't' ? "\t" : c == '\\' ? "\\" : std::string("\\") + c;
        }
        pack.texts.try_emplace(std::string(l.substr(0, 16)), utf8_to_u32(t));
    }
    return true;
}

TextFile text_file_kind(std::string_view gamePath) {
    std::string p;
    for (char c : gamePath) p += c == '/' ? '\\' : c >= 'a' && c <= 'z' ? char(c - 32) : c;
    const size_t at = p.find("LOCALE\\");
    if (at == std::string::npos || (at && p[at - 1] != '\\')) return TextFile::None;
    p.erase(0, at + 7);
    auto ends = [&](std::string_view e) { return p.size() >= e.size() && p.compare(p.size() - e.size(), e.size(), e) == 0; };
    if (ends(".CSV")) {
        if (ends("INVENTORY.CSV")) return TextFile::Inventory;
        return ends("DATABASE_CAPTIONS.CSV") || ends("STRING_COLLECTION.CSV") ? TextFile::Csv0 : TextFile::Csv1;
    }
    if (p.rfind("ENGLISH\\", 0) != 0 || !ends(".TXT") || ends("\\CREDITS.TXT")) return TextFile::None;
    return p.find("SUBTITLE") != std::string::npos ? TextFile::Subtitles : TextFile::Document;
}

TranslatedFile translate_file(TextFile kind, std::string_view latin1, const TextPack& pack, const TranslateOptions& o) {
    std::string s(latin1);
    std::erase(s, '\r');  // o jogo ignora
    Translator t(kind, pack, o);
    switch (kind) {
    case TextFile::None: t.raw(s); break;
    case TextFile::Csv0: t.csv(s, 0, kCell); break;
    case TextFile::Csv1: t.csv(s, 1, kCell); break;
    case TextFile::Inventory: t.csv(s, 0, kInventoryName); break;
    case TextFile::Subtitles: t.subtitles(s); break;
    case TextFile::Document: t.document(s); break;
    }
    return std::move(t.out);
}

} // namespace hh::native::localization
