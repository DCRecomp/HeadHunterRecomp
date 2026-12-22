// SPDX-License-Identifier: MIT
// F5 na janela do jogo: liga e desliga a gravacao de diagnostico (bug_report.h), com o aviso na tela. O aviso e uma
// janelinha propria (popup do SDL presa a do jogo), para aparecer com qualquer forma de apresentacao do quadro.
#pragma once
#include "bug_report.h"
#include "input_bridge.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <filesystem>
#include <memory>
#include <string>

namespace hh::diag {

class ReportWindow {
public:
    struct Options {
        std::filesystem::path dir;       // onde o .zip e salvo
        std::string           shownDir;  // como a pasta aparece no aviso (vazio = o caminho)
        std::string           about;     // versao e opcoes
        bool                  dialogs = true;  // caixa de mensagem se o jogo acabar durante a gravacao
    };
    explicit ReportWindow(Options o);
    ~ReportWindow();

    // Thread do jogo.
    void on_frame(const HostFrame& f);
    void observe(uint64_t sample, const native::input::ControllerState& s);

    // Thread da janela.
    void attach(SDL_Window* win, SDL_Renderer* ren);  // ren nulo = apresentacao direta do Vulkan
    void detach();                                    // antes de destruir a janela no meio da sessao
    bool key(const SDL_Event& e);  // true = era o F5
    void on_present(bool drawn);
    void end(const std::string& reason, const std::string& error);  // o jogo acabou: salva, se estava gravando

private:
    std::string about() const;
    bool        save(const std::string& reason, const std::string& error, std::string& text);
    void        notice(const std::string& text, bool recording);
    void        hide();

    Options       opt_;
    Recorder      rec_;
    SDL_Window*   win_ = nullptr;
    SDL_Renderer* ren_ = nullptr;
    SDL_Window*   box_ = nullptr;
    SDL_Renderer* boxRen_ = nullptr;
    std::string   title_, shown_;
    uint64_t      hideAt_ = 0, second_ = UINT64_MAX;
    int64_t       bootRtc_ = 0;
    bool          pt_ = false;
    std::atomic<bool>                                       routeBroken_{false};
    std::unique_ptr<transitional::input_bridge::ReadRecorder> route_;
};

} // namespace hh::diag
