// SPDX-License-Identifier: MIT
// graficos.toml, ao lado do HeadHunter.exe: as opcoes de video escolhidas no menu do jogo ou no RecompLauncher (o perfil
// tools/dist/recomplauncher.json edita as mesmas chaves). A linha de comando vence o arquivo, so naquela execucao.
#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace hh {

struct VideoSettings {  // vazio = o arquivo nao diz: vale o padrao
    std::optional<bool>     fullscreen;  // tela_cheia
    std::optional<bool>     vsync;       // vsync
    std::optional<uint32_t> height;      // resolucao (kInternalHeights)
    bool                    operator==(const VideoSettings&) const = default;
};

inline constexpr const wchar_t* kVideoFile = L"graficos.toml";

// Texto do arquivo novo, comentado, sem valores.
std::string video_settings_header();
// Arquivo ausente: vazio. Ilegivel ou com valor invalido: o que for valido, com o motivo em *warning.
VideoSettings read_video_settings(const std::filesystem::path& dir, std::string* warning);
// Grava so as chaves presentes em `v`; o resto do arquivo fica como esta. Um arquivo que nao e TOML nao e tocado.
bool save_video_settings(const std::filesystem::path& dir, const VideoSettings& v, std::string* error);

} // namespace hh
