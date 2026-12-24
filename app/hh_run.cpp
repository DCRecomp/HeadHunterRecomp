// SPDX-License-Identifier: MIT
// hh-run (HH05/HH06): executa o codigo recompilado sem janela, a partir dos dados de execucao
// (hh-extract --runtime), por um numero de VBlanks, sobre o nucleo comum app/hh_host.
//
//   hh-run --data <pasta> [--vblanks N] [--capture <pasta> [--every K]] [--rtc <segundos Unix>]
//          [--watch <endereco>]...   (diagnostico: VBlank e r4-r7 de cada entrada na funcao)
// Entrada: HH_INPUT_SCRIPT=<roteiro> (deterministico); sem ele, nenhum botao. --controles nativo
// (padrao, HH10) entrega as amostras pelo nucleo nativo; legado, pelo Maple do runtime.
//
// Saida: uma linha por quadro amostrado (VBlank, dimensoes, hash FNV-1a do ARGB, leituras do
// controle) e o motivo da parada. rc: 0 = limite de VBlanks atingido; 3 = o jogo pediu para
// sair antes do limite; 1 = erro (PC e valor). Os portoes de teste exigem rc 0.
#include "hh_discs.h"
#include "hh_host.h"
#include "language_settings.h"
#include "input_bridge.h"
#include "input/input.h"
#include "platform/input.h"
#include "render_devices.h"
#include "resolucao.h"
#include "saida.h"

#include <iterator>
#include <memory>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <process.h>

namespace fs = std::filesystem;

namespace {

uint64_t fnv1a(const std::vector<uint32_t>& v) {
    uint64_t h = 1469598103934665603ull;
    for (uint32_t x : v)
        for (int k = 0; k < 4; ++k) h = (h ^ ((x >> (8 * k)) & 0xFF)) * 1099511628211ull;
    return h;
}

void writePpm(const fs::path& p, const std::vector<uint32_t>& argb, uint32_t w, uint32_t h) {
    std::ofstream f(p, std::ios::binary);
    f << "P6\n" << w << ' ' << h << "\n255\n";
    for (uint32_t x : argb) {
        const char rgb[3] = {char((x >> 16) & 0xFF), char((x >> 8) & 0xFF), char(x & 0xFF)};
        f.write(rgb, 3);
    }
}

struct TempSaves {
    fs::path dir;
    ~TempSaves() {
        std::error_code ec;
        if (!dir.empty()) fs::remove_all(dir, ec);
    }
};

int usage() {
    std::fprintf(stderr, "uso: hh-run --data <pasta> [--vblanks N] [--capture <pasta> [--every K]] [--rtc <segundos Unix>]"
                         " [--watch <endereco>]... [--arquivos legado|nativo] [--tempo legado|nativo|experimental]"
                         " [--controles legado|nativo] [--saves legado|nativo [--saves-pasta <pasta>]] [--video legado|nativo] [--audio legado|nativo]"
                         " [--render software|nativo] [--resolucao 480|720|960|1080|1440|2160] [--sistema hle|nativo]"
                         " [--mods <pasta>] [--idioma en|de|fr|es|pt-br|ru|ja|zh]\n");
    return 2;
}

} // namespace

int main(int argc, char** argv) {
    const hh::StdoutFlush flushOnExit;  // a ultima mensagem nao se perde no fim do processo
    hh::HostOptions opt;
    opt.vblankLimit = 600;
    fs::path capture;
    uint64_t every = 0;
    bool     systemSet = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        const char* v = nullptr;
        if (a == "--data" && (v = next())) opt.data = v;
        else if (a == "--vblanks" && (v = next())) opt.vblankLimit = std::strtoull(v, nullptr, 10);
        else if (a == "--capture" && (v = next())) capture = v;
        else if (a == "--every" && (v = next())) every = std::strtoull(v, nullptr, 10);
        else if (a == "--rtc" && (v = next())) opt.rtcUnix = std::strtoll(v, nullptr, 10);
        else if (a == "--watch" && (v = next())) opt.watch.push_back(uint32_t(std::strtoul(v, nullptr, 16)));
        else if (a == "--arquivos" && (v = next()) && (std::string(v) == "legado" || std::string(v) == "nativo"))
            opt.files = std::string(v) == "nativo" ? hh::FileProvider::Native : hh::FileProvider::Legacy;
        else if (a == "--tempo" && (v = next()) &&
                 (std::string(v) == "legado" || std::string(v) == "nativo" || std::string(v) == "experimental"))
            opt.time = std::string(v) == "nativo"         ? hh::TimeProvider::Native
                       : std::string(v) == "experimental" ? hh::TimeProvider::Experimental
                                                          : hh::TimeProvider::Legacy;
        else if (a == "--mods" && (v = next())) opt.modsDir = v;
        else if (a == "--controles" && (v = next()) && (std::string(v) == "legado" || std::string(v) == "nativo"))
            opt.controls = std::string(v) == "nativo" ? hh::ControlsProvider::Native : hh::ControlsProvider::Legacy;
        else if (a == "--saves" && (v = next()) && (std::string(v) == "legado" || std::string(v) == "nativo"))
            opt.saves = std::string(v) == "nativo" ? hh::SavesProvider::Native : hh::SavesProvider::Legacy;
        else if (a == "--saves-pasta" && (v = next())) opt.savesRoot = v;
        else if (a == "--video" && (v = next()) && (std::string(v) == "legado" || std::string(v) == "nativo"))
            opt.video = std::string(v) == "nativo" ? hh::VideoProvider::Native : hh::VideoProvider::Legacy;
        else if (a == "--audio" && (v = next()) && (std::string(v) == "legado" || std::string(v) == "nativo"))
            opt.audio = std::string(v) == "nativo" ? hh::AudioProvider::Native : hh::AudioProvider::Legacy;
        else if (a == "--render" && (v = next()) && (std::string(v) == "software" || std::string(v) == "nativo"))
            opt.render = std::string(v) == "nativo" ? hh::RenderProvider::Native : hh::RenderProvider::Software;
        else if (a == "--resolucao" && (v = next()) && hh::parse_internal_height(v)) opt.internalHeight = *hh::parse_internal_height(v);
        else if (a == "--idioma" && (v = next()) && hh::find_game_language(v)) {
            const hh::GameLanguage& l = hh::kGameLanguages[*hh::find_game_language(v)];
            opt.language = l.console, opt.translation = l.pack, opt.textLanguage = hh::language_tag(l);
        }
        else if (a == "--sistema" && (v = next()) && (std::string(v) == "hle" || std::string(v) == "nativo"))
            opt.system = std::string(v) == "nativo" ? hh::SystemProvider::Native : hh::SystemProvider::Hle, systemSet = true;
        else return usage();
    }
    // HH15.3: o BIOS HLE fica implicito com o que so ele atende (o gdFs original le setores pelo drive simulado; o perfil
    // de tempo do drive), salvo --sistema explicito
    if (!systemSet && (opt.files == hh::FileProvider::Legacy || std::getenv("HH_GDROM_TIMING")))
        opt.system = hh::SystemProvider::Hle;
    if (opt.data.empty()) return usage();
    // HH11: sem --saves-pasta, um cartao vazio e temporario do processo (apagado no fim): nenhum teste le ou
    // grava os saves do usuario
    TempSaves tempSaves;
    if (opt.saves == hh::SavesProvider::Native && opt.savesRoot.empty()) {
        tempSaves.dir  = fs::temp_directory_path() / ("hh-saves-run-" + std::to_string(_getpid()));
        std::error_code ec;
        fs::remove_all(tempSaves.dir, ec);
        opt.savesRoot = tempSaves.dir;
    }
    try {
        const hh::InstallData inst = hh::resolve_install(opt.data);
        opt.filesManifest          = inst.manifest;
        opt.expectVersion          = hh::kInstallBootVersion;
        if (!inst.merged) std::fprintf(stderr, "[disco] dados so do disco 1 (sem arquivos.manifest)\n");
    } catch (const std::exception& e) {
        std::printf("PARADA: %s\n", e.what());
        return 1;
    }
    if (!capture.empty()) {
        fs::create_directories(capture);
        if (!every) every = 60;
    }
    opt.onFrame = [&](const hh::HostFrame& f) {
        if (!every || f.vblank % every) return;
        bool blank = true;
        for (uint32_t x : f.argb)
            if (x & 0x00FFFFFFu) {
                blank = false;
                break;
            }
        std::printf("quadro %llu: %ux%u hash %016llx leituras %llu%s\n", (unsigned long long)f.vblank, f.width, f.height,
                    (unsigned long long)fnv1a(f.argb), (unsigned long long)f.reads, blank ? " (preto)" : "");
        if (!capture.empty() && f.width && f.height) {
            char name[64];
            std::snprintf(name, sizeof name, "frame_%06llu.ppm", (unsigned long long)f.vblank);
            writePpm(capture / name, f.argb, f.width, f.height);
            // --resolucao: a imagem maior do mesmo quadro (onFrame roda na thread do jogo)
            std::vector<uint32_t> big;
            if (const auto h = hh::transitional::render_capture::hires_for(f.argb, f.width, f.height);
                f.hiresSeq && h.seq && hh::transitional::render_capture::read_hires(h, big)) {
                std::snprintf(name, sizeof name, "interna_%06llu.ppm", (unsigned long long)f.vblank);
                writePpm(capture / name, big, h.width, h.rows);
            }
        }
    };

    // HH10: no --controles nativo, as amostras vem de um InputSystem: o roteiro (HH_INPUT_SCRIPT),
    // pela ponte, ou nenhum (controle presente e neutro, como o estado fixo do Maple no legado)
    std::unique_ptr<hh::native::input::InputSystem> input;
    if (opt.controls == hh::ControlsProvider::Native) {
        input = std::make_unique<hh::native::input::InputSystem>();
        if (const char* script = std::getenv("HH_INPUT_SCRIPT"); script && *script) {
            std::ifstream f(script, std::ios::binary);
            if (!f) {
                std::printf("PARADA: roteiro de entrada nao encontrado: %s\n", script);
                return 1;
            }
            const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            input->set_test_source(hh::transitional::input_bridge::from_runtime_source(
                std::shared_ptr<hh::InputSource>(hh::make_scripted_input(text))));
            std::fprintf(stderr, "[input] roteiro %s (controles nativos)\n", script);
        }
        opt.input = input.get();
    }
    const hh::HostResult r = hh::host_run(opt);
    std::printf("vblanks: %llu | quadros nao pretos: %llu (primeiro no vblank %llu)\n", (unsigned long long)r.vblanks,
                (unsigned long long)r.nonBlank, (unsigned long long)r.firstNonBlank);
    switch (r.end) {
    case hh::HostEnd::Limit: std::printf("ok: limite de VBlanks atingido\n"); return 0;
    case hh::HostEnd::GameExit:
        std::printf("o jogo pediu para sair (codigo %08X) antes do limite de VBlanks\n", r.exitCode);
        return 3;
    default: std::printf("PARADA: %s\n", r.error.c_str()); return 1;
    }
}
