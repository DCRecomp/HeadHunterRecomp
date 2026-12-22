// SPDX-License-Identifier: MIT
// Derivado de recomp-BStinger app/window_present.h (MIT, Copyright (c) 2026 Blue Stinger
// Recompiled contributors; ver third_party/licenses/recomp-BStinger-LICENSE.txt).
#pragma once
// Apresentacao direta da resolucao interna (--resolucao acima de 480): o MESMO dispositivo Vulkan do renderizador desenha
// na janela. A imagem maior (HostFrame::hiresSeq) vai direto da GPU para a tela; sem ela (filmes, telas escritas pela
// CPU, recuo para o software), vai a imagem da CPU. So o necessario do BS: sem camadas nem pos-processamento.
#include "hh_host.h"

#include <SDL3/SDL.h>

#include <cstdint>
#include <memory>
#include <string>

namespace hh {

class VulkanPresenter {
public:
    virtual ~VulkanPresenter() = default;  // antes de destruir a janela
    // Desenha e apresenta (thread da janela); frameSeq muda a cada quadro novo do jogo. false = falhou.
    virtual bool        present(const HostFrame& f, uint64_t frameSeq, bool vsync) = 0;
    virtual std::string stats() const = 0;  // resumo (stderr, no fim)
};

// Carrega o Vulkan do SDL e pede ao dispositivo compartilhado as extensoes da superficie. Antes do primeiro uso do
// dispositivo (a thread do jogo) e da janela, criada com SDL_WINDOW_VULKAN.
bool vulkan_presenter_prepare(std::string* error);
std::unique_ptr<VulkanPresenter> make_vulkan_presenter(SDL_Window* window, std::string* error);

} // namespace hh
