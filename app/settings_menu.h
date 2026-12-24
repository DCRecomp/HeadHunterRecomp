// SPDX-License-Identifier: MIT
// Menu de configuracoes dentro do jogo (F10, ESC ou Back/View): estado, navegacao e textos. Sem SDL nem desenho
// (menu_window.h), para o teste compilar sem os dados do jogo. So oferece o que tem efeito de verdade.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace hh {

enum class MenuText;  // menu_texts.h

class SettingsMenu {
public:
    // O que o menu mostra; o dono le de volta depois de cada acao.
    struct State {
        bool     fullscreen = false, vsync = true;
        uint32_t height     = 480;    // em uso nesta execucao
        uint32_t nextHeight = 480;    // na proxima abertura
        uint32_t language     = 0;    // idioma do jogo (kGameLanguages), em uso nesta execucao
        uint32_t nextLanguage = 0;    // na proxima abertura
        bool     vulkan     = true;   // sem Vulkan nao ha resolucao interna
        bool     remap      = true;   // false: reproducao de roteiro, os controles vem dele
        // a linha de comando mandou na abertura: a escolha do menu vale agora, mas ela volta a mandar na proxima
        bool     fullscreenForced = false, vsyncForced = false, heightForced = false, languageForced = false;
    };
    // Efeitos. Os que devolvem texto: vazio = ok, senao o motivo (mostrado no rodape).
    struct Actions {
        std::function<std::string(bool)>                                          fullscreen, vsync;
        std::function<std::string(uint32_t)>                                      height, language;
        std::function<std::vector<std::string>(const std::string&, bool)>         controls;  // (acao, controle?)
        std::function<std::string(const std::string&, const std::string&, bool)>  rebind;    // (acao, tecla ou botao, controle?)
        std::function<std::string(bool)>                                          restore;   // (controle?)
        std::function<void()>                                                     quit;
    };
    enum class Nav { Up, Down, Left, Right, Ok, Back };
    enum class Capture { None, Key, Button };
    enum class Page { Main, Keyboard, Gamepad };

    struct Row {
        std::string label, value;
        bool        enabled = true, adjustable = false;
    };
    struct View {
        std::string      title, help;
        std::vector<Row> rows;
        int              selected = 0;
        bool             warning  = false;  // help e um erro ou uma confirmacao
        bool             operator==(const View&) const;
    };

    // `text`: idioma dos textos do proprio menu (indice em kGameLanguages)
    SettingsMenu(Actions a, size_t text) : act_(std::move(a)), text_(text) {}

    State state;

    void    open();
    void    close() { open_ = false, capture_ = Capture::None; }
    bool    is_open() const { return open_; }
    void    nav(Nav n);
    void    hover(int row);  // mouse
    void    click(int row);
    Capture capture() const { return capture_; }
    void    captured(const std::string& control);  // tecla ou botao apertado durante a captura; "" = sem nome conhecido
    void    cancel_capture();
    View    view() const;

private:
    enum class Item { Continue, Fullscreen, Vsync, Height, Language, Keyboard, Gamepad, Quit, Action, Restore, Back };
    struct Entry {
        Item item;
        int  action = -1;
    };
    std::vector<Entry> entries() const;
    bool               enabled(const Entry& e) const;
    void               go(Page p, int selected);
    void               adjust(const Entry& e, int dir);
    void               activate(const Entry& e);
    void               result(const std::string& error);
    std::string        tr(MenuText t) const;
    std::string        action_label(const std::string& a) const;
    std::string        control_label(const std::string& c) const;

    Actions     act_;
    size_t      text_ = 0;
    bool        open_ = false, confirmQuit_ = false;
    Page        page_     = Page::Main;
    int         selected_ = 0;
    Capture     capture_  = Capture::None;
    std::string message_;  // erro da ultima acao
};

} // namespace hh
