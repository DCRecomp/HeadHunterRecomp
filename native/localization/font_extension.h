// SPDX-License-Identifier: MIT
// HH19 (idiomas): as fontes do jogo com as letras que faltam. Uma fonte do jogo e uma textura com as letras numa grade e, por
// codigo de um byte, o retangulo (UV) e a largura. A textura cresce `factor` vezes: a original fica no canto e as letras
// novas ocupam o resto. As UVs continuam nas unidades da original (as novas passam de 1; ReplacementTexture::tiles): os
// modelos do jogo que usam a mesma textura com UVs proprias, como os nomes do mapa da cidade, seguem certos. O acento
// que a fonte tem noutra letra (o til do N) e aproveitado; as escritas que ela nao tem vem de uma fonte do sistema
// (glyph_raster.h).
#pragma once
#include "localization/game_codepage.h"
#include "localization/glyph_raster.h"
#include "render/texture_replacement.h"

#include <array>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace hh::native::localization {

// Medidas de uma fonte do disco (linhas a partir do topo da letra): so numeros, conferidos pelo hash da textura.
struct FontSpec {
    std::string_view name;
    render::TextureId texture;
    uint8_t          lineHeight, capTop, baseline, xTop;  // xTop 0 = a fonte so tem maiusculas
    bool             outline;                             // letra clara com contorno escuro
    int              weight;                              // peso da fonte do sistema mais parecido
};
std::span<const FontSpec> game_fonts();
const FontSpec*           find_game_font(std::string_view name);

struct FontTable {  // o que o jogo consulta por codigo
    struct Uv {
        float x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // 1 = a textura original inteira
        bool  empty() const { return x1 <= x0 || y1 <= y0; }
        bool  operator==(const Uv&) const = default;
    };
    std::array<Uv, 256>     uv;
    std::array<int8_t, 256> width{};
    int8_t                  spacing = 0;
};

class ExtendedFont {
public:
    // `t` e a tabela original; `raster` pode faltar (as letras que dependem dele ficam sem desenho).
    static std::optional<ExtendedFont> make(const FontSpec& spec, const FontTable& t, const CodePage& page, IGlyphRaster* raster);

    const FontSpec&  spec() const { return *spec_; }
    const FontTable& table() const { return table_; }  // a nova, com as UVs nas unidades da textura original
    // letra de dois bytes; nullopt = nao e
    std::optional<FontTable::Uv> wide(uint8_t lead, uint8_t trail) const;
    bool     wide_lead(uint8_t lead) const { const auto it = wide_.lower_bound({lead, 0}); return it != wide_.end() && it->first.lead == lead; }
    uint32_t factor() const { return factor_; }
    size_t   glyphs() const { return glyphs_.size(); }
    size_t   missing() const { return missing_; }  // sem desenho possivel

    // a textura maior, a partir dos texels originais (ARGB)
    render::ReplacementTexture atlas(std::span<const uint32_t> argb, IGlyphRaster* raster) const;

private:
    struct Glyph {
        char32_t ch = 0;
        uint8_t  base = 0, mark = 0;      // composicao: a letra e a que empresta o acento (0 = fonte do sistema)
        bool     upper = false;
        bool     sign = false;            // + ou - do zoom do mapa: barras, sem fonte do sistema
        float    advance = 0;             // do sistema, em em
        uint32_t x = 0, y = 0, w = 0, h = 0;  // na textura maior
    };
    const FontSpec*                        spec_ = nullptr;
    FontTable                              original_, table_;
    std::map<CodePage::Code, FontTable::Uv> wide_;
    std::vector<Glyph>                     glyphs_;
    GlyphStyle                             style_;
    uint32_t                               factor_ = 1, density_ = 1;
    float                                  em_ = 0, stretch_ = 1, baseline_ = 0;  // em pixels do jogo
    size_t                                 missing_ = 0;
};

// Letra acentuada -> letra e acento ('~', '\'', '`', '^', '"', ','); base 0 = nao se decompoe.
struct Decomposed {
    char base = 0, mark = 0;
};
Decomposed decompose(char32_t c);
char32_t   to_upper(char32_t c);  // latim e cirilico

} // namespace hh::native::localization
