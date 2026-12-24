// SPDX-License-Identifier: MIT
#include "menu_window.h"

#include "language_settings.h"

#include <algorithm>
#include <cstdio>
#include <string_view>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace hh {
namespace {

using Nav = SettingsMenu::Nav;

// idioma do sistema, entre os do jogo; os outros veem o menu em ingles
size_t system_language() {
    int    n     = 0;
    size_t index = 0;
    if (SDL_Locale** l = SDL_GetPreferredLocales(&n)) {
        if (n > 0 && l[0]->language) index = language_for_locale(l[0]->language).value_or(0);
        SDL_free(l);
    }
    return index;
}

// Fonte do Windows: com a Segoe UI, os ideogramas viriam na forma do idioma do sistema, nao na do menu.
const wchar_t* font_face(size_t language) {
    const std::string_view code = kGameLanguages[language].code;
    return code == "ja" ? L"Yu Gothic UI" : code == "zh" ? L"Microsoft YaHei UI" : L"Segoe UI";
}

std::wstring wide(const std::string& s) {
    std::wstring w(size_t(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), int(w.size()));
    return w;
}

// Imagem em memoria com o texto do Windows (GDI): nenhuma biblioteca a mais.
class Canvas {
public:
    Canvas(int w, int h, const wchar_t* face) : w_(w), h_(h), face_(face), dc_(CreateCompatibleDC(nullptr)) {
        BITMAPINFO bi{};
        bi.bmiHeader.biSize        = sizeof bi.bmiHeader;
        bi.bmiHeader.biWidth       = w;
        bi.bmiHeader.biHeight      = -h;
        bi.bmiHeader.biPlanes      = 1;
        bi.bmiHeader.biBitCount    = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        bmp_ = CreateDIBSection(dc_, &bi, DIB_RGB_COLORS, &bits_, nullptr, 0);
        old_ = bmp_ ? SelectObject(dc_, bmp_) : nullptr;
        SetBkMode(dc_, TRANSPARENT);
    }
    ~Canvas() {
        if (old_) SelectObject(dc_, old_);
        if (bmp_) DeleteObject(bmp_);
        DeleteDC(dc_);
    }
    Canvas(const Canvas&)            = delete;
    Canvas& operator=(const Canvas&) = delete;

    bool ok() const { return bits_ != nullptr; }
    void fill(int x, int y, int w, int h, COLORREF c) {
        const RECT   r{x, y, x + w, y + h};
        const HBRUSH b = CreateSolidBrush(c);
        FillRect(dc_, &r, b);
        DeleteObject(b);
    }
    void text(int x, int y, int w, int h, int px, bool bold, COLORREF c, UINT format, const std::string& s) {
        const HFONT   f    = CreateFontW(-px, 0, 0, 0, bold ? FW_SEMIBOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                         CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, face_);
        const HGDIOBJ old  = SelectObject(dc_, f);
        RECT          r{x, y, x + w, y + h};
        SetTextColor(dc_, c);
        DrawTextW(dc_, wide(s).c_str(), -1, &r, format | DT_NOPREFIX);
        SelectObject(dc_, old);
        DeleteObject(f);
    }
    bool show(SDL_Window* win) {
        GdiFlush();
        SDL_Surface* dst = SDL_GetWindowSurface(win);
        SDL_Surface* src = SDL_CreateSurfaceFrom(w_, h_, SDL_PIXELFORMAT_XRGB8888, bits_, w_ * 4);
        const bool   ok  = dst && src && SDL_BlitSurface(src, nullptr, dst, nullptr) && SDL_UpdateWindowSurface(win);
        SDL_DestroySurface(src);
        return ok;
    }

private:
    int            w_, h_;
    const wchar_t* face_;
    HDC     dc_;
    HBITMAP bmp_  = nullptr;
    HGDIOBJ old_  = nullptr;
    void*   bits_ = nullptr;
};

} // namespace

MenuWindow::MenuWindow(Options o)
    : opt_(std::move(o)), text_(opt_.language.value_or(system_language())), menu_(opt_.actions, text_) {}

MenuWindow::~MenuWindow() { hide(); }

void MenuWindow::detach() {
    hide();
    win_ = nullptr;
}

void MenuWindow::hide() {
    if (box_) SDL_DestroyWindow(box_);
    box_ = nullptr, dirty_ = true;
}

void MenuWindow::open() {
    float x = 0, y = 0;
    mouseDown_ = (SDL_GetGlobalMouseState(&x, &y) & SDL_BUTTON_LMASK) != 0;
    mouseX_ = x, mouseY_ = y;  // parado: o mouse nao muda a selecao
    stickX_ = stickY_ = 0;
    menu_.open();
    open_ = dirty_ = true;
    opt_.paused(true);
}

void MenuWindow::sync() {
    dirty_ = true;
    if (!open_ || menu_.is_open()) return;
    open_ = false;
    hide();
    opt_.paused(false);
}

bool MenuWindow::event(const SDL_Event& e) {
    if (!win_) return false;
    const bool isKey = e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP;
    if (!open_) {
        if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat &&
            (e.key.key == SDLK_ESCAPE || (e.key.key == SDLK_F10 && !opt_.key_in_use("F10"))))
            return open(), true;
        if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK && !opt_.button_in_use("back"))
            return open(), true;
        return false;
    }

    if (menu_.capture() != SettingsMenu::Capture::None) {
        const bool key = menu_.capture() == SettingsMenu::Capture::Key;
        if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
            if (e.key.key == SDLK_ESCAPE) menu_.cancel_capture();
            else if (key) menu_.captured(opt_.key_name(e.key.key));
        } else if (!key && e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
            const char* n = SDL_GetGamepadStringForButton(SDL_GamepadButton(e.gbutton.button));
            menu_.captured(n ? n : "");
        } else if (!key && e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && e.gaxis.value > 16000 &&
                   (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) {
            menu_.captured(SDL_GetGamepadStringForAxis(SDL_GamepadAxis(e.gaxis.axis)));
            sync();
            return false;  // o eixo sempre chega ao InputSystem
        }
        sync();
        return isKey ? e.type == SDL_EVENT_KEY_DOWN : e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    }

    if (e.type == SDL_EVENT_KEY_DOWN) {
        switch (e.key.key) {
        case SDLK_UP: menu_.nav(Nav::Up); break;
        case SDLK_DOWN: menu_.nav(Nav::Down); break;
        case SDLK_LEFT: menu_.nav(Nav::Left); break;
        case SDLK_RIGHT: menu_.nav(Nav::Right); break;
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
        case SDLK_SPACE:
            if (!e.key.repeat) menu_.nav(Nav::Ok);
            break;
        case SDLK_ESCAPE:
        case SDLK_BACKSPACE:
            if (!e.key.repeat) menu_.nav(Nav::Back);
            break;
        case SDLK_F10:
            if (!e.key.repeat) menu_.close();
            break;
        default: break;
        }
        sync();
        return true;
    }
    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        switch (e.gbutton.button) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP: menu_.nav(Nav::Up); break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: menu_.nav(Nav::Down); break;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: menu_.nav(Nav::Left); break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: menu_.nav(Nav::Right); break;
        case SDL_GAMEPAD_BUTTON_SOUTH: menu_.nav(Nav::Ok); break;
        case SDL_GAMEPAD_BUTTON_EAST: menu_.nav(Nav::Back); break;
        case SDL_GAMEPAD_BUTTON_BACK:
        case SDL_GAMEPAD_BUTTON_START: menu_.close(); break;
        default: break;
        }
        sync();
        return true;
    }
    if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX || e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY)) {
        const bool x   = e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX;
        int&       was = x ? stickX_ : stickY_;
        const int  now = e.gaxis.value > 20000 ? 1 : e.gaxis.value < -20000 ? -1 : std::abs(int(e.gaxis.value)) < 12000 ? 0 : was;
        if (now != was && now) menu_.nav(x ? (now > 0 ? Nav::Right : Nav::Left) : (now > 0 ? Nav::Down : Nav::Up)), sync();
        was = now;
    }
    // soltar teclas e botoes, eixos, foco e conexao de controles seguem para o jogo
    return false;
}

MenuWindow::Layout MenuWindow::layout(size_t rows) const {
    Layout l;
    int    w = 0, h = 0;
    SDL_GetWindowSize(win_, &w, &h);
    const float need = 44.0f + 20.0f * float(rows) + 46.0f;
    l.unit           = std::max(0.5f, std::min(float(w) / 480.0f, float(h) / std::max(400.0f, need + 16.0f)));
    l.w = int(440 * l.unit), l.h = int(need * l.unit);
    l.x = (w - l.w) / 2, l.y = (h - l.h) / 2;
    l.top = int(44 * l.unit), l.row = int(20 * l.unit);
    return l;
}

void MenuWindow::tick() {
    if (!win_ || !open_) return;
    float      gx = 0, gy = 0;
    const bool down = (SDL_GetGlobalMouseState(&gx, &gy) & SDL_BUTTON_LMASK) != 0;
    const bool moved = gx != mouseX_ || gy != mouseY_, pressed = down && !mouseDown_;
    mouseX_ = gx, mouseY_ = gy, mouseDown_ = down;
    if (box_ && (moved || pressed) && (SDL_GetWindowFlags(win_) & SDL_WINDOW_INPUT_FOCUS)) {
        const size_t rows = menu_.view().rows.size();
        const Layout l    = layout(rows);
        int          wx = 0, wy = 0, bx = 0, by = 0;
        SDL_GetWindowPosition(win_, &wx, &wy);
        SDL_GetWindowPosition(box_, &bx, &by);  // relativa ao jogo; a SDL pode te-lo afastado da borda da tela
        const float x = gx - float(wx + bx), y = gy - float(wy + by + l.top);
        if (x >= 0 && x < float(l.w) && y >= 0 && y < float(l.row * int(rows))) {
            const int row = int(y) / l.row;
            if (pressed) menu_.click(row);
            else menu_.hover(row);
            sync();
        }
    }
    if (open_) draw();
}

void MenuWindow::draw() {
    if (SDL_GetWindowFlags(win_) & SDL_WINDOW_MINIMIZED) return;
    int w = 0, h = 0;
    SDL_GetWindowSize(win_, &w, &h);
    if (!dirty_ && w == shownW_ && h == shownH_) return;
    const SettingsMenu::View v = menu_.view();
    if (box_ && w == shownW_ && h == shownH_ && v == shown_) return void(dirty_ = false);
    const Layout l = layout(v.rows.size());
    if (!box_) box_ = SDL_CreatePopupWindow(win_, l.x, l.y, l.w, l.h, SDL_WINDOW_TOOLTIP | SDL_WINDOW_NOT_FOCUSABLE);
    else {
        // Tamanho antes: a SDL prende o painel na tela pelo tamanho atual ao mudar a posicao.
        SDL_SetWindowSize(box_, l.w, l.h);
        SDL_SetWindowPosition(box_, l.x, l.y);
        SDL_SyncWindow(box_);
    }
    auto   px = [&](float u) { return int(u * l.unit); };
    Canvas c(l.w, l.h, font_face(text_));
    const COLORREF bg = RGB(18, 20, 26), text = RGB(235, 235, 235), dim = RGB(120, 124, 132), accent = RGB(200, 60, 40);
    if (box_ && c.ok()) {
        c.fill(0, 0, l.w, l.h, bg);
        c.fill(0, 0, l.w, std::max(1, px(3)), accent);
        c.text(px(18), px(8), l.w - px(36), px(30), px(18), true, text, DT_LEFT | DT_VCENTER | DT_SINGLELINE, v.title);
        for (int i = 0; i < int(v.rows.size()); ++i) {
            const auto&    r   = v.rows[size_t(i)];
            const bool     sel = i == v.selected;
            const int      y   = l.top + i * l.row;
            const COLORREF col = r.enabled ? text : dim;
            if (sel) c.fill(px(8), y, l.w - px(16), l.row, r.enabled ? accent : RGB(50, 52, 60));
            c.text(px(18), y, l.w - px(36), l.row, px(12), sel, col, DT_LEFT | DT_VCENTER | DT_SINGLELINE, r.label);
            c.text(px(18), y, l.w - px(36), l.row, px(12), sel, col, DT_RIGHT | DT_VCENTER | DT_SINGLELINE,
                   r.adjustable && r.enabled && sel ? "\xE2\x97\x84 " + r.value + " \xE2\x96\xBA" : r.value);
        }
        const int y = l.top + int(v.rows.size()) * l.row + px(8);
        c.text(px(18), y, l.w - px(36), l.h - y - px(4), px(11), false, v.warning ? RGB(255, 190, 90) : RGB(170, 174, 182),
               DT_LEFT | DT_WORDBREAK, v.help);
    }
    if (!box_ || !c.ok() || !c.show(box_)) {  // sem painel nao ha pausa as cegas: o jogo continua
        std::fprintf(stderr, "[menu] painel: %s\n", SDL_GetError());
        menu_.close();
        sync();
        return;
    }
    shown_ = v, shownW_ = w, shownH_ = h, dirty_ = false;
}

} // namespace hh
