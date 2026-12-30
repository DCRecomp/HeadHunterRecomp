// SPDX-License-Identifier: MIT
// Derivado de recomp-BStinger tests/unit/test_render_vulkan.cpp (MIT, Copyright (c) 2026 Blue Stinger
// Recompiled contributors; ver third_party/licenses/recomp-BStinger-LICENSE.txt).
// N7b: o backend Vulkan (native/render/vulkan) nas cenas de fidelidade (native/render/fidelity_scenes): cada prova
// das cenas fieis tem de sair na tolerancia da cena. Sem GPU/Vulkan na maquina: [skip] (com HH_EXIGIR_DADOS=1,
// falha). Tambem: determinismo (o mesmo quadro duas vezes, a mesma imagem) e 0 objetos vivos no fim.
#include "test.h"

#include "render/fidelity_scenes.h"
#include "render/frame_prep.h"
#include "render/vulkan/vk_device.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace nr = hh::native::render;

namespace {
bool close(uint32_t a, uint32_t b, int tol) {
    for (int sh = 0; sh <= 16; sh += 8)
        if (std::abs(int((a >> sh) & 0xFF) - int((b >> sh) & 0xFF)) > tol) return false;
    return true;
}

// renderiza a cena no dispositivo; false se algo falhar
bool run(nr::VulkanDevice& d, const nr::FidelityScene& s, std::vector<uint32_t>& img) {
    uint32_t w = 0, h = 0;
    if (s.image) return d.present_image(s.image_argb, s.cl.frame.width, s.cl.frame.height).ok() && d.read_frame(img, w, h).ok();
    std::vector<nr::TextureHandle> handles;
    for (const auto& t : s.textures) {
        auto r = d.create_texture(t.desc, std::as_bytes(std::span<const uint32_t>(t.argb)));
        if (!r) return false;
        handles.push_back(r.value());
    }
    nr::CommandList cl = s.cl;
    for (size_t i = 0; i < cl.draws.size(); ++i)
        cl.draws[i].state.texture = s.draw_texture[i] >= 0 ? handles[size_t(s.draw_texture[i])] : nr::TextureHandle{};
    const bool ok = d.submit(cl).ok() && d.read_frame(img, w, h).ok() && w == cl.frame.width && h == cl.frame.height;
    for (auto h : handles) d.destroy_texture(h);
    return ok;
}
} // namespace

// Troca de cena: o buffer de triangulos cresce varias vezes e o descritor precisa acompanhar,
// sem o driver reciclar o VkBuffer antigo por baixo do descritor. Os quadrados de 1 pixel de
// enchimento ficam dentro das listas por pixel para isolar o crescimento do buffer de triangulos.
HH_TEST(render_vulkan_triangle_buffer_growth) {
    std::string err;
    auto d = nr::VulkanDevice::create(&err);
    if (!d) HH_SKIP("dispositivo Vulkan");
    nr::CommandList cl;
    cl.frame.width = cl.frame.height = 128;
    auto quad = [&](float x, float size, uint32_t color) {
        nr::Draw dr;
        dr.state.list = nr::ListType::Opaque;
        dr.first_vertex = uint32_t(cl.vertices.size()), dr.vertex_count = 4;
        for (int i = 0; i < 4; ++i) {
            nr::Vertex v;
            v.x = x + (i & 1 ? size : 0.f), v.y = i & 2 ? size : 0.f, v.inv_w = 1.f, v.color = color;
            cl.vertices.push_back(v);
        }
        cl.draws.push_back(dr);
    };
    std::vector<uint32_t> image;
    uint32_t w = 0, h = 0;
    quad(0.f, 8.f, 0xFFFF0000);
    HH_CHECK(d->submit(cl).ok() && d->read_frame(image, w, h).ok());
    HH_CHECK(image.size() == 16384 && image[4 * 128 + 4] == 0xFFFF0000);
    for (int round = 0; round < 16; ++round) {
        for (int i = 0; i < 400; ++i) quad(0.f, 1.f, 0xFFFF0000);
        quad(16.f, 8.f, 0xFF00FF00);
        HH_CHECK(d->submit(cl).ok() && d->read_frame(image, w, h).ok());
        HH_CHECK(image.size() == 16384 && image[4 * 128 + 20] == 0xFF00FF00);
    }
}

HH_TEST(render_vulkan_fidelity_scenes) {
    std::string err;
    {
        auto d = nr::VulkanDevice::create(&err);
        if (!d) {
            std::fprintf(stderr, "  (sem Vulkan: %s)\n", err.c_str());
            HH_SKIP("dispositivo Vulkan");
        }
        std::fprintf(stderr, "  dispositivo: %s\n", d->stats().device.c_str());
        int scenes = 0, eligible = 0, probes = 0;
        for (const auto& s : nr::fidelity_scenes()) {
            if (!s.blocked.empty() || s.mode != nr::SceneMode::Faithful) continue;
            ++eligible;
            std::vector<uint32_t> img;
            const bool            ok = run(*d, s, img);
            HH_CHECK(ok);
            if (!ok) continue;
            ++scenes;
            for (const auto& p : s.probes) {
                ++probes;
                const uint32_t got  = img[size_t(p.y) * s.cl.frame.width + p.x] & 0xFFFFFF;
                const bool     good = close(got, p.rgb, p.tolerance);
                if (!good) std::fprintf(stderr, "  cena %s (%u,%u): Vulkan %06X, esperado %06X (tol %u)\n", s.name.c_str(), p.x, p.y, got, p.rgb, p.tolerance);
                HH_CHECK(good);
            }
            // determinismo: o mesmo quadro de novo
            std::vector<uint32_t> again;
            HH_CHECK(run(*d, s, again) && again == img);
        }
        std::fprintf(stderr, "  cenas fieis %d de %d, provas %d\n", scenes, eligible, probes);
        HH_CHECK(scenes == eligible && eligible >= 7);
    }
    HH_CHECK(nr::vulkan_live_objects() == 0);
}

// N7c: resolucao interna. Com escala, o Vulkan desenha a GEOMETRIA no alvo maior (as contas do modo fiel em cada
// pixel do alvo), nao amplia a imagem do jogo: (1) as provas das cenas fieis continuam certas nos pontos
// correspondentes do alvo; (2) a borda inclinada de um triangulo tem degraus mais finos que a imagem original
// ampliada; (3) a imagem reduzida volta perto da original. Caminho B: a imagem maior fica num slot da GPU (lida aqui
// com read_slot); read_frame devolve a reducao feita na GPU, que tem de ser IGUAL a da CPU (frame_prep: downsample).
HH_TEST(render_vulkan_internal_resolution) {
    std::string err;
    {
        auto d = nr::VulkanDevice::create(&err);
        if (!d) HH_SKIP("dispositivo Vulkan");
        for (const float sc : {1.5f, 2.25f}) {
            d->set_scale(sc);
            int probes = 0, expected = 0;
            for (const auto& s : nr::fidelity_scenes()) {
                if (!s.blocked.empty() || s.mode != nr::SceneMode::Faithful || s.image) continue;
                expected += int(s.probes.size());
                std::vector<nr::TextureHandle> handles;
                for (const auto& t : s.textures)
                    handles.push_back(d->create_texture(t.desc, std::as_bytes(std::span<const uint32_t>(t.argb))).value());
                nr::CommandList cl = s.cl;
                for (size_t i = 0; i < cl.draws.size(); ++i)
                    cl.draws[i].state.texture = s.draw_texture[i] >= 0 ? handles[size_t(s.draw_texture[i])] : nr::TextureHandle{};
                std::vector<uint32_t> img, small, cpu;
                uint32_t              w = 0, h = 0, sw = 0, shh = 0;
                HH_CHECK(d->submit(cl).ok() && d->read_frame(small, sw, shh).ok());
                HH_CHECK(sw == cl.frame.width && shh == cl.frame.height);  // a leitura de volta: na resolucao do jogo
                const uint64_t seq = d->last_slot(w, h);
                HH_CHECK(seq && w == nr::scaled_size(cl.frame.width, sc) && h == nr::scaled_size(cl.frame.height, sc));
                uint32_t rw = 0;
                HH_CHECK(d->read_slot(seq, 0, h, img, rw) && rw == w && img.size() == size_t(w) * h);
                nr::downsample(img, w, h, cpu, sw, shh);
                HH_CHECK(cpu == small);  // a reducao da GPU e a da CPU sao a mesma conta
                for (auto hd : handles) d->destroy_texture(hd);
                if (img.size() != size_t(w) * h) continue;
                for (const auto& p : s.probes) {  // o pixel do alvo com o centro no centro do pixel da prova
                    const uint32_t x = uint32_t((float(p.x) + 0.5f) * sc), y = uint32_t((float(p.y) + 0.5f) * sc);
                    const uint32_t got = img[size_t(y) * w + x] & 0xFFFFFF;
                    ++probes;
                    if (!close(got, p.rgb, p.tolerance + 2))
                        std::fprintf(stderr, "  escala %.2f cena %s (%u,%u): %06X, esperado %06X\n", sc, s.name.c_str(), p.x, p.y, got, p.rgb);
                    HH_CHECK(close(got, p.rgb, p.tolerance + 2));
                }
            }
            HH_CHECK(probes == expected && expected >= 10);
        }
        // um triangulo branco de borda inclinada num quadro 64 x 48
        nr::CommandList cl;
        cl.frame.width = 64, cl.frame.height = 48, cl.frame.clear_color = 0xFF000000;
        auto vtx = [](float x, float y) {
            nr::Vertex v;
            v.x = x, v.y = y, v.inv_w = 1, v.color = 0xFFFFFFFF;
            return v;
        };
        cl.vertices = {vtx(3.3f, 2.1f), vtx(60.7f, 9.4f), vtx(11.2f, 45.6f)};
        nr::Draw dr;
        dr.vertex_count = 3, dr.state.depth = nr::DepthTest::Always;
        cl.draws = {dr};
        std::vector<uint32_t> lo, hi, dummy;
        uint32_t              lw = 0, lh = 0, hw = 0, hh = 0, rw = 0;
        d->set_scale(1);
        HH_CHECK(d->submit(cl).ok() && d->read_frame(lo, lw, lh).ok() && lw == 64 && lh == 48);
        HH_CHECK(d->last_slot(hw, hh) == 0);  // na escala 1 nao ha slot
        d->set_scale(3);
        HH_CHECK(d->submit(cl).ok() && d->read_frame(dummy, lw, lh).ok() && lw == 64 && lh == 48);
        const uint64_t seq = d->last_slot(hw, hh);
        HH_CHECK(seq && hw == 192 && hh == 144 && d->read_slot(seq, 0, hh, hi, rw) && rw == hw);
        if (lo.size() == 64u * 48 && hi.size() == 192u * 144) {
            // a borda esquerda (do vertice de cima ao de baixo) por linha do alvo: na imagem ampliada ela so anda de 3
            // em 3 pixels; desenhada no alvo, aparece em posicoes que nao sao multiplos de 3
            int offGrid = 0, rows = 0;
            for (uint32_t y = 12; y < 132; ++y) {
                uint32_t x = 0;
                while (x < hw && (hi[size_t(y) * hw + x] & 0xFFFFFF) == 0) ++x;
                if (x == hw) continue;
                ++rows, offGrid += x % 3 != 0;
            }
            std::fprintf(stderr, "  borda: %d de %d linhas fora da grade da imagem original\n", offGrid, rows);
            HH_CHECK(rows > 100 && offGrid > rows / 3);
            // reduzida, volta perto da original (so a cobertura parcial das bordas difere)
            std::vector<uint32_t> down;
            nr::downsample(hi, hw, hh, down, 64, 48);
            double se = 0;
            for (size_t i = 0; i < lo.size(); ++i)
                for (int s = 0; s < 24; s += 8) {
                    const double dd = double(int((lo[i] >> s) & 0xFF) - int((down[i] >> s) & 0xFF));
                    se += dd * dd;
                }
            const double psnr = 10 * std::log10(255.0 * 255.0 / std::max(se / (3.0 * double(lo.size())), 1e-9));
            std::fprintf(stderr, "  reduzida x original: PSNR %.1f dB\n", psnr);
            HH_CHECK(psnr > 20);
        }
    }
    HH_CHECK(nr::vulkan_live_objects() == 0);
}

// As translucidas que nao mudam a imagem (a borda vazia da fumaca, o preto somado do fogo, o que esta atras das opacas) nao
// entram nas listas por pixel, que sao o custo das cenas de fogo numa GPU integrada; as que mudam, mesmo por um nivel,
// entram, e a imagem e a mesma de quando so elas sao enviadas
HH_TEST(render_vulkan_lists_skip_fragments_without_effect) {
    std::string err;
    {
        auto d = nr::VulkanDevice::create(&err);
        if (!d) HH_SKIP("dispositivo Vulkan");
        constexpr uint32_t W = 32, H = 32;
        nr::CommandList    all, some;
        for (nr::CommandList* cl : {&all, &some}) cl->frame.width = W, cl->frame.height = H, cl->frame.clear_color = 0xFF406080;
        auto quad = [&](uint32_t color, float z, nr::ListType list, nr::Blend src, nr::Blend dst, bool effect) {
            for (nr::CommandList* cl : {&all, &some}) {
                if (cl == &some && !effect) continue;
                nr::Draw dr;
                dr.state.list = list, dr.state.src = src, dr.state.dst = dst, dr.state.use_alpha = true;
                dr.first_vertex = uint32_t(cl->vertices.size()), dr.vertex_count = 4;
                for (int i = 0; i < 4; ++i) {
                    nr::Vertex v;
                    v.x = i & 1 ? float(W) : 0.f, v.y = i & 2 ? float(H) : 0.f, v.inv_w = z, v.color = color;
                    cl->vertices.push_back(v);
                }
                cl->draws.push_back(dr);
            }
        };
        using B = nr::Blend;
        using L = nr::ListType;
        quad(0xFF204060, 0.5f, L::Opaque, B::One, B::Zero, true);
        quad(0x00FFFFFF, 0.6f, L::Translucent, B::SrcAlpha, B::InvSrcAlpha, false);  // transparente
        quad(0x01FFFFFF, 0.7f, L::Translucent, B::SrcAlpha, B::InvSrcAlpha, true);   // um nivel de alfa
        quad(0x80000000, 0.8f, L::Translucent, B::SrcAlpha, B::One, true);           // so o alfa da imagem muda
        quad(0x00000000, 0.8f, L::Translucent, B::One, B::One, false);               // preto somado
        quad(0x00010000, 0.9f, L::Translucent, B::One, B::One, true);                // um nivel somado
        quad(0x00FFFFFF, 0.9f, L::Translucent, B::SrcAlpha, B::Zero, true);          // apaga o destino
        quad(0x00FF8040, 1.0f, L::Translucent, B::SrcAlpha, B::InvDstAlpha, true);   // destino vezes 1 - alfa dele
        quad(0x80FF8040, 1.1f, L::Translucent, B::SrcAlpha, B::InvSrcAlpha, true);
        quad(0x80FFFFFF, 0.4f, L::Translucent, B::SrcAlpha, B::InvSrcAlpha, false);  // atras da opaca
        std::vector<uint32_t> a, b;
        uint32_t              w = 0, h = 0;
        HH_CHECK(d->submit(all).ok());  // as listas crescem aqui: a tentativa refeita tambem soma fragmentos
        const uint64_t f0 = d->stats().fragments, retries = d->stats().fragment_retries;
        HH_CHECK(d->submit(all).ok() && d->read_frame(a, w, h).ok());
        const uint64_t f1 = d->stats().fragments, frags = f1 - f0;
        HH_CHECK(d->submit(some).ok() && d->read_frame(b, w, h).ok());
        std::fprintf(stderr, "  fragmentos nas listas: %llu (com efeito: %u)\n", static_cast<unsigned long long>(frags), 6 * W * H);
        HH_CHECK(a == b && a.size() == size_t(W) * H);
        HH_CHECK(frags == 6u * W * H && d->stats().fragments - f1 == frags && d->stats().fragment_retries == retries);
    }
    HH_CHECK(nr::vulkan_live_objects() == 0);
}

// a reducao: media exata de blocos inteiros e cobertura completa das colunas com fator fracionario
HH_TEST(render_downsample_box) {
    std::vector<uint32_t> src(4 * 2), dst;
    for (uint32_t i = 0; i < src.size(); ++i) src[i] = 0xFF000000u | (i * 10u);
    nr::downsample(src, 4, 2, dst, 2, 1);
    HH_CHECK(dst.size() == 2 && dst[0] == (0xFF000000u | ((0 + 10 + 40 + 50 + 2) / 4)) &&
             dst[1] == (0xFF000000u | ((20 + 30 + 60 + 70 + 2) / 4)));
    std::vector<uint32_t> big(9 * 9, 0xFF808080u), small;
    nr::downsample(big, 9, 9, small, 4, 4);  // 2,25 por pixel: tudo cinza continua cinza
    bool all = small.size() == 16;
    for (uint32_t c : small) all = all && c == 0xFF808080u;
    HH_CHECK(all);
}
