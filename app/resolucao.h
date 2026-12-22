// SPDX-License-Identifier: MIT
// Resolucao interna pedida pelo jogador (--resolucao): a altura do render 3D, com a largura em 4:3. 480 e a do console
// (o modo fiel). O dispositivo pode reduzir o pedido (VulkanStats::max_internal_height).
#pragma once
#include <cstdint>
#include <optional>
#include <string_view>

namespace hh {

inline std::optional<uint32_t> parse_internal_height(std::string_view text) {
    if (text == "480") return 480u;
    if (text == "720") return 720u;
    if (text == "960") return 960u;
    if (text == "1080") return 1080u;
    if (text == "1440") return 1440u;
    if (text == "2160" || text == "4k" || text == "4K") return 2160u;
    return std::nullopt;
}

} // namespace hh
