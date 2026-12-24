// SPDX-License-Identifier: MIT
// Liga o SettingsMenu a janela do jogo: teclas, controle, mouse, pausa e desenho. O painel e uma janelinha propria (popup do
// SDL presa a do jogo, como o aviso do F5), para aparecer com qualquer forma de apresentacao do quadro.
#pragma once
#include "settings_menu.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

namespace hh {

// Pausa do jogo entre dois VBlanks: a thread do jogo espera em wait(), sem o tempo logico andar.
class PauseGate {
public:
    void set(bool on) {
        {
            std::lock_guard lk(mu_);
            on_ = on;
        }
        cv_.notify_all();
    }
    void wait() {
        std::unique_lock lk(mu_);
        cv_.wait(lk, [&] { return !on_; });
    }

private:
    std::mutex              mu_;
    std::condition_variable cv_;
    bool                    on_ = false;
};

class MenuWindow {
public:
    struct Options {
        SettingsMenu::Actions                     actions;
        std::function<std::string(SDL_Keycode)>   key_name;    // nome da tecla no controles.toml
        std::function<bool(const std::string&)>   key_in_use;  // tecla ligada a uma acao (F10 do jogador continua do jogo)
        std::function<bool(const std::string&)>   button_in_use;
        std::function<void(bool)>                 paused;      // abriu / fechou
        std::optional<size_t>                     language;    // dos textos do menu (kGameLanguages); vazio = o do sistema
    };
    explicit MenuWindow(Options o);
    ~MenuWindow();

    SettingsMenu& menu() { return menu_; }

    void attach(SDL_Window* win) { win_ = win; }
    void detach();                  // antes de destruir a janela no meio da sessao
    bool event(const SDL_Event& e);  // true = era do menu, nao chega ao jogo
    void tick();                     // a cada volta da janela: mouse e desenho

private:
    void open();
    void sync();  // depois de uma acao: avisa se o menu fechou
    void draw();
    void hide();

    struct Layout {
        int   w = 0, h = 0, x = 0, y = 0, top = 0, row = 0;
        float unit = 1;
    };
    Layout layout(size_t rows) const;

    Options            opt_;
    size_t             text_;
    SettingsMenu       menu_;
    SDL_Window*        win_ = nullptr;
    SDL_Window*        box_ = nullptr;
    SettingsMenu::View shown_;
    int                shownW_ = 0, shownH_ = 0;
    bool               open_ = false, dirty_ = false, mouseDown_ = false;
    float              mouseX_ = -1, mouseY_ = -1;
    int                stickX_ = 0, stickY_ = 0;
};

} // namespace hh
