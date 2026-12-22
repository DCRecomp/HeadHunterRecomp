// SPDX-License-Identifier: MIT
// Derivado de recomp-BStinger app/window_present.cpp (MIT, Copyright (c) 2026 Blue Stinger
// Recompiled contributors; ver third_party/licenses/recomp-BStinger-LICENSE.txt).
#include "window_present.h"

#include "render/vulkan/vk_device.h"

#include <SDL3/SDL_vulkan.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace hh {
namespace {

namespace nr = native::render;

class Presenter final : public VulkanPresenter {
public:
    explicit Presenter(SDL_Window* w) : window_(w) {}
    ~Presenter() override { release(); }

    bool init(std::string* error) {
        dev_ = nr::vulkan_shared(error);
        if (!dev_) return false;
        generation_ = nr::vulkan_shared_generation();
        instance_   = reinterpret_cast<VkInstance>(dev_->instance_handle());
        if (!SDL_Vulkan_CreateSurface(window_, instance_, nullptr, &surface_)) {
            if (error) *error = std::string("superficie: ") + SDL_GetError();
            surface_ = {};
            return false;
        }
        return dev_->present_attach(reinterpret_cast<uint64_t>(surface_), error);
    }

    bool present(const HostFrame& f, uint64_t frameSeq, bool vsync) override {
        // o renderizador perdeu o dispositivo e criou outro: a apresentacao vai junto (outra superficie)
        if ((!dev_ || nr::vulkan_shared_generation() != generation_) && !reattach()) return false;
        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window_, &w, &h);
        // minimizada: o SDL mantem o tamanho, mas a superficie tem 0x0 e a swapchain nao pode ser criada. Nao e falha
        if (w <= 0 || h <= 0 || (SDL_GetWindowFlags(window_) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN))) {
            SDL_Delay(10);  // sem o V-Sync para marcar o ritmo
            return true;
        }
        nr::PresentRequest r;
        r.out_w = uint32_t(std::max(w, 0)), r.out_h = uint32_t(std::max(h, 0)), r.vsync = vsync;
        // a maior area 4:3 centrada, com barras (como o SDL_LOGICAL_PRESENTATION_LETTERBOX da apresentacao SDL)
        const float aw = std::min(float(w), float(h) * 4.f / 3.f), ah = aw * 3.f / 4.f;
        r.area[0] = std::floor((float(w) - aw) / 2), r.area[1] = std::floor((float(h) - ah) / 2);
        r.area[2] = std::floor(aw), r.area[3] = std::floor(ah);
        r.slot_seq = f.hiresSeq, r.slot_y0 = f.hiresY0, r.slot_rows = f.hiresRows;
        if (f.width && f.height) r.argb = f.argb.data(), r.width = f.width, r.height = f.height, r.argb_version = frameSeq;
        const auto res = dev_->present(r);
        if (!res && res.error() == native::Error::Io) {  // dispositivo perdido: o compartilhado e descartado e refeito
            nr::vulkan_shared_lost(dev_.get());
            reattach();
        }
        return bool(res);
    }

    std::string stats() const override {
        if (!dev_) return {};
        const nr::PresentStats& s = dev_->present_stats();
        char                    b[300];
        std::snprintf(b, sizeof b,
                      "[apresentacao] Vulkan direta: %llu quadros (resolucao interna %llu, imagem da CPU %llu); swapchain criada "
                      "%llu vez(es); CPU por quadro: media %.2f ms, pior %.1f ms\n",
                      (unsigned long long)s.frames, (unsigned long long)s.slot_frames, (unsigned long long)s.cpu_frames,
                      (unsigned long long)s.recreated, s.frames ? s.cpu_ms_total / double(s.frames) : 0.0, s.cpu_ms_max);
        return b;
    }

private:
    SDL_Window*                       window_;
    std::shared_ptr<nr::VulkanDevice> dev_;
    VkInstance                        instance_   = {};
    VkSurfaceKHR                      surface_    = {};
    uint64_t                          generation_ = 0;

    void release() {
        if (dev_) dev_->present_detach();
        if (surface_) SDL_Vulkan_DestroySurface(instance_, surface_, nullptr), surface_ = {};
        dev_.reset();
    }
    bool reattach() {
        release();
        std::string err;
        if (init(&err)) return true;
        std::fprintf(stderr, "[apresentacao] Vulkan: %s\n", err.c_str());
        release();
        return false;
    }
};

} // namespace

bool vulkan_presenter_prepare(std::string* error) {
    Uint32             n   = 0;
    const char* const* ext = SDL_Vulkan_LoadLibrary(nullptr) ? SDL_Vulkan_GetInstanceExtensions(&n) : nullptr;
    if (!ext) {
        if (error) *error = SDL_GetError();
        return false;
    }
    nr::vulkan_shared_configure(std::vector<std::string>(ext, ext + n));
    return true;
}

std::unique_ptr<VulkanPresenter> make_vulkan_presenter(SDL_Window* window, std::string* error) {
    auto p = std::make_unique<Presenter>(window);
    if (!p->init(error)) return nullptr;
    return p;
}

} // namespace hh
