// SPDX-License-Identifier: MIT
// HH15.7d4b: o renderizador do produto (transitional/render_devices) separado da captura: a IR do ListSink desenhada no
// software sobre a IR igual ao dispositivo direto, as contagens e o resumo no formato da captura, os texels so da
// memoria nativa (sem ela, a textura nao e enviada e o render falha, nunca pelo decodificador do legado) e a
// instalacao (so Native e Software; Off descarta).
#include "test.h"

#include "render/kamui/list_sink.h"
#include "render/soft/soft_device.h"
#include "render/vulkan/vk_device.h"
#include "render_devices.h"

#include <span>
#include <string>
#include <vector>

namespace rc = hh::transitional::render_capture;
namespace nr = hh::native::render;
namespace km = hh::native::render::kamui;

namespace {

// 32x32, um triangulo sem textura que cobre metade da tela (ou com a textura 8x8 RGB565 em 0x400000)
km::ListFrame triangle(bool textured) {
    km::ListFrame lf;
    lf.cl.frame.width = 32, lf.cl.frame.height = 32;
    lf.cl.frame.clear_color = 0xFF102030;
    nr::Draw d;
    d.first_vertex = 0, d.vertex_count = 3;
    if (textured) {
        d.state.texture = nr::TextureHandle{1};
        lf.textures.push_back({(1u << 27) | (0x400000u >> 3), 8, 8, 0});
    }
    lf.cl.draws.push_back(d);
    for (auto [x, y] : {std::pair{0.f, 0.f}, std::pair{32.f, 0.f}, std::pair{0.f, 32.f}}) {
        nr::Vertex v;
        v.x = x, v.y = y, v.inv_w = 1, v.color = 0xFFC08040;
        lf.cl.vertices.push_back(v);
    }
    lf.sprites = 0;
    return lf;
}

} // namespace

HH_TEST(hh15_render_devices_produto_desenha_a_ir_do_list_sink) {
    rc::install_renderer(rc::Mode::Off);
    std::vector<uint32_t> image(32 * 32, 0xFF102030);
    const km::ListFrame   lf = triangle(false);
    HH_CHECK(!rc::draws_lists() && !rc::draw_list(lf, 32, 32, image) && rc::renderer_summary().empty());
    rc::install_renderer(rc::Mode::Capture);  // so Native e Software sao do renderizador
    HH_CHECK(!rc::draws_lists() && rc::renderer_mode() == rc::Mode::Off);

    rc::install_renderer(rc::Mode::Software);
    HH_CHECK(rc::draws_lists() && rc::renderer_mode() == rc::Mode::Software);
    HH_CHECK(rc::draw_list(lf, 32, 32, image));
    nr::soft::SoftwareDevice direct;  // a mesma IR no dispositivo direto
    HH_CHECK(direct.submit(lf.cl).ok());
    std::vector<uint32_t> ref;
    uint32_t              rw = 0, rh = 0;
    HH_CHECK(direct.read_frame(ref, rw, rh).ok() && rw == 32 && rh == 32);
    HH_CHECK(image == ref);
    HH_CHECK(image[1 * 32 + 1] == 0xFFC08040 && image[31 * 32 + 31] == 0xFF102030);  // desenhou o triangulo, so ele
    const rc::Stats& s = rc::renderer_stats();
    HH_CHECK(s.renders == 1 && s.soft_frames == 1 && s.soft_failures == 0 && s.draws == 1 && s.vertices == 3);
    HH_CHECK(s.vk_frames == 0 && s.vk_device.empty());  // o software nao abre o Vulkan
    const std::string sum = rc::renderer_summary();
    HH_CHECK(sum == rc::format_summary(s));
    HH_CHECK(sum.rfind("[render-ir] renders 1 (conferidos 0): desenhos 1, vertices 3,", 0) == 0);
    HH_CHECK(sum.find("[render-soft] quadros 1, falhas 0,") != std::string::npos);

    // sem a memoria nativa a textura nao tem texels: o render falha (o chamador para com erro explicito)
    rc::set_native_memory(nullptr, nullptr);
    HH_CHECK(!rc::draw_list(triangle(true), 32, 32, image));
    HH_CHECK(rc::renderer_stats().soft_failures == 1 && rc::renderer_stats().renders == 2);
    HH_CHECK(rc::renderer_stats().soft_error.find("textura sem conversao") != std::string::npos);

    // com a memoria nativa, os texels vem dela (RGB565 vermelho)
    km::FrameState  fs;
    km::TextureHeap heap;
    for (uint32_t i = 0; i < 2 * 64; ++i)  // pelo caminho de 64 bits, como o jogo enderecou
        heap.data()[km::TextureHeap::offset64(0x400000 + i)] = (i & 1) ? 0xF8 : 0x00;
    rc::set_native_memory(&fs, &heap);
    HH_CHECK(rc::draw_list(triangle(true), 32, 32, image));
    HH_CHECK((image[1 * 32 + 1] & 0x0000FFFF) == 0 && (image[1 * 32 + 1] & 0x00FF0000) != 0);  // modulado pelo vermelho
    HH_CHECK(rc::renderer_stats().soft_tex_uploads == 1 && rc::renderer_stats().soft_tex_legacy == 0);
    rc::set_native_memory(nullptr, nullptr);

    rc::install_renderer(rc::Mode::Off);  // descarta
    HH_CHECK(!rc::draws_lists() && rc::renderer_stats().renders == 0 && rc::renderer_summary().empty());
}

// HH19: a pagina das letras novas de uma traducao (e uma troca HD) passa de 1024: o software a amostra no tamanho dela. O
// que o rasterizador nao sabe repetir (nao potencia de dois) segue recusado.
HH_TEST(hh19_software_desenha_textura_acima_de_1024) {
    auto shot = [](uint32_t w, uint32_t h, std::vector<uint32_t>& image) {
        std::vector<uint32_t> t(size_t(w) * h);
        for (uint32_t y = 0; y < h; ++y)
            for (uint32_t x = 0; x < w; ++x) t[size_t(y) * w + x] = 0xFF000000u | (x * 4 / w) * 0x400000u | (y * 4 / h) * 0x40u;
        nr::soft::SoftwareDevice dev;
        nr::TextureDesc          desc;
        desc.width = w, desc.height = h;
        const auto tex = dev.create_texture(desc, std::as_bytes(std::span<const uint32_t>(t)));
        HH_CHECK(tex.ok());
        km::ListFrame lf                    = triangle(false);
        lf.cl.draws[0].state.texture        = tex.value();
        for (auto& v : lf.cl.vertices) v.u = v.x / 32.f, v.v = v.y / 32.f, v.color = 0xFFFFFFFF;
        uint32_t iw = 0, ih = 0;
        return dev.submit(lf.cl).ok() && dev.read_frame(image, iw, ih).ok();
    };
    std::vector<uint32_t> small, big, wide, bad;
    HH_CHECK(shot(256, 256, small) && shot(2048, 2048, big) && shot(4096, 512, wide));
    HH_CHECK(small == big && small == wide);
    HH_CHECK(small[2 * 32 + 2] != small[2 * 32 + 18] && small[2 * 32 + 2] != small[18 * 32 + 2]);
    HH_CHECK(!shot(1536, 1024, bad) && !shot(4, 4, bad) && !shot(8192, 8, bad));
}

// A folha de uma fonte com letras novas (ReplacementTexture::tiles) tem a original no canto: um desenho com as UVs do jogo,
// de 0 a 1, mostra so a original, seja texto ou modelo (os nomes do mapa da cidade sumiam em russo e em portugues), e as
// UVs acima de 1 mostram o resto. Uma versao maior do mesmo desenho (tiles = 1) segue sem mudanca. No software e no Vulkan.
HH_TEST(hh19_folha_de_fonte_mantem_as_uvs_do_jogo) {
    struct Provider : nr::ITextureReplacements {
        nr::ReplacementTexture        tex;
        const nr::ReplacementTexture* find(const nr::TextureId&) override { return &tex; }
    } p;
    constexpr uint32_t kSide = 32;  // 4 x 8; a original (vermelha) em 8x8 no canto, o resto verde
    p.tex.width = p.tex.height = kSide;
    for (uint32_t y = 0; y < kSide; ++y)
        for (uint32_t x = 0; x < kSide; ++x) p.tex.argb.push_back(x < 8 && y < 8 ? 0xFFFF0000u : 0xFF00FF00u);
    km::FrameState  fs;
    km::TextureHeap heap;
    rc::set_native_memory(&fs, &heap);
    rc::set_texture_replacements(&p);
    const auto count = [&](rc::Mode m, uint32_t tiles, float from, uint32_t color) {
        p.tex.tiles      = tiles;
        km::ListFrame lf = triangle(true);
        lf.cl.draws[0].state.filter = nr::Filter::Point;
        for (auto& v : lf.cl.vertices) v.u = from + v.x / 32.f, v.v = from + v.y / 32.f, v.color = 0xFFFFFFFF;
        std::vector<uint32_t> image(32 * 32);
        rc::install_renderer(rc::Mode::Off);
        rc::install_renderer(m);
        HH_CHECK(rc::draw_list(lf, 32, 32, image));
        uint32_t n = 0;
        for (uint32_t c : image) n += (c & 0xFFFFFF) == color;
        return n;
    };
    std::vector<rc::Mode> modes = {rc::Mode::Software};
    std::string           err;
    if (nr::vulkan_shared(&err)) modes.push_back(rc::Mode::Native);
    for (rc::Mode m : modes) {
        HH_CHECK(count(m, 4, 0, 0xFF0000) > 400 && count(m, 4, 0, 0x00FF00) == 0);  // so a original
        HH_CHECK(count(m, 4, 1, 0x00FF00) > 400 && count(m, 4, 1, 0xFF0000) == 0);  // so o resto
        HH_CHECK(count(m, 1, 0, 0xFF0000) > 0 && count(m, 1, 0, 0x00FF00) > 0);     // versao maior: a folha inteira
    }
    rc::install_renderer(rc::Mode::Off);
    rc::set_texture_replacements(nullptr);
    rc::set_native_memory(nullptr, nullptr);
}

// Um pedido acima do que a GPU comporta (VulkanStats::max_internal_height) e reduzido: o Vulkan continua desenhando, em
// vez de falhar e cair no software. E a imagem maior e achada pelo quadro exibido.
HH_TEST(resolucao_interna_limitada_pela_gpu) {
    std::string err;
    if (!nr::vulkan_shared(&err)) return;  // sem Vulkan
    const uint32_t        limit = nr::vulkan_shared(&err)->stats().max_internal_height;
    const km::ListFrame   lf    = triangle(false);
    std::vector<uint32_t> image(32 * 32);
    rc::install_renderer(rc::Mode::Native);
    rc::set_scale(4.5f);  // 2160 / 480
    HH_CHECK(rc::draw_list(lf, 32, 32, image));
    HH_CHECK(rc::renderer_stats().hires_w == 144 && rc::renderer_stats().hires_h == 144);
    const rc::HiresImage  big = rc::hires_for(image, 32, 32);
    std::vector<uint32_t> px;
    HH_CHECK(big.seq && big.width == 144 && big.rows == 144 && rc::read_hires(big, px) && px.size() == 144u * 144u);

    rc::set_scale(float(limit) / 32.f * 4.f);
    HH_CHECK(rc::draw_list(lf, 32, 32, image));
    const rc::Stats& s = rc::renderer_stats();
    HH_CHECK(s.vk_frames == 2 && s.vk_failures == 0 && s.soft_frames == 0);
    HH_CHECK(s.hires_h > 144 && s.hires_h <= limit);
    rc::set_scale(1.f);
    rc::install_renderer(rc::Mode::Off);
}
