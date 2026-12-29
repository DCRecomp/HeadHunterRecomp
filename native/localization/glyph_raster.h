// SPDX-License-Identifier: MIT
// HH19 (idiomas): letras que as fontes do jogo nao tem, desenhadas com uma fonte do sistema do jogador (nenhuma fonte vai no
// pacote). Uma folha de cobertura (0..255) com cada letra na sua celula; a cor e o contorno sao do font_extension.
#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace hh::native::localization {

struct GlyphStyle {
    std::vector<std::string> families;      // em ordem de preferencia (letra ausente: a proxima)
    int                      weight = 400;  // 100..900
};
struct GlyphCell {
    char32_t ch = 0;
    float    x = 0, baseline = 0;  // origem da letra na folha, em pixels
    float    left = 0, top = 0, right = 0, bottom = 0;  // a celula: nada e desenhado fora dela
};

class IGlyphRaster {
public:
    virtual ~IGlyphRaster() = default;
    // Metricas com em = 1: avanco de cada letra (negativo = nenhuma familia a tem) e a altura das maiusculas.
    virtual std::vector<float> advances(const GlyphStyle& s, std::span<const char32_t> chars) = 0;
    virtual float              cap_height(const GlyphStyle& s) = 0;
    // `out` recebe w x h; `em` em pixels, `stretch` = escala horizontal
    virtual bool draw(const GlyphStyle& s, float em, float stretch, std::span<const GlyphCell> cells, uint32_t w, uint32_t h,
                      std::vector<uint8_t>& out) = 0;
};
// DirectWrite/Direct2D; nullptr se o sistema nao os tem.
std::unique_ptr<IGlyphRaster> make_glyph_raster();

} // namespace hh::native::localization
