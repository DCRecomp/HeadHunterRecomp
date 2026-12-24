// SPDX-License-Identifier: MIT
#pragma once
// As passadas de um quadro do PowerVR2 (Region Array tipo 2: FPU_PARAM_CFG bit 21). Cada tile tem uma entrada de 6
// palavras por passada: controle (bit 31 ultima entrada, 30 mantem a profundidade da passada anterior, 29 pre-sort das
// translucidas, 28 sem escrita no framebuffer, 13-8 e 7-2 o tile) e os ponteiros das 5 listas (bit 31: lista ausente). As
// passadas sao desenhadas uma depois da outra, cada uma com as suas listas na ordem opaca, punch-through, translucida, e
// chegam ao TA separadas por TA_LIST_CONT. O Head Hunter usa duas: a cena (translucidas ordenadas por pixel) e o que vai
// por cima dela (radar, HUD), na ordem de submissao: o radar abre a sua janela com um retangulo de profundidade ALWAYS,
// atras de tudo, e desenha o resto sobre ele (issue 10: com as duas juntas, a cena o escondia inteiro).
#include <array>
#include <cstdint>

namespace hh::native::render {

inline constexpr uint32_t kMaxPasses = 8;

struct FramePass {
    bool autosort   = true;   // translucidas ordenadas por pixel (senao, na ordem de submissao)
    bool keep_depth = true;   // a profundidade da passada anterior continua (sem efeito na primeira)
    bool operator==(const FramePass&) const = default;
};

struct FramePasses {
    uint32_t                          count = 1;
    std::array<FramePass, kMaxPasses> pass{};
    bool                              operator==(const FramePasses&) const = default;
};

// Le as passadas do Region Array em `base` (`rd(endereco)` le uma palavra): as do primeiro tile, sem as entradas em que
// nenhuma lista existe (a que so limpa o tile). `uniform` (se dado) = false quando algum outro tile pede passadas
// diferentes: o quadro inteiro usa as do primeiro. Sem nenhuma entrada com listas: uma passada com `autosort`.
template <class Read> FramePasses region_passes(uint32_t base, bool autosort, Read rd, bool* uniform = nullptr) {
    FramePasses first, cur;
    bool        have = false, same = true;
    uint32_t    tile = ~0u;
    cur.count        = 0;
    auto close       = [&] {
        if (cur.count && !have) first = cur, have = true;
        else if (cur.count && !(cur == first)) same = false;
        cur       = {};
        cur.count = 0;
    };
    for (uint32_t n = 0, a = base; n < 4096 * kMaxPasses; ++n, a += 24) {
        const uint32_t ctrl = rd(a);
        if ((ctrl & 0x3FFC) != tile) close(), tile = ctrl & 0x3FFC;
        bool lists = false;
        for (uint32_t i = 1; i <= 5; ++i) lists = lists || !(rd(a + 4 * i) >> 31);
        if (lists && cur.count < kMaxPasses) cur.pass[cur.count++] = {!((ctrl >> 29) & 1), bool((ctrl >> 30) & 1)};
        if (ctrl >> 31) break;
        if (have && !uniform) break;
    }
    close();
    if (!have) first.pass[0].autosort = autosort;
    first.pass[0].keep_depth = true;  // sem efeito na primeira: o mesmo valor sempre (comparacoes)
    if (uniform) *uniform = same;
    return first;
}

} // namespace hh::native::render
