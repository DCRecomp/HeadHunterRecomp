// SPDX-License-Identifier: MIT
#include "traducao_adapter.h"

#include "cpu/sh4_runtime.h"
#include "guest_abi.h"
#include "localization/font_extension.h"
#include "localization/game_codepage.h"
#include "localization/game_texts.h"
#include "localization/mod_packages.h"
#include "mods/mod_api.h"
#include "render_devices.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <deque>
#include <map>
#include <memory>
#include <stdexcept>

namespace hh::transitional::traducao {
namespace {

namespace nl = native::localization;

// a API de arquivos do jogo e o que as traducoes trocam ([native] slots)
constexpr uint32_t kOpen = 0x8C0A1FF8, kRead = 0x8C0A2388, kClose = 0x8C0A22EC, kSize = 0x8C0A27E4, kFontLoad = 0x8C0E79BA,
                   kQuad     = 0x8C09127C;
constexpr uint32_t kFontList = 0x8C151E48;  // lista das fontes: @0 proxima, @8202 nome
constexpr size_t   kFileLimit = 8191;       // o jogo le no maximo 8192 bytes de cada texto
constexpr char     kGame[]    = "MK-5104150 V1.006";

struct Served {  // um arquivo de texto aberto: os bytes que o jogo le
    std::string bytes;
    size_t      pos = 0;
};

struct State;
// As texturas das fontes com as letras novas, para os dois renderizadores.
struct FontAtlases final : native::render::ITextureReplacements {
    std::map<const nl::FontSpec*, nl::ExtendedFont>                    fonts;
    std::map<const nl::FontSpec*, native::render::ReplacementTexture> made;
    const native::render::ReplacementTexture* find(const native::render::TextureId&) override { return nullptr; }
    const native::render::ReplacementTexture* find(const native::render::TextureId& id, std::span<const uint32_t> argb) override;
};

struct State {
    bool                       on = false;
    nl::TextPack               pack;
    nl::CodePage               page;
    std::map<uint32_t, Served> open;  // por handle do jogo
    std::unique_ptr<nl::IGlyphRaster>    raster;
    std::map<uint32_t, nl::ExtendedFont> fonts;  // por endereco da estrutura
    FontAtlases                          atlas;
    // letra de dois bytes em curso (fQuad)
    std::deque<std::array<std::byte, 64>> pending;
    uint8_t                               lead     = 0;
    uint32_t                              leadFont = 0;
    bool                                  trailing = false;
    Stats                      stats;
};
State& st() {
    static State s;
    return s;
}

const native::render::ReplacementTexture* FontAtlases::find(const native::render::TextureId& id, std::span<const uint32_t> argb) {
    for (const auto& [spec, font] : fonts) {
        if (!(spec->texture == id) || font.factor() < 2) continue;
        const auto [it, fresh] = made.try_emplace(spec);
        if (fresh) it->second = font.atlas(argb, st().raster.get()), ++st().stats.atlases;
        return &it->second;
    }
    return nullptr;
}

uint32_t callGuest(Sh4Context* c, uint32_t func, uint32_t a0 = 0, uint32_t a1 = 0, uint32_t a2 = 0, uint32_t a3 = 0) {
    const uint32_t savedPr = c->pr, savedRet = c->ret_expect, savedSp = c->ret_sp, savedFn = c->cur_fn;
    const uint32_t savedR4 = c->r[4], savedR5 = c->r[5], savedR6 = c->r[6], savedR7 = c->r[7];
    constexpr uint32_t kBack = 0xFFFFFFF0u;  // retorno sentinela (so comparado)
    c->pr = c->ret_expect = kBack;
    c->ret_sp            = c->r[15];
    c->r[4] = a0, c->r[5] = a1, c->r[6] = a2, c->r[7] = a3;
    mods::call_original(func, c);
    const uint32_t r0 = c->r[0];
    c->pr = savedPr, c->ret_expect = savedRet, c->ret_sp = savedSp, c->cur_fn = savedFn;
    c->r[4] = savedR4, c->r[5] = savedR5, c->r[6] = savedR6, c->r[7] = savedR7;
    return r0;
}

// ---- arquivos de texto ----

// o arquivo inteiro pela leitura do proprio jogo (ele ja esta aberto), por um pedaco da pilha dele
bool read_all(Sh4Context* c, uint32_t file, std::string& out) {
    constexpr uint32_t kChunk = 2048;
    GuestMemory        mem(c);
    const uint32_t     sp = c->r[15], buf = (sp - kChunk - 64) & ~31u;
    std::vector<std::byte> keep(sp - buf), part(kChunk);
    if (!mem.read(buf, keep)) return false;
    c->r[15] = buf - 32;
    bool ok  = true;
    for (;;) {
        const uint32_t n = callGuest(c, kRead, buf, 1, kChunk, file);
        if (n > kChunk || !mem.read(buf, std::span(part).first(n)) || out.size() > 0x10000) { ok = false; break; }
        out.append(reinterpret_cast<const char*>(part.data()), n);
        if (n < kChunk) break;
    }
    c->r[15] = sp;
    mem.write(buf, keep);
    return ok;
}

void fOpen(Sh4Context* c) {
    State&     s    = st();
    const auto name = GuestMemory(c).cstring(c->r[4], 255);
    const auto kind = name ? nl::text_file_kind(*name) : nl::TextFile::None;
    mods::call_original(kOpen, c);
    const uint32_t file = c->r[0];
    if (!file) return;
    s.open.erase(file);
    if (kind == nl::TextFile::None) return;
    std::string original;
    const bool  ok = read_all(c, file, original);
    c->r[0]        = file;
    if (!ok) {  // nao acontece com os arquivos do disco: reabrir e seguir com o original exigiria o estado do jogo
        std::fprintf(stderr, "[idioma] %s nao pode ser lido inteiro\n", name->c_str());
        s.open[file] = {original, 0};
        return;
    }
    nl::TranslateOptions o;
    o.breaks = s.page.wide();
    o.fits   = [&](std::u32string_view t, size_t limit) { return s.page.encode(t).size() <= limit; };
    const nl::TranslatedFile t = nl::translate_file(kind, original, s.pack, o);
    std::string              b = s.page.encode(t.text);
    ++s.stats.files, s.stats.units += t.units, s.stats.translated += t.translated, s.stats.rejected += t.rejected;
    if (kind != nl::TextFile::Csv0 && kind != nl::TextFile::Csv1 && kind != nl::TextFile::Inventory && b.size() > kFileLimit) {
        std::fprintf(stderr, "[idioma] %s traduzido nao cabe (%zu bytes): fica o original\n", name->c_str(), b.size());
        ++s.stats.tooLong;
        b = original;
    }
    if (std::getenv("HH_IDIOMA_LOG")) std::fprintf(stderr, "[idioma] %s: %zu -> %zu bytes, %u de %u\n", name->c_str(), original.size(), b.size(), t.translated, t.units);
    s.open[file] = {std::move(b), 0};
}

void fRead(Sh4Context* c) {
    const auto it = st().open.find(c->r[7]);
    if (it == st().open.end()) return mods::call_original(kRead, c);
    Served&      f = it->second;
    const size_t n = std::min<size_t>(size_t(c->r[5]) * c->r[6], f.bytes.size() - f.pos);
    GuestMemory(c).write(c->r[4], std::as_bytes(std::span(f.bytes)).subspan(f.pos, n));
    f.pos += n;
    c->r[0] = uint32_t(n);
}

void fClose(Sh4Context* c) {
    st().open.erase(c->r[4]);
    mods::call_original(kClose, c);
}

void fSize(Sh4Context* c) {
    const auto it = st().open.find(c->r[4]);
    if (it == st().open.end()) return mods::call_original(kSize, c);
    c->r[0] = uint32_t(it->second.bytes.size());
}

// ---- fontes ----

// a estrutura da fonte do jogo: @4 + 32 * codigo as UVs dos 4 cantos (cima-esquerda, cima-direita, baixo-direita,
// baixo-esquerda), @8202 o nome, @8234 as larguras (com sinal), @8490 a altura, @8491 o espaco, @8492 as caixas que ela tem
constexpr uint32_t kUv = 4, kName = 8202, kWidth = 8234, kHeight = 8490, kSpacing = 8491, kCase = 8492;

std::array<float, 8> corners(const nl::FontTable::Uv& u) { return {u.x0, u.y0, u.x1, u.y0, u.x1, u.y1, u.x0, u.y1}; }

std::vector<uint32_t> font_list(const GuestMemory& mem) {
    std::vector<uint32_t> v;
    for (uint32_t f = mem.load<uint32_t>(kFontList).value_or(0); f && v.size() < 64; f = mem.load<uint32_t>(f).value_or(0)) v.push_back(f);
    return v;
}

void extend_font(GuestMemory& mem, uint32_t font) {
    State&      s    = st();
    const auto  name = mem.cstring(font + kName, 31);
    s.fonts.erase(font);
    const nl::FontSpec* spec = name ? nl::find_game_font(*name) : nullptr;
    if (!spec || mem.load<uint8_t>(font + kHeight).value_or(0) != spec->lineHeight) return;
    nl::FontTable t;
    std::array<std::array<float, 8>, 256> q{};
    if (!mem.read(font + kUv, std::as_writable_bytes(std::span(q))) || !mem.read(font + kWidth, std::as_writable_bytes(std::span(t.width)))) return;
    for (size_t c = 0; c < 256; ++c) t.uv[c] = {q[c][0], q[c][1], q[c][4], q[c][5]};
    t.spacing = mem.load<int8_t>(font + kSpacing).value_or(0);
    auto e    = nl::ExtendedFont::make(*spec, t, s.page, s.raster.get());
    if (!e) {
        std::fprintf(stderr, "[idioma] fonte %s diferente da esperada: sem as letras novas\n", name->c_str());
        return;
    }
    if (e->missing()) std::fprintf(stderr, "[idioma] fonte %s: %zu letras sem desenho no sistema\n", name->c_str(), e->missing());
    for (size_t c = 0; c < 256; ++c) q[c] = corners(e->table().uv[c]);
    mem.write(font + kUv, std::as_bytes(std::span(q)));
    mem.write(font + kWidth, std::as_bytes(std::span(e->table().width)));
    mem.store<uint8_t>(font + kCase, 3);  // sem trocar a caixa: as minusculas que faltam sao apelidos das maiusculas
    ++s.stats.fonts, s.stats.glyphs += uint32_t(e->glyphs());
    s.atlas.fonts.insert_or_assign(spec, *e);
    s.fonts.insert_or_assign(font, std::move(*e));
}

void fFontLoad(Sh4Context* c) {
    GuestMemory mem(c);
    const auto  before = font_list(mem);
    mods::call_original(kFontLoad, c);
    for (uint32_t f : font_list(mem))
        if (std::find(before.begin(), before.end(), f) == before.end()) extend_font(mem, f);
}

// O retangulo de uma letra: r4 = 4 vertices, r5 = UVs (dentro da estrutura da fonte). As letras de dois bytes chegam em
// dois retangulos: o do primeiro guarda o lugar, o do segundo desenha nele (as funcoes de texto podem desenhar cada letra
// mais de uma vez, com sombra: todas as copias do primeiro vem antes das do segundo).
void fQuad(Sh4Context* c) {
    State&         s  = st();
    const uint32_t uv = c->r[5];
    auto           it = s.page.wide() ? s.fonts.upper_bound(uv) : s.fonts.begin();
    if (!s.page.wide() || it == s.fonts.begin()) return mods::call_original(kQuad, c);
    --it;
    const uint32_t code = (uv - it->first - kUv) / 32;
    if (uv < it->first + kUv || code > 255) return mods::call_original(kQuad, c);
    GuestMemory mem(c);
    if (code >= 0x80 && code < 0xC0 && it->second.wide_lead(uint8_t(code))) {
        if (s.trailing || s.lead != code || s.leadFont != it->first) s.pending.clear();
        s.trailing = false, s.lead = uint8_t(code), s.leadFont = it->first;
        auto& v = s.pending.emplace_back();
        mem.read(c->r[4], v);
        return;
    }
    const auto g = code >= 0xC0 && !s.pending.empty() && s.leadFont == it->first ? it->second.wide(s.lead, uint8_t(code)) : std::nullopt;
    if (!g) return mods::call_original(kQuad, c);
    s.trailing = true;
    std::array<std::byte, 64> keepV;
    std::array<std::byte, 32> keepUv;
    mem.read(c->r[4], keepV), mem.read(uv, keepUv);
    const auto     q     = corners(*g);
    const uint32_t verts = c->r[4];
    mem.write(verts, s.pending.front()), mem.write(uv, std::as_bytes(std::span(q)));
    s.pending.pop_front();
    mods::call_original(kQuad, c);
    mem.write(verts, keepV), mem.write(uv, keepUv);
}

const std::pair<uint32_t, Sh4Func> kFns[] = {
    {kOpen, &fOpen}, {kRead, &fRead}, {kClose, &fClose}, {kSize, &fSize}, {kFontLoad, &fFontLoad}, {kQuad, &fQuad}};

} // namespace

bool install(const std::filesystem::path& modsRoot, std::string_view language, std::vector<std::string>* log) {
    auto   say = [&](const std::string& m) { if (log) log->push_back(m); };
    State& s   = st();
    uninstall();
    s = {};
    const auto packs = nl::ModPackages::discover(modsRoot, kGame);
    for (const auto& p : packs.problems()) say("pacote recusado: " + p.dir.filename().string() + ": " + p.message);
    std::string used;
    for (const auto& p : packs.packages()) {
        const auto f = nl::safe_join(p.dir, "textos/" + std::string(language) + ".tsv");
        std::error_code ec;
        if (!f || !std::filesystem::is_regular_file(*f, ec)) continue;
        std::string err;
        if (!nl::load_text_pack(*f, s.pack, &err)) {
            say(p.id + ": " + err);
            continue;
        }
        used += (used.empty() ? "" : ", ") + p.name + " " + p.version + (p.provisional ? " (nao revisado)" : "");
    }
    for (const std::string& p : s.pack.problems) say(p);
    if (s.pack.texts.empty()) {
        say("nenhum pacote com textos em " + std::string(language) + ": o jogo fica em ingles");
        return false;
    }
    auto chars = s.pack.chars();
    chars.insert(U'\u00E9');  // os textos do disco em ingles tambem o usam
    s.page = nl::CodePage::make(chars);
    if (s.page.dropped()) say(std::to_string(s.page.dropped()) + " caracteres sem codigo no jogo");
    for (const auto& [addr, fn] : kFns)
        if (!mods::has_slot(addr)) throw std::runtime_error("idioma: funcao do jogo sem slot (gere o codigo de novo)");
    for (const auto& [addr, fn] : kFns) mods::replace(addr, fn);
    s.raster = nl::make_glyph_raster();
    if (!s.raster) say("sem o desenho de letras do Windows: as que a fonte do jogo nao tem ficam em branco");
    render_capture::set_texture_replacements(&s.atlas);
    s.on = true;
    say(std::string(language) + ": " + std::to_string(s.pack.texts.size()) + " textos de " + used);
    return true;
}

void uninstall() {
    if (!st().on) return;
    render_capture::set_texture_replacements(nullptr);
    for (const auto& [addr, fn] : kFns) mods::replace(addr, mods::original(addr));
    st() = State{};
}

bool         installed() { return st().on; }
const Stats& stats() { return st().stats; }

std::string summary() {
    const Stats& s = st().stats;
    char         b[200];
    std::snprintf(b, sizeof b, "[idioma] %llu arquivos de texto, %llu de %llu textos traduzidos, %llu recusados, %llu longos; %u letras em %u fontes\n",
                  (unsigned long long)s.files, (unsigned long long)s.translated, (unsigned long long)s.units,
                  (unsigned long long)s.rejected, (unsigned long long)s.tooLong, s.glyphs, s.fonts);
    return b;
}

std::wstring decode(std::string_view bytes) {
    std::wstring w;
    if (!st().on) {
        for (char ch : bytes) w += wchar_t(static_cast<unsigned char>(ch));
        return w;
    }
    for (char32_t ch : st().page.decode(bytes)) {
        if (ch >= 0x10000) w += wchar_t(0xD7C0 + (ch >> 10)), w += wchar_t(0xDC00 + (ch & 0x3FF));
        else w += wchar_t(ch);
    }
    return w;
}

} // namespace hh::transitional::traducao
