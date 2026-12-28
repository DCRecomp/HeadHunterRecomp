// SPDX-License-Identifier: MIT
// Derivado de recomp-BStinger tests/unit/test_render_capture.cpp (MIT, Copyright (c) 2026 Blue Stinger
// Recompiled contributors; ver third_party/licenses/recomp-BStinger-LICENSE.txt).
// N7a: captura da IR de render (transitional/render_capture) a partir do decodificador do TA, em cenas sinteticas
// pelo caminho do jogo (registradores, FIFO do TA, STARTRENDER). O modo conferir prova em cada render que os
// triangulos da IR sao os desenhados e que a imagem redesenhada a partir dela e identica.
#include "test.h"

#include "cpu/sh4_mem.h"
#include "cpu/sh4_runtime.h"
#include "pvr/pvr_regs.h"
#include "pvr/ta.h"
#include "pvr/vram.h"
#include "pvr/pvr_render.h"
#include "pvr/pvr_texture.h"
#include "pvr/pvr_video.h"
#include "render/kamui/display_service.h"
#include "render/kamui/frame_state.h"
#include "render/kamui/list_sink.h"
#include "render/kamui/texture_heap.h"
#include "render/kamui/texture_source.h"
#include "render/soft/soft_device.h"
#include "render/vulkan/vk_device.h"
#include "render_capture.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace hh;
namespace rc = hh::transitional::render_capture;
namespace nr = hh::native::render;

namespace {

uint32_t fb(float f) {
    uint32_t w;
    std::memcpy(&w, &f, 4);
    return w;
}

constexpr uint32_t kIspAlways = 7u << 29;
constexpr uint32_t kTspOpaque = 0x20800000u;

// Tela de 32x32, fundo pelo plano em PARAM_BASE 0, framebuffer 565 em 0x100000; captura no modo conferir.
struct CaptureScene {
    std::vector<uint8_t> ram = std::vector<uint8_t>(16u << 20);
    Sh4Context           c{};
    rc::Stats            before;
    // HH15.7b: os mesmos blocos no ListSink nativo; a captura o confere em cada render (expectClean)
    hh::native::render::kamui::ListSink list;

    explicit CaptureScene(rc::Mode mode = rc::Mode::Check) {
        c.ram = ram.data();
        vram_reset();
        pvr_regs_reset();
        ta_reset();
        reg(0x13C, 0);
        reg(0x060, 0x100000);
        reg(0x04C, 32 * 2 / 8);
        reg(0x048, 1);
        reg(0x068, 31u << 16);
        reg(0x06C, 31u << 16);
        reg(0x020, 0);
        reg(0x08C, 1u << 24);
        reg(0x088, fb(0.0001f));
        reg(0x080, 7);
        const uint32_t plane[3 + 3 * 4] = {0, 0, 0, 0, 0, 1, 0xFF102030, 32, 0, 1, 0xFF102030, 0, 32, 1, 0xFF102030};
        std::memcpy(vram_data(), plane, sizeof plane);
        reg(0x144, 0x80000000);
        list.list_init();
        rc::install(mode);
        rc::set_list_sink(&list);
        before = rc::stats();
    }
    ~CaptureScene() {
        rc::set_list_sink(nullptr);
        rc::install(rc::Mode::Off);
    }

    void reg(uint32_t off, uint32_t v) { sh4_write32(&c, 0xA05F8000 + off, v); }
    void ta(std::initializer_list<uint32_t> words) {
        uint32_t d[8] = {};
        std::copy(words.begin(), words.end(), d);
        HH_CHECK(ta_fifo_write(&c, 0x10000000, d));
        HH_CHECK(!list.feed(d).invalid);
    }
    void vtx(float x, float y, float z, uint32_t w4, uint32_t w5, uint32_t w6, bool end = false) {
        ta({0xE0000000u | (end ? 1u << 28 : 0), fb(x), fb(y), fb(z), w4, w5, w6, 0});
    }
    void endList() { ta({0}); }
    void render() { reg(0x014, 1); }

    // conferido e sem divergencias desde o inicio da cena
    void expectClean() {
        const rc::Stats& s = rc::stats();
        HH_CHECK(s.checked == before.checked + 1);
        HH_CHECK(s.invalid == before.invalid);
        HH_CHECK(s.triangle_mismatch == before.triangle_mismatch);
        HH_CHECK(s.image_mismatch == before.image_mismatch);
        HH_CHECK(s.texture_mismatch == before.texture_mismatch);
        HH_CHECK(s.soft_mismatch == before.soft_mismatch);  // HH15.7a: o software sobre a IR desenhou o mesmo
        HH_CHECK(s.soft_frames == before.soft_frames + 1);
        HH_CHECK(s.list_checked == before.list_checked + 1);  // HH15.7b: o ListSink deu a mesma IR
        HH_CHECK(s.list_mismatch == before.list_mismatch);
    }
};

// longe do framebuffer (0x100000 no caminho de 32 bits = 0x200000.. no de 64): o id e lido depois do render
constexpr uint32_t kTexA = 0x400000, kTexB = 0x410000;
void loadTexture(uint32_t base, uint16_t seed) {  // 8x8 RGB565 twiddled
    for (uint32_t i = 0; i < 64; ++i) {
        const uint16_t v = uint16_t(seed + i * 0x0841);
        std::memcpy(vram_data() + vram_offset64(base + 2 * i), &v, 2);
    }
}

} // namespace

HH_TEST(render_capture_strip_is_one_draw) {
    CaptureScene s;
    s.ta({0x80000002u, kIspAlways, kTspOpaque, 0});
    s.vtx(2, 2, 1, 0, 0, 0xFFFF0000);
    s.vtx(30, 2, 1, 0, 0, 0xFF00FF00);
    s.vtx(2, 30, 1, 0, 0, 0xFF0000FF);
    s.vtx(30, 30, 1, 0, 0, 0xFFFFFFFF, true);
    s.endList();
    s.render();
    const rc::Frame& f = rc::last_frame();
    HH_CHECK(f.cl.draws.size() == 1);
    HH_CHECK(f.cl.draws[0].vertex_count == 4);
    HH_CHECK(f.cl.draws[0].state.list == nr::ListType::Opaque);
    HH_CHECK(f.cl.draws[0].state.gouraud);
    HH_CHECK(f.cl.vertices[1].color == 0xFF00FF00);
    const auto tris = rc::triangles(f);
    HH_CHECK(tris.size() == 2);
    HH_CHECK(tris[1].v[0].x == 2 && tris[1].v[0].y == 30);  // k impar: (v2, v1, v3), os dois primeiros trocados
    HH_CHECK(tris[1].v[1].x == 30 && tris[1].v[1].y == 2 && tris[1].v[2].y == 30);
    HH_CHECK(f.cl.frame.clear_color == 0xFF102030);
    s.expectClean();
}

HH_TEST(render_capture_sprite_is_two_triangle_draws) {
    CaptureScene s;
    s.ta({0xA0000000u, kIspAlways, kTspOpaque, 0, 0xFF808080, 0});
    s.ta({0xF0000000u, fb(4), fb(4), fb(1), fb(28), fb(4), fb(1), fb(28)});
    s.ta({fb(28), fb(1), fb(4), fb(28), 0, 0, 0, 0});
    s.endList();
    s.render();
    const rc::Frame& f = rc::last_frame();
    HH_CHECK(f.sprites == 1);
    HH_CHECK(f.cl.draws.size() == 2);
    HH_CHECK(f.cl.draws[0].vertex_count == 3 && f.cl.draws[1].vertex_count == 3);
    HH_CHECK(f.cl.vertices[3].x == 4 && f.cl.vertices[4].x == 28 && f.cl.vertices[5].x == 4);  // (A, C, D)
    s.expectClean();
}

HH_TEST(render_capture_state_change_mid_strip_goes_per_triangle) {
    CaptureScene s;
    s.ta({0x80020002u, kIspAlways, kTspOpaque, 0});  // recorte do usuario: dentro
    s.ta({0x20000000u, 0, 0, 0, 0, 0, 0, 0});        // tile (0, 0)
    s.vtx(0, 0, 1, 0, 0, 0xFFFF0000);
    s.vtx(32, 0, 1, 0, 0, 0xFFFF0000);
    s.vtx(0, 32, 1, 0, 0, 0xFFFF0000);
    s.ta({0x20000000u, 0, 0, 0, 1, 1, 1, 1});        // muda o retangulo no meio do strip
    s.vtx(32, 32, 1, 0, 0, 0xFF00FF00);
    s.vtx(0, 40, 1, 0, 0, 0xFF00FF00, true);
    s.endList();
    s.render();
    const rc::Frame& f = rc::last_frame();
    HH_CHECK(f.cl.draws.size() == 3);
    for (const nr::Draw& d : f.cl.draws) HH_CHECK(d.vertex_count == 3 && d.state.clip == nr::Clip::Inside);
    HH_CHECK(f.cl.draws[0].state.clip_x1 == 31 && f.cl.draws[1].state.clip_x1 == 63);
    s.expectClean();
}

// Todos os bits do TSP fora do tamanho da textura (31-6) e os do ISP do estado (31-26) voltam iguais: cada campo
// isolado (um bit por vez) e combinacoes pseudoaleatorias (revisao Codex 2026-10-21: filtro 3, mip bias, SRC/DST)
HH_TEST(render_capture_state_round_trip) {
    std::vector<uint32_t> tsps = {kTspOpaque}, isps = {kIspAlways};
    for (uint32_t b = 6; b < 32; ++b) tsps.push_back(1u << b);
    for (uint32_t b = 26; b < 32; ++b) isps.push_back(1u << b);
    uint32_t x = 0x12345678;
    for (int i = 0; i < 64; ++i) {
        x = x * 1664525u + 1013904223u;
        tsps.push_back(x & ~0x3Fu);
        isps.push_back(x & 0xFC000000u);
    }
    for (uint32_t& tsp : tsps) {  // flip junto com clamp nao tem efeito (o clamp prevalece, como no rasterizador)
        if (tsp & (1u << 16)) tsp &= ~(1u << 18);
        if (tsp & (1u << 15)) tsp &= ~(1u << 17);
    }
    for (uint32_t tsp : tsps)
        for (uint32_t isp : isps) {
            PvrTri t;
            t.list = 2, t.isp = isp, t.tsp = tsp, t.gouraud = true, t.offset = true;
            t.clipMode = 3, t.cx0 = 32, t.cy0 = 0, t.cx1 = 63, t.cy1 = 31;
            const nr::DrawState d = rc::draw_state(t, 0);
            const PvrTri        b = rc::pvr_state(d, nullptr);
            HH_CHECK(b.tsp == tsp && b.isp == isp && b.list == 2 && b.gouraud && b.offset && b.clipMode == 3);
            HH_CHECK(b.cx1 == 63 && rc::draw_state(b, 0) == d);
            if (b.tsp != tsp || b.isp != isp) {
                std::printf("  tsp %08X -> %08X, isp %08X -> %08X\n", tsp, b.tsp, isp, b.isp);
                return;
            }
        }
    PvrTri t;
    t.tsp = 3u << 13;
    HH_CHECK(rc::draw_state(t, 0).filter == nr::Filter::TrilinearB);
    t.isp = 2u << 27;
    HH_CHECK(rc::draw_state(t, 0).cull == nr::Cull::CounterClockwise);
    t.isp = 3u << 27;
    HH_CHECK(rc::draw_state(t, 0).cull == nr::Cull::Clockwise);
    PvrVertex v{1.5f, -2.25f, 0.125f, 0.5f, 0.75f, {1, 0.2f, 0.4f, 0.6f}, {0, 0, 0, 0}};
    v.col = {200 / 255.f, 51 / 255.f, 102 / 255.f, 153 / 255.f};
    const PvrVertex w = rc::pvr_vertex(rc::vertex(v));
    HH_CHECK(std::memcmp(&v, &w, sizeof v) == 0);
}

HH_TEST(render_capture_modifier_volume) {
    CaptureScene s;
    s.ta({0x80000002u, kIspAlways, kTspOpaque, 0});
    s.vtx(2, 2, 1, 0, 0, 0xFFFF0000);
    s.vtx(30, 2, 1, 0, 0, 0xFFFF0000);
    s.vtx(2, 30, 1, 0, 0, 0xFFFF0000, true);
    s.endList();
    s.ta({0x81000000u, 1u << 29, 0, 0});  // volume modificador opaco, ultimo poligono "dentro"
    s.ta({0xF0000000u, fb(0), fb(0), fb(2), fb(32), fb(0), fb(2), fb(0)});
    s.ta({fb(32), fb(2), 0, 0, 0, 0, 0, 0});
    s.endList();
    s.render();
    const rc::Frame& f = rc::last_frame();
    HH_CHECK(f.cl.draws.size() == 1);
    HH_CHECK(f.cl.modifiers.size() == 1);
    HH_CHECK(f.modifier_volumes == 1 && f.modifier_params == 1);
    HH_CHECK(f.cl.modifiers[0].triangle_count == 1 && f.cl.modifiers[0].inclusion);
    HH_CHECK(f.cl.modifiers[0].list == nr::ListType::OpaqueModifier);
    HH_CHECK(f.cl.vertices[f.cl.modifiers[0].first_vertex + 1].x == 32);
    s.expectClean();
}

// Identidade por conteudo (contrato das texturas HD): a mesma textura em dois enderecos tem o mesmo id; outro
// conteudo, outro id. O handle da IR continua por chave (TCW), o id nao depende do endereco.
HH_TEST(render_capture_texture_content_id_is_address_independent) {
    CaptureScene s;
    loadTexture(kTexA, 0x1234);
    loadTexture(kTexB, 0x1234);
    const uint32_t tcwA = (1u << 27) | (kTexA >> 3), tcwB = (1u << 27) | (kTexB >> 3);
    for (uint32_t tcw : {tcwA, tcwB}) {
        s.ta({0x8000000Au, kIspAlways, kTspOpaque, tcw});
        s.vtx(0, 0, 1, fb(0), fb(0), 0xFFFFFFFF);
        s.vtx(32, 0, 1, fb(1), fb(0), 0xFFFFFFFF);
        s.vtx(0, 32, 1, fb(0), fb(1), 0xFFFFFFFF, true);
    }
    s.endList();
    s.render();
    const rc::Frame& f = rc::last_frame();
    HH_CHECK(f.textures.size() == 2);
    nr::TextureId a, b;
    HH_CHECK(rc::content_id(f.textures[0], a) && rc::content_id(f.textures[1], b));
    HH_CHECK(a == b && a.width == 8 && a.height == 8);
    HH_CHECK(nr::parse_texture_id(a.text()) == a);
    loadTexture(kTexB, 0x4321);
    HH_CHECK(rc::content_id(f.textures[1], b) && !(a == b));
    s.expectClean();
}

// Cull 2 descarta o anti-horario na tela (y para baixo) e 3 o horario: o nome no enum segue o que o rasterizador faz
HH_TEST(render_capture_cull_names_follow_the_rasterizer) {
    for (uint32_t cull : {2u, 3u}) {
        CaptureScene s;
        s.ta({0x80000002u, kIspAlways | (cull << 27), kTspOpaque, 0});
        s.vtx(2, 2, 1, 0, 0, 0xFFFF0000);
        s.vtx(30, 2, 1, 0, 0, 0xFFFF0000);
        s.vtx(2, 30, 1, 0, 0, 0xFFFF0000, true);  // horario na tela: (2,2) -> (30,2) -> (2,30)
        s.endList();
        s.render();
        const rc::Frame& f = rc::last_frame();
        HH_CHECK(f.cl.draws.size() == 1);
        uint16_t px;
        std::memcpy(&px, vram_data() + 0x100000 + 8 * 64 + 8 * 2, 2);
        const bool drawn = px == 0xF800;
        HH_CHECK(f.cl.draws[0].state.cull == (cull == 2 ? nr::Cull::CounterClockwise : nr::Cull::Clockwise));
        HH_CHECK(drawn == (cull == 2));  // horario: o modo 2 desenha, o 3 descarta
        s.expectClean();
    }
}

// Volumes modificadores fecham pela instrucao do global (1 inclusao, 2 exclusao); globais 0 iguais continuam o
// volume, e o global seguinte ao ultimo poligono comeca outro, mesmo com as palavras iguais
HH_TEST(render_capture_modifier_volumes_close_on_last_polygon) {
    CaptureScene s;
    auto tri = [&](float x) {
        s.ta({0xF0000000u, fb(x), fb(0), fb(2), fb(x + 8), fb(0), fb(2), fb(x)});
        s.ta({fb(8), fb(2), 0, 0, 0, 0, 0, 0});
    };
    s.ta({0x81000000u, 0, 0, 0});        // volume 1: poligonos normais...
    tri(0);
    s.ta({0x81000000u, 0, 0, 0});        // ...global igual: continua o volume
    tri(1);
    s.ta({0x81000000u, 1u << 29, 0, 0});  // ultimo poligono, inclusao
    tri(2);
    s.ta({0x81000000u, 1u << 29, 0, 0});  // global igual ao anterior: volume 2 (so o ultimo poligono)
    tri(3);
    s.ta({0x81000000u, 0, 0, 0});        // volume 3, exclusao
    tri(4);
    s.ta({0x81000000u, 2u << 29, 0, 0});
    tri(5);
    s.ta({0x81000000u, 0, 0, 0});        // volume 4 sem ultimo poligono
    tri(6);
    s.endList();
    s.render();
    const rc::Frame& f = rc::last_frame();
    HH_CHECK(f.cl.modifiers.size() == 4 && f.modifier_volumes == 4);
    if (f.cl.modifiers.size() != 4) return;
    HH_CHECK(f.cl.modifiers[0].triangle_count == 3 && f.cl.modifiers[0].inclusion);
    HH_CHECK(f.cl.modifiers[1].triangle_count == 1 && f.cl.modifiers[1].inclusion);
    HH_CHECK(f.cl.modifiers[2].triangle_count == 2 && !f.cl.modifiers[2].inclusion);
    HH_CHECK(f.cl.modifiers[3].triangle_count == 1);
    HH_CHECK(f.modifier_unclosed == 1);
    HH_CHECK(f.cl.vertices[f.cl.modifiers[1].first_vertex].x == 3);
    s.expectClean();
}

// A imagem a partir da IR so depende da IR: os registradores do quadro mudados depois do render nao a alteram, e os
// FrameParams reproduzem os registradores usados (revisao Codex 2026-10-21)
HH_TEST(render_capture_image_from_ir_ignores_live_registers) {
    CaptureScene s;
    s.reg(0x080, 7);             // HALF_OFFSET
    s.reg(0x11C, 0x40);          // PT_ALPHA_REF
    s.reg(0x0BC, 0xFFC0C0C0);    // FPU_CLAMP_MAX
    s.reg(0x0C0, 0x00101010);    // FPU_CLAMP_MIN
    s.reg(0x078, fb(1.5f));      // FPU_CULL_VAL
    s.ta({0x80000002u, kIspAlways, kTspOpaque | (1u << 21), 0});  // color clamp
    s.vtx(1.3f, 1.7f, 1, 0, 0, 0xFFFF8000);
    s.vtx(30.2f, 3.1f, 1, 0, 0, 0xFF00FFFF);
    s.vtx(4.4f, 29.9f, 1, 0, 0, 0xFF4080C0, true);
    s.endList();
    s.render();
    const rc::Frame& f   = rc::last_frame();
    const PvrFrame   fr  = rc::pvr_frame(f);
    HH_CHECK(fr == pvr_frame_from_regs());
    const auto       tri = rc::triangles(f);
    const auto       a   = pvr_render_triangles(tri, fr, 32, 32);
    s.reg(0x080, 0), s.reg(0x0BC, 0xFFFFFFFF), s.reg(0x0C0, 0), s.reg(0x088, fb(5.f)), s.reg(0x098, 1);
    HH_CHECK(!(pvr_frame_from_regs() == fr));
    HH_CHECK(pvr_render_triangles(tri, fr, 32, 32) == a);
    s.expectClean();
}

// N7b: --render nativo pelo caminho do jogo (registradores, FIFO do TA, STARTRENDER): a imagem do Vulkan vai para o
// framebuffer. Texturas HD pelo contrato do N7a: a substituicao compativel do mesmo TextureId e usada; uma
// incompativel (outra proporcao) fica no original; sem provedor, o original. Sem Vulkan: [skip].
HH_TEST(render_capture_native_vulkan_and_hd_replacement) {
    {
        std::string err;
        if (!nr::VulkanDevice::create(&err)) HH_SKIP("dispositivo Vulkan");
    }
    struct Provider : nr::ITextureReplacements {
        nr::TextureId          want;
        nr::ReplacementTexture tex;
        const nr::ReplacementTexture* find(const nr::TextureId& id) override { return id == want ? &tex : nullptr; }
    };
    auto frame = [](CaptureScene& s) {
        for (uint32_t i = 0; i < 64; ++i) {  // 8x8 RGB565 vermelho
            const uint16_t red = 0xF800;
            std::memcpy(vram_data() + vram_offset64(kTexA + 2 * i), &red, 2);
        }
        s.ta({0x8000000Au, kIspAlways, kTspOpaque, (1u << 27) | (kTexA >> 3)});  // decal: a cor e o texel
        s.vtx(0, 0, 1, fb(0), fb(0), 0xFFFFFFFF);
        s.vtx(32, 0, 1, fb(1), fb(0), 0xFFFFFFFF);
        s.vtx(0, 32, 1, fb(0), fb(1), 0xFFFFFFFF);
        s.vtx(32, 32, 1, fb(1), fb(1), 0xFFFFFFFF, true);
        s.endList();
        s.render();
        uint16_t px;
        std::memcpy(&px, vram_data() + 0x100000 + 16 * 64 + 16 * 2, 2);
        return px;
    };
    Provider p;
    p.want = nr::texture_id(8, 8, std::vector<uint32_t>(64, 0xFFFF0000u));
    {
        CaptureScene s(rc::Mode::Native);
        HH_CHECK(frame(s) == 0xF800);  // sem provedor: o original, desenhado pelo Vulkan
        HH_CHECK(rc::stats().vk_frames == 1 && rc::stats().vk_failures == 0);
    }
    p.tex = {32, 32, std::vector<uint32_t>(32 * 32, 0xFF00FF00u)};  // 4x, verde
    rc::set_texture_replacements(&p);
    {
        CaptureScene s(rc::Mode::Native);
        HH_CHECK(frame(s) == 0x07E0);
        HH_CHECK(rc::stats().tex_replaced == 1);
    }
    p.tex = {32, 16, std::vector<uint32_t>(32 * 16, 0xFF00FF00u)};  // outra proporcao: incompativel
    {
        CaptureScene s(rc::Mode::Native);
        HH_CHECK(frame(s) == 0xF800);
        HH_CHECK(rc::stats().tex_replace_rejected == 1 && rc::stats().tex_replaced == 0);
    }
    rc::set_texture_replacements(nullptr);
}

// N7b (revisao Codex 2026-10-21): a IMAGEM INTEIRA do Vulkan contra a do software (HH_RENDER_IR=comparar) em cenas
// pelo caminho do jogo: gouraud, sprite, recorte, textura bilinear com repeticao e espelho, HALF_OFFSET 1 e 3,
// 1/w negativo (Always com escrita, depois Less e Equal), e translucidas em autosort alem da capacidade inicial da
// lista por pixel (o quadro e refeito). Criterio: PSNR >= 40 dB (docs/N7-PLANO.md secao 5) e no maximo 1% dos
// pixels com mais de 8 niveis de diferenca (bordas: a GPU encaixa os vertices em 1/256 de pixel). Sem Vulkan: [skip].
HH_TEST(render_capture_vulkan_full_image_matches_software) {
    {
        std::string err;
        if (!nr::VulkanDevice::create(&err)) HH_SKIP("dispositivo Vulkan");
    }
    struct Case {
        const char* name;
        void (*draw)(CaptureScene&);
    };
    const Case cases[] = {
        {"gouraud", [](CaptureScene& s) {
             s.ta({0x80000002u, kIspAlways, kTspOpaque, 0});
             s.vtx(1.3f, 0.7f, 1, 0, 0, 0xFFFF0000);
             s.vtx(31.2f, 3.4f, 0.5f, 0, 0, 0xFF00FF00);
             s.vtx(2.6f, 30.9f, 2, 0, 0, 0xFF0000FF);
             s.vtx(29.7f, 29.1f, 1.5f, 0, 0, 0xFFFFFFFF, true);
             s.endList();
         }},
        {"fatias_finas", [](CaptureScene& s) {  // o caso dos quadros < 40 dB da rota: arestas quase horizontais
             s.ta({0x80000002u, kIspAlways, kTspOpaque, 0});
             for (int i = 0; i < 8; ++i) {
                 const float y = 2.5f + 3.7f * float(i), e = 0.013f * float(i + 1);
                 s.vtx(0.31f, y - e, 1, 0, 0, 0xFFFF2010);
                 s.vtx(31.77f, y + 2 * e, 1, 0, 0, 0xFFFF2010);
                 s.vtx(0.31f, y + 0.61f, 1, 0, 0, 0xFFFF2010, true);
             }
             s.endList();
         }},
        {"sprite", [](CaptureScene& s) {
             s.ta({0xA0000000u, kIspAlways, kTspOpaque, 0, 0xFF808040, 0});
             s.ta({0xF0000000u, fb(4.5f), fb(3.25f), fb(1), fb(27.75f), fb(5), fb(1), fb(26)});
             s.ta({fb(28.5f), fb(1), fb(3), fb(27), 0, 0, 0, 0});
             s.endList();
         }},
        {"recorte", [](CaptureScene& s) {
             s.ta({0x80030002u, kIspAlways, kTspOpaque, 0});  // fora do tile (0, 0)
             s.ta({0x20000000u, 0, 0, 0, 0, 0, 0, 0});
             s.vtx(0, 0, 1, 0, 0, 0xFF20C040);
             s.vtx(32, 0, 1, 0, 0, 0xFF20C040);
             s.vtx(0, 32, 1, 0, 0, 0xFF20C040, true);
             s.endList();
         }},
        {"textura_bilinear", [](CaptureScene& s) {
             loadTexture(kTexA, 0x1234);
             // bilinear (TSP 14-13 = 1), U espelhado (18), V repetido; decal; UV de -0.7 a 2.3
             s.ta({0x8000000Au, kIspAlways, kTspOpaque | (1u << 13) | (1u << 18), (1u << 27) | (kTexA >> 3)});
             s.vtx(0, 0, 1, fb(-0.7f), fb(-0.7f), 0xFFFFFFFF);
             s.vtx(32, 0, 1, fb(2.3f), fb(-0.7f), 0xFFFFFFFF);
             s.vtx(0, 32, 1, fb(-0.7f), fb(2.3f), 0xFFFFFFFF);
             s.vtx(32, 32, 1, fb(2.3f), fb(2.3f), 0xFFFFFFFF, true);
             s.endList();
         }},
        {"half_offset_1", [](CaptureScene& s) {
             s.reg(0x080, 1);
             s.ta({0x80000002u, kIspAlways, kTspOpaque, 0});
             s.vtx(0, -32, 1, 0, 0, 0xFF000000);
             s.vtx(32, -32, 1, 0, 0, 0xFFFF0000);
             s.vtx(0, 96, 1, 0, 0, 0xFF000000);
             s.vtx(32, 96, 1, 0, 0, 0xFFFF0000, true);
             s.endList();
         }},
        {"half_offset_3", [](CaptureScene& s) {
             s.reg(0x080, 3);
             s.ta({0x80000002u, kIspAlways, kTspOpaque, 0});
             s.vtx(0, -32, 1, 0, 0, 0xFF000000);
             s.vtx(32, -32, 1, 0, 0, 0xFFFF0000);
             s.vtx(0, 96, 1, 0, 0, 0xFF000000);
             s.vtx(32, 96, 1, 0, 0, 0xFFFF0000, true);
             s.endList();
         }},
        {"profundidade_negativa", [](CaptureScene& s) {
             auto quad = [&](uint32_t isp, float z, uint32_t c) {
                 s.ta({0x80000002u, isp, kTspOpaque, 0});
                 s.vtx(0, 0, z, 0, 0, c);
                 s.vtx(32, 0, z, 0, 0, c);
                 s.vtx(0, 32, z, 0, 0, c);
                 s.vtx(32, 32, z, 0, 0, c, true);
             };
             quad(kIspAlways, -0.5f, 0xFFFF0000);  // escreve -0.5
             quad(1u << 29, -1.0f, 0xFF00FF00);    // Less: -1 < -0.5, escreve -1
             quad(2u << 29, -1.0f, 0xFF0000FF);    // Equal: -1 == -1
             s.endList();
         }},
        {"profundidade_extrema", [](CaptureScene& s) {  // o contraexemplo da revisao Codex 2026-10-22
             auto quad = [&](uint32_t isp, float z, uint32_t c) {
                 s.ta({0x80000002u, isp, kTspOpaque, 0});
                 s.vtx(0, 0, z, 0, 0, c);
                 s.vtx(32, 0, z, 0, 0, c);
                 s.vtx(0, 32, z, 0, 0, c);
                 s.vtx(32, 32, z, 0, 0, c, true);
             };
             // z - (-16777216) junta 0 e 1 em float; com a profundidade crua, 1 > 0 continua verdadeiro
             s.ta({0x80000002u, kIspAlways, kTspOpaque, 0});
             s.vtx(0, 0, -16777216.f, 0, 0, 0xFF808080);
             s.vtx(4, 0, -16777216.f, 0, 0, 0xFF808080);
             s.vtx(0, 4, -16777216.f, 0, 0, 0xFF808080, true);
             quad(kIspAlways, 0.0f, 0xFFFF0000);  // escreve 0
             quad(4u << 29, 1.0f, 0xFF00FF00);    // Greater: 1 > 0
             s.endList();
         }},
        {"autosort_70_camadas", [](CaptureScene& s) {  // 70 camadas: a ordenacao local do resolve
             for (int i = 0; i < 70; ++i) {
                 const float    z = 0.5f + float((i * 37) % 70) * 0.01f;  // profundidades fora de ordem, todas diferentes
                 const uint32_t c = (0x10u + uint32_t(i)) << 24 | uint32_t(i * 0x030507) & 0xFFFFFF;
                 s.ta({0x82000002u, kIspAlways, (4u << 29) | (5u << 26) | (1u << 20) | 0x00800000u, 0});
                 s.vtx(0, 0, z, 0, 0, c);
                 s.vtx(32, 0, z, 0, 0, c);
                 s.vtx(0, 32, z, 0, 0, c);
                 s.vtx(32, 32, z, 0, 0, c, true);
             }
             s.endList();
         }},
        {"autosort_140_camadas", [](CaptureScene& s) {  // acima de 128 camadas: o caminho da selecao repetida
             for (int i = 0; i < 140; ++i) {
                 const float    z = 0.5f + float((i * 37) % 140) * 0.005f;  // profundidades fora de ordem, todas diferentes
                 const uint32_t c = (0x08u + uint32_t(i)) << 24 | uint32_t(i * 0x030507) & 0xFFFFFF;
                 s.ta({0x82000002u, kIspAlways, (4u << 29) | (5u << 26) | (1u << 20) | 0x00800000u, 0});
                 s.vtx(0, 0, z, 0, 0, c);
                 s.vtx(32, 0, z, 0, 0, c);
                 s.vtx(0, 32, z, 0, 0, c);
                 s.vtx(32, 32, z, 0, 0, c, true);
             }
             s.endList();
         }},
        {"autosort_camadas", [](CaptureScene& s) {
             s.ta({0x80000002u, kIspAlways, kTspOpaque, 0});
             s.vtx(0, 0, 0.5f, 0, 0, 0xFF202020);
             s.vtx(32, 0, 0.5f, 0, 0, 0xFF202020);
             s.vtx(0, 32, 0.5f, 0, 0, 0xFF202020);
             s.vtx(32, 32, 0.5f, 0, 0, 0xFF202020, true);
             s.endList();
             // 6 camadas translucidas de tela inteira (SrcAlpha/InvSrcAlpha, use alpha) em profundidades fora de
             // ordem: 6 x 1024 fragmentos > 4 x 1024 (a capacidade inicial do alvo 32x32)
             const float    zs[6] = {1.5f, 0.8f, 2.5f, 1.1f, 3.0f, 0.9f};
             const uint32_t cs[6] = {0x80FF0000, 0x6000FF00, 0x400000FF, 0x90FFFF00, 0x50FF00FF, 0x7000FFFF};
             for (int i = 0; i < 6; ++i) {
                 s.ta({0x82000002u, kIspAlways, (4u << 29) | (5u << 26) | (1u << 20) | 0x00800000u, 0});
                 s.vtx(0, 0, zs[i], 0, 0, cs[i]);
                 s.vtx(32, 0, zs[i], 0, 0, cs[i]);
                 s.vtx(0, 32, zs[i], 0, 0, cs[i]);
                 s.vtx(32, 32, zs[i], 0, 0, cs[i], true);
             }
             s.endList();
         }},
        // issue 10: as translucidas na ordem de submissao (o radar e o HUD). Na mistura fixa da GPU, o arredondamento de
        // cada camada diferia do software (ate 9 niveis no jogo); as tres reprovam sem as listas por pixel
        {"ordem_70_camadas", [](CaptureScene& s) {
             s.reg(0x098, 1);
             for (int i = 0; i < 70; ++i) {
                 const float    z = 0.5f + float((i * 37) % 70) * 0.01f;
                 const uint32_t c = (0x10u + uint32_t(i)) << 24 | uint32_t(i * 0x030507) & 0xFFFFFF;
                 s.ta({0x82000002u, kIspAlways, (4u << 29) | (5u << 26) | (1u << 20) | 0x00800000u, 0});
                 s.vtx(0, 0, z, 0, 0, c);
                 s.vtx(32, 0, z, 0, 0, c ^ 0x00FFFFFF);
                 s.vtx(0, 32, z, 0, 0, c);
                 s.vtx(32, 32, z, 0, 0, c ^ 0x00FFFFFF, true);
             }
             s.endList();
         }},
        {"ordem_comparacoes", [](CaptureScene& s) {  // as 8 comparacoes, com e sem escrita, em planos que se cruzam
             s.reg(0x098, 1);
             s.ta({0x80000002u, kIspAlways, kTspOpaque, 0});
             s.vtx(0, 0, 1, 0, 0, 0xFF405060);
             s.vtx(32, 0, 1, 0, 0, 0xFF405060);
             s.vtx(0, 32, 1, 0, 0, 0xFF405060, true);
             s.endList();
             for (int i = 0; i < 48; ++i) {
                 const float    z = 0.6f + float((i * 29) % 16) * 0.05f, e = float((i * 5) % 7 - 3) * 0.1f;
                 const uint32_t c = (0x30u + uint32_t(i) * 4) << 24 | uint32_t(i * 0x4F2B17) & 0xFFFFFF;
                 s.ta({0x82000002u, uint32_t(i % 8) << 29 | uint32_t(i / 8 % 2) << 26, (4u << 29) | (5u << 26) | (1u << 20) | 0x00800000u, 0});
                 s.vtx(0, 0, z, 0, 0, c);
                 s.vtx(32, 0, i % 3 ? z + e : z, 0, 0, c);
                 s.vtx(0, 32, i % 3 ? z - e : z, 0, 0, c);
                 s.vtx(32, 32, z, 0, 0, c, true);
             }
             s.endList();
         }},
        {"ordem_140_camadas", [](CaptureScene& s) {  // o caminho da selecao repetida, com profundidade escrita
             s.reg(0x098, 1);
             for (int i = 0; i < 140; ++i) {
                 const float    z = 0.5f + float((i * 37) % 140) * 0.005f;
                 const uint32_t c = (0x08u + uint32_t(i)) << 24 | uint32_t(i * 0x030507) & 0xFFFFFF;
                 s.ta({0x82000002u, i % 5 ? kIspAlways : 4u << 29, (4u << 29) | (5u << 26) | (1u << 20) | 0x00800000u, 0});
                 s.vtx(0, 0, z, 0, 0, c);
                 s.vtx(32, 0, z, 0, 0, c);
                 s.vtx(0, 32, z, 0, 0, c);
                 s.vtx(32, 32, z, 0, 0, c, true);
             }
             s.endList();
         }},
    };
    for (const Case& c : cases) {
        // diagnostico: HH_TESTE_BMP=<pasta> grava software | Vulkan | diferenca de cada cena
        if (const char* d = std::getenv("HH_TESTE_BMP")) rc::set_compare_dump(std::string(d) + "/" + c.name, 1);
        CaptureScene s(rc::Mode::Compare);
        c.draw(s);
        s.render();
        const rc::Stats& st   = rc::stats();
        const double     frac = st.cmp_pixels ? double(st.cmp_diff8) / double(st.cmp_pixels) : 1.0;
        std::fprintf(stderr, "  %-22s PSNR %5.1f dB, pixels diferentes %llu, > 8 niveis %llu, maior %u\n", c.name,
                     st.cmp_min_psnr, static_cast<unsigned long long>(st.cmp_diff), static_cast<unsigned long long>(st.cmp_diff8),
                     st.cmp_max);
        HH_CHECK(st.vk_frames == 1 && st.vk_failures == 0 && st.cmp_frames == 1);
        // modo fiel: imagem IDENTICA (revisao Codex 2026-10-22); PSNR e fracao ficam para os modos de melhoria
        HH_CHECK(st.cmp_diff == 0 && st.cmp_max == 0);
        (void)frac;
        if (std::string(c.name) == "autosort_camadas") HH_CHECK(st.vk_fragment_retries >= 1);
        if (std::string(c.name) == "profundidade_negativa") HH_CHECK(st.vk_negative_depth == 1);
    }
}

// Recuo para o software (revisao Codex 2026-10-21): textura que nao chega ao Vulkan = este render no software
// (nunca um desenho sem textura); falha do dispositivo = o Vulkan sai e o resto da sessao fica no software.
HH_TEST(render_capture_vulkan_failures_fall_back_to_software) {
    {
        std::string err;
        if (!nr::VulkanDevice::create(&err)) HH_SKIP("dispositivo Vulkan");
    }
    auto textured = [](CaptureScene& s) {
        for (uint32_t i = 0; i < 64; ++i) {
            const uint16_t red = 0xF800;
            std::memcpy(vram_data() + vram_offset64(kTexA + 2 * i), &red, 2);
        }
        s.ta({0x8000000Au, kIspAlways, kTspOpaque, (1u << 27) | (kTexA >> 3)});
        s.vtx(0, 0, 1, fb(0), fb(0), 0xFFFFFFFF);
        s.vtx(32, 0, 1, fb(1), fb(0), 0xFFFFFFFF);
        s.vtx(0, 32, 1, fb(0), fb(1), 0xFFFFFFFF);
        s.vtx(32, 32, 1, fb(1), fb(1), 0xFFFFFFFF, true);
        s.endList();
        s.render();
        uint16_t px;
        std::memcpy(&px, vram_data() + 0x100000 + 16 * 64 + 16 * 2, 2);
        return px;
    };
    {
        CaptureScene s(rc::Mode::Native);
        rc::inject_fault(rc::Fault::Texture);
        HH_CHECK(textured(s) == 0xF800);  // o software desenhou (com a textura)
        HH_CHECK(rc::stats().vk_frames == 0 && rc::stats().vk_failures == 1);
        s.reg(0x144, 0x80000000);
        HH_CHECK(textured(s) == 0xF800 && rc::stats().vk_frames == 1);  // o render seguinte volta ao Vulkan
    }
    {  // perda transitoria: o dispositivo e recriado e o mesmo render sai pelo Vulkan
        CaptureScene s(rc::Mode::Native);
        rc::inject_fault(rc::Fault::DeviceOnce);
        HH_CHECK(textured(s) == 0xF800);
        HH_CHECK(rc::stats().vk_recoveries == 1 && rc::stats().vk_frames == 1 && rc::stats().vk_error.empty());
    }
    {  // perda que se repete na recuperacao: software ate o fim da sessao
        CaptureScene s(rc::Mode::Native);
        rc::inject_fault(rc::Fault::Device);
        HH_CHECK(textured(s) == 0xF800);
        HH_CHECK(rc::stats().vk_failures == 2 && rc::stats().vk_error.find("dispositivo") != std::string::npos);
        s.reg(0x144, 0x80000000);
        HH_CHECK(textured(s) == 0xF800 && rc::stats().vk_frames == 0);  // sem Vulkan ate o fim da sessao
    }
    rc::inject_fault(rc::Fault::None);
}

// Diagnostico (nao roda sem a variavel): HH_RENDER_IR_REPRODUZIR=<arquivo de HH_RENDER_IR_GUARDAR> reproduz o render
// gravado no dispositivo de HH_VULKAN_GPU, HH_RENDER_IR_VEZES vezes (padrao 3), na escala HH_RENDER_IR_ESCALA (padrao 1);
// mostra o tempo de cada render (mediana e pior, sem o primeiro) e a imagem (a exibida e a da resolucao interna). Se o dispositivo falhar, procura por
// bissecao o menor prefixo de desenhos que ainda falha (um dispositivo novo por tentativa) e mostra o desenho culpado.
HH_TEST(render_vulkan_replay_dump) {
    const char* path = std::getenv("HH_RENDER_IR_REPRODUZIR");
    if (!path || !*path) return;
    nr::CommandList              cl;
    std::vector<rc::DumpTexture> tex;
    HH_CHECK(rc::load_frame_dump(path, cl, tex));
    std::fprintf(stderr, "  IR: %zu desenhos, %zu vertices, %zu texturas, %ux%u\n", cl.draws.size(), cl.vertices.size(),
                 tex.size(), cl.frame.width, cl.frame.height);
    auto attempt = [&](size_t draws, int times, std::string* why) {
        std::string err;
        auto        d = nr::VulkanDevice::create(&err);
        if (!d) {
            *why = "create: " + err;
            return false;
        }
        std::vector<nr::TextureHandle> h;
        for (const auto& t : tex) {
            auto r = d->create_texture(t.desc, std::as_bytes(std::span<const uint32_t>(t.argb)));
            if (!r) {
                *why = "textura";
                return false;
            }
            h.push_back(r.value());
        }
        const char* sv    = std::getenv("HH_RENDER_IR_ESCALA");
        const float scale = sv ? float(std::atof(sv)) : 1.f;
        d->set_scale(scale);
        std::vector<double> gpu;
        nr::CommandList c = cl;
        c.draws.resize(draws);
        for (auto& dr : c.draws)
            if (dr.state.texture) dr.state.texture = h[dr.state.texture.value - 1];
        uint64_t hash = 0, bigHash = 0xCBF29CE484222325ull;
        for (int i = 0; i < times; ++i) {
            std::vector<uint32_t> img, big;
            uint32_t              w = 0, hh = 0;
            const double          before = d->stats().gpu_ms_total;
            if (!d->submit(c).ok() || !d->read_frame(img, w, hh).ok()) {
                *why = d->stats().last_error;
                return false;
            }
            if (i || times == 1) gpu.push_back(d->stats().gpu_ms_total - before);  // o primeiro cria pipelines e listas
            if (uint32_t iw = 0, ih = 0; scale != 1.f && !i)
                if (const uint64_t seq = d->last_slot(iw, ih); seq && d->read_slot(seq, 0, ih, big, w))
                    for (uint32_t px : big) bigHash = (bigHash ^ px) * 0x100000001B3ull;
            uint64_t hv = 0xCBF29CE484222325ull;
            for (uint32_t px : img) hv = (hv ^ px) * 0x100000001B3ull;
            if (i && hv != hash) std::fprintf(stderr, "  imagem diferente entre repeticoes (%d)\n", i);
            hash = hv;
        }
        std::sort(gpu.begin(), gpu.end());
        const auto& st = d->stats();
        std::fprintf(stderr,
                     "  %zu desenhos x %d: ok (GPU mediana %.2f ms, pior %.2f ms; desenho %.2f ms, resolucao %.2f ms; camadas %llu, fragmentos por render %llu, "
                     "refeitos %llu, lotes %llu, triangulos %llu), imagem %016llX, interna %016llX\n",
                     draws, times, gpu[gpu.size() / 2], gpu.back(), st.raster_ms_total / times, st.resolve_ms_total / times, static_cast<unsigned long long>(st.max_layers),
                     static_cast<unsigned long long>(st.fragments / uint64_t(times)),
                     static_cast<unsigned long long>(st.fragment_retries), static_cast<unsigned long long>(st.batches / uint64_t(times)),
                     static_cast<unsigned long long>(st.triangles / uint64_t(times)), static_cast<unsigned long long>(hash),
                     static_cast<unsigned long long>(bigHash));
        return true;
    };
    const char* v     = std::getenv("HH_RENDER_IR_VEZES");
    const int   times = v ? std::max(1, std::atoi(v)) : 3;
    std::string why;
    if (attempt(cl.draws.size(), times, &why)) return;
    std::fprintf(stderr, "  falhou com todos os desenhos: %s\n", why.c_str());
    size_t lo = 0, hi = cl.draws.size();  // lo passa, hi falha
    while (hi - lo > 1) {
        const size_t mid = (lo + hi) / 2;
        if (attempt(mid, times, &why)) lo = mid;
        else hi = mid;
    }
    const nr::Draw& d = cl.draws[hi - 1];
    std::fprintf(stderr, "  o desenho %zu derruba o dispositivo: lista %u, %u vertices a partir de %u, textura %u, recorte %u\n",
                 hi - 1, unsigned(d.state.list), d.vertex_count, d.first_vertex, d.state.texture.value, unsigned(d.state.clip));
    for (uint32_t i = 0; i < std::min<uint32_t>(d.vertex_count, 6); ++i) {
        const nr::Vertex& x = cl.vertices[d.first_vertex + i];
        std::fprintf(stderr, "    v%u: x %g y %g 1/w %g u %g v %g cor %08X\n", i, x.x, x.y, x.inv_w, x.u, x.v, x.color);
    }
    HH_CHECK(false);
}

// HH15.7a: as conversoes da IR para as palavras do hardware do software sobre a IR (native/render/soft/soft_device) sao
// as da captura (pvr_state, pvr_vertex, pvr_frame): estado com e sem textura, vertices e quadro
HH_TEST(soft_device_conversions_match_the_capture) {
    namespace soft = nr::soft;
    std::vector<uint32_t> tsps = {kTspOpaque}, isps = {kIspAlways};
    for (uint32_t b = 6; b < 32; ++b) tsps.push_back(1u << b);
    for (uint32_t b = 26; b < 32; ++b) isps.push_back(1u << b);
    uint32_t x = 0x9E3779B9;
    for (int i = 0; i < 64; ++i) {
        x = x * 1664525u + 1013904223u;
        tsps.push_back(x & ~0x3Fu);
        isps.push_back(x & 0xFC000000u);
    }
    const rc::TextureKey key{(1u << 27) | (kTexA >> 3), 16, 64, 0};
    for (uint32_t tsp : tsps)
        for (uint32_t isp : isps)
            for (bool tex : {false, true}) {
                PvrTri t;
                t.list = 4, t.isp = isp, t.tsp = tsp, t.tex = tex, t.tcw = tex ? key.tcw : 0;
                t.gouraud = !(tsp & 1), t.offset = tsp & 2;
                t.clipMode = 2, t.cx0 = 0, t.cy0 = 32, t.cx1 = 31, t.cy1 = 63;
                const nr::DrawState d = rc::draw_state(t, 1);
                const PvrTri        a = rc::pvr_state(d, tex ? &key : nullptr);
                const PvrTri        b = soft::tri_state(d, key.tcw, tex ? key.width : 0, key.height);
                const bool same = a.list == b.list && a.isp == b.isp && a.tsp == b.tsp && a.tcw == b.tcw && a.tex == b.tex &&
                                  a.offset == b.offset && a.gouraud == b.gouraud && a.clipMode == b.clipMode &&
                                  a.cx0 == b.cx0 && a.cy0 == b.cy0 && a.cx1 == b.cx1 && a.cy1 == b.cy1;
                HH_CHECK(same);
                if (!same) {
                    std::printf("  tsp %08X isp %08X tex %d: captura %08X/%08X, software %08X/%08X\n", tsp, isp, int(tex),
                                a.tsp, a.isp, b.tsp, b.isp);
                    return;
                }
            }
    PvrVertex v{1.5f, -2.25f, 0.125f, 0.5f, 0.75f, {}, {}};
    v.col = {200 / 255.f, 51 / 255.f, 102 / 255.f, 153 / 255.f}, v.off = {0, 1 / 255.f, 0, 254 / 255.f};
    const PvrVertex a = rc::pvr_vertex(rc::vertex(v)), b = soft::tri_vertex(rc::vertex(v));
    HH_CHECK(std::memcmp(&a, &b, sizeof a) == 0);
    rc::Frame f;
    f.cl.frame.clear_color = 0xFF123456, f.cl.frame.clear_depth = 0.25f, f.cl.frame.small_cull = 0.5f;
    f.cl.frame.punch_through_ref = 77 / 255.f, f.cl.frame.sample_center = false, f.cl.frame.texel_center = true;
    f.cl.frame.passes.pass[0].autosort = false, f.cl.frame.clamp_min = 0x01020304, f.cl.frame.clamp_max = 0xF0E0D0C0;
    f.texture_stride = 96;
    HH_CHECK(soft::tri_frame(f.cl.frame, 96) == rc::pvr_frame(f));
}

// HH15.7a: o modo Software (o software do produto) desenha a IR com as texturas convertidas e a imagem vai ao
// framebuffer como a do rasterizador sobre o TA: mesma cena texturizada nos dois modos, mesmos bytes no framebuffer
HH_TEST(soft_mode_writes_the_same_framebuffer_as_the_ta_rasterizer) {
    auto scene = [](rc::Mode m) {
        CaptureScene s(m);
        loadTexture(kTexA, 0x1234);
        s.ta({0x8000000Au, kIspAlways, kTspOpaque | (1u << 13) | (1u << 6), (1u << 27) | (kTexA >> 3)});  // bilinear, modulate
        s.vtx(1, 1, 1, fb(0), fb(0), 0xFFFF8040);
        s.vtx(31, 3, 1, fb(1.5f), fb(0), 0xFF40FF80);
        s.vtx(2, 30, 1, fb(0), fb(1.25f), 0xFF8040FF);
        s.vtx(29, 29, 1, fb(1.5f), fb(1.25f), 0xFFFFFFFF, true);
        s.endList();
        s.render();
        std::vector<uint8_t> out(32 * 32 * 2);
        std::memcpy(out.data(), vram_data() + 0x100000, out.size());
        return std::pair{out, rc::stats()};
    };
    const auto [ref, rs] = scene(rc::Mode::Check);
    const auto [got, gs] = scene(rc::Mode::Software);
    HH_CHECK(rs.soft_mismatch == 0 && rs.soft_frames == 1);
    HH_CHECK(gs.soft_frames == 1 && gs.soft_failures == 0 && gs.soft_tex_uploads == 1);
    HH_CHECK(ref == got);
    size_t lit = 0;  // a cena desenhou (nao e so o fundo)
    for (size_t i = 0; i < got.size(); i += 2) lit += got[i] != got[0] || got[i + 1] != got[1];
    HH_CHECK(lit > 100);
}

// HH15.7a (revisao Codex): no modo Software, um render que o software sobre a IR nao desenhou e erro explicito, nunca o
// rasterizador sobre o TA no lugar
HH_TEST(soft_mode_failure_is_fatal_not_the_ta_rasterizer) {
    struct Fatal {};
    sh4_set_fatal_handler([](Sh4Context*, const char*, uint32_t, uint32_t) { throw Fatal{}; });
    bool fatal = false;
    {
        CaptureScene s(rc::Mode::Software);
        s.ta({0x80000002u, kIspAlways, kTspOpaque, 0});
        s.vtx(2, 2, 1, 0, 0, 0xFFFF0000);
        s.vtx(30, 2, 1, 0, 0, 0xFF00FF00);
        s.vtx(2, 30, 1, 0, 0, 0xFF0000FF, true);
        s.endList();
        rc::inject_fault(rc::Fault::Soft);
        try {
            s.render();
        } catch (const Fatal&) {
            fatal = true;
        }
        HH_CHECK(rc::stats().soft_failures == 1 && rc::stats().soft_frames == 0);
    }
    sh4_set_fatal_handler(nullptr);
    rc::inject_fault(rc::Fault::None);
    HH_CHECK(fatal);
}

// HH15.7b: o ListSink (as listas decodificadas direto, o caminho do produto) da a mesma IR da captura com estado
// mudando no meio do strip, sprite, intensidade, volume modificador fechado e parametro de 64 bytes, e acusa um vertice
// mudado (o comparador da captura)
HH_TEST(list_sink_matches_the_capture_and_the_comparator_sees_a_change) {
    namespace km = hh::native::render::kamui;
    CaptureScene s;
    s.ta({0x80020002u, kIspAlways, kTspOpaque, 0});  // recorte do usuario: dentro
    s.ta({0x20000000u, 0, 0, 0, 0, 0, 0, 0});
    s.vtx(0, 0, 1, 0, 0, 0xFFFF0000);
    s.vtx(32, 0, 1, 0, 0, 0xFFFF0000);
    s.vtx(0, 32, 1, 0, 0, 0xFFFF0000);
    s.ta({0x20000000u, 0, 0, 0, 1, 1, 1, 1});  // muda o retangulo no meio do strip
    s.vtx(32, 32, 1, 0, 0, 0xFF00FF00, true);
    s.ta({0xA0000000u, kIspAlways, kTspOpaque, 0, 0xFF808080, 0});  // sprite
    s.ta({0xF0000000u, fb(4), fb(4), fb(1), fb(28), fb(4), fb(1), fb(28)});
    s.ta({fb(28), fb(1), fb(4), fb(28), 0, 0, 0, 0});
    s.endList();
    s.ta({0x81000000u | 0x40u, 1u << 29, 0, 0, 0, 0, 0, 0});  // volume modificador opaco, ultimo poligono (inclusao)
    s.ta({0xF0000000u, fb(1), fb(1), fb(1), fb(30), fb(1), fb(1), fb(1)});
    s.ta({fb(30), fb(1), 0, 0, 0, 0, 0, 0});
    s.endList();
    s.render();
    s.expectClean();
    km::ListFrame lf;
    s.list.build(rc::last_frame().cl.frame, rc::last_frame().texture_stride, lf);
    HH_CHECK(lf.sprites == 1 && lf.cl.modifiers.size() == 1 && lf.modifier_unclosed == 0);
    HH_CHECK(lf.cl.draws.size() == rc::last_frame().cl.draws.size() && lf.cl.draws.size() == 4);
    // o comparador ve uma lista diferente: as duas listas recomecam (TA_LIST_INIT do runtime e do ListSink), o mesmo
    // strip vai as duas e um strip a mais so ao ListSink, antes do fim da lista
    s.reg(0x144, 0x80000000);
    s.list.list_init();
    const rc::Stats before = rc::stats();
    s.ta({0x80000002u, kIspAlways, kTspOpaque, 0});
    s.vtx(2, 2, 1, 0, 0, 0xFFFF0000);
    s.vtx(30, 2, 1, 0, 0, 0xFF00FF00);
    s.vtx(2, 30, 1, 0, 0, 0xFF0000FF, true);
    for (float y : {4.f, 20.f, 8.f}) {
        uint32_t v[8] = {0xE0000000u | (y == 8.f ? 1u << 28 : 0), fb(y), fb(y), fb(1), 0, 0, 0xFFFFFFFF, 0};
        s.list.feed(v);
    }
    s.endList();
    s.render();
    HH_CHECK(rc::stats().checked == before.checked + 1);  // a cena foi conferida (nao uma captura vazia)
    HH_CHECK(rc::last_frame().cl.draws.size() == 1);
    HH_CHECK(rc::stats().list_mismatch == before.list_mismatch + 1);
}

// Issue 10: o quadro do jogo tem duas passadas (Region Array tipo 2), separadas no TA por TA_LIST_CONT. O radar abre a
// janela com ALWAYS atras de tudo e desenha nela com GREATER: na segunda passada (ordem de submissao) aparece por cima da
// cena; sem ela (Region Array tipo 1, uma passada ordenada por pixel), a cena o esconde
HH_TEST(two_passes_draw_the_radar_window_over_the_scene) {
    constexpr uint32_t kTrOrder = 0x20800000u, kAlways = 7u << 29, kGreater = 4u << 29;  // ONE, ZERO; modos do ISP
    for (const bool two : {true, false}) {
        CaptureScene s;
        const uint32_t region[3][6] = {{0x10000000, 1u << 31, 1u << 31, 1u << 31, 1u << 31, 1u << 31},  // so limpa
                                       {0x10000000, 0, 1u << 31, 0, 1u << 31, 1u << 31},
                                       {0xE0000000, 0, 1u << 31, 0, 1u << 31, 1u << 31}};
        std::memcpy(vram_data() + 0x2000, region, sizeof region);
        s.reg(0x02C, 0x2000);
        s.reg(0x07C, two ? 1u << 21 : 0);
        auto strip = [&](uint32_t list, uint32_t isp, float x1, float z, uint32_t color) {
            s.ta({0x80000002u | list << 24, isp, kTrOrder, 0});
            s.vtx(0, 0, z, 0, 0, color), s.vtx(x1, 0, z, 0, 0, color);
            s.vtx(0, 32, z, 0, 0, color), s.vtx(x1, 32, z, 0, 0, color, true);
            s.endList();
        };
        strip(0, kAlways, 32, 1, 0xFFFF0000);  // a cena
        s.reg(0x160, 0x80000000);              // TA_LIST_CONT
        s.list.list_continue();
        s.ta({0x82000002u, kAlways, kTrOrder, 0});  // a janela, atras de tudo
        for (int i = 0; i < 4; ++i) s.vtx(i & 1 ? 16.f : 0.f, i & 2 ? 32.f : 0.f, 0.001f, 0, 0, 0xFF0000FF, i == 3);
        s.ta({0x82000002u, kGreater, kTrOrder, 0});  // o conteudo: so aparece na janela
        for (int i = 0; i < 4; ++i) s.vtx(i & 1 ? 32.f : 8.f, i & 2 ? 32.f : 0.f, 0.002f, 0, 0, 0xFF00FF00, i == 3);
        s.endList();
        s.render();
        s.expectClean();
        const auto& cl = rc::last_frame().cl;
        HH_CHECK(cl.frame.passes.count == (two ? 2u : 1u) && cl.draws.size() == 3);
        HH_CHECK(cl.draws[0].state.pass == 0 && cl.draws[1].state.pass == (two ? 1 : 0) && cl.draws[2].state.pass == (two ? 1 : 0));
        auto pixel = [](uint32_t x) {  // framebuffer 565 em 0x100000 (caminho de 32 bits)
            uint16_t v;
            std::memcpy(&v, vram_data() + 0x100000 + 16 * 64 + 2 * x, 2);
            return v;
        };
        HH_CHECK(pixel(4) == (two ? 0x001F : 0xF800));   // a janela
        HH_CHECK(pixel(12) == (two ? 0x07E0 : 0xF800));  // o conteudo
        HH_CHECK(pixel(24) == 0xF800);                   // fora da janela, a cena esta na frente
    }
}

// YUV422 em todas as disposicoes que o jogo pode pedir: linear (com e sem stride), twiddled, VQ e as duas com mipmap. O
// jogo desenha a area depois do primeiro tunel com YUV422 em VQ 512x512 (TCW 580DECC4) e o produto parava ali com "render
// com vertices de estados que a IR nao representa". O par horizontal divide U (texel par) e V (texel impar), cada um no
// byte baixo do texel de 16 bits; o Y de cada texel fica no byte alto.
HH_TEST(yuv422_layouts_are_drawn_and_converted) {
    namespace km = hh::native::render::kamui;
    constexpr uint32_t kYuv = 3u << 27, kVq = 1u << 30, kMip = 1u << 31, kLinear = 1u << 26, kStride = 1u << 25;
    // imagem de referencia 8x8: U, V por par e Y por texel; os tres primeiros pares tem o resultado calculado a mao
    auto U = [](uint32_t px, uint32_t y) { return !y && px < 3 ? (px == 1 ? 160u : 128u) : (px * 61 + y * 29 + 7) & 0xFF; };
    auto V = [](uint32_t px, uint32_t y) { return !y && px < 3 ? (px == 2 ? 160u : 128u) : (px * 37 + y * 83 + 90) & 0xFF; };
    auto Y = [](uint32_t x, uint32_t y) { return !y && x < 6 ? (x & 1 ? 128u : 100u) : (x * 23 + y * 41 + 13) & 0xFF; };
    auto raw = [&](uint32_t x, uint32_t y) { return uint16_t((Y(x, y) << 8) | ((x & 1) ? V(x / 2, y) : U(x / 2, y))); };
    auto put = [](uint32_t off, const void* v, size_t n) {
        for (size_t i = 0; i < n; ++i) vram_data()[vram_offset64(uint32_t(kTexA + off + i))] = static_cast<const uint8_t*>(v)[i];
    };
    for (const uint32_t mode : {kLinear, kLinear | kStride, 0u, kVq, kMip, kVq | kMip}) {
        CaptureScene s;
        s.reg(0x0E4, 1);  // TEXT_CONTROL: stride de 32 texels (so vale com stride select)
        for (uint32_t y = 0; y < 8; ++y)
            for (uint32_t x = 0; x < 8; ++x) {
                const uint16_t v = raw(x, y);
                if (mode & kVq) {  // bloco 2x2 = 1 vetor de 4 texels na ordem (0,0), (0,1), (1,0), (1,1); 16 blocos distintos
                    const uint8_t code = uint8_t((y / 2) * 4 + x / 2);
                    put(code * 8 + (((x & 1) << 1) | (y & 1)) * 2, &v, 2);
                    put(2048 + ((mode & kMip) ? 6 : 0) + pvr_twiddle(x / 2, y / 2, 4, 4), &code, 1);
                } else if (mode & kLinear) {
                    put(2 * (y * ((mode & kStride) ? 32 : 8) + x), &v, 2);
                } else {
                    put(((mode & kMip) ? 48 : 0) + 2 * pvr_twiddle(x, y, 8, 8), &v, 2);
                }
            }
        const uint32_t tcw = kYuv | mode | (kTexA >> 3);
        s.ta({0x80000008u, kIspAlways, kTspOpaque, tcw});
        s.vtx(1, 1, 1, fb(0), fb(0), 0xFFFFFFFF);
        s.vtx(31, 1, 1, fb(1), fb(0), 0xFFFFFFFF);
        s.vtx(1, 31, 1, fb(0), fb(1), 0xFFFFFFFF, true);
        s.endList();
        s.render();
        s.expectClean();
        km::ListFrame lf;
        s.list.build(rc::last_frame().cl.frame, rc::last_frame().texture_stride, lf);
        HH_CHECK(lf.unsupported == 0 && lf.cl.draws.size() == 1 && rc::last_frame().skipped_params == 0);

        km::FrameState        fs;
        std::vector<uint32_t> bank(km::FrameState::kSize / 4);
        for (uint32_t i = 0; i < bank.size(); ++i) bank[i] = pvr_reg(0xA05F8000 + 4 * i);
        fs.load(bank.data());
        km::TextureHeap heap;
        std::memcpy(heap.data(), vram_data(), km::TextureHeap::kSize);
        const rc::TextureKey  k{tcw, 8, 8, (mode & kStride) ? 32u : 0u};
        std::vector<uint32_t> nativa, captura;
        HH_CHECK(km::convert_texture(fs, heap, k, nativa) && nativa.size() == 64);
        HH_CHECK(rc::convert_texture(k, captura) && captura == nativa);
        const TexInfo t{k.tcw, k.width, k.height, k.stride};
        size_t        bad = 0;
        for (uint32_t y = 0; y < 8; ++y)
            for (uint32_t x = 0; x < 8; ++x) {
                const uint32_t want = pvr_yuv_to_argb(Y(x, y), U(x / 2, y), V(x / 2, y));
                bad += nativa.size() != 64 || nativa[y * 8 + x] != want || pvr_texel(t, x, y) != want;
            }
        HH_CHECK(bad == 0);
        const uint32_t mao[6] = {0xFF646464, 0xFF808080, 0xFF64599B, 0xFF8075B7, 0xFF904E64, 0xFFAC6A80};
        HH_CHECK(nativa.size() == 64 && std::equal(mao, mao + 6, nativa.begin()));
        std::vector<uint8_t> bytes, nbytes;  // a chave do cache cobre os mesmos bytes nos dois lados
        rc::texture_source(k, bytes);
        km::texture_bytes(fs, heap, k, nbytes);
        HH_CHECK(!bytes.empty() && bytes == nbytes);
    }
}

// HH15.7b (revisao Codex): um poligono de estado que a IR nao representa (textura bump, que o decodificador nao le)
// e omitido nos dois decodificadores com a mesma contagem; o ListSink o conta em `unsupported` (o produto para com erro
// explicito por ele) e o comparador confere essa contagem com os omitidos da captura
HH_TEST(list_sink_counts_unsupported_like_the_capture) {
    namespace km = hh::native::render::kamui;
    CaptureScene s;
    s.ta({0x80000008u, kIspAlways, kTspOpaque, (4u << 27) | (kTexA >> 3)});  // bump: sem suporte
    s.vtx(2, 2, 1, fb(0), fb(0), 0xFFFFFFFF);
    s.vtx(30, 2, 1, fb(1), fb(0), 0xFFFFFFFF);
    s.vtx(2, 30, 1, fb(0), fb(1), 0xFFFFFFFF, true);
    s.endList();
    s.render();
    s.expectClean();
    km::ListFrame lf;
    s.list.build(rc::last_frame().cl.frame, rc::last_frame().texture_stride, lf);
    HH_CHECK(lf.unsupported == 3 && rc::last_frame().skipped_params == 3 && lf.cl.draws.empty());
    HH_CHECK(lf.unsupported_tcw != 0 && !hh::native::render::kamui::texture_supported(lf.unsupported_tcw));
}

// HH15.7c: o estado nativo (native/render/kamui: estado do quadro, memoria das texturas, imagem exibida) da os mesmos
// resultados das funcoes do runtime sobre o mesmo banco e a mesma VRAM: parametros do quadro, cor do fundo, texels (16
// bits twiddled, paleta de 4 e de 8 bits, esta antes so pelo decodificador do legado), gravacao do framebuffer e quadro
// exibido
HH_TEST(native_frame_state_matches_the_runtime) {
    namespace km = hh::native::render::kamui;
    CaptureScene s;
    loadTexture(kTexA, 0x1234);
    for (uint32_t i = 0; i < 64; ++i) {  // paleta de 8 bits 8x8 (indices) em kTexB e a paleta em 565
        const uint8_t v = uint8_t(i * 3);
        vram_data()[vram_offset64(kTexB + i)] = v;
    }
    for (uint32_t i = 0; i < 1024; ++i) s.reg(0x1000 + 4 * i, 0x8000u | (i * 37u & 0x7FFF));
    s.reg(0x108, 1);   // PAL_RAM_CTRL: 565
    s.reg(0x0E4, 2);   // TEXT_CONTROL: stride 64
    s.reg(0x0B0, 0x112233), s.reg(0x11C, 0x40), s.reg(0x0BC, 0xFFEEDDCC), s.reg(0x0C0, 0x01020304);
    s.reg(0x044, 1 | (1u << 2)), s.reg(0x05C, (15u) | (31u << 10)), s.reg(0x050, 0x100000);  // leitura 565, 32x32
    s.ta({0x8000000Au, kIspAlways, kTspOpaque | (1u << 6), (1u << 27) | (kTexA >> 3)});
    s.vtx(1, 1, 1, fb(0), fb(0), 0xFFFF8040);
    s.vtx(31, 3, 1, fb(1), fb(0), 0xFF40FF80);
    s.vtx(2, 30, 1, fb(0), fb(1), 0xFF8040FF, true);
    s.endList();
    s.render();
    s.expectClean();
    km::FrameState fs;
    std::vector<uint32_t> bank(km::FrameState::kSize / 4);
    for (uint32_t i = 0; i < bank.size(); ++i) bank[i] = pvr_reg(0xA05F8000 + 4 * i);
    fs.load(bank.data());
    km::TextureHeap heap;
    std::memcpy(heap.data(), vram_data(), km::TextureHeap::kSize);
    // quadro e fundo
    const nr::FrameParams a = km::frame_params(fs, heap, 32, 32), b = rc::frame_params(32, 32);
    HH_CHECK(a.clear_color == b.clear_color && a.clear_depth == b.clear_depth && a.fog_color == b.fog_color);
    HH_CHECK(a.punch_through_ref == b.punch_through_ref && a.clamp_max == b.clamp_max && a.clamp_min == b.clamp_min);
    HH_CHECK(a.passes == b.passes && a.sample_center == b.sample_center);
    HH_CHECK(km::background_color(fs, heap) == pvr_background_color() && fs.texture_stride() == 64);
    // texels: 16 bits twiddled, paleta de 4 bits e de 8 bits contra o decodificador do legado
    for (const rc::TextureKey& k : {rc::TextureKey{(1u << 27) | (kTexA >> 3), 8, 8, 0},
                                    rc::TextureKey{(5u << 27) | (3u << 21) | (kTexB >> 3), 8, 8, 0},
                                    rc::TextureKey{(6u << 27) | (2u << 25) | (kTexB >> 3), 8, 8, 0}}) {
        std::vector<uint32_t> n;
        HH_CHECK(km::convert_texture(fs, heap, k, n) && n.size() == 64);
        const TexInfo t{k.tcw, k.width, k.height, k.stride};
        size_t        bad = 0;
        for (uint32_t y = 0; y < 8; ++y)
            for (uint32_t x = 0; x < 8; ++x) bad += n[y * 8 + x] != pvr_texel(t, x, y);
        HH_CHECK(bad == 0);
        std::vector<uint8_t> raw, nraw;
        rc::texture_source(k, raw);
        km::texture_bytes(fs, heap, k, nraw);
        HH_CHECK(raw == nraw);
    }
    // gravacao do framebuffer: os bytes que o caminho do TA gravou sao os da gravacao nativa
    uint32_t w = 0, h = 0;
    const std::vector<uint32_t>* img = rc::last_image(w, h);
    HH_CHECK(!img);  // sem o estado nativo registrado a captura nao guarda a imagem
    std::vector<uint32_t> again = pvr_render_triangles(rc::triangles(rc::last_frame()), rc::pvr_frame(rc::last_frame()), 32, 32);
    HH_CHECK(km::framebuffer_mismatch(fs, heap, again, 32, 32) == 0);
    again[100] ^= 0x00FFFFFF;
    HH_CHECK(km::framebuffer_mismatch(fs, heap, again, 32, 32) == 1);
    km::TextureHeap written;
    km::write_framebuffer(fs, written, again, 32, 32);
    HH_CHECK(km::framebuffer_mismatch(fs, written, again, 32, 32) == 0);
    // quadro exibido
    std::vector<uint32_t> legacy, native;
    uint32_t              lw = 0, lh = 0, nw = 0, nh = 0;
    pvr_video_frame(legacy, lw, lh);
    km::scanout(fs, pvr_reg(0xA05F80D0), heap, native, nw, nh);
    HH_CHECK(lw == 32 && lh == 32 && nw == lw && nh == lh && native == legacy);
}

// HH15.7c (revisao Codex): a semantica das escritas do estado do quadro nativo e a do banco do PVR do runtime (o que fica,
// comandos, so de leitura, ponteiros do TA no TA_LIST_INIT, TA_LIST_CONT), e as leituras do funil
HH_TEST(native_frame_state_writes_like_the_runtime_bank) {
    namespace km = hh::native::render::kamui;
    using FS     = km::FrameState;
    CaptureScene s;
    FS           fs;
    std::vector<uint32_t> bank(FS::kSize / 4);
    for (uint32_t i = 0; i < bank.size(); ++i) bank[i] = pvr_reg(0xA05F8000 + 4 * i);
    fs.load(bank.data());
    const std::pair<uint32_t, uint32_t> writes[] = {
        {0x128, 0x00123400}, {0x164, 0x00200000}, {0x144, 0x80000000}, {0x144, 0x00000001}, {0x160, 0x80000000},
        {0x000, 0x11111111}, {0x004, 0x22222222}, {0x008, 0x00000001}, {0x10C, 0x33333333}, {0x150, 0x44444444},
        {0x044, 0x0000000D}, {0x108, 0x00000002}, {0x1004, 0x0000ABCD}, {0x0E4, 0x00000003}, {0x13C, 0x000E0013}};
    std::vector<FS::Effect> effects;
    for (const auto& [off, v] : writes) {
        s.reg(off, v);
        effects.push_back(fs.write(off, v));
    }
    size_t bad = 0;
    for (uint32_t off = 0; off < FS::kSize; off += 4)
        if (off != 0x10C && fs.reg(off) != pvr_reg(0xA05F8000 + off)) {  // SPG_STATUS: calculado pelo runtime
            std::printf("  registrador %03X: nativo %08X, runtime %08X\n", off, fs.reg(off), pvr_reg(0xA05F8000 + off));
            ++bad;
        }
    HH_CHECK(bad == 0);
    HH_CHECK(effects[2] == FS::Effect::ListInit && effects[3] == FS::Effect::None && effects[4] == FS::Effect::ListContinue);
    HH_CHECK(fs.reg(0x134) == 0x00200000 && fs.reg(0x138) == 0x00123400);  // NEXT_OPB, ITP_CURRENT
    HH_CHECK(fs.read(0x000) == 0x17FD11DB && fs.read(0x004) == 0x11 && fs.read(0x150) == 0);
    HH_CHECK(fs.render_width() == 640 && fs.render_height() == 480 && fs.texture_stride() == 96);
}

// HH15.7c (revisao Codex): a gravacao nativa do framebuffer nos 7 formatos de FB_W_CTRL (com o K e o limiar de alfa),
// com o recorte e o passo de linha, e a saida de video nativa nos 4 formatos de leitura, com a duplicacao de linhas e o
// entrelacamento (dois campos), iguais as do runtime
HH_TEST(native_framebuffer_and_scanout_formats_match_the_runtime) {
    namespace km = hh::native::render::kamui;
    CaptureScene          s;
    std::vector<uint32_t> img(32 * 32);
    for (uint32_t i = 0; i < img.size(); ++i) img[i] = (i * 0x9E3779B9u) ^ (i << 7);
    auto native = [&] {
        km::FrameState fs;
        std::vector<uint32_t> bank(km::FrameState::kSize / 4);
        for (uint32_t i = 0; i < bank.size(); ++i) bank[i] = pvr_reg(0xA05F8000 + 4 * i);
        fs.load(bank.data());
        return fs;
    };
    for (uint32_t fmt = 0; fmt < 7; ++fmt) {
        s.reg(0x048, fmt | (0x80u << 8) | (0x60u << 16));  // FB_W_CTRL: formato, K e limiar do 1555
        s.reg(0x04C, 40), s.reg(0x060, 0x7FFFF0);           // passo de 320 bytes; FB_W_SOF1 perto do fim (volta)
        s.reg(0x068, 3u | (29u << 16)), s.reg(0x06C, 2u | (30u << 16));  // recorte
        std::memset(vram_data(), 0, kVramSize);
        pvr_write_framebuffer(img, 32, 32);
        km::TextureHeap heap;
        std::memcpy(heap.data(), vram_data(), km::TextureHeap::kSize);
        const km::FrameState fs = native();
        HH_CHECK(km::framebuffer_mismatch(fs, heap, img, 32, 32) == 0);
        km::TextureHeap mine;
        km::write_framebuffer(fs, mine, img, 32, 32);
        HH_CHECK(std::memcmp(mine.data(), heap.data(), km::TextureHeap::kSize) == 0);
    }
    for (uint32_t i = 0; i < 64 * 1024; ++i) vram_data()[0x100000 + i] = uint8_t(i * 7 + (i >> 8));
    for (uint32_t fmt = 0; fmt < 4; ++fmt)
        for (uint32_t mode = 0; mode < 3; ++mode) {  // progressivo, linhas duplicadas, entrelacado
            const uint32_t bpp = fmt == 2 ? 3 : (fmt == 3 ? 4 : 2);
            s.reg(0x044, 1 | (fmt << 2) | (mode == 1 ? 2u : 0u));
            s.reg(0x05C, (32 * bpp / 4 - 1) | (15u << 10) | (3u << 20));  // largura 32, 16 linhas, modulo 3
            s.reg(0x050, 0x100000), s.reg(0x054, 0x108000);
            s.reg(0x0D0, mode == 2 ? 0x10u : 0u);  // SPG_CONTROL: entrelacado
            s.reg(0x0E8, 0);
            std::vector<uint32_t> a, b;
            uint32_t              aw = 0, ah = 0, bw = 0, bh = 0;
            pvr_video_frame(a, aw, ah);
            km::TextureHeap heap;
            std::memcpy(heap.data(), vram_data(), km::TextureHeap::kSize);
            km::scanout(native(), pvr_reg(0xA05F80D0), heap, b, bw, bh);
            HH_CHECK(aw == bw && ah == bh && a == b && aw == 32 && ah == (mode ? 32u : 16u));
        }
    s.reg(0x0E8, 8);  // VO_CONTROL blank: preto nos dois
    std::vector<uint32_t> a, b;
    uint32_t              aw = 0, ah = 0, bw = 0, bh = 0;
    pvr_video_frame(a, aw, ah);
    km::TextureHeap heap;
    std::memcpy(heap.data(), vram_data(), km::TextureHeap::kSize);
    km::scanout(native(), pvr_reg(0xA05F80D0), heap, b, bw, bh);
    HH_CHECK(a == b && std::all_of(b.begin(), b.end(), [](uint32_t v) { return v == 0xFF000000; }));
}
