// SPDX-License-Identifier: MIT
#include "settings_menu.h"

#include "language_settings.h"
#include "platform/input.h"
#include "resolucao.h"

#include <algorithm>
#include <iterator>

namespace hh {

using native::input::ActionMap;

bool SettingsMenu::View::operator==(const View& o) const {
    return title == o.title && help == o.help && selected == o.selected && warning == o.warning &&
           std::equal(rows.begin(), rows.end(), o.rows.begin(), o.rows.end(), [](const Row& a, const Row& b) {
               return a.label == b.label && a.value == b.value && a.enabled == b.enabled && a.adjustable == b.adjustable;
           });
}

std::vector<SettingsMenu::Entry> SettingsMenu::entries() const {
    if (page_ == Page::Main)
        return {{Item::Continue}, {Item::Fullscreen}, {Item::Vsync}, {Item::Height}, {Item::Language}, {Item::Keyboard}, {Item::Gamepad}, {Item::Quit}};
    std::vector<Entry> v;
    for (int i = 0; i < int(ActionMap::menu_actions(page_ == Page::Gamepad).size()); ++i) v.push_back({Item::Action, i});
    v.push_back({Item::Restore});
    v.push_back({Item::Back});
    return v;
}

bool SettingsMenu::enabled(const Entry& e) const {
    if (e.item == Item::Height) return state.vulkan && !state.heightForced;
    if (e.item == Item::Language) return !state.languageForced;
    if (e.item == Item::Keyboard || e.item == Item::Gamepad) return state.remap;
    return true;
}

void SettingsMenu::go(Page p, int selected) {
    page_ = p, selected_ = selected, confirmQuit_ = false;
    message_.clear();
}

void SettingsMenu::open() {
    open_ = true, capture_ = Capture::None;
    go(Page::Main, 0);
}

void SettingsMenu::result(const std::string& error) {
    message_ = error.empty() ? "" : tr("Não foi salvo: ", "Not saved: ") + error;
}

void SettingsMenu::adjust(const Entry& e, int dir) {
    if (!enabled(e)) return;
    switch (e.item) {
    case Item::Fullscreen: result(act_.fullscreen(!state.fullscreen)); break;
    case Item::Vsync: result(act_.vsync(!state.vsync)); break;
    case Item::Height: {
        const int  n  = int(std::size(kInternalHeights));
        const auto it = std::find(std::begin(kInternalHeights), std::end(kInternalHeights), state.nextHeight);
        const int  i  = it == std::end(kInternalHeights) ? 0 : int(it - std::begin(kInternalHeights));
        result(act_.height(kInternalHeights[(i + dir + n) % n]));
        break;
    }
    case Item::Language: {
        const int n = int(std::size(kGameLanguages));
        result(act_.language(uint32_t((int(state.nextLanguage) + dir + n) % n)));
        break;
    }
    default: break;
    }
}

void SettingsMenu::activate(const Entry& e) {
    if (!enabled(e)) return;
    const bool pad = page_ == Page::Gamepad;
    switch (e.item) {
    case Item::Continue: close(); break;
    case Item::Fullscreen:
    case Item::Vsync:
    case Item::Height:
    case Item::Language: adjust(e, 1); break;
    case Item::Keyboard: go(Page::Keyboard, 0); break;
    case Item::Gamepad: go(Page::Gamepad, 0); break;
    case Item::Action: capture_ = pad ? Capture::Button : Capture::Key; break;
    case Item::Restore: result(act_.restore(pad)); break;
    case Item::Back: go(Page::Main, pad ? 6 : 5); break;
    case Item::Quit:
        if (confirmQuit_) act_.quit();
        else confirmQuit_ = true;
        break;
    }
}

void SettingsMenu::nav(Nav n) {
    if (!open_ || capture_ != Capture::None) return;
    const auto  list = entries();
    const int   size = int(list.size());
    const Entry e    = list[size_t(selected_)];
    message_.clear();
    if (n != Nav::Ok) confirmQuit_ = false;
    switch (n) {
    case Nav::Up: selected_ = (selected_ + size - 1) % size; break;
    case Nav::Down: selected_ = (selected_ + 1) % size; break;
    case Nav::Left: adjust(e, -1); break;
    case Nav::Right: adjust(e, 1); break;
    case Nav::Ok: activate(e); break;
    case Nav::Back:
        if (page_ == Page::Main) close();
        else activate({Item::Back});
        break;
    }
}

void SettingsMenu::hover(int row) {
    if (!open_ || capture_ != Capture::None || row == selected_ || row < 0 || row >= int(entries().size())) return;
    selected_ = row, confirmQuit_ = false;
    message_.clear();
}

void SettingsMenu::click(int row) {
    if (!open_ || row < 0 || row >= int(entries().size())) return;
    if (capture_ != Capture::None) return cancel_capture();
    hover(row);
    nav(Nav::Ok);
}

void SettingsMenu::cancel_capture() { capture_ = Capture::None; }

void SettingsMenu::captured(const std::string& control) {
    if (capture_ == Capture::None) return;
    const bool        pad    = capture_ == Capture::Button;
    const std::string action = ActionMap::menu_actions(pad)[size_t(entries()[size_t(selected_)].action)];
    capture_                 = Capture::None;
    const bool trigger       = control == "lefttrigger" || control == "righttrigger";
    if (pad && trigger && action != "LT" && action != "RT")
        message_ = tr("Os gatilhos só servem para L e R.", "The triggers only work for L and R.");
    else if (control.empty() || (!pad && (control == "F5" || control == "F10" || !ActionMap::valid_key(control))))
        message_ = tr("Essa tecla não pode ser usada.", "That key can't be used.");
    else result(act_.rebind(action, control, pad));
}

std::string SettingsMenu::action_label(const std::string& a) const {
    if (a == "UP") return tr("Direcional para cima", "D-pad up");
    if (a == "DOWN") return tr("Direcional para baixo", "D-pad down");
    if (a == "LEFT") return tr("Direcional para a esquerda", "D-pad left");
    if (a == "RIGHT") return tr("Direcional para a direita", "D-pad right");
    if (a == "ANALOG_UP") return tr("Analógico para cima", "Analog stick up");
    if (a == "ANALOG_DOWN") return tr("Analógico para baixo", "Analog stick down");
    if (a == "ANALOG_LEFT") return tr("Analógico para a esquerda", "Analog stick left");
    if (a == "ANALOG_RIGHT") return tr("Analógico para a direita", "Analog stick right");
    if (a == "LT") return tr("Gatilho L", "L trigger");
    if (a == "RT") return tr("Gatilho R", "R trigger");
    if (a == "START") return "Start";
    return tr("Botão ", "Button ") + a;
}

std::string SettingsMenu::control_label(const std::string& c) const {
    if (page_ == Page::Gamepad) {
        static const char* const kNames[][3] = {
            {"a", "A", "A"}, {"b", "B", "B"}, {"x", "X", "X"}, {"y", "Y", "Y"}, {"start", "Start", "Start"},
            {"back", "Back", "Back"}, {"leftshoulder", "LB", "LB"}, {"rightshoulder", "RB", "RB"},
            {"lefttrigger", "LT", "LT"}, {"righttrigger", "RT", "RT"}, {"leftstick", "L3", "L3"}, {"rightstick", "R3", "R3"},
            {"dpup", "Direcional cima", "D-pad up"}, {"dpdown", "Direcional baixo", "D-pad down"},
            {"dpleft", "Direcional esquerda", "D-pad left"}, {"dpright", "Direcional direita", "D-pad right"}};
        for (const auto& n : kNames)
            if (c == n[0]) return tr(n[1], n[2]);
        return c;
    }
    if (c == "UP") return tr("Seta cima", "Up arrow");
    if (c == "DOWN") return tr("Seta baixo", "Down arrow");
    if (c == "LEFT") return tr("Seta esquerda", "Left arrow");
    if (c == "RIGHT") return tr("Seta direita", "Right arrow");
    if (c == "SPACE") return tr("Espaço", "Space");
    if (c.size() > 2) return c.substr(0, 1) + [&] {  // ENTER -> Enter
        std::string r = c.substr(1);
        for (char& ch : r)
            if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
        return r;
    }();
    return c;
}

SettingsMenu::View SettingsMenu::view() const {
    View v;
    if (!open_) return v;
    const bool pad = page_ == Page::Gamepad;
    v.title        = page_ == Page::Main ? tr("Jogo em pausa", "Game paused")
                     : pad               ? tr("Controle", "Controller")
                                         : tr("Teclado", "Keyboard");
    v.selected     = selected_;
    auto size      = [](uint32_t h) { return std::to_string(h * 4 / 3) + "x" + std::to_string(h); };
    const auto list = entries();
    for (const Entry& e : list) {
        Row r;
        r.enabled = enabled(e);
        switch (e.item) {
        case Item::Continue: r.label = tr("Continuar", "Continue"); break;
        case Item::Fullscreen:
            r.label = tr("Modo de tela", "Display mode"), r.adjustable = true;
            r.value = state.fullscreen ? tr("Tela cheia sem borda", "Borderless fullscreen") : tr("Janela", "Windowed");
            break;
        case Item::Vsync:
            r.label = "V-Sync", r.adjustable = true;
            r.value = state.vsync ? tr("Ligado", "On") : tr("Desligado", "Off");
            break;
        case Item::Height:
            r.label = tr("Resolução interna", "Internal resolution"), r.adjustable = true;
            r.value = size(state.vulkan ? state.nextHeight : 480);
            if (state.vulkan && state.nextHeight != state.height) r.value += tr(" (ao reabrir)", " (after restart)");
            break;
        case Item::Language:
            r.label = tr("Idioma do jogo", "Game language"), r.adjustable = true;
            r.value = kGameLanguages[state.nextLanguage].name;
            if (state.nextLanguage != state.language) r.value += tr(" (ao reabrir)", " (after restart)");
            break;
        case Item::Keyboard: r.label = tr("Teclado...", "Keyboard..."); break;
        case Item::Gamepad: r.label = tr("Controle...", "Controller..."); break;
        case Item::Quit: r.label = tr("Sair para a área de trabalho", "Quit to desktop"); break;
        case Item::Restore: r.label = tr("Restaurar o padrão", "Restore defaults"); break;
        case Item::Back: r.label = tr("Voltar", "Back"); break;
        case Item::Action: {
            const std::string& a = ActionMap::menu_actions(pad)[size_t(e.action)];
            r.label              = action_label(a);
            for (const std::string& c : act_.controls(a, pad)) r.value += (r.value.empty() ? "" : ", ") + control_label(c);
            if (r.value.empty()) r.value = "-";
            if (capture_ != Capture::None && int(v.rows.size()) == selected_) r.value = "...";
            break;
        }
        }
        v.rows.push_back(std::move(r));
    }

    const Entry& e      = list[size_t(selected_)];
    const bool   forced = (e.item == Item::Fullscreen && state.fullscreenForced) || (e.item == Item::Vsync && state.vsyncForced) ||
                        (e.item == Item::Height && state.heightForced) || (e.item == Item::Language && state.languageForced);
    if (!message_.empty()) v.help = message_, v.warning = true;
    else if (capture_ == Capture::Key) v.help = tr("Aperte a nova tecla. ESC cancela.", "Press the new key. ESC cancels.");
    else if (capture_ == Capture::Button) v.help = tr("Aperte o novo botão do controle. ESC cancela.", "Press the new controller button. ESC cancels.");
    else if (confirmQuit_)
        v.help = tr("O que não foi salvo no jogo será perdido. Confirme de novo para sair.",
                    "Progress not saved in the game will be lost. Select again to quit."), v.warning = true;
    else if (forced && (e.item == Item::Height || e.item == Item::Language))
        v.help = tr("Uma opção na abertura do jogo define este valor.", "A launch option sets this value.");
    else if (forced)
        v.help = tr("Uma opção na abertura do jogo define este valor. A troca vale até fechar.",
                    "A launch option sets this value. Your change lasts until you close the game.");
    else switch (e.item) {
        case Item::Height:
            v.help = state.vulkan ? tr("Mais detalhe no 3D. Vale na próxima vez que abrir o jogo.", "More 3D detail. Applies the next time you start the game.")
                                  : tr("Precisa do render por Vulkan.", "Needs the Vulkan renderer.");
            break;
        case Item::Language:
            v.help = tr("Textos e menus do disco. As vozes continuam em inglês. Vale na próxima vez que abrir o jogo.",
                        "Text and menus from the disc. Voices stay in English. Applies the next time you start the game.");
            break;
        case Item::Vsync: v.help = tr("Evita cortes na imagem. Não muda a velocidade do jogo.", "Prevents tearing. Doesn't change the game speed."); break;
        case Item::Keyboard:
        case Item::Gamepad:
            v.help = state.remap ? tr("Troca os botões.", "Change the buttons.")
                                 : tr("Indisponível durante uma reprodução.", "Not available during a replay.");
            break;
        case Item::Action: v.help = tr("Enter ou A troca. Se já estiver em uso, as duas ações trocam entre si.", "Enter or A changes it. If it's already in use, the two actions swap."); break;
        default: v.help = tr("Setas ou direcional movem, Enter ou A escolhe, ESC ou B volta.", "Arrows or D-pad move, Enter or A selects, ESC or B goes back."); break;
        }
    return v;
}

} // namespace hh
