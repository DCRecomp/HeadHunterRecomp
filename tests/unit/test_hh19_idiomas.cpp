// SPDX-License-Identifier: MIT
// HH19 (idiomas): pacotes de mods, unidades de texto dos arquivos do jogo e codigos das letras. Todos os textos sao
// sinteticos: nada aqui vem do disco.
#include "test.h"

#include "localization/game_codepage.h"
#include "localization/game_texts.h"
#include "localization/locale.h"
#include "localization/mod_packages.h"

#include <filesystem>
#include <fstream>
#include <string>

using namespace hh::native::localization;
namespace fs = std::filesystem;

namespace {

struct Dir {
    fs::path p = fs::temp_directory_path() / "hh_hh19_idiomas";
    Dir() { fs::remove_all(p), fs::create_directories(p); }
    ~Dir() {
        std::error_code ec;
        fs::remove_all(p, ec);
    }
    fs::path put(const std::string& rel, const std::string& text) const {
        fs::create_directories((p / rel).parent_path());
        std::ofstream(p / rel, std::ios::binary) << text;
        return p / rel;
    }
};

TextPack pack(std::initializer_list<std::pair<std::string, std::u32string>> l) {
    TextPack p;
    for (const auto& [k, v] : l) p.texts[unit_key(k)] = v;
    return p;
}

TranslateOptions opts(const CodePage& page) {
    TranslateOptions o;
    o.breaks = page.wide();
    o.fits   = [&page](std::u32string_view t, size_t n) { return page.encode(t).size() <= n; };
    return o;
}

std::set<char32_t> many(char32_t from, int n) {
    std::set<char32_t> s;
    for (int i = 0; i < n; ++i) s.insert(from + char32_t(i));
    return s;
}

} // namespace

HH_TEST(idiomas_unit_key_and_pack_file) {
    HH_CHECK(unit_key("") == "cbf29ce484222325" && unit_key("a\r\nb") == unit_key("a\nb") && unit_key("a b") != unit_key("a\nb"));
    Dir         d;
    TextPack    p;
    std::string e;
    const auto  f = d.put("x.tsv", "\xEF\xBB\xBF# nota\r\n" + unit_key("Open") + "\tAbr\xC3\xAD\\nr\\t\\\\\r\nruim\n" + unit_key("Open") + "\toutra\n");
    HH_CHECK(load_text_pack(f, p, &e) && p.texts.size() == 1 && p.problems.size() == 1);
    HH_CHECK(p.texts[unit_key("Open")] == U"Abr\u00ED\nr\t\\");  // a primeira fica
    TextPack q;
    HH_CHECK(!load_text_pack(d.put("y.tsv", unit_key("Open") + "\t\xFF\n"), q, &e) && !e.empty() && q.texts.empty());
    HH_CHECK(!load_text_pack(d.p / "nada.tsv", q, &e));
}

HH_TEST(idiomas_file_kinds) {
    HH_CHECK(text_file_kind("HEADHUNTER\\Locale\\English\\SubTitle\\a.txt") == TextFile::Subtitles);
    HH_CHECK(text_file_kind("headhunter/locale/english/db/a.txt") == TextFile::Document);
    HH_CHECK(text_file_kind("HEADHUNTER\\Locale\\Inventory.csv") == TextFile::Inventory);
    HH_CHECK(text_file_kind("HEADHUNTER\\Locale\\String_Collection.csv") == TextFile::Csv0);
    HH_CHECK(text_file_kind("HEADHUNTER\\Locale\\S05.csv") == TextFile::Csv1);
    for (const char* no : {"HEADHUNTER\\Locale\\English\\Credits.txt", "HEADHUNTER\\Locale\\French\\a.txt", "XLocale\\a.csv", "MOVIES\\a.4xm", ""})
        HH_CHECK(text_file_kind(no) == TextFile::None);
}

HH_TEST(idiomas_csv) {
    const TextPack p = pack({{"Red door", U"Porta"}, {"Blue door", U"Azul;1"}, {"Old key", U"\"Chave\""}, {"Two", U"a\nb"}});
    const CodePage c = CodePage::make(p.chars());
    const auto     o = opts(c);
    auto           t = translate_file(TextFile::Csv0, "\"Red door;Tuer;K1\"\r\nBlue door;x;K2\nOld key;x;K3\nTwo;x;K4\nNew one;x;K5\n123;x;K6", p, o);
    HH_CHECK(t.text == U"\"Porta;Tuer;K1\"\nBlue door;x;K2\nOld key;x;K3\nTwo;x;K4\nNew one;x;K5\n123;x;K6");
    HH_CHECK(t.units == 5 && t.translated == 1 && t.rejected == 3);  // ';', aspas e quebra de linha: fica o original
    HH_CHECK(t.missing.size() == 1 && t.missing[0] == unit_key("New one"));
    t = translate_file(TextFile::Csv1, "Red door;Red door;x", p, o);
    HH_CHECK(t.text == U"Red door;Porta;x");
    const TextPack n = pack({{"Red door", std::u32string(31, U'a')}, {"Blue door", std::u32string(32, U'a')}});
    t = translate_file(TextFile::Inventory, "Red door;x\nBlue door;x", n, o);
    HH_CHECK(t.translated == 1 && t.rejected == 1 && t.text == std::u32string(31, U'a') + U";x\nBlue door;x");
    HH_CHECK(translate_file(TextFile::Csv0, "", p, o).text.empty());
}

HH_TEST(idiomas_subtitles_never_break_the_game_reader) {
    const std::string src = ";00:01;Hello there\nsecond line\n\n;00:05;Good bye\n";
    const auto        run = [&](const std::u32string& a) {
        const TextPack p = pack({{"Hello there\nsecond line", a}});
        const CodePage c = CodePage::make(p.chars());
        return translate_file(TextFile::Subtitles, src, p, opts(c));
    };
    auto t = run(U"Ol\u00E1\nsegunda");
    HH_CHECK(t.text == U";00:01;Ol\u00E1\nsegunda\n\n;00:05;Good bye\n" && t.translated == 1 && t.missing.size() == 1);
    // o leitor do jogo copia cada linha para 128 bytes da pilha e trata ';', '"' e '{' como marcas (parada no VBlank 99)
    for (const std::u32string& bad : {std::u32string(U"um; dois"), std::u32string(U"um \"dois\""), std::u32string(U"{um"), std::u32string(128, U'a'),
                                      U"ok\n" + std::u32string(128, U'a')}) {
        t = run(bad);
        HH_CHECK(t.rejected == 1 && t.translated == 0 && t.text == utf8_to_u32(src));
    }
    HH_CHECK(run(std::u32string(127, U'a')).translated == 1);
    HH_CHECK(run(std::u32string(127, U'\u00E3')).translated == 1);  // conta os bytes do jogo, nao os do UTF-8
}

HH_TEST(idiomas_subtitles_count_two_byte_letters) {
    TextPack p = pack({{"Hello", std::u32string(64, U'\u4E00')}});
    p.texts["0000000000000000"] = [] { std::u32string s; for (char32_t c : many(U'\u4E00', 400)) s += c; return s; }();
    const CodePage c = CodePage::make(p.chars());
    HH_CHECK(c.wide() && translate_file(TextFile::Subtitles, ";00:01;Hello", p, opts(c)).rejected == 1);
    p.texts[unit_key("Hello")] = std::u32string(63, U'\u4E00');
    HH_CHECK(translate_file(TextFile::Subtitles, ";00:01;Hello", p, opts(c)).translated == 1);
}

HH_TEST(idiomas_document) {
    const TextPack p = pack({{"First line\nsecond line", U"Tudo junto"}, {"Alone here", U"S\u00F3"}});
    const CodePage c = CodePage::make(p.chars());
    const auto     t = translate_file(TextFile::Document, "First line\r\nsecond line\r\n\r\nAlone here  \r\nOther words\r\n", p, opts(c));
    HH_CHECK(t.text == U"Tudo junto\n\nS\u00F3  \nOther words\n" && t.translated == 2 && t.units == 3);
}

HH_TEST(idiomas_codepage) {
    auto one = many(U'\u0410', 64);
    one.insert(U'\u00E9');
    const CodePage a = CodePage::make(one);
    auto           two = many(U'\u4E00', 1500);
    two.insert(U'\u00E9');
    const CodePage b = CodePage::make(two);
    HH_CHECK(!a.wide() && b.wide() && !a.dropped() && !b.dropped());
    for (const CodePage* c : {&a, &b}) {
        std::set<CodePage::Code> seen;
        for (const auto& [ch, k] : c->glyphs()) {
            HH_CHECK(seen.insert(k).second && k.lead >= 0x80 && !CodePage::icon(k.lead) && k.lead != CodePage::kSpace);
            HH_CHECK(!k.trail || (k.lead < 0xC0 && k.trail >= 0xC0 && !CodePage::icon(k.trail)));  // nunca ';', '"', '\n' ou icone
        }
    }
    std::u32string s = U"A \u0411\u00E9;";
    HH_CHECK(a.encode(s).size() == 5 && a.decode(a.encode(s)) == s);
    s = U"A \u4E05\u00E9;";
    HH_CHECK(b.encode(s).size() == 7 && b.decode(b.encode(s)) == s);
    HH_CHECK(b.encode(U"\u200B") == " " && a.encode(U"\u200B").empty() && a.encode(U"\u4E00") == "?");
    HH_CHECK(a.encode(U"\u00BA\u00B4") == "\xBA\xB4");                     // icones dos botoes passam
    HH_CHECK(CodePage::make(many(U'\u4E00', 6000)).dropped() > 0);         // o excesso e contado, nao sobrescreve
}

HH_TEST(idiomas_locale) {
    using V = std::vector<std::string>;
    HH_CHECK(canonical_language("PT-br") == "pt-BR" && canonical_language("pt_BR").empty());
    HH_CHECK((language_fallback("pt-BR") == V{"pt-BR", "pt"}) && language_fallback("").empty());
}

HH_TEST(idiomas_packages) {
    Dir               d;
    const std::string ok = "formato = 1\nid = \"textos-pt\"\nnome = \"T\"\nversao = \"1\"\nprioridade = 10\nidiomas = [\"pt-BR\"]\nprovisorio = true\n";
    d.put("a/mod.toml", ok + "jogo = [\"J 1\"]\n");
    d.put("a/textos/pt-BR.tsv", "");
    d.put("b/mod.toml", "formato = 2\nid = \"b\"\n");
    d.put("c/mod.toml", "id = \n");
    d.put("d/mod.toml", ok);  // id repetido
    d.put("e/mod.toml", "formato = 1\nid = \"e\"\njogo = \"outro\"\n");
    d.put("f/mod.toml", "formato = 1\nid = \"f\"\nidiomas = [\"x_y\"]\n");
    d.put("assets/nada.txt", "");  // sem mod.toml: nao e pacote
    const auto m = ModPackages::discover(d.p, "J 1");
    HH_CHECK(m.packages().size() == 1 && m.packages()[0].id == "textos-pt" && m.packages()[0].provisional && m.problems().size() == 5);
    HH_CHECK(m.find("textos/{idioma}.tsv", "pt-BR") && !m.find("textos/{idioma}.tsv", "ru") && !m.find("../b/mod.toml", ""));
    HH_CHECK(!safe_join(d.p, "../x") && !safe_join(d.p, "C:/x") && safe_join(d.p, "a/mod.toml"));
}
