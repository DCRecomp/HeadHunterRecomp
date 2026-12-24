// SPDX-License-Identifier: MIT
// Menu do jogo com eventos do SDL (driver de video "dummy", sem tela): quem abre, quem fecha, o que nunca chega ao jogo e
// o que sempre chega.
#include "test.h"

#include "menu_window.h"
#include "platform/input.h"

#include <SDL3/SDL.h>

#include <chrono>
#include <future>
#include <string>
#include <vector>

using namespace hh;
using V = std::vector<std::string>;

namespace {

struct Rig {
    V                 calls;
    bool              f10InUse = false, backInUse = false;
    SDL_Window*       win = nullptr;
    MenuWindow        menu;
    Rig() : menu(options()) {
        win = SDL_CreateWindow("t", 640, 480, SDL_WINDOW_HIDDEN);
        menu.attach(win);
    }
    ~Rig() { menu.detach(), SDL_DestroyWindow(win); }
    MenuWindow::Options options() {
        MenuWindow::Options o;
        o.actions.fullscreen = o.actions.vsync = [this](bool) { calls.push_back("valor"); return std::string(); };
        o.actions.height     = [](uint32_t) { return std::string(); };
        o.actions.controls   = [](const std::string&, bool) { return V{}; };
        o.actions.rebind     = [this](const std::string& a, const std::string& c, bool) { calls.push_back(a + "=" + c); return std::string(); };
        o.actions.restore    = [](bool) { return std::string(); };
        o.actions.quit       = [this] { calls.push_back("sair"); };
        o.key_name           = [](SDL_Keycode k) { return k == SDLK_T ? "T" : ""; };
        o.key_in_use         = [this](const std::string& k) { return f10InUse && k == "F10"; };
        o.button_in_use      = [this](const std::string& b) { return backInUse && b == "back"; };
        o.paused             = [this](bool on) { calls.push_back(on ? "pausa" : "volta"); };
        return o;
    }
    bool key(SDL_Keycode k, bool down = true, bool repeat = false) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.key = k, e.key.repeat = repeat;
        return menu.event(e);
    }
    bool button(SDL_GamepadButton b, bool down = true) {
        SDL_Event e{};
        e.type           = down ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP;
        e.gbutton.button = Uint8(b);
        return menu.event(e);
    }
    bool axis(SDL_GamepadAxis a, int v) {
        SDL_Event e{};
        e.type       = SDL_EVENT_GAMEPAD_AXIS_MOTION;
        e.gaxis.axis = Uint8(a), e.gaxis.value = Sint16(v);
        return menu.event(e);
    }
    bool isOpen() { return menu.menu().is_open(); }
    int  selected() { return menu.menu().view().selected; }
};

} // namespace

HH_TEST(menu_window_opens_and_closes) {
    Rig r;
    HH_CHECK(!r.key(SDLK_T) && !r.button(SDL_GAMEPAD_BUTTON_SOUTH) && !r.isOpen());  // fechado: tudo e do jogo
    for (SDL_Keycode k : {SDLK_ESCAPE, SDLK_F10}) {
        HH_CHECK(!r.key(k, true, true));  // repeticao nao abre
        HH_CHECK(r.key(k) && r.isOpen() && !r.key(k, false));
        HH_CHECK(r.key(k) && !r.isOpen());
    }
    HH_CHECK(r.button(SDL_GAMEPAD_BUTTON_BACK) && r.isOpen() && r.button(SDL_GAMEPAD_BUTTON_EAST) && !r.isOpen());
    HH_CHECK((r.calls == V{"pausa", "volta", "pausa", "volta", "pausa", "volta"}));
    r.f10InUse = r.backInUse = true;  // o jogador ligou F10 e Back a acoes: continuam do jogo
    HH_CHECK(!r.key(SDLK_F10) && !r.button(SDL_GAMEPAD_BUTTON_BACK) && !r.isOpen());
    HH_CHECK(r.key(SDLK_ESCAPE) && r.isOpen());
}

HH_TEST(menu_window_input_never_leaks_and_releases_pass) {
    Rig r;
    r.key(SDLK_ESCAPE);
    HH_CHECK(r.key(SDLK_T) && r.key(SDLK_DOWN) && r.button(SDL_GAMEPAD_BUTTON_WEST) && r.button(SDL_GAMEPAD_BUTTON_DPAD_DOWN));
    HH_CHECK(r.selected() == 2);
    HH_CHECK(!r.key(SDLK_T, false) && !r.button(SDL_GAMEPAD_BUTTON_WEST, false));  // soltar sempre chega
    HH_CHECK(!r.axis(SDL_GAMEPAD_AXIS_LEFTY, 30000) && r.selected() == 3);  // o eixo tambem, e anda uma linha so
    r.axis(SDL_GAMEPAD_AXIS_LEFTY, 32000), r.axis(SDL_GAMEPAD_AXIS_LEFTY, 15000);
    HH_CHECK(r.selected() == 3);
    r.axis(SDL_GAMEPAD_AXIS_LEFTY, 0), r.axis(SDL_GAMEPAD_AXIS_LEFTY, -30000);
    HH_CHECK(r.selected() == 2);
    HH_CHECK(r.button(SDL_GAMEPAD_BUTTON_SOUTH) && r.calls.back() == "valor");
}

HH_TEST(menu_window_captures_keys_and_buttons) {
    Rig r;
    r.key(SDLK_ESCAPE);
    r.menu.menu().click(5), r.key(SDLK_RETURN);  // teclado, primeira acao
    HH_CHECK(!r.key(SDLK_RETURN, false) && r.key(SDLK_RETURN, true, true));
    HH_CHECK(r.menu.menu().capture() == SettingsMenu::Capture::Key);
    HH_CHECK(!r.axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767) && r.menu.menu().capture() == SettingsMenu::Capture::Key);
    HH_CHECK(r.key(SDLK_T) && r.calls.back() == native::input::ActionMap::menu_actions(false)[0] + "=T");
    r.key(SDLK_RETURN), r.key(SDLK_ESCAPE);  // ESC cancela a captura, nao fecha
    HH_CHECK(r.isOpen() && r.menu.menu().capture() == SettingsMenu::Capture::None && r.calls.size() == 2);
    r.key(SDLK_ESCAPE);
    r.menu.menu().click(6), r.button(SDL_GAMEPAD_BUTTON_SOUTH);
    HH_CHECK(r.button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) && r.calls.back() == native::input::ActionMap::menu_actions(true)[0] + "=rightshoulder");
    r.key(SDLK_RIGHT);
    HH_CHECK(r.isOpen());
}

HH_TEST(menu_window_quit_and_pause_gate) {
    Rig r;
    r.key(SDLK_ESCAPE);
    r.key(SDLK_UP), r.key(SDLK_RETURN);
    HH_CHECK(r.calls.back() == "pausa");
    r.key(SDLK_RETURN);
    HH_CHECK(r.calls.back() == "sair");

    PauseGate g;
    g.wait();  // aberto: nao espera
    g.set(true);
    auto game = std::async(std::launch::async, [&] { g.wait(); });
    HH_CHECK(game.wait_for(std::chrono::milliseconds(100)) == std::future_status::timeout);
    g.set(false);
    HH_CHECK(game.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
}
