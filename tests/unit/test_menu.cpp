// SPDX-License-Identifier: MIT
// Menu do jogo: troca de um valor no TOML do jogador, graficos.toml, troca de botoes no controles.toml e o modelo do menu.
#include "test.h"

#include "platform/input.h"
#include "platform/toml_edit.h"
#include "language_settings.h"
#include "localization/locale.h"
#include "menu_texts.h"
#include "settings_menu.h"
#include "video_settings.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace hh;
namespace fs = std::filesystem;
namespace ni = hh::native::input;
namespace te = hh::native::toml_edit;
using V      = std::vector<std::string>;

namespace {

struct Dir {
    fs::path p = fs::temp_directory_path() / "hh_menu_tests";
    Dir() { fs::remove_all(p), fs::create_directories(p); }
    ~Dir() {
        std::error_code ec;
        fs::remove_all(p, ec);
    }
};
std::string get(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}
void put(const fs::path& p, const std::string& t) { std::ofstream(p, std::ios::binary) << t; }

V keysOf(const std::string& text, const std::string& action) {
    std::string err;
    auto        m = ni::ActionMap::parse(text, &err);
    return m ? m.value().controls_of(action, false) : V{"ERRO " + err};
}
V padOf(const std::string& text, const std::string& action, const std::string& guid = "") {
    std::string err;
    auto        m = ni::ActionMap::parse(text, &err);
    return m ? m.value().controls_of(action, true, guid) : V{"ERRO " + err};
}

// Dono falso: guarda o que o menu pediu.
struct Owner {
    std::vector<std::string> calls;
    std::string              error;
    SettingsMenu*            menu = nullptr;
    SettingsMenu::Actions    actions() {
        SettingsMenu::Actions a;
        a.fullscreen = [this](bool on) { calls.push_back(on ? "tela" : "janela"); if (error.empty()) menu->state.fullscreen = on; return error; };
        a.vsync      = [this](bool on) { calls.push_back(on ? "vsync" : "sem-vsync"); if (error.empty()) menu->state.vsync = on; return error; };
        a.height     = [this](uint32_t h) { calls.push_back(std::to_string(h)); if (error.empty()) menu->state.nextHeight = h; return error; };
        a.language   = [this](uint32_t i) { calls.push_back(kGameLanguages[i].code); if (error.empty()) menu->state.nextLanguage = i; return error; };
        a.controls   = [](const std::string& n, bool pad) { return ni::ActionMap::defaults().controls_of(n, pad); };
        a.rebind     = [this](const std::string& n, const std::string& c, bool pad) { calls.push_back(n + "=" + c + (pad ? " (controle)" : "")); return error; };
        a.restore    = [this](bool pad) { calls.push_back(pad ? "padrao controle" : "padrao teclado"); return error; };
        a.quit       = [this] { calls.push_back("sair"); };
        return a;
    }
};
using Nav = SettingsMenu::Nav;
void times(SettingsMenu& m, Nav n, int k) { while (k-- > 0) m.nav(n); }

} // namespace

HH_TEST(toml_edit_changes_only_the_value) {
    std::string e;
    for (const std::string nl : {"\n", "\r\n"}) {
        const std::string in = "\xEF\xBB\xBF# cabe\xC3\xA7" "alho" + nl + "a = 1  # um" + nl + "nome = \"\xC3\xA9\" # b = 3" + nl + nl +
                               "[s] # sec" + nl + "Lista = [\"x\", # interno" + nl + " \"y\"] # fim" + nl + "z = 0";
        std::string t = in;
        HH_CHECK(te::set_value(t, {}, "a", "22", &e));
        std::string want = in;
        want.replace(want.find("a = 1"), 5, "a = 22");
        HH_CHECK(t == want);
        HH_CHECK(te::set_value(t, {"s"}, "lista", "\"q\"", &e));  // sem diferenca de maiusculas, valor de varias linhas
        HH_CHECK(t.find("Lista = \"q\" # fim" + nl) != std::string::npos && t.find("interno") == std::string::npos);
        HH_CHECK(te::set_value(t, {}, "novo", "true", &e));  // na raiz: antes da primeira secao
        HH_CHECK(t.find("novo = true" + nl) < t.find("[s]"));
        HH_CHECK(te::set_value(t, {"s"}, "w", "1", &e) && t.find("[s] # sec" + nl + "w = 1" + nl) != std::string::npos);
        HH_CHECK(te::set_value(t, {"perfis", "03ab"}, "A", "\"b\"", &e) && t.find("[perfis.\"03ab\"]" + nl + "A = \"b\"") != std::string::npos);
        HH_CHECK(t.find("z = 0" + nl) != std::string::npos);  // a ultima linha nao tinha fim
    }
    std::string vazio;
    HH_CHECK(te::set_value(vazio, {}, "a", "1", &e) && vazio == "a = 1\n");
}

HH_TEST(toml_edit_refuses_what_it_cannot_change) {
    for (const std::string in : {"a = \n", "s = { b = 1 }\n", "s = 3\n"}) {
        std::string t = in, e;
        HH_CHECK(!te::set_value(t, {"s"}, "c", "1", &e));
        HH_CHECK(t == in && !e.empty());
    }
}

HH_TEST(video_settings_round_trip_and_bad_files) {
    Dir         d;
    std::string w, e;
    const auto  f = d.p / kVideoFile;
    HH_CHECK(read_video_settings(d.p, &w) == VideoSettings{} && w.empty());
    HH_CHECK(save_video_settings(d.p, {.vsync = false}, &e));
    HH_CHECK((read_video_settings(d.p, &w) == VideoSettings{.vsync = false}) && w.empty());  // so o que o jogador mudou
    HH_CHECK(save_video_settings(d.p, {.fullscreen = true, .height = 1440}, &e));
    HH_CHECK((read_video_settings(d.p, &w) == VideoSettings{true, false, 1440u}) && w.empty());
    HH_CHECK(get(f).rfind("# Head Hunter", 0) == 0 && !fs::exists(d.p / "graficos.toml.tmp"));

    put(f, "vsync = \"sim\" # meu\nresolucao = 1000\ntela_cheia = true\noutra = 7\n");
    HH_CHECK((read_video_settings(d.p, &w) == VideoSettings{.fullscreen = true}));
    HH_CHECK(w.find("vsync") != std::string::npos && w.find("resolucao") != std::string::npos);
    HH_CHECK(save_video_settings(d.p, {.vsync = true}, &e));
    HH_CHECK(get(f) == "vsync = true # meu\nresolucao = 1000\ntela_cheia = true\noutra = 7\n");

    put(f, "vsync = \n");  // nao e TOML: avisa e nao toca
    w.clear();
    HH_CHECK(read_video_settings(d.p, &w) == VideoSettings{} && !w.empty());
    HH_CHECK(!save_video_settings(d.p, {.vsync = true}, &e) && !e.empty() && get(f) == "vsync = \n");
}

HH_TEST(menu_actions_cover_the_default_map) {
    const auto& k = ni::ActionMap::menu_actions(false);
    const auto& p = ni::ActionMap::menu_actions(true);
    HH_CHECK(k.size() == 15 && p.size() == 11);
    const auto d = ni::ActionMap::defaults();
    for (const auto& a : k) HH_CHECK(!d.controls_of(a, false).empty());
    for (const auto& a : p) HH_CHECK(!d.controls_of(a, true).empty());
}

HH_TEST(rebind_keyboard_swaps_and_keeps_the_file) {
    std::string       t = ni::ActionMap::default_text(), e;
    const std::string before = t;
    HH_CHECK(keysOf(t, "A") == V{"Z"} && keysOf(t, "B") == V{"X"});
    HH_CHECK(ni::ActionMap::rebind(t, "A", "X", false, "", &e));
    HH_CHECK(keysOf(t, "A") == V{"X"} && keysOf(t, "B") == V{"Z"});  // troca
    HH_CHECK(ni::ActionMap::rebind(t, "A", "F2", false, "", &e) && keysOf(t, "A") == V{"F2"} && keysOf(t, "B") == V{"Z"});
    HH_CHECK(padOf(t, "A") == V{"a"});
    HH_CHECK(std::count(t.begin(), t.end(), '#') == std::count(before.begin(), before.end(), '#'));  // comentarios ficam
    HH_CHECK(ni::ActionMap::rebind(t, "START", "F2", false, "", &e) && keysOf(t, "A") == V{"ENTER"});
    HH_CHECK(ni::ActionMap::restore_defaults(t, false, "", &e));
    for (const auto& a : ni::ActionMap::menu_actions(false)) HH_CHECK(keysOf(t, a) == ni::ActionMap::defaults().controls_of(a, false));

    for (const std::string bad : {"ESC", "", "NADA"}) {
        std::string u = before;
        HH_CHECK(!ni::ActionMap::rebind(u, "A", bad, false, "", &e) && u == before);
    }
    std::string broken = "[teclado\nA = 1";
    const auto  copy   = broken;
    e.clear();
    HH_CHECK(!ni::ActionMap::rebind(broken, "A", "X", false, "", &e) && !e.empty() && broken == copy);
    HH_CHECK(!ni::ActionMap::restore_defaults(broken, false, "", &e) && broken == copy);
}

HH_TEST(rebind_gamepad_writes_where_the_pad_reads) {
    const std::string g = "030000005e0400008e02000000000000";
    std::string       e, t = "[controle]\nA = \"a\"\n[perfis.\"" + g + "\"]\nnome = \"meu\"\nA = \"x\"\nX = \"a\"\n";
    HH_CHECK(ni::ActionMap::rebind(t, "A", "rightstick", true, g, &e));
    HH_CHECK(padOf(t, "A", g) == V{"rightstick"} && padOf(t, "A") == V{"a"});  // so o perfil deste controle
    HH_CHECK(ni::ActionMap::rebind(t, "A", "b", true, "outro", &e));
    HH_CHECK(padOf(t, "A") == V{"b"} && padOf(t, "B") == V{"a"} && padOf(t, "A", g) == V{"rightstick"});
    // gatilho e botao
    HH_CHECK(padOf(t, "LT") == V{"lefttrigger"});
    HH_CHECK(ni::ActionMap::rebind(t, "LT", "y", true, "", &e) && padOf(t, "LT") == V{"y"});
    HH_CHECK(padOf(t, "Y").empty());  // um eixo nao pode acionar Y
    HH_CHECK(ni::ActionMap::restore_defaults(t, true, "", &e));
    for (const auto& a : ni::ActionMap::menu_actions(true)) HH_CHECK(padOf(t, a) == ni::ActionMap::defaults().controls_of(a, true));
    HH_CHECK(padOf(t, "A", g) == V{"rightstick"});
}

HH_TEST(menu_navigation_and_values) {
    Owner        o;
    SettingsMenu m(o.actions(), 0);
    o.menu = &m;
    m.nav(Nav::Down);
    HH_CHECK(!m.is_open() && m.view().rows.empty());
    m.open();
    HH_CHECK(m.view().rows.size() == 8 && m.view().selected == 0);
    m.nav(Nav::Up);
    HH_CHECK(m.view().selected == 7);
    times(m, Nav::Down, 2);
    m.nav(Nav::Right);
    HH_CHECK(m.view().rows[1].value == "Borderless fullscreen");
    m.nav(Nav::Left), m.nav(Nav::Down), m.nav(Nav::Ok);
    HH_CHECK(m.view().rows[2].value == "Off");
    m.nav(Nav::Down), m.nav(Nav::Left), m.nav(Nav::Right), m.nav(Nav::Right);
    HH_CHECK((o.calls == V{"tela", "janela", "sem-vsync", "2160", "480", "720"}));
    HH_CHECK(m.view().rows[3].value == "960x720 (after restart)");
    o.error = "disco";
    m.nav(Nav::Right);
    HH_CHECK(m.view().warning && m.view().help == "Not saved: disco" && m.view().rows[3].value.rfind("960x720", 0) == 0);
    m.nav(Nav::Back);
    HH_CHECK(!m.is_open());
}

HH_TEST(menu_disabled_and_forced_rows) {
    Owner        o;
    SettingsMenu m(o.actions(), *find_game_language("pt-br"));
    o.menu         = &m;
    m.state.vulkan = m.state.remap = false;
    m.open();
    for (int r : {3, 5, 6}) {
        m.click(r);
        HH_CHECK(!m.view().rows[size_t(r)].enabled && m.view().rows.size() == 8);
        m.nav(Nav::Right);
    }
    HH_CHECK(o.calls.empty());
    m.state.vulkan = m.state.heightForced = true;
    m.click(3);
    HH_CHECK(o.calls.empty() && !m.view().rows[3].enabled);
    m.state.vsyncForced = true;
    m.click(2);
    HH_CHECK(o.calls == V{"sem-vsync"} && m.view().help.find("vale até fechar") != std::string::npos);
}

HH_TEST(menu_game_language_row) {
    Owner        o;
    SettingsMenu m(o.actions(), 0);
    o.menu = &m;
    m.open();
    HH_CHECK(m.view().rows[4].value == "English");
    m.click(4);
    HH_CHECK(m.view().rows[4].value == "Deutsch (after restart)");
    HH_CHECK(m.view().help.find("AI") == std::string::npos);
    m.nav(Nav::Left), m.nav(Nav::Left);
    HH_CHECK((o.calls == V{"de", "en", "zh"}) && m.view().rows[4].value == "\xE4\xB8\xAD\xE6\x96\x87 (after restart)");
    HH_CHECK(m.view().help.find("translated by AI and not reviewed") != std::string::npos);  // so nos pacotes
    m.nav(Nav::Right);
    HH_CHECK(o.calls.back() == "en" && m.view().rows[4].value == "English");
    o.error = "disco";
    m.nav(Nav::Right);
    HH_CHECK(m.view().warning && m.view().rows[4].value == "English");
    o.calls.clear();
    m.state.languageForced = true;
    m.click(4), m.nav(Nav::Right);
    HH_CHECK(o.calls.empty() && !m.view().rows[4].enabled);
}

HH_TEST(menu_texts_in_every_language) {
    for (const auto& row : kMenuTexts)
        for (const char* t : row) HH_CHECK(t && *t && native::localization::valid_utf8(t));
    for (size_t l = 0; l < std::size(kGameLanguages); ++l) {
        HH_CHECK(std::string(menu_text(MenuText::Button, l)).find("{}") != std::string::npos);
        Owner        o;
        SettingsMenu m(o.actions(), l);
        o.menu = &m;
        m.open();
        HH_CHECK(m.view().title == menu_text(MenuText::Paused, l) && m.view().rows[0].label == menu_text(MenuText::Continue, l));
        m.click(6);
        HH_CHECK(m.view().title == menu_text(MenuText::Controller, l));
        for (const auto& r : m.view().rows) HH_CHECK(!r.label.empty() && r.label.find("{}") == std::string::npos);
        // cada idioma tem o texto dele, nao o do ingles
        size_t same = 0;
        for (const auto& row : kMenuTexts) same += l && std::string_view(row[l]) == row[0];
        HH_CHECK(same <= 1);
    }
}

HH_TEST(menu_language_from_system) {
    HH_CHECK(language_for_locale("en") == 0u && language_for_locale("de") == 1u);
    HH_CHECK(language_for_locale("pt") == find_game_language("pt-br") && language_for_locale("pt-PT") == find_game_language("pt-br"));
    HH_CHECK(language_for_locale("zh_TW") == find_game_language("zh"));
    for (const char* no : {"", "it", "p", "eng", "-"}) HH_CHECK(!language_for_locale(no));
    HH_CHECK(game_language_codes("|") == "en|de|fr|es|pt-br|ru|ja|zh");
}

HH_TEST(game_language_file_and_recording) {
    Dir         d;
    std::string w, e;
    const auto  f = d.p / kLanguageFile;
    HH_CHECK(!read_game_language(d.p, &w) && w.empty());
    for (size_t i = 0; i < std::size(kGameLanguages); ++i) {
        HH_CHECK(save_game_language(d.p, i, &e) && read_game_language(d.p, &w) == i && w.empty());
        const std::string c = language_comment(i);
        HH_CHECK(recorded_language("# x\r\n" + (c.empty() ? c : "# " + c + "\r\n") + "0 A\r\n") == i);
    }
    HH_CHECK(language_comment(0).empty());  // a gravacao em ingles nao muda
    HH_CHECK(!recorded_language("# idioma it\n"));

    for (const std::string bad : {"jogo = \"it\"\n", "jogo = 2\n", "jogo = \n"}) {
        put(f, bad), w.clear();
        HH_CHECK(!read_game_language(d.p, &w) && !w.empty() && get(f) == bad);
    }
    HH_CHECK(!save_game_language(d.p, 1, &e) && get(f) == "jogo = \n");  // nao e TOML: nao toca
    put(f, "outra = 1\njogo = \"de\" # meu\n");
    HH_CHECK(save_game_language(d.p, 3, &e) && get(f) == "outra = 1\njogo = \"es\" # meu\n");
    HH_CHECK(!save_game_language(d.p, std::size(kGameLanguages), &e));
}

HH_TEST(menu_quit_needs_confirmation) {
    Owner        o;
    SettingsMenu m(o.actions(), 0);
    o.menu = &m;
    m.open();
    m.click(7);
    HH_CHECK(o.calls.empty() && m.view().warning);
    m.nav(Nav::Up), m.nav(Nav::Down), m.nav(Nav::Ok);  // sair da linha desfaz a confirmacao
    HH_CHECK(o.calls.empty());
    m.nav(Nav::Ok);
    HH_CHECK(o.calls == V{"sair"});
}

HH_TEST(menu_capture) {
    Owner        o;
    SettingsMenu m(o.actions(), 0);
    o.menu = &m;
    m.open();
    m.click(5);
    HH_CHECK(m.view().title == "Keyboard" && m.view().rows.size() == 17);
    m.nav(Nav::Ok);
    HH_CHECK(m.capture() == SettingsMenu::Capture::Key && m.view().rows[0].value == "...");
    m.nav(Nav::Down);  // nao navega enquanto espera a tecla
    HH_CHECK(m.view().selected == 0);
    m.captured("T");
    const std::string first = ni::ActionMap::menu_actions(false)[0];
    HH_CHECK(o.calls == V{first + "=T"} && m.capture() == SettingsMenu::Capture::None);
    for (const char* bad : {"F5", "F10", ""}) {
        m.nav(Nav::Ok), m.captured(bad);
        HH_CHECK(o.calls.size() == 1 && m.view().warning);
    }
    m.nav(Nav::Ok), m.click(3);  // clique cancela
    HH_CHECK(m.capture() == SettingsMenu::Capture::None && m.view().selected == 0);
    m.nav(Nav::Back);
    HH_CHECK(m.is_open() && m.view().rows.size() == 8 && m.view().selected == 5);

    m.click(6);
    HH_CHECK(m.view().rows.size() == 13);
    const auto& pad = ni::ActionMap::menu_actions(true);
    const int   lt = int(std::find(pad.begin(), pad.end(), "LT") - pad.begin()), a = int(std::find(pad.begin(), pad.end(), "A") - pad.begin());
    m.click(a), m.captured("lefttrigger");
    HH_CHECK(o.calls.size() == 1 && m.view().warning);  // gatilho so em L e R
    m.click(lt), m.captured("lefttrigger");
    HH_CHECK(o.calls.back() == "LT=lefttrigger (controle)");
    m.click(11);
    HH_CHECK(o.calls.back() == "padrao controle");
    m.click(12);
    HH_CHECK(m.view().selected == 6 && m.view().rows.size() == 8);
}
