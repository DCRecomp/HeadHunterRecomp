// SPDX-License-Identifier: MIT
// HH19 (idiomas): pacotes de mods, unidades de texto dos arquivos do jogo e codigos das letras. Todos os textos sao
// sinteticos: nada aqui vem do disco.
#include "test.h"

#include "localization/font_extension.h"
#include "localization/game_codepage.h"
#include "localization/game_texts.h"
#include "localization/locale.h"
#include "localization/mod_packages.h"

#include <algorithm>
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

// O jogo guarda os textos do CSV numa tabela pelo hash dos 10 primeiros bytes da chave, com sinal: um byte acima de 0x7F
// escrevia fora dela. Em japones e chines o espaco da chave virava 0xA0 e o jogo parava ao carregar o L.E.I.L.A. Office.
HH_TEST(idiomas_csv_key_keeps_the_disc_bytes) {
    for (const char32_t from : {U'\u0430', U'\u4E00'}) {  // um e dois bytes por letra
        TextPack p                       = pack({{"Big red door", std::u32string{from, U' ', char32_t(from + 1)}}});
        for (char32_t c : many(from, from == U'\u4E00' ? 600 : 2)) p.texts["x"] += c;
        const CodePage    c = CodePage::make(p.chars());
        const auto        t = translate_file(TextFile::Csv1, "Big red door;Big red door;Grosse Tuer", p, opts(c));
        const std::string b = c.encode(t.text);
        HH_CHECK(c.wide() == (from == U'\u4E00') && t.translated == 1);
        HH_CHECK(b.rfind("Big red door;", 0) == 0);
        HH_CHECK(b.substr(13, b.find(';', 13) - 13) == c.encode(std::u32string{from, U' ', char32_t(from + 1)}));  // o texto, com o espaco visivel
    }
}

// Os modelos do jogo (os nomes do mapa da cidade) usam a textura da fonte com UVs proprias: as da tabela nao podem mudar,
// a original fica no canto da folha e so as letras novas ficam fora dela.
HH_TEST(idiomas_font_keeps_original_uvs) {
    const FontSpec& f = *find_game_font("Font_Estile");
    const float     W = float(f.texture.width), H = float(f.texture.height);
    FontTable       t;
    const auto      put = [&](uint8_t c, int col) {
        t.uv[c]    = {float(col * 16) / W, 0, float(col * 16 + 12) / W, float(f.lineHeight) / H};
        t.width[c] = 12;
    };
    int col = 0;
    for (uint8_t c : {'H', 'a', 'n', 'x'}) put(c, col++);
    put(0xF1, col);  // n com til: empresta o acento
    const CodePage page = CodePage::make({U'\u00E3'});
    const auto     e    = ExtendedFont::make(f, t, page, nullptr);
    HH_CHECK(e && e->factor() >= 2 && e->glyphs() == 1);
    for (uint8_t c : {uint8_t('H'), uint8_t('a'), uint8_t('n'), uint8_t('x')}) HH_CHECK(e->table().uv[c] == t.uv[c]);
    const std::string code = page.encode(U"\u00E3");
    HH_CHECK(code.size() == 1);
    const FontTable::Uv n = e->table().uv[uint8_t(code[0])];
    HH_CHECK(!n.empty() && (n.x0 >= 1 || n.y0 >= 1) && n.x1 <= float(e->factor()) && n.y1 <= float(e->factor()));
    std::vector<uint32_t> px(size_t(f.texture.width) * f.texture.height);
    for (size_t i = 0; i < px.size(); ++i) px[i] = 0xFF808080u + uint32_t(i % 97);
    const auto a = e->atlas(px, nullptr);
    HH_CHECK(a.tiles == e->factor() && hh::native::render::replacement_compatible(f.texture, a));
    bool same = true;
    for (uint32_t y = 0; y < f.texture.height; ++y)
        for (uint32_t x = 0; x < f.texture.width; ++x) same &= a.argb[size_t(y) * a.width + x] == px[size_t(y) * f.texture.width + x];
    HH_CHECK(same);
}

HH_TEST(idiomas_font_zoom_signs) {
    // ＋ e −: mesma largura, no mesmo centro e maiores que as maiusculas, em todas as fontes e sem fonte do sistema
    const CodePage page = CodePage::make({U'\uFF0B', U'\u2212'});
    for (const FontSpec& f : game_fonts()) {
        FontTable t;
        t.uv['H'] = {0, 0, 8.f / float(f.texture.width), float(f.lineHeight) / float(f.texture.height)}, t.width['H'] = 8;
        const auto e = ExtendedFont::make(f, t, page, nullptr);
        HH_CHECK(e && e->missing() == 0 && e->glyphs() == 2);
        const auto a = e->atlas(std::vector<uint32_t>(size_t(f.texture.width) * f.texture.height, 0xFFFFFFFFu), nullptr);
        int        box[2][4];
        for (int k = 0; k < 2; ++k) {
            const uint8_t code = page.glyphs().at(k ? U'\u2212' : U'\uFF0B').lead;
            const auto&   u    = e->table().uv[code];
            const int     x0 = int(u.x0 * float(f.texture.width) + .5f), y0 = int(u.y0 * float(f.texture.height) + .5f);
            const int     w = int(u.x1 * float(f.texture.width) + .5f) - x0;
            int*          b = box[k];
            b[0] = b[1] = 999, b[2] = b[3] = -1;
            for (int y = 0; y < f.lineHeight; ++y)
                for (int x = 0; x < w; ++x)
                    if ((a.argb[size_t(y0 + y) * a.width + size_t(x0 + x)] & 0xFF000000u) && (a.argb[size_t(y0 + y) * a.width + size_t(x0 + x)] & 0xFFu) > 128)
                        b[0] = std::min(b[0], x), b[1] = std::min(b[1], y), b[2] = std::max(b[2], x), b[3] = std::max(b[3], y);
        }
        HH_CHECK(box[0][0] == box[1][0] && box[0][2] == box[1][2] && box[0][0] > 0);
        HH_CHECK(box[0][1] + box[0][3] == f.capTop + f.baseline - 3 && box[1][1] + box[1][3] == f.capTop + f.baseline - 3);
        HH_CHECK(box[0][3] - box[0][1] == box[0][2] - box[0][0] && box[0][3] - box[0][1] + 1 == f.baseline - f.capTop + 4);
        HH_CHECK(box[1][3] - box[1][1] + 1 >= 3);
    }
}

HH_TEST(idiomas_font_glyph_stays_in_its_cell) {
    // um sinal mais alto que a linha riscava a letra da celula vizinha (a tela de carregar com U+254B no pacote)
    const auto raster = make_glyph_raster();
    if (!raster) return;
    GlyphStyle s;
    s.families = {"Microsoft YaHei", "Yu Gothic", "Segoe UI", "Arial"};
    for (const char32_t ch : {U'\u254B', U'H'}) {
        const GlyphCell      c{ch, 24, 40, 24, 32, 36, 38};
        std::vector<uint8_t> cov;
        HH_CHECK(raster->draw(s, 32, 1.25f, std::span(&c, 1), 64, 64, cov) && cov.size() == 64 * 64);
        int in = 0, out = 0;
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) (x >= 24 && x < 36 && y >= 32 && y < 38 ? in : out) += cov[size_t(y) * 64 + size_t(x)] != 0;
        HH_CHECK(out == 0 && (in > 0 || raster->advances(s, std::span(&ch, 1))[0] < 0));
    }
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
