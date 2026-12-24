// SPDX-License-Identifier: MIT
#include "settings_menu.h"

#include "language_settings.h"
#include "menu_texts.h"
#include "platform/input.h"
#include "resolucao.h"

#include <algorithm>
#include <iterator>

namespace hh {

using native::input::ActionMap;
using T = MenuText;

std::string SettingsMenu::tr(MenuText t) const { return menu_text(t, text_); }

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
    message_ = error.empty() ? "" : tr(T::NotSaved) + error;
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
        message_ = tr(T::TriggersOnly);
    else if (control.empty() || (!pad && (control == "F5" || control == "F10" || !ActionMap::valid_key(control))))
        message_ = tr(T::BadKey);
    else result(act_.rebind(action, control, pad));
}

std::string SettingsMenu::action_label(const std::string& a) const {
    if (a == "UP") return tr(T::PadUp);
    if (a == "DOWN") return tr(T::PadDown);
    if (a == "LEFT") return tr(T::PadLeft);
    if (a == "RIGHT") return tr(T::PadRight);
    if (a == "ANALOG_UP") return tr(T::StickUp);
    if (a == "ANALOG_DOWN") return tr(T::StickDown);
    if (a == "ANALOG_LEFT") return tr(T::StickLeft);
    if (a == "ANALOG_RIGHT") return tr(T::StickRight);
    if (a == "LT") return tr(T::TriggerL);
    if (a == "RT") return tr(T::TriggerR);
    if (a == "START") return "Start";
    return [&] {
        std::string s = tr(T::Button);
        return s.replace(s.find("{}"), 2, a);
    }();
}

std::string SettingsMenu::control_label(const std::string& c) const {
    if (page_ == Page::Gamepad) {
        static const char* const kNames[][2] = {
            {"a", "A"}, {"b", "B"}, {"x", "X"}, {"y", "Y"}, {"start", "Start"}, {"back", "Back"}, {"leftshoulder", "LB"}, {"rightshoulder", "RB"},
            {"lefttrigger", "LT"}, {"righttrigger", "RT"}, {"leftstick", "L3"}, {"rightstick", "R3"}};
        for (const auto& n : kNames)
            if (c == n[0]) return n[1];
        if (c == "dpup") return tr(T::PadUp);
        if (c == "dpdown") return tr(T::PadDown);
        if (c == "dpleft") return tr(T::PadLeft);
        if (c == "dpright") return tr(T::PadRight);
        return c;
    }
    if (c == "UP") return tr(T::ArrowUp);
    if (c == "DOWN") return tr(T::ArrowDown);
    if (c == "LEFT") return tr(T::ArrowLeft);
    if (c == "RIGHT") return tr(T::ArrowRight);
    if (c == "SPACE") return tr(T::Space);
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
    v.title        = page_ == Page::Main ? tr(T::Paused)
                     : pad               ? tr(T::Controller)
                                         : tr(T::Keyboard);
    v.selected     = selected_;
    auto size      = [](uint32_t h) { return std::to_string(h * 4 / 3) + "x" + std::to_string(h); };
    const auto list = entries();
    for (const Entry& e : list) {
        Row r;
        r.enabled = enabled(e);
        switch (e.item) {
        case Item::Continue: r.label = tr(T::Continue); break;
        case Item::Fullscreen:
            r.label = tr(T::DisplayMode), r.adjustable = true;
            r.value = state.fullscreen ? tr(T::Fullscreen) : tr(T::Windowed);
            break;
        case Item::Vsync:
            r.label = "V-Sync", r.adjustable = true;
            r.value = state.vsync ? tr(T::On) : tr(T::Off);
            break;
        case Item::Height:
            r.label = tr(T::Resolution), r.adjustable = true;
            r.value = size(state.vulkan ? state.nextHeight : 480);
            if (state.vulkan && state.nextHeight != state.height) r.value += tr(T::AfterRestart);
            break;
        case Item::Language:
            r.label = tr(T::Language), r.adjustable = true;
            r.value = kGameLanguages[state.nextLanguage].name;
            if (state.nextLanguage != state.language) r.value += tr(T::AfterRestart);
            break;
        case Item::Keyboard: r.label = tr(T::Keyboard) + "..."; break;
        case Item::Gamepad: r.label = tr(T::Controller) + "..."; break;
        case Item::Quit: r.label = tr(T::Quit); break;
        case Item::Restore: r.label = tr(T::Restore); break;
        case Item::Back: r.label = tr(T::Back); break;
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
    else if (capture_ == Capture::Key) v.help = tr(T::PressKey);
    else if (capture_ == Capture::Button) v.help = tr(T::PressButton);
    else if (confirmQuit_)
        v.help = tr(T::ConfirmQuit), v.warning = true;
    else if (forced && (e.item == Item::Height || e.item == Item::Language))
        v.help = tr(T::Forced);
    else if (forced)
        v.help = tr(T::ForcedForNow);
    else switch (e.item) {
        case Item::Height:
            v.help = state.vulkan ? tr(T::HelpResolution)
                                  : tr(T::NeedsVulkan);
            break;
        case Item::Language:
            v.help = tr(*kGameLanguages[state.nextLanguage].pack ? T::HelpLanguagePack : T::HelpLanguage);
            break;
        case Item::Vsync: v.help = tr(T::HelpVsync); break;
        case Item::Keyboard:
        case Item::Gamepad:
            v.help = state.remap ? tr(T::HelpControls)
                                 : tr(T::NotInReplay);
            break;
        case Item::Action: v.help = tr(T::HelpAction); break;
        default: v.help = tr(T::HelpMove); break;
        }
    return v;
}

} // namespace hh
