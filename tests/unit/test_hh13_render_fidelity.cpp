// SPDX-License-Identifier: MIT
// Derivado de recomp-BStinger tests/unit/test_render_fidelity.cpp (MIT, Copyright (c) 2026 Blue Stinger
// Recompiled contributors; ver third_party/licenses/recomp-BStinger-LICENSE.txt).
// N7 (preparacao): as cenas de fidelidade (native/render/fidelity_scenes) sao coerentes, os valores esperados
// saem da GEOMETRIA (avaliador independente abaixo, nao as constantes da cena) e a cena de autosort
// discrimina a ordenacao por triangulo. Sem GPU: o backend Vulkan as executa na integracao.
#include "test.h"

#include "render/fidelity_scenes.h"
#include "render/render_ir.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace nr = hh::native::render;

namespace {
bool close(uint32_t a, uint32_t b, int tol) {
    for (int sh = 0; sh <= 16; sh += 8)
        if (std::abs(int((a >> sh) & 0xFF) - int((b >> sh) & 0xFF)) > tol) return false;
    return true;
}
const nr::FidelityScene* find(const std::vector<nr::FidelityScene>& v, const char* n) {
    for (const auto& s : v)
        if (s.name == n) return &s;
    return nullptr;
}

// ---- avaliador de um pixel, independente da cena: cobertura, 1/w e cor interpolados no centro do pixel e
// as regras do PVR2 da referencia em software (runtime/pvr/pvr_render.cpp): opacos na ordem com o compare do
// desenho; punch-through da frente para tras com alfa >= ref e >=; translucidas com >= forcado contra os
// opacos, ordenadas POR PIXEL (do mais longe ao mais perto, empate na ordem de submissao) ou, no modo nao
// fiel, POR TRIANGULO (media de 1/w dos 3 vertices). Fatores de mistura nao usados pelas cenas: falha.
struct Frag {
    size_t   draw, tri;
    float    inv_w;
    uint32_t argb;
    float    tri_key;
};
uint32_t sat_add(uint32_t a, uint32_t b) {
    uint32_t o = 0;
    for (int sh = 0; sh <= 16; sh += 8) o |= std::min(255u, ((a >> sh) & 0xFF) + ((b >> sh) & 0xFF)) << sh;
    return o;
}
bool depth_pass(nr::DepthTest t, float f, float d) {
    switch (t) {
    case nr::DepthTest::Never: return false;
    case nr::DepthTest::Less: return f < d;
    case nr::DepthTest::Equal: return f == d;
    case nr::DepthTest::LessEqual: return f <= d;
    case nr::DepthTest::Greater: return f > d;
    case nr::DepthTest::NotEqual: return f != d;
    case nr::DepthTest::GreaterEqual: return f >= d;
    default: return true;
    }
}
std::optional<double> factor(nr::Blend b, uint32_t srcA) {
    switch (b) {
    case nr::Blend::Zero: return 0.0;
    case nr::Blend::One: return 1.0;
    case nr::Blend::SrcAlpha: return srcA / 255.0;
    case nr::Blend::InvSrcAlpha: return 1.0 - srcA / 255.0;
    default: return std::nullopt;
    }
}
std::vector<Frag> fragments(const nr::FidelityScene& s, uint32_t px, uint32_t py) {
    std::vector<Frag> out;
    const double      x = px + 0.5, y = py + 0.5;
    for (size_t di = 0; di < s.cl.draws.size(); ++di) {
        const auto& d = s.cl.draws[di];
        for (uint32_t t = 0; t + 2 < d.vertex_count; ++t) {
            const auto& a = s.cl.vertices[d.first_vertex + t];
            const auto& b = s.cl.vertices[d.first_vertex + t + 1];
            const auto& c = s.cl.vertices[d.first_vertex + t + 2];
            const double area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
            if (area == 0) continue;
            const double w0 = ((b.x - x) * (c.y - y) - (b.y - y) * (c.x - x)) / area;
            const double w1 = ((c.x - x) * (a.y - y) - (c.y - y) * (a.x - x)) / area;
            const double w2 = 1 - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            auto lerp = [&](uint32_t ca, uint32_t cb, uint32_t cc, int sh) {
                return uint32_t(std::lround(((ca >> sh) & 0xFF) * w0 + ((cb >> sh) & 0xFF) * w1 + ((cc >> sh) & 0xFF) * w2));
            };
            uint32_t base = 0, off = 0;
            for (int sh = 0; sh <= 24; sh += 8) base |= lerp(a.color, b.color, c.color, sh) << sh;
            for (int sh = 0; sh <= 16; sh += 8) off |= lerp(a.offset, b.offset, c.offset, sh) << sh;
            uint32_t argb = base;
            if (s.draw_texture[di] >= 0) {  // textura (pontual) modulando a base
                const auto&    tx = s.textures[size_t(s.draw_texture[di])];
                const double   u = a.u * w0 + b.u * w1 + c.u * w2, v = a.v * w0 + b.v * w1 + c.v * w2;
                const uint32_t tu = std::min(tx.desc.width - 1, uint32_t(u * tx.desc.width));
                const uint32_t tv = std::min(tx.desc.height - 1, uint32_t(v * tx.desc.height));
                const uint32_t tex = tx.argb[size_t(tv) * tx.desc.width + tu];
                argb = base & 0xFF000000u;
                for (int sh = 0; sh <= 16; sh += 8) argb |= ((((tex >> sh) & 0xFF) * ((base >> sh) & 0xFF) + 127) / 255) << sh;
            }
            if (d.state.offset_color) argb = (argb & 0xFF000000u) | sat_add(argb & 0xFFFFFF, off);
            const float iw = float(a.inv_w * w0 + b.inv_w * w1 + c.inv_w * w2);
            out.push_back({di, t, iw, argb, (a.inv_w + b.inv_w + c.inv_w) / 3.0f});
        }
    }
    return out;
}
// devolve -1 se a cena usar algo que o avaliador nao conhece
int64_t evaluate(const nr::FidelityScene& s, uint32_t px, uint32_t py, bool triangleSort) {
    if (s.image) return s.image_argb[size_t(py) * s.cl.frame.width + px] & 0xFFFFFF;
    const auto fr    = fragments(s, px, py);
    uint32_t   color = s.cl.frame.clear_color & 0xFFFFFF;
    float      depth = 0;  // fundo: o mais longe
    // passadas (Region Array tipo 2): cada uma com as suas listas, sobre a cor (e, com o bit 30, a profundidade) da anterior
    for (uint32_t pass = 0; pass < s.cl.frame.passes.count; ++pass) {
    const nr::FramePass& ps = s.cl.frame.passes.pass[pass];
    if (pass && !ps.keep_depth) depth = 0;
    for (const auto& f : fr) {
        const auto& st = s.cl.draws[f.draw].state;
        if (st.list != nr::ListType::Opaque || st.pass != pass) continue;
        if (!depth_pass(st.depth, f.inv_w, depth)) continue;
        color = f.argb & 0xFFFFFF;
        if (st.depth_write) depth = f.inv_w;
    }
    const uint32_t ref = uint32_t(std::lround(s.cl.frame.punch_through_ref * 255));
    const Frag*    pt  = nullptr;
    for (const auto& f : fr) {  // frente para tras: o mais perto que passa no limiar; empate, o primeiro
        const auto& st = s.cl.draws[f.draw].state;
        if (st.list != nr::ListType::PunchThrough || st.pass != pass) continue;
        if ((f.argb >> 24) < ref || f.inv_w < depth) continue;
        if (!pt || f.inv_w > pt->inv_w) pt = &f;
    }
    if (pt) color = pt->argb & 0xFFFFFF, depth = pt->inv_w;
    std::vector<Frag> tr;
    for (const auto& f : fr)
        if (const auto& st = s.cl.draws[f.draw].state; st.list == nr::ListType::Translucent && st.pass == pass)
            if (!ps.autosort || f.inv_w >= depth) tr.push_back(f);
    if (ps.autosort)
        std::stable_sort(tr.begin(), tr.end(), [&](const Frag& a, const Frag& b) {
            return triangleSort ? a.tri_key < b.tri_key : a.inv_w < b.inv_w;
        });
    for (const auto& f : tr) {
        const auto&    st = s.cl.draws[f.draw].state;
        if (!ps.autosort) {  // pre-sort: na ordem de submissao, com o compare e a escrita do desenho
            if (!depth_pass(st.depth, f.inv_w, depth)) continue;
            if (st.depth_write) depth = f.inv_w;
        }
        const uint32_t sa = f.argb >> 24;
        auto           fs = factor(st.src, sa), fd = factor(st.dst, sa);
        if (!fs || !fd) return -1;
        uint32_t o = 0;
        for (int sh = 0; sh <= 16; sh += 8) {
            const double c = ((f.argb >> sh) & 0xFF) * *fs + ((color >> sh) & 0xFF) * *fd;
            o |= uint32_t(std::min(255L, std::lround(c))) << sh;
        }
        color = o;
    }
    }
    return color;
}
} // namespace

// Toda cena: nome unico, regra citada, IR valida, provas dentro do quadro, textura por desenho coerente;
// as fieis nao bloqueadas tem provas; as bloqueadas tem motivo e nenhuma prova (nunca passam em silencio)
HH_TEST(render_fidelity_scenes_coherent) {
    const auto            v = nr::fidelity_scenes();
    std::set<std::string> names;
    int                   faithful = 0, enhancement = 0, blocked = 0;
    for (const auto& s : v) {
        HH_CHECK(names.insert(s.name).second && !s.rule.empty());
        std::string err;
        if (!s.image) HH_CHECK(nr::validate(s.cl, &err));
        if (s.image) HH_CHECK(s.image_argb.size() == size_t(s.cl.frame.width) * s.cl.frame.height && s.cl.draws.empty());
        HH_CHECK(s.draw_texture.size() == s.cl.draws.size());
        for (int32_t t : s.draw_texture) HH_CHECK(t < int32_t(s.textures.size()));
        for (const auto& t : s.textures) HH_CHECK(t.argb.size() == size_t(t.desc.width) * t.desc.height);
        for (const auto& p : s.probes) HH_CHECK(p.x < s.cl.frame.width && p.y < s.cl.frame.height && p.rgb <= 0xFFFFFF);
        if (!s.blocked.empty()) {
            ++blocked;
            HH_CHECK(s.probes.empty());
        } else {
            HH_CHECK(!s.probes.empty());
        }
        (s.mode == nr::SceneMode::Faithful ? faithful : enhancement)++;
    }
    HH_CHECK(faithful >= 9 && enhancement >= 1 && blocked == 2);
    for (const char* n : {"modificador_opaco", "modificador_translucido"}) HH_CHECK(find(v, n) && !find(v, n)->blocked.empty());
}

// Os valores esperados de todas as provas saem da geometria pelo avaliador independente (revisao Codex
// 2026-10-20, MEDIA): fieis por pixel, a melhoria por triangulo
HH_TEST(render_fidelity_probes_match_independent_evaluator) {
    for (const auto& s : nr::fidelity_scenes()) {
        if (!s.blocked.empty()) continue;
        const bool tri = s.mode == nr::SceneMode::Enhancement;
        for (const auto& p : s.probes) {
            const int64_t got = evaluate(s, p.x, p.y, tri);
            const bool    ok  = got >= 0 && close(uint32_t(got), p.rgb, p.tolerance);
            if (!ok) std::fprintf(stderr, "  cena %s (%u,%u): avaliador %06llX, esperado %06X\n", s.name.c_str(), p.x, p.y,
                                  static_cast<unsigned long long>(got), p.rgb);
            HH_CHECK(ok);
            if (p.rgb_if_triangle_sorted >= 0) {
                const int64_t ts = evaluate(s, p.x, p.y, true);
                HH_CHECK(ts >= 0 && close(uint32_t(ts), uint32_t(p.rgb_if_triangle_sorted), p.tolerance));
            }
        }
    }
}

// O autosort por pixel e obrigatorio no modo fiel: na cena das translucidas cruzadas, o avaliador por
// triangulo erra pelo menos uma prova (fora da tolerancia); a ordenacao por triangulo so existe como MELHORIA
HH_TEST(render_fidelity_autosort_discriminates_triangle_sort) {
    const auto  v = nr::fidelity_scenes();
    const auto* s = find(v, "autosort_cruzadas");
    HH_CHECK(s && s->mode == nr::SceneMode::Faithful);
    int discriminating = 0;
    for (const auto& p : s->probes) {
        const int64_t px = evaluate(*s, p.x, p.y, false), tr = evaluate(*s, p.x, p.y, true);
        if (px >= 0 && tr >= 0 && !close(uint32_t(px), uint32_t(tr), p.tolerance * 4)) ++discriminating;
    }
    HH_CHECK(discriminating >= 1);
    const auto* e = find(v, "translucidas_por_triangulo");
    HH_CHECK(e && e->mode == nr::SceneMode::Enhancement && e->probes.size() == s->probes.size());
}

// Regras ja provadas na referencia em software (tests/unit/test_render_formats.cpp), conferidas pelo avaliador
HH_TEST(render_fidelity_expected_values) {
    const auto v = nr::fidelity_scenes();
    HH_CHECK(nr::blend_rgb(0xFF0000, 0x0000FF, 0x80) == 0x80007F);
    HH_CHECK(evaluate(*find(v, "autosort_forca_maior_igual"), 32, 32, false) == 0xFF0000);  // a de tras some
    const auto* pt = find(v, "punch_through_limiar_e_ordem");
    HH_CHECK(evaluate(*pt, 8, 32, false) == 0xFF0000 && evaluate(*pt, 24, 32, false) == 0x0000FF);
    HH_CHECK(evaluate(*pt, 40, 32, false) == 0xFF0000 && evaluate(*pt, 56, 32, false) == 0x00FF00);
    HH_CHECK(evaluate(*find(v, "mistura_one_one"), 56, 32, false) == 0xFFFFFF);  // satura
    const auto* vid = find(v, "video_quadro_pronto");
    HH_CHECK(vid->image && vid->probes[1].rgb == (vid->image_argb[1000] & 0xFFFFFF) && vid->probes[1].tolerance == 0);
}
