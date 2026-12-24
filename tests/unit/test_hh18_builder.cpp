// SPDX-License-Identifier: MIT
// HH18: troca da instalacao pelo Builder (builder_core.install_swap) a partir de uma instalacao do Builder antigo
// (HH06-HH11: marca .hh-builder, data\, sem lista .hh-package). Arquivos sinteticos numa pasta temporaria.
#include "test.h"

#include "builder_core.h"

#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;
using namespace hh::builder;

namespace {

void put(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

std::string get(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

fs::path freshDir(const char* name) {
    const fs::path d = fs::temp_directory_path() / (std::string("hh18_") + name);
    std::error_code ec;
    fs::remove_all(d, ec);
    fs::create_directories(d);
    return d;
}

} // namespace

HH_TEST(hh18_package_criterion_covers_old_builder_install) {
    HH_CHECK(is_package_file(L"HeadHunter.exe"));
    HH_CHECK(is_package_file(L"msvcp140.dll"));
    HH_CHECK(is_package_file(L".hh-builder"));
    HH_CHECK(is_package_file(fs::path(L"data") / L"disc" / L"X.AHF"));
    HH_CHECK(!is_package_file(L"controles.toml"));
    HH_CHECK(!is_package_file(L"graficos.toml"));
    HH_CHECK(!is_package_file(fs::path(L"saves") / L"card0" / L"A.hhsv"));
    HH_CHECK(!is_package_file(fs::path(L"mods") / L"x.dll"));  // DLL so conta na raiz
}

HH_TEST(hh18_swap_from_old_builder_keeps_user_files_only) {
    const fs::path root = freshDir("swap_antigo");
    const fs::path dest = root / L"HeadHunter", stage = root / L"stage";
    // instalacao do Builder antigo
    put(dest / L".hh-builder", "1\n");
    put(dest / L"HeadHunter.exe", "exe antigo");
    put(dest / L"data" / L"velho.bin", "dado que o pacote novo nao tem");
    put(dest / L"controles.toml", "# do usuario\n");
    put(dest / L"graficos.toml", "vsync = false\n");
    put(dest / L"saves" / L"card0" / L"A.hhsv", "save");
    // pacote novo
    put(stage / L"HeadHunter.exe", "exe novo");
    put(stage / L"data" / L"novo.bin", "dado novo");
    install_swap(stage, dest, is_package_file);

    HH_CHECK(get(dest / L"HeadHunter.exe") == "exe novo");
    HH_CHECK(get(dest / L"controles.toml") == "# do usuario\n");
    HH_CHECK(get(dest / L"graficos.toml") == "vsync = false\n");
    HH_CHECK(get(dest / L"saves" / L"card0" / L"A.hhsv") == "save");
    HH_CHECK(!fs::exists(dest / L".hh-builder"));          // a marca antiga nao passa como arquivo do usuario
    HH_CHECK(!fs::exists(dest / L"data" / L"velho.bin"));  // nem os dados antigos
    HH_CHECK(fs::exists(dest / L".hh-install") && fs::exists(dest / L".hh-package"));
    HH_CHECK(get(root / L"HeadHunter.anterior" / L"HeadHunter.exe") == "exe antigo");  // rollback intacto

    // segunda troca: agora pela lista do pacote; a .anterior antiga e arquivada, nunca apagada
    put(stage / L"HeadHunter.exe", "exe 3");
    install_swap(stage, dest, is_package_file);
    HH_CHECK(get(dest / L"HeadHunter.exe") == "exe 3");
    HH_CHECK(get(dest / L"controles.toml") == "# do usuario\n");
    HH_CHECK(get(dest / L"graficos.toml") == "vsync = false\n");
    HH_CHECK(fs::exists(root / L"HeadHunter.anterior" / L".hh-install"));
    int archived = 0;
    for (const auto& e : fs::directory_iterator(root))
        if (e.path().filename().wstring().rfind(L"HeadHunter.anterior-", 0) == 0) ++archived;
    HH_CHECK(archived == 1);
    std::error_code ec;
    fs::remove_all(root, ec);
}

// HH19: as traducoes do kit entram em mods\\<id>, fazem parte do pacote e nao tocam nos mods do usuario.
HH_TEST(hh19_builder_installs_default_mods) {
    const fs::path root = freshDir("mods_padrao"), kit = root / L"kit", dest = root / L"HeadHunter", stage = root / L"stage";
    HH_CHECK(install_default_mods(kit, stage).empty() && !fs::exists(stage));  // kit sem traducoes
    put(kit / L"mods-padrao" / L"README.md", "x");
    put(kit / L"mods-padrao" / L"sem-toml" / L"a.txt", "x");
    put(kit / L"mods-padrao" / L"textos-b" / L"mod.toml", "novo");
    put(kit / L"mods-padrao" / L"textos-b" / L"textos" / L"ru.tsv", "texto");
    put(kit / L"mods-padrao" / L"textos-a" / L"mod.toml", "x");
    HH_CHECK((install_default_mods(kit, stage) == std::vector<std::string>{"textos-a", "textos-b"}));
    HH_CHECK(!fs::exists(stage / L"mods" / L"sem-toml") && !fs::exists(stage / L"mods" / L"README.md"));
    put(stage / L"HeadHunter.exe", "exe");
    put(dest / L"HeadHunter.exe", "exe antigo");
    put(dest / L"mods" / L"meu" / L"mod.toml", "do usuario");
    install_swap(stage, dest, is_package_file);
    HH_CHECK(get(dest / L"mods" / L"textos-b" / L"textos" / L"ru.tsv") == "texto");
    HH_CHECK(get(dest / L"mods" / L"meu" / L"mod.toml") == "do usuario");
    // a versao nova sem o pacote o remove; o mod do usuario fica
    put(stage / L"HeadHunter.exe", "exe 2");
    install_swap(stage, dest, is_package_file);
    HH_CHECK(!fs::exists(dest / L"mods" / L"textos-b" / L"mod.toml") && get(dest / L"mods" / L"meu" / L"mod.toml") == "do usuario");
    std::error_code ec;
    fs::remove_all(root, ec);
}

// O jogo instalado sem os filmes tem de avisar o jogador, com o que falta (antes so ia para o builder.log).
HH_TEST(builder_warns_when_movies_are_skipped) {
    Result r;
    r.ok = true;
    HH_CHECK(movies_skipped_text(r, true).empty() && movies_skipped_text(r, false).empty() && !*movies_skipped_key(r));
    r.moviesSkipped = "nao foi possivel executar o ffprobe (instale o FFmpeg ou informe o caminho)";
    HH_CHECK(movies_skipped_text(r, true).find("Install FFmpeg") != std::string::npos);
    HH_CHECK(movies_skipped_text(r, false).find("Instale o FFmpeg") != std::string::npos);
    HH_CHECK(std::string(movies_skipped_key(r)) == "msg.movies_ffmpeg");
    r.moviesSkipped = "codificador H.264 indisponivel";
    HH_CHECK(movies_skipped_text(r, true).find("Media Feature Pack") != std::string::npos);
    HH_CHECK(std::string(movies_skipped_key(r)) == "msg.movies_codec");
}
