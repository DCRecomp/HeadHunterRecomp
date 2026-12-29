// SPDX-License-Identifier: MIT
#include "localization/font_extension.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace hh::native::localization {
namespace {

constexpr uint32_t kGap = 2;  // pixels vazios entre as letras novas (a filtragem le o vizinho)

// Medido nas fontes do disco MK-5104150 V1.006 (docs/relatorios/HH19-RELATORIO.md). As fontes so de numeros ficam de fora.
constexpr FontSpec kFonts[] = {
    {"Font_Big", {256, 256, 0x39857174853c51b0ull}, 25, 5, 18, 9, true, 500},
    {"Font_Estile", {256, 256, 0x22c038438b0ba6b4ull}, 20, 4, 15, 7, false, 700},
    {"Font_EstileSmall", {128, 128, 0xd7e74caf91759a0bull}, 16, 4, 11, 0, true, 700},
    {"Font_Location", {256, 256, 0x98ab4c373f124fe0ull}, 27, 4, 20, 0, true, 700},
    {"Font_Menu", {256, 256, 0xd66838cf5c619868ull}, 17, 4, 14, 7, false, 400},
    {"Font_Message", {256, 256, 0x3e78d0d9225f5c4aull}, 43, 9, 36, 0, false, 700},
    {"Font_Options_Big", {256, 256, 0x9acc2913b876bfc1ull}, 28, 5, 24, 0, false, 700},
    {"Font_Options_Small", {256, 256, 0x9dea945ec55d5afaull}, 20, 5, 16, 0, false, 700},
    {"Font_Small", {256, 256, 0xfe3a572382e896d6ull}, 21, 3, 14, 6, false, 400},
};

struct Accent {
    char16_t         ch;
    Decomposed       d;
};
constexpr Accent kAccents[] = {
    {0xC0, {'A', '`'}}, {0xC1, {'A', '\''}}, {0xC2, {'A', '^'}}, {0xC3, {'A', '~'}}, {0xC4, {'A', '"'}}, {0xC7, {'C', ','}},
    {0xC8, {'E', '`'}}, {0xC9, {'E', '\''}}, {0xCA, {'E', '^'}}, {0xCB, {'E', '"'}}, {0xCC, {'I', '`'}}, {0xCD, {'I', '\''}},
    {0xCE, {'I', '^'}}, {0xCF, {'I', '"'}}, {0xD1, {'N', '~'}}, {0xD2, {'O', '`'}}, {0xD3, {'O', '\''}}, {0xD4, {'O', '^'}},
    {0xD5, {'O', '~'}}, {0xD6, {'O', '"'}}, {0xD9, {'U', '`'}}, {0xDA, {'U', '\''}}, {0xDB, {'U', '^'}}, {0xDC, {'U', '"'}},
    {0xDD, {'Y', '\''}}};

struct Px {  // celula de uma letra na textura original
    int x = 0, y = 0, w = 0, h = 0;
};
Px cell(const FontTable::Uv& u, const render::TextureId& t) {
    const auto r = [](float v, uint32_t n) { return int(std::lround(v * float(n))); };
    return {r(u.x0, t.width), r(u.y0, t.height), r(u.x1 - u.x0, t.width), r(u.y1 - u.y0, t.height)};
}
// ＋ e − ocupam o lugar das palavras do zoom do mapa: maiores que as maiusculas, traco grosso e a mesma largura. As fontes
// do sistema os fazem menores que as minusculas. Passam 3 para cima e 1 para baixo: o botao ao lado fica
// acima da linha. Com esta medida dao 11 x 11 pixels com traco de 3 no mapa em 480p, sem borda serrilhada.
bool is_sign(char32_t c) { return c == 0xFF0B || c == 0x2212; }
int  sign_size(const FontSpec& f) { return f.baseline + 1 - (f.capTop - 3); }

uint32_t lum(uint32_t c) { return ((c >> 16 & 255) + (c >> 8 & 255) + (c & 255)) / 3; }

GlyphStyle system_style(const FontSpec& f, const CodePage& page) {
    // japones se o texto tem kana; senao chines
    bool kana = false, han = false;
    for (const auto& [c, k] : page.glyphs()) kana |= c >= 0x3041 && c <= 0x30FF, han |= c >= 0x4E00 && c < 0xA000;
    GlyphStyle s;
    s.weight = kana || han ? std::min(f.weight, 500) : f.weight;  // ideogramas grossos fecham em 14 linhas
    if (kana) s.families = {"Yu Gothic", "Yu Gothic UI", "Meiryo", "MS Gothic"};
    else if (han) s.families = {"Microsoft YaHei", "DengXian", "SimHei", "SimSun"};
    for (const char* n : {"Bahnschrift", "Segoe UI", "Arial", "Microsoft YaHei", "Yu Gothic"}) s.families.push_back(n);
    return s;
}

} // namespace

std::span<const FontSpec> game_fonts() { return kFonts; }
const FontSpec*           find_game_font(std::string_view name) {
    for (const FontSpec& f : kFonts)
        if (f.name == name) return &f;
    return nullptr;
}

char32_t to_upper(char32_t c) {
    if ((c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7) || (c >= 0x430 && c <= 0x44F)) return c - 32;
    if (c >= 0x450 && c <= 0x45F) return c - 80;  // yo
    return c;
}

Decomposed decompose(char32_t c) {
    const char32_t u = to_upper(c);
    for (const Accent& a : kAccents)
        if (a.ch == u) return {char(u == c ? a.d.base : a.d.base + 32), a.d.mark};
    return {};
}

std::optional<ExtendedFont> ExtendedFont::make(const FontSpec& spec, const FontTable& t, const CodePage& page, IGlyphRaster* raster) {
    ExtendedFont f;
    f.spec_ = &spec, f.original_ = t, f.table_ = t;
    FontTable& n    = f.table_;
    const bool caps = spec.xTop == 0;
    if (t.uv['H'].empty() || cell(t.uv['H'], spec.texture).h != spec.lineHeight) return std::nullopt;  // nao e a fonte medida
    const auto alias = [&](uint8_t to, uint8_t from) { n.uv[to] = t.uv[from], n.width[to] = t.width[from]; };
    if (caps)
        for (uint8_t c = 'a'; c <= 'z'; ++c)
            if (t.uv[c].empty()) alias(c, uint8_t(c - 32));
    // de onde vem cada acento de maiuscula (a fonte tem a letra com ele)
    const auto mark_source = [&](char mark, bool upper) -> uint8_t {
        const char* from = mark == '~' ? (upper && caps ? "\xD1" : "\xF1") : !upper ? "" : mark == '\'' ? "\xC9\xC1" : mark == '^' ? "\xCA\xC2"
                           : mark == '`' ? "\xC8\xC0" : mark == '"' ? "\xC4\xD6" : "";
        for (; *from; ++from)
            if (!t.uv[uint8_t(*from)].empty()) return uint8_t(*from);
        return 0;
    };
    f.style_ = system_style(spec, page);
    std::vector<char32_t>          ask;  // do sistema
    std::vector<std::pair<Glyph, CodePage::Code>> todo;
    for (const auto& [ch, code] : page.glyphs()) {
        if (!code.trail) {
            if (code.lead == ch && !t.uv[code.lead].empty()) continue;  // a fonte ja tem
            const char32_t c = caps ? to_upper(ch) : ch;
            if (c < 0x100 && c != ch && !t.uv[uint8_t(c)].empty()) {
                alias(code.lead, uint8_t(c));
                continue;
            }
            const Decomposed d = decompose(c);
            if (d.base && !t.uv[uint8_t(d.base)].empty()) {
                Glyph g;
                g.ch = c, g.base = uint8_t(d.base), g.upper = c == to_upper(c), g.mark = mark_source(d.mark, g.upper);
                if (g.mark) todo.push_back({g, code});
                else alias(code.lead, g.base);  // como o original: a fonte sem acentos mostra a letra simples
                continue;
            }
        }
        Glyph g;
        g.ch = caps ? to_upper(ch) : ch, g.sign = is_sign(g.ch);
        todo.push_back({g, code}), ask.push_back(g.ch);
    }
    const int capH = spec.baseline - spec.capTop;
    if (page.wide()) n.width[' '] = int8_t(-t.spacing), n.width[CodePage::kSpace] = t.width[' '];
    // medidas das letras do sistema: na altura das maiusculas do jogo; ideogramas um pouco maiores, centrados nelas
    std::vector<float> adv(ask.size(), -1.f);
    int                wideW = 0;
    if (raster && !ask.empty()) {
        adv = raster->advances(f.style_, ask);
        if (page.wide()) {
            f.em_       = float(std::min<int>(spec.lineHeight - 1, int(std::lround(float(capH) * 1.3f))));
            f.baseline_ = float(spec.capTop + spec.baseline) / 2 + f.em_ * 0.38f;
            wideW       = int(f.em_) + (spec.outline ? 2 : 1);
        } else {
            f.em_       = float(capH) / raster->cap_height(f.style_);
            f.baseline_ = spec.baseline;
            const char32_t H = U'H';
            const float    h = raster->advances(f.style_, std::span(&H, 1))[0] * f.em_;
            if (h > 0) f.stretch_ = std::clamp(float(t.width['H']) / h, 0.8f, 1.5f);
        }
        f.density_ = spec.lineHeight > 24 ? 1 : 2;
    }
    size_t k = 0;
    std::vector<std::pair<Glyph, CodePage::Code>> ready;
    for (auto& [g, code] : todo) {
        int width = 0;
        if (g.base) {
            width = t.width[g.base];
            const Px b = cell(t.uv[g.base], spec.texture);
            g.w = uint32_t(b.w), g.h = uint32_t(b.h);
        } else {
            g.advance = adv[k++];
            if (g.advance <= 0 && !g.sign) {
                ++f.missing_;
                continue;
            }
            width = wideW ? wideW : std::max(1, int(std::ceil(g.advance * f.em_ * f.stretch_)) + (spec.outline ? 1 : 0));
            if (g.sign) width = sign_size(spec) + 2;
            width = std::min(width, 127);
            g.w = uint32_t(width) * f.density_, g.h = spec.lineHeight * f.density_;
        }
        if (!code.trail) n.width[code.lead] = int8_t(width);
        else n.width[code.lead] = int8_t(width), n.width[code.trail] = int8_t(-t.spacing);
        ready.push_back({g, code});
    }
    if (ready.empty() && !page.wide()) return f;  // so apelidos: a textura fica a do disco
    // prateleiras abaixo da textura original
    std::stable_sort(ready.begin(), ready.end(), [](const auto& a, const auto& b) { return a.first.h > b.first.h; });
    const uint32_t W = spec.texture.width, H = spec.texture.height;
    bool           fits = false;
    for (f.factor_ = 2; f.factor_ <= 16 && W * f.factor_ <= 4096; f.factor_ *= 2) {
        uint32_t x = kGap, y = H + kGap, row = 0;
        fits       = true;
        for (auto& [g, code] : ready) {
            if (x + g.w + kGap > W * f.factor_) x = kGap, y += row + kGap, row = 0;
            if (y + g.h + kGap > H * f.factor_) { fits = false; break; }
            g.x = x, g.y = y;
            x += g.w + kGap, row = std::max(row, g.h);
        }
        if (fits) break;
    }
    if (!fits) return std::nullopt;
    const float         aw = 1.f / float(W), ah = 1.f / float(H), right = float(f.factor_);
    const FontTable::Uv blank{right - 3 * aw, ah, right - 2 * aw, 2 * ah};  // a direita da original: transparente
    if (page.wide()) n.uv[CodePage::kSpace] = blank;
    for (const auto& [g, code] : ready) {
        const FontTable::Uv u{float(g.x) * aw, float(g.y) * ah, float(g.x + g.w) * aw, float(g.y + g.h) * ah};
        if (code.trail) f.wide_[code] = u, n.uv[code.lead] = n.uv[code.trail] = blank;
        else n.uv[code.lead] = u;
        f.glyphs_.push_back(g);
    }
    return f;
}

std::optional<FontTable::Uv> ExtendedFont::wide(uint8_t lead, uint8_t trail) const {
    const auto it = wide_.find({lead, trail});
    return it == wide_.end() ? std::nullopt : std::optional(it->second);
}

render::ReplacementTexture ExtendedFont::atlas(std::span<const uint32_t> argb, IGlyphRaster* raster) const {
    render::ReplacementTexture r;
    const uint32_t             W = spec_->texture.width, H = spec_->texture.height;
    if (factor_ < 2 || argb.size() != size_t(W) * H) return r;
    // a cor do corpo das letras: a mais comum entre as opacas e claras
    std::map<uint32_t, uint32_t> count;
    for (uint32_t c : argb)
        if ((c >> 24) >= 0xC0 && lum(c) >= 0x80) ++count[c];
    uint32_t body = 0xFFFFFFFF, best = 0;
    for (const auto& [c, n] : count)
        if (n > best) best = n, body = c;
    r.width = W * factor_, r.height = H * factor_, r.tiles = factor_;
    const uint32_t empty = spec_->outline ? 0u : body & 0xFFFFFFu;  // sem halo escuro na filtragem
    r.argb.assign(size_t(r.width) * r.height, empty);
    for (uint32_t y = 0; y < H; ++y) std::memcpy(&r.argb[size_t(y) * r.width], &argb[size_t(y) * W], W * 4);

    std::vector<GlyphCell> cells;
    const int              edge = spec_->outline ? int(density_) : 0;
    for (const Glyph& g : glyphs_) {
        if (g.sign) continue;
        if (!g.base) {
            const float w = g.advance * em_ * stretch_ * float(density_);
            cells.push_back({g.ch, float(g.x) + (float(g.w) - w) / 2, float(g.y) + baseline_ * float(density_),
                             float(g.x), float(g.y), float(g.x + g.w), float(g.y + g.h)});
            continue;
        }
        const auto put = [&](int x, int y, uint32_t c) {
            if (x < 0 || y < 0 || x >= int(g.w) || y >= int(g.h)) return;
            uint32_t& d = r.argb[size_t(g.y + uint32_t(y)) * r.width + g.x + uint32_t(x)];
            if ((c >> 24) > (d >> 24) || ((c >> 24) == (d >> 24) && lum(c) > lum(d))) d = c;
        };
        const Px b = cell(original_.uv[g.base], spec_->texture), m = cell(original_.uv[g.mark], spec_->texture);
        for (int y = 0; y < b.h; ++y)
            for (int x = 0; x < b.w; ++x) put(x, y, argb[size_t(b.y + y) * W + size_t(b.x + x)]);
        // o acento: as linhas acima do corpo da letra que o empresta, ate o topo do corpo desta
        const bool lower = g.mark >= 0xE0;
        const int  from = lower ? spec_->xTop : spec_->capTop, to = g.upper ? spec_->capTop : spec_->xTop;
        for (int y = 0; y < from; ++y)
            for (int x = 0; x < m.w; ++x) put(x + (b.w - m.w) / 2, y + to - from, argb[size_t(m.y + y) * W + size_t(m.x + x)]);
    }
    std::vector<uint8_t> cov;
    if (cells.empty()) cov.assign(r.argb.size(), 0);
    else if (!raster || !raster->draw(style_, (em_ - (spec_->outline ? 1.f : 0.f)) * float(density_), stretch_, cells, r.width, r.height, cov))
        return r;
    for (const Glyph& g : glyphs_) {
        if (!g.sign) continue;
        const uint32_t size = uint32_t(sign_size(*spec_)) * density_, t = size / 4 + (size / 4 + size) % 2;  // centro exato
        const uint32_t x0 = g.x + (g.w - size) / 2, y0 = g.y + (spec_->capTop - 3u) * density_, mid = (size - t) / 2;
        for (uint32_t y = 0; y < size; ++y)
            for (uint32_t x = 0; x < size; ++x)
                if ((y >= mid && y < mid + t) || (g.ch == 0xFF0B && x >= mid && x < mid + t)) cov[size_t(y0 + y) * r.width + x0 + x] = 255;
    }
    for (const Glyph& g : glyphs_) {
        if (g.base) continue;
        const int x0 = int(g.x), y0 = int(g.y), x1 = x0 + int(g.w), y1 = y0 + int(g.h);
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                const uint32_t c = cov[size_t(y) * r.width + size_t(x)];
                uint32_t&      d = r.argb[size_t(y) * r.width + size_t(x)];
                if (!edge) {
                    d = (c * (body >> 24) / 255) << 24 | (body & 0xFFFFFF);
                    continue;
                }
                uint32_t a = c;
                for (int j = std::max(y0, y - edge); j <= std::min(y1 - 1, y + edge); ++j)
                    for (int i = std::max(x0, x - edge); i <= std::min(x1 - 1, x + edge); ++i) a = std::max<uint32_t>(a, cov[size_t(j) * r.width + size_t(i)]);
                const auto mix = [&](int sh) { return a ? (body >> sh & 255) * c / a : 0u; };
                d = a << 24 | mix(16) << 16 | mix(8) << 8 | mix(0);
            }
    }
    return r;
}

} // namespace hh::native::localization
