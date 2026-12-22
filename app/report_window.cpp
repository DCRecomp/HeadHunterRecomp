// SPDX-License-Identifier: MIT
#include "report_window.h"

#include <process.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <sstream>
#include <vector>

namespace fs = std::filesystem;

namespace hh::diag {
namespace {

std::string utf8(const fs::path& p) {
    const auto u = p.u8string();
    return std::string(u.begin(), u.end());
}

std::string clock_text(uint64_t ms) {
    char b[32];
    std::snprintf(b, sizeof b, "%02llu:%02llu", (unsigned long long)(ms / 60000), (unsigned long long)(ms / 1000 % 60));
    return b;
}

} // namespace

ReportWindow::ReportWindow(Options o) : opt_(std::move(o)), rec_([] { return SDL_GetTicks(); }) {
    const std::time_t now = std::time(nullptr);  // hora local em segundos Unix, como o --rtc espera
    std::tm           tm{};
    localtime_s(&tm, &now);
    bootRtc_ = _mkgmtime(&tm);
    route_   = std::make_unique<transitional::input_bridge::ReadRecorder>([this](const std::string& l) { rec_.route_line(l); });
}

ReportWindow::~ReportWindow() { hide(); }

void ReportWindow::on_frame(const HostFrame& f) {
    HostDiagnostics d;
    host_diagnostics(d, f.vblank % 60 == 1);
    rec_.on_frame(f, d);
}

void ReportWindow::observe(uint64_t sample, const native::input::ControllerState& s) {
    if (routeBroken_) return;
    try {
        route_->filter(sample, s);  // o retorno (arredondado aos bytes do controle) nao vai para o jogo
    } catch (const std::exception& e) {
        routeBroken_ = true;
        std::fprintf(stderr, "[relatorio] roteiro interrompido: %s\n", e.what());
    }
}

void ReportWindow::attach(SDL_Window* win, SDL_Renderer* ren) {
    win_ = win, ren_ = ren;
    title_ = SDL_GetWindowTitle(win);
    int n  = 0;
    if (SDL_Locale** l = SDL_GetPreferredLocales(&n)) {
        pt_ = n > 0 && l[0]->language && std::strncmp(l[0]->language, "pt", 2) == 0;
        SDL_free(l);
    }
}

void ReportWindow::detach() {
    hide();
    win_ = nullptr, ren_ = nullptr, second_ = UINT64_MAX;
}

std::string ReportWindow::about() const {
    std::ostringstream o;
    o << opt_.about << "Hora da abertura do jogo (para --rtc): " << bootRtc_ << "\n" << system_info();
    int w = 0, h = 0, n = 0;
    SDL_GetWindowSizeInPixels(win_, &w, &h);
    o << "Janela: " << w << "x" << h;
    if (const SDL_DisplayMode* m = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(win_)))
        o << ", monitor " << m->w << "x" << m->h << " a " << m->refresh_rate << " Hz";
    const char* r = ren_ ? SDL_GetRendererName(ren_) : nullptr;
    o << ", apresentacao " << (r ? r : ren_ ? "?" : "Vulkan direta") << "\n";
    if (SDL_JoystickID* g = SDL_GetGamepads(&n)) {
        for (int i = 0; i < n; ++i) {
            const char* name = SDL_GetGamepadNameForID(g[i]);
            o << "Controle: " << (name ? name : "?") << "\n";
        }
        SDL_free(g);
    }
    if (!n) o << "Controle: nenhum (teclado)\n";
    return o.str();
}

bool ReportWindow::save(const std::string& reason, const std::string& error, std::string& text) {
    try {
        // o --reproduzir para nesta leitura (vale o ultimo comentario de fim do roteiro)
        if (route_->last_sample() != UINT64_MAX)
            route_->comment("fim da sessao, ultima leitura " + std::to_string(route_->last_sample()));
        Recorder::End e;
        e.reason = reason, e.error = error, e.about = about(), e.users = user_names();
        const fs::path out = rec_.finish(opt_.dir, e);
        text = (pt_ ? "Relatorio salvo: " : "Report saved: ") + utf8(out.filename()) + "\n" +
               (pt_ ? "Pasta: " : "Folder: ") + (opt_.shownDir.empty() ? utf8(opt_.dir) : opt_.shownDir);
        std::fprintf(stderr, "[relatorio] salvo: %s\n", out.filename().string().c_str());
        return true;
    } catch (const std::exception& e) {
        text = (pt_ ? "O relatorio NAO foi salvo: " : "The report was NOT saved: ") + std::string(e.what());
        std::fprintf(stderr, "[relatorio] falhou: %s\n", e.what());
        return false;
    }
}

bool ReportWindow::key(const SDL_Event& e) {
    if ((e.type != SDL_EVENT_KEY_DOWN && e.type != SDL_EVENT_KEY_UP) || e.key.key != SDLK_F5) return false;
    if (e.type == SDL_EVENT_KEY_UP || e.key.repeat) return true;
    if (!rec_.active()) {
        std::error_code ec;
        fs::path        tmp = fs::temp_directory_path(ec);
        rec_.start(ec ? fs::path{} : tmp / ("hh-report-" + std::to_string(_getpid()) + ".txt"));
        second_ = UINT64_MAX, hideAt_ = 0;
        return true;
    }
    std::string text;
    save("F5", {}, text);
    SDL_SetWindowTitle(win_, title_.c_str());
    notice(text, false);
    hideAt_ = SDL_GetTicks() + 10000;
    return true;
}

void ReportWindow::on_present(bool drawn) {
    if (drawn) rec_.on_present();
    if (rec_.active()) {
        const uint64_t ms = rec_.elapsed_ms();
        if (ms / 1000 != second_) {
            second_             = ms / 1000;
            const std::string t = pt_ ? "GRAVANDO RELATORIO " + clock_text(ms) + "\nF5 termina e salva"
                                      : "RECORDING REPORT " + clock_text(ms) + "\nPress F5 again to save";
            notice(t, true);
            SDL_SetWindowTitle(win_, (title_ + (pt_ ? " - GRAVANDO RELATORIO (F5 salva)" : " - RECORDING REPORT (F5 saves)")).c_str());
        }
    } else if (hideAt_ && SDL_GetTicks() >= hideAt_) hide();
}

void ReportWindow::end(const std::string& reason, const std::string& error) {
    if (!rec_.active()) return;
    std::string text;
    const bool  ok = save(reason, error, text);
    hide();
    if (!opt_.dialogs) return;
    if (!error.empty())
        text = std::string(pt_ ? "O jogo parou durante a gravacao.\n\n" : "The game stopped while recording.\n\n") + text;
    SDL_ShowSimpleMessageBox(ok ? SDL_MESSAGEBOX_INFORMATION : SDL_MESSAGEBOX_WARNING, "Head Hunter", text.c_str(), win_);
}

void ReportWindow::notice(const std::string& text, bool recording) {
    std::vector<std::string> lines;
    std::istringstream       in(text);
    size_t                   cols = 0;
    for (std::string l; std::getline(in, l); lines.push_back(l)) cols = std::max(cols, l.size());
    int ww = 0, wh = 0;
    SDL_GetWindowSize(win_, &ww, &wh);
    const int scale = int(cols) * 16 + 32 <= ww ? 2 : 1, cell = 8 * scale;
    const int w = int(cols) * cell + 16 + (recording ? 2 * cell : 0), h = int(lines.size()) * (cell + 6) + 14;
    if (!box_) {
        box_ = SDL_CreatePopupWindow(win_, 12, 12, w, h, SDL_WINDOW_TOOLTIP | SDL_WINDOW_NOT_FOCUSABLE);
        if (box_) boxRen_ = SDL_CreateRenderer(box_, "software");
        if (!boxRen_) {  // sem o aviso, o titulo da janela ainda diz que esta gravando
            std::fprintf(stderr, "[relatorio] aviso: %s\n", SDL_GetError());
            hide();
            return;
        }
    }
    if (text == shown_) return;
    shown_ = text;
    SDL_SetWindowSize(box_, w, h);
    SDL_SyncWindow(box_);
    SDL_SetRenderScale(boxRen_, 1, 1);
    SDL_SetRenderDrawColor(boxRen_, 16, 16, 16, 255);
    SDL_RenderClear(boxRen_);
    if (recording) {
        const SDL_FRect dot{8, 8, float(cell), float(cell)};
        SDL_SetRenderDrawColor(boxRen_, 230, 30, 30, 255);
        SDL_RenderFillRect(boxRen_, &dot);
    }
    SDL_SetRenderDrawColor(boxRen_, 255, 255, 255, 255);
    SDL_SetRenderScale(boxRen_, float(scale), float(scale));
    const float x = (8.0f + (recording ? 2 * cell : 0)) / float(scale);
    for (size_t i = 0; i < lines.size(); ++i)
        SDL_RenderDebugText(boxRen_, x, (8.0f + float(i) * float(cell + 6)) / float(scale), lines[i].c_str());
    SDL_RenderPresent(boxRen_);
}

void ReportWindow::hide() {
    if (boxRen_) SDL_DestroyRenderer(boxRen_);
    if (box_) SDL_DestroyWindow(box_);
    boxRen_ = nullptr, box_ = nullptr, hideAt_ = 0;
    shown_.clear();
}

} // namespace hh::diag
