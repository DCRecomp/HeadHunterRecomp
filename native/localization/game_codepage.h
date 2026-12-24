// SPDX-License-Identifier: MIT
// HH19 (idiomas): os textos traduzidos nos bytes que o jogo desenha. O jogo usa Latin-1 com 1 byte por letra e alguns
// codigos como icones dos botoes. As letras que faltam recebem codigos livres:
//   - ate ~100 letras (portugues, russo): 1 byte cada uma;
//   - mais (japones, chines): 2 bytes, o primeiro em 0x80-0xBF e o segundo em 0xC0-0xFF (nunca ';', '"' ou quebra de
//     linha, que o jogo interpreta). O desenho junta os dois (transitional/traducao_adapter).
#pragma once
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace hh::native::localization {

class CodePage {
public:
    struct Code {
        uint8_t lead = 0, trail = 0;  // trail 0 = um byte
        auto    operator<=>(const Code&) const = default;
    };
    static constexpr uint8_t kSpace = 0xA0;  // o espaco visivel com dois bytes (0x20 vira so um ponto de quebra)

    // `used`: os caracteres dos pacotes. O que e ASCII ou Latin-1 fica como esta.
    static CodePage make(const std::set<char32_t>& used);
    bool wide() const { return wide_; }
    // as letras novas (fora do ASCII e dos codigos do jogo) e os codigos delas
    const std::map<char32_t, Code>& glyphs() const { return codes_; }
    size_t                          dropped() const { return dropped_; }  // nao couberam

    std::string    encode(std::u32string_view s) const;
    std::u32string decode(std::string_view s) const;

    static bool icon(uint32_t code);  // icone dos botoes ou simbolo do jogo: nunca reaproveitado

private:
    std::map<char32_t, Code> codes_;
    std::map<Code, char32_t> back_;
    bool                     wide_    = false;
    size_t                   dropped_ = 0;
};

} // namespace hh::native::localization
