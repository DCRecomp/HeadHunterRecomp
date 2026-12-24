// SPDX-License-Identifier: MIT
// HH19 (idiomas): o jogo em idiomas que nao vem no disco, com pacotes de mods (native/localization). O jogo roda por dentro
// em ingles; aqui ele recebe os textos traduzidos quando abre os arquivos de texto, as letras que faltam nas fontes dele
// e o desenho das letras de dois bytes (japones e chines). Sem pacote, nada e instalado.
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace hh::transitional::traducao {

struct Stats {
    uint64_t files = 0, units = 0, translated = 0, rejected = 0, tooLong = 0;
    uint32_t fonts = 0, glyphs = 0, atlases = 0;
};

// Procura em `modsRoot` (mods\) o pacote do idioma (BCP-47, ex.: "pt-BR") e troca as funcoes do jogo. false = sem pacote
// ou pacote invalido: o jogo segue em ingles. As mensagens saem em `log`. Chamar depois de mods::reset().
bool         install(const std::filesystem::path& modsRoot, std::string_view language, std::vector<std::string>* log);
void         uninstall();
bool         installed();
const Stats& stats();
std::string  summary();
// Um texto que o jogo carregou (Latin-1 ou os codigos do pacote) em Unicode.
std::wstring decode(std::string_view gameBytes);

} // namespace hh::transitional::traducao
