// SPDX-License-Identifier: MIT
// Resolucao interna pedida pelo jogador (--resolucao): a altura do render 3D, com a largura em 4:3. 480 e a do console
// (o modo fiel). O dispositivo pode reduzir o pedido (VulkanStats::max_internal_height).
#pragma once
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>

namespace hh {

inline constexpr uint32_t kInternalHeights[] = {480, 720, 960, 1080, 1440, 2160};

inline bool valid_internal_height(int64_t h) {
    return std::find(std::begin(kInternalHeights), std::end(kInternalHeights), h) != std::end(kInternalHeights);
}

inline std::optional<uint32_t> parse_internal_height(std::string_view text) {
    if (text == "4k" || text == "4K") return 2160u;
    for (uint32_t h : kInternalHeights)
        if (text == std::to_string(h)) return h;
    return std::nullopt;
}

} // namespace hh
