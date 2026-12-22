// SPDX-License-Identifier: MIT
#include "video_settings.h"

#include "platform/toml_edit.h"
#include "resolucao.h"

#include <toml++/toml.hpp>

#include <fstream>
#include <iterator>

namespace fs = std::filesystem;

namespace hh {
namespace {

// false = existe e nao pode ser lido
bool read_text(const fs::path& p, std::string& out, bool& exists) {
    std::error_code ec;
    exists = fs::exists(p, ec);
    if (ec) return false;
    if (!exists) return true;
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return !f.bad();
}

} // namespace

std::string video_settings_header() {
    return "# Head Hunter - video (gravado pelo menu do jogo, F10 ou ESC, e pelo RecompLauncher). Apague para voltar ao padrao.\n"
           "# tela_cheia = true ou false\n"
           "# vsync      = true ou false\n"
           "# resolucao  = 480 (a original), 720, 960, 1080, 1440 ou 2160; vale na proxima abertura\n";
}

VideoSettings read_video_settings(const fs::path& dir, std::string* warning) {
    VideoSettings v;
    std::string   text;
    bool          exists = false;
    auto          warn   = [&](const std::string& w) {
        if (warning) *warning += (warning->empty() ? "" : "; ") + w;
    };
    if (!read_text(dir / kVideoFile, text, exists)) return warn("graficos.toml nao pode ser lido"), v;
    if (!exists) return v;
    try {
        const toml::table t    = toml::parse(text);
        auto              flag = [&](const char* key, std::optional<bool>& out) {
            if (const toml::node* n = t.get(key)) {
                out = n->value_exact<bool>();
                if (!out) warn(std::string("graficos.toml: ") + key + " deve ser true ou false");
            }
        };
        flag("tela_cheia", v.fullscreen);
        flag("vsync", v.vsync);
        if (const toml::node* n = t.get("resolucao")) {
            const auto h = n->value_exact<int64_t>();
            if (h && valid_internal_height(*h)) v.height = uint32_t(*h);
            else warn("graficos.toml: resolucao deve ser 480, 720, 960, 1080, 1440 ou 2160");
        }
    } catch (const toml::parse_error& e) {
        warn("graficos.toml ignorado, linha " + std::to_string(e.source().begin.line) + ": " + std::string(e.description()));
    }
    return v;
}

bool save_video_settings(const fs::path& dir, const VideoSettings& v, std::string* error) {
    std::string text;
    bool        exists = false;
    if (!read_text(dir / kVideoFile, text, exists)) {
        if (error) *error = "o arquivo nao pode ser lido";
        return false;
    }
    if (!exists) text = video_settings_header();
    auto set = [&](const char* key, const std::string& value) {
        return native::toml_edit::set_value(text, {}, key, value, error);
    };
    if (v.fullscreen && !set("tela_cheia", *v.fullscreen ? "true" : "false")) return false;
    if (v.vsync && !set("vsync", *v.vsync ? "true" : "false")) return false;
    if (v.height && !set("resolucao", std::to_string(*v.height))) return false;
    return native::toml_edit::write_file(dir / kVideoFile, text, error);
}

} // namespace hh
