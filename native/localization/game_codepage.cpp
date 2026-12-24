// SPDX-License-Identifier: MIT
#include "localization/game_codepage.h"

namespace hh::native::localization {
namespace {

char32_t plain(char32_t c) {  // pontuacao tipografica que o jogo tem em ASCII
    switch (c) {
    case 0x2018: case 0x2019: return U'\'';
    case 0x201C: case 0x201D: return U'\'';  // as aspas duplas sao do CSV
    case 0x2013: case 0x2014: return U'-';
    default: return c;
    }
}

} // namespace

bool CodePage::icon(uint32_t c) {
    return c == 0x80 || c == 0x91 || c == 0xA7 || c == 0xAA || c == 0xB4 || c == 0xBA || c == 0xD1;
}

CodePage CodePage::make(const std::set<char32_t>& used) {
    CodePage               p;
    std::vector<char32_t>  latin, extra;
    for (char32_t c : used) {
        c = plain(c);
        if (c < 0x80 || c == 0x200B || c == 0xA0 || (c < 0x100 && icon(uint32_t(c)))) continue;
        (c < 0x100 ? latin : extra).push_back(c);
    }
    auto add = [&](char32_t ch, Code k) {
        if (p.codes_.try_emplace(ch, k).second) p.back_.emplace(k, ch);
    };
    std::vector<uint8_t> one;
    const std::set<char32_t> own(latin.begin(), latin.end());
    for (uint32_t c = 0x81; c < 0x100; ++c)
        if (!icon(c) && c != kSpace && !own.contains(c)) one.push_back(uint8_t(c));
    p.wide_ = extra.size() > one.size();
    if (!p.wide_) {
        for (char32_t c : latin) add(c, {uint8_t(c), 0});
        for (size_t i = 0; i < extra.size(); ++i) add(extra[i], {one[i], 0});
        return p;
    }
    // dois bytes para tudo o que nao e ASCII
    extra.insert(extra.begin(), latin.begin(), latin.end());
    uint32_t lead = 0x81, trail = 0xC0;
    for (char32_t c : extra) {
        if (lead > 0xBF) {
            ++p.dropped_;
            continue;
        }
        add(c, {uint8_t(lead), uint8_t(trail)});
        do ++trail;
        while (trail < 0x100 && icon(trail));
        if (trail == 0x100) {
            trail = 0xC0;
            do ++lead;
            while (lead <= 0xBF && (icon(lead) || lead == kSpace));
        }
    }
    return p;
}

std::string CodePage::encode(std::u32string_view s) const {
    std::string out;
    for (char32_t c : s) {
        c = plain(c);
        if (c == 0x200B) {
            if (wide_) out += ' ';  // com um byte por letra o espaco comum ja quebra
        } else if (c == U' ' || c == 0xA0) {
            out += wide_ ? char(kSpace) : ' ';
        } else if (const auto it = codes_.find(c); it != codes_.end()) {
            out += char(it->second.lead);
            if (it->second.trail) out += char(it->second.trail);
        } else if (c < 0x80 || (c < 0x100 && (!wide_ || icon(uint32_t(c))))) {
            out += char(c);
        } else {
            out += '?';
        }
    }
    return out;
}

std::u32string CodePage::decode(std::string_view s) const {
    std::u32string out;
    for (size_t i = 0; i < s.size(); ++i) {
        const uint8_t a = uint8_t(s[i]);
        if (wide_ && a == ' ') continue;
        if (wide_ && a == kSpace) { out += U' '; continue; }
        if (wide_ && i + 1 < s.size()) {
            if (const auto it = back_.find({a, uint8_t(s[i + 1])}); it != back_.end()) {
                out += it->second, ++i;
                continue;
            }
        }
        const auto it = back_.find({a, 0});
        out += it != back_.end() ? it->second : char32_t(a);
    }
    return out;
}

} // namespace hh::native::localization
