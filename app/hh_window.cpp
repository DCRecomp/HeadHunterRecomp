// SPDX-License-Identifier: MIT
// HeadHunter (Preview, HH06): janela SDL3 sobre o nucleo de execucao (hh_host). O jogo roda
// numa thread propria no ritmo do Dreamcast (59,94 VBlanks por segundo); a janela apresenta o
// quadro mais recente na frequencia do monitor, com area logica 4:3 e barras. Entrada (HH10,
// --controles nativo, padrao): nucleo nativo (native/platform/input.h) com o teclado da janela e
// os controles do SDL3 Gamepad (ou XInput, se o controles.toml pedir), mapa em controles.toml ao
// lado do executavel. Com HH_INPUT_SCRIPT, so o roteiro (modo espectador).
//
//   HeadHunter [--data <pasta>] [--vblanks N] [--rtc <segundos Unix>] [--log <arquivo> --hash-every K]
//              [--tempo legado|nativo|experimental] [--saves-pasta <pasta> | --saves-portatil] [--mods <pasta>]
//              [--resolucao 480|720|960|1080|1440|2160] [--tela-cheia | --janela] [--com-vsync | --sem-vsync]
// Menu do jogo (menu_window.h): F10, ESC ou Back/View do controle pausa o jogo e abre as configuracoes. Video fica em
// graficos.toml e os botoes em controles.toml, ao lado do executavel; a linha de comando vence o arquivo.
// Resolucao interna (--resolucao, altura do render 3D em 4:3; 2160 = 4K, 2880x2160): so no render nativo (Vulkan). Acima
// de 480 a janela apresenta direto pelo Vulkan (window_present); se ele falhar, volta a apresentacao SDL em 640x480.
// HH15 (fim do legado no produto): --arquivos/--controles/--saves/--video/--audio legado exigem o hardware simulado
// (drive, Maple, VMU, AICA) e sao recusados com saida 2; ficam no hh-run (verificacao). As opcoes "nativo" continuam
// aceitas.
// Tempo (HH15.1, --tempo experimental, padrao na janela): o tempo logico, sem ciclos estimados (cadencia B); as cargas
// nao consomem tempo (D11 do BS). O --headless fica no estavel (--tempo nativo), salvo --tempo.
// Audio (HH14, --audio nativo, padrao na janela): a reconstrucao do driver de som (transitional/audio_device) e o motor
// nativo de canais, pelo XAudio2 (no --headless, so o motor, sem dispositivo).
// Render (HH13, --render nativo, padrao na janela): a IR do TA desenhada no Vulkan, igual ao software na rota de
// referencia; sem Vulkan ou se o dispositivo cair, o software (o --headless fica no software, salvo --render nativo).
// Filmes (HH12, --video nativo, padrao na janela): os MP4 que o Builder converteu dos 4X (data\video), com audio
// pelo XAudio2 e mods em mods\video (no --headless, sem audio no dispositivo).
// Saves (HH11, --saves nativo, padrao na janela): Documentos\DC-Recomp\Head Hunter\saves (pasta Documentos do
// Windows, que segue o redirecionamento), --saves-pasta <pasta> ou --saves-portatil (saves\ ao lado do
// executavel). --headless (verificacao do produto, roteiro newgame_area1_nativo) usa um cartao temporario, sem tocar
// nos saves do usuario.
// Formato do Dreamcast (HH11.4; o arquivo do save e o arquivo da VMU, sem transformacao):
//   --saves-exportar <pasta>                      cada save vira <pasta>\<NOME>.VMS
//   --saves-importar <arquivo.vms> [--saves-nome <NOME>]  (padrao: o nome do arquivo, em maiusculas)
// operam na pasta dos saves (as mesmas opcoes acima) e saem sem abrir o jogo.
// Campanha (HH16.0, docs/planos/HH16-PLANO.md): --gravar <arquivo> (so na janela) grava a entrada efetiva do jogador
// como roteiro indexado pela leitura do controle (transitional/input_bridge ReadRecorder), uma linha por mudanca, com
// flush a cada linha; --reproduzir <arquivo> toca esse roteiro (janela ou --headless). As duas correm no tempo logico
// (--tempo experimental; outro --tempo e recusado): a gravacao e a reproducao tem de correr no mesmo tempo.
// --estado <arquivo> [--estado-cada K] (HH16.0, docs/planos/HH16-PREPARACAO.md 7.2): a cada K leituras do controle (padrao
// 60), "estado <leitura> <hash>" da regiao de variaveis do jogo (.data e .bss do 1ST_READ, 0x8C147B20-0x8C32EF60; as
// pilhas das threads ficam fora dela), tirado na thread do jogo no ponto de amostragem: a primeira leitura em que a
// reproducao diverge da gravacao.
// Os dois discos estao juntos em data\ (HH08): nao ha troca de disco; o jogo continua do disco
// 1 para o 2 sozinho.
// --log grava "quadro N: LxA hash H" a cada K VBlanks (mesmo hash do hh-run): prova que a
// execucao na janela e a mesma do modo headless com o mesmo roteiro.
// Pasta de dados padrao: data\ ao lado do executavel. Teclas padrao (runtime/input):
// setas = direcional, ENTER = START, Z/X/A/S = A/B/X/Y. ESC abre o menu. F5 (reservada) comeca e termina a gravacao de
// diagnostico (bug_report.h), salva em --relatorios-pasta (padrao: Documentos\DC-Recomp\Head Hunter\reports).
//
// Fase hibrida: liga o runtime temporario (removido do produto no HH15).
#include "cpu/sh4_runtime.h"  // HH16.0: sh4_session_context (--estado)
#include "hh_discs.h"
#include "hh_host.h"

#include "input/input.h"
#include "input_bridge.h"
#include "menu_window.h"
#include "platform/input.h"
#include "platform/install_config.h"
#include "platform/saves.h"
#include "platform/toml_edit.h"
#include "resolucao.h"
#include "saida.h"
#include "window_present.h"
#include "hh_verified_files.h"
#include "report_window.h"
#include "language_settings.h"
#include "video_settings.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <process.h>
#include <shlobj.h>

#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

namespace fs = std::filesystem;

namespace {

std::string keyName(SDL_Keycode k) {
    if (k >= SDLK_A && k <= SDLK_Z) return std::string(1, char('A' + (k - SDLK_A)));
    if (k >= SDLK_0 && k <= SDLK_9) return std::string(1, char('0' + (k - SDLK_0)));
    if (k >= SDLK_F1 && k <= SDLK_F12) return "F" + std::to_string(1 + (k - SDLK_F1));
    switch (k) {
    case SDLK_RETURN: case SDLK_KP_ENTER: return "ENTER";
    case SDLK_SPACE: return "SPACE";
    case SDLK_TAB: return "TAB";
    case SDLK_BACKSPACE: return "BACKSPACE";
    case SDLK_LSHIFT: case SDLK_RSHIFT: return "SHIFT";
    case SDLK_LCTRL: case SDLK_RCTRL: return "CTRL";
    case SDLK_UP: return "UP";
    case SDLK_DOWN: return "DOWN";
    case SDLK_LEFT: return "LEFT";
    case SDLK_RIGHT: return "RIGHT";
    default: return "";
    }
}

struct Shared {
    std::mutex    mu;
    hh::HostFrame frame;
    uint64_t      seq = 0;
};

namespace ni = hh::native::input;

std::string readFile(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) throw std::runtime_error("nao foi possivel ler " + p.string());
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// Controles pelo SDL3 (HH10, como no Blue Stinger N3-1): o SDL traz o banco de mapeamentos de
// Xbox, PlayStation, Switch e genericos; os nomes de botoes e eixos do SDL sao os do controles.toml.
void gamepadEvent(ni::InputSystem& sys, const SDL_Event& e) {
    switch (e.type) {
    case SDL_EVENT_GAMEPAD_ADDED:
        if (SDL_Gamepad* g = SDL_OpenGamepad(e.gdevice.which)) {
            const char* n        = SDL_GetGamepadName(g);
            char        guid[33] = {};  // perfis por GUID ([perfis."<guid>"] no controles.toml)
            SDL_GUIDToString(SDL_GetGamepadGUIDForID(e.gdevice.which), guid, sizeof guid);
            sys.gamepad_added(e.gdevice.which, n ? n : "controle", guid);
        }
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        sys.gamepad_removed(e.gdevice.which);
        if (SDL_Gamepad* g = SDL_GetGamepadFromID(e.gdevice.which)) SDL_CloseGamepad(g);
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        if (const char* n = SDL_GetGamepadStringForButton(SDL_GamepadButton(e.gbutton.button)))
            sys.gamepad_button(e.gbutton.which, n, e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (const char* n = SDL_GetGamepadStringForAxis(SDL_GamepadAxis(e.gaxis.axis))) {
            const bool trig = e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
            sys.gamepad_axis(e.gaxis.which, n, trig ? ni::trigger_from_s16(e.gaxis.value) : ni::axis_from_s16(e.gaxis.value));
        }
        break;
    default: break;
    }
}

fs::path exeDir() {
    const char* base = SDL_GetBasePath();
    return base ? fs::path(reinterpret_cast<const char8_t*>(base)) : fs::current_path();
}

// Pasta padrao dos saves: Documentos\DC-Recomp\Head Hunter\saves (precedente do Blue Stinger); sem a pasta
// Documentos, saves\ ao lado do executavel.
fs::path defaultSavesRoot() {
    PWSTR    docs = nullptr;
    fs::path root;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_CREATE, nullptr, &docs)) && docs)
        root = fs::path(docs) / L"DC-Recomp" / L"Head Hunter" / L"saves";
    CoTaskMemFree(docs);
    if (root.empty()) {
        root = exeDir() / "saves";
        std::fprintf(stderr, "[saves] pasta Documentos indisponivel: usando %s\n", root.string().c_str());
    }
    return root;
}

struct TempSaves {  // cartao temporario do --headless com --saves nativo (apagado no fim)
    fs::path dir;
    ~TempSaves() {
        std::error_code ec;
        if (!dir.empty()) fs::remove_all(dir, ec);
    }
};

// controles.toml ao lado do executavel (criado com o texto padrao se faltar). Arquivo com erro:
// valem os controles padrao, com aviso.
ni::ActionMap loadActionMap() {
    const fs::path  path = exeDir() / "controles.toml";
    std::error_code ec;
    if (!fs::exists(path, ec)) {
        std::ofstream out(path, std::ios::binary);
        out << ni::ActionMap::default_text();
    }
    ni::ActionMap m = ni::ActionMap::defaults();
    if (fs::exists(path, ec)) {
        std::string err;
        auto        parsed = ni::ActionMap::parse(readFile(path), &err);
        if (parsed) m = parsed.value();
        else std::fprintf(stderr, "[controles] %s tem um erro e foi ignorado (valem os padrao): %s\n",
                          path.string().c_str(), err.c_str());
    }
    return m;
}

// Troca do menu: muda so aquela acao no controles.toml (comentarios e perfis ficam) e passa a valer na hora. Um arquivo com
// erro nao e tocado. Vazio = ok.
std::string editActionMap(ni::InputSystem& input, const std::function<bool(std::string&, std::string*)>& edit) {
    const fs::path path = exeDir() / "controles.toml";
    try {
        std::error_code ec;
        std::string     text = fs::exists(path, ec) ? readFile(path) : ni::ActionMap::default_text(), err;
        if (!edit(text, &err)) return err;
        auto map = ni::ActionMap::parse(text, &err);
        if (!map) return err;
        if (!hh::native::toml_edit::write_file(path, text, &err)) return err;
        input.set_map(map.value());
        return "";
    } catch (const std::exception& e) {
        return e.what();
    }
}

} // namespace

#ifndef HH_VERSION_TEXT
#define HH_VERSION_TEXT "dev"
#endif

int main(int argc, char** argv) {
    const hh::StdoutFlush flushOnExit;  // a ultima mensagem nao se perde no fim do processo
    // HH15.3-HH15.6 (revisao Codex): os provedores legados de arquivos, controles, saves, filmes e audio dependem do
    // hardware simulado (drive, Maple com controle, VMU, decodificador 4X sobre a AICA, AICA), que nao existe no produto
    // (so no hh-run). A recusa vem antes de tudo, para valer em todos os modos (jogo, --verify-data, saves).
    for (int i = 1; i + 1 < argc; ++i) {
        const std::string a = argv[i];
        if ((a == "--arquivos" || a == "--controles" || a == "--saves" || a == "--video" || a == "--audio") &&
            std::string(argv[i + 1]) == "legado") {
            std::fprintf(stderr, "ERRO: %s legado exige o hardware simulado, que nao existe no produto (use o hh-run)\n",
                         a.c_str());
            return 2;
        }
    }
    // HH18 (verificacao do Builder): --version imprime a identificacao; --verify-data confere todos os arquivos de data\
    // contra o manifesto do Builder (sem abrir o jogo). Os dois saem na hora.
    if (argc >= 2 && std::string(argv[1]) == "--version") {
        std::printf("Head Hunter Recompiled %s\n", HH_VERSION_TEXT);
        return 0;
    }
    if (argc >= 2 && std::string(argv[1]) == "--verify-data") {
        try {
            const fs::path            data = argc >= 4 && std::string(argv[2]) == "--data" ? fs::path(argv[3]) : exeDir() / "data";
            const hh::InstallData     inst = hh::resolve_install(data);
            if (!inst.merged) {  // revisao Codex: a verificacao da instalacao completa exige o disco 2 junto
                std::printf("PARADA: dados so do disco 1 em %s (falta arquivos.manifest)\n", data.string().c_str());
                return 1;
            }
            hh::native::files::DataFileSystem files(data / "disc", {});
            hh::VerifiedFileSystem    verified(files, inst.manifest);
            const std::string         bad = verified.verify_all();
            if (!bad.empty()) {
                std::printf("PARADA: dados diferentes do manifesto: %s\n", bad.c_str());
                return 1;
            }
            std::printf("ok: %zu arquivos conferidos (%s)\n", verified.verified(), inst.merged ? "discos 1 e 2" : "disco 1");
            return 0;
        } catch (const std::exception& e) {
            std::printf("PARADA: %s\n", e.what());
            return 1;
        }
    }
    hh::HostOptions opt;
    std::string     logPath;
    uint64_t        hashEvery = 0;
    bool            headless  = false;
    bool            fullscreen = false, vsync = true;
    bool            fullscreenSet = false, vsyncSet = false, heightSet = false;  // pela linha de comando
    std::optional<size_t> language;  // indice em kGameLanguages; vazio = nada escolhido
    bool            savesPortable = false, renderSet = false;
    bool            timeSet = false;
    fs::path        vmsExport, vmsImport;
    std::string     vmsName;
    std::string     recordPath, replayPath;  // HH16.0
    std::string     statePath;               // HH16.0: --estado
    uint64_t        stateEvery = 60;         // --estado-cada
    fs::path        reportsDir;              // --relatorios-pasta (F5)
    opt.realtime = true;
    opt.saves    = hh::SavesProvider::Native;
    opt.video    = hh::VideoProvider::Native;  // HH12: filmes nativos padrao na janela (promovido; legado como reserva)
    opt.audio    = hh::AudioProvider::Native;  // HH14: audio nativo padrao na janela (legado: sem o ARM7 o jogo fica mudo)
    opt.render   = hh::RenderProvider::Native;  // HH13: Vulkan padrao na janela (recuo automatico para o software)
    opt.data     = exeDir() / "data";
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--data" && i + 1 < argc) opt.data = argv[++i];
        else if (a == "--vblanks" && i + 1 < argc) opt.vblankLimit = std::strtoull(argv[++i], nullptr, 10);
        else if (a == "--rtc" && i + 1 < argc) opt.rtcUnix = std::strtoll(argv[++i], nullptr, 10);
        else if (a == "--log" && i + 1 < argc) logPath = argv[++i];
        else if (a == "--hash-every" && i + 1 < argc) hashEvery = std::strtoull(argv[++i], nullptr, 10);
        else if (a == "--headless") headless = true;
        else if (a == "--tela-cheia" || a == "--janela") fullscreen = a == "--tela-cheia", fullscreenSet = true;
        else if (a == "--sem-vsync" || a == "--com-vsync") vsync = a == "--com-vsync", vsyncSet = true;
        else if (a == "--arquivos" && i + 1 < argc &&
                 (std::string(argv[i + 1]) == "legado" || std::string(argv[i + 1]) == "nativo"))
            opt.files = std::string(argv[++i]) == "nativo" ? hh::FileProvider::Native : hh::FileProvider::Legacy;
        else if (a == "--tempo" && i + 1 < argc &&
                 (std::string(argv[i + 1]) == "legado" || std::string(argv[i + 1]) == "nativo" ||
                  std::string(argv[i + 1]) == "experimental")) {
            const std::string t = argv[++i];
            timeSet = true;
            opt.time = t == "nativo" ? hh::TimeProvider::Native
                       : t == "experimental" ? hh::TimeProvider::Experimental : hh::TimeProvider::Legacy;
        }
        else if (a == "--mods" && i + 1 < argc) opt.modsDir = argv[++i];
        else if (a == "--controles" && i + 1 < argc &&
                 (std::string(argv[i + 1]) == "legado" || std::string(argv[i + 1]) == "nativo"))
            opt.controls = std::string(argv[++i]) == "nativo" ? hh::ControlsProvider::Native : hh::ControlsProvider::Legacy;
        else if (a == "--saves" && i + 1 < argc &&
                 (std::string(argv[i + 1]) == "legado" || std::string(argv[i + 1]) == "nativo"))
            opt.saves = std::string(argv[++i]) == "nativo" ? hh::SavesProvider::Native : hh::SavesProvider::Legacy;
        else if (a == "--saves-pasta" && i + 1 < argc) opt.savesRoot = argv[++i];
        else if (a == "--video" && i + 1 < argc &&
                 (std::string(argv[i + 1]) == "legado" || std::string(argv[i + 1]) == "nativo"))
            opt.video = std::string(argv[++i]) == "nativo" ? hh::VideoProvider::Native : hh::VideoProvider::Legacy;
        else if (a == "--audio" && i + 1 < argc &&
                 (std::string(argv[i + 1]) == "legado" || std::string(argv[i + 1]) == "nativo"))
            opt.audio = std::string(argv[++i]) == "nativo" ? hh::AudioProvider::Native : hh::AudioProvider::Legacy;
        else if (a == "--render" && i + 1 < argc &&
                 (std::string(argv[i + 1]) == "software" || std::string(argv[i + 1]) == "nativo"))
            opt.render = std::string(argv[++i]) == "nativo" ? hh::RenderProvider::Native : hh::RenderProvider::Software, renderSet = true;
        else if (a == "--resolucao" && i + 1 < argc && hh::parse_internal_height(argv[i + 1]))
            opt.internalHeight = *hh::parse_internal_height(argv[++i]), heightSet = true;
        else if (a == "--idioma" && i + 1 < argc && hh::find_game_language(argv[i + 1])) language = hh::find_game_language(argv[++i]);
        else if (a == "--saves-portatil") savesPortable = true;
        else if (a == "--relatorios-pasta" && i + 1 < argc) reportsDir = argv[++i];
        else if (a == "--saves-exportar" && i + 1 < argc) vmsExport = argv[++i];
        else if (a == "--saves-importar" && i + 1 < argc) vmsImport = argv[++i];
        else if (a == "--saves-nome" && i + 1 < argc) vmsName = argv[++i];
        else if (a == "--gravar" && i + 1 < argc) recordPath = argv[++i];
        else if (a == "--estado" && i + 1 < argc) statePath = argv[++i];
        else if (a == "--estado-cada" && i + 1 < argc) stateEvery = std::strtoull(argv[++i], nullptr, 10);
        else if (a == "--reproduzir" && i + 1 < argc) replayPath = argv[++i];
        else {
            std::fprintf(stderr, "uso: HeadHunter [--data <pasta>] [--vblanks N] [--rtc <segundos Unix>] "
                                 "[--log <arquivo> --hash-every K] [--headless] [--arquivos legado|nativo] "
                                 "[--tempo legado|nativo|experimental] [--controles legado|nativo] [--saves legado|nativo] "
                                 "[--saves-pasta <pasta> | --saves-portatil] [--video legado|nativo] [--audio legado|nativo] [--render software|nativo] "
                                 "[--resolucao 480|720|960|1080|1440|2160] [--tela-cheia | --janela] [--com-vsync | --sem-vsync] "
                                 "[--idioma en|de|fr|es|pt-br|ru|ja|zh] [--mods <pasta>] [--gravar <arquivo> | --reproduzir <arquivo>] "
                                 "[--estado <arquivo> [--estado-cada K]] [--relatorios-pasta <pasta>]\n"
                                 "       HeadHunter [--saves-pasta <pasta> | --saves-portatil] --saves-exportar <pasta>\n"
                                 "       HeadHunter [--saves-pasta <pasta> | --saves-portatil] --saves-importar <arquivo.vms> "
                                 "[--saves-nome <NOME>]\n");
            return 2;
        }
    }
    if (!vmsExport.empty() || !vmsImport.empty()) {
        namespace ns = hh::native::saves;
        // precedencia: --saves-pasta > --saves-portatil > instalacao.toml > Documentos (revisao Codex HH18)
        if (opt.savesRoot.empty() && !savesPortable) {
            std::string warn;
            if (hh::native::install::read_config(exeDir(), &warn).saves == hh::native::install::SavesLocation::Portable)
                savesPortable = true;
            if (!warn.empty()) std::fprintf(stderr, "[saves] %s\n", warn.c_str());
        }
        const fs::path root = !opt.savesRoot.empty() ? opt.savesRoot : savesPortable ? exeDir() / "saves" : defaultSavesRoot();
        ns::FileStoreOptions so;
        so.log     = [](const std::string& m) { std::fprintf(stderr, "[saves] %s\n", m.c_str()); };
        auto store = ns::make_file_store(root, so);
        if (!vmsImport.empty()) {
            std::string n = vmsName.empty() ? vmsImport.filename().replace_extension().string() : vmsName;
            for (char& ch : n) ch = char(std::toupper(static_cast<unsigned char>(ch)));
            const ns::SaveError e = ns::valid_save_name(n) ? ns::import_vms(*store, 0, n, vmsImport) : ns::SaveError::BadName;
            std::printf(e == ns::SaveError::None ? "importado: %s -> %s\n" : "PARADA: %s -> %s: ", vmsImport.string().c_str(),
                        n.c_str());
            if (e != ns::SaveError::None) std::printf("%s\n", ns::save_error_name(e));
            return e == ns::SaveError::None ? 0 : 1;
        }
        std::vector<ns::SaveEntry> list;
        if (const ns::SaveError e = store->list(0, list); e != ns::SaveError::None) {
            std::printf("PARADA: %s: %s\n", root.string().c_str(), ns::save_error_name(e));
            return 1;
        }
        std::error_code ec;
        fs::create_directories(vmsExport, ec);
        int failed = 0;
        for (const auto& s : list) {
            const fs::path      out = vmsExport / (s.name + ".VMS");
            const ns::SaveError e   = ns::export_vms(*store, 0, s.name, out);
            if (e == ns::SaveError::None) std::printf("exportado: %s -> %s\n", s.name.c_str(), out.string().c_str());
            else std::printf("PARADA: %s: %s\n", s.name.c_str(), ns::save_error_name(e)), ++failed;
        }
        return failed ? 1 : 0;
    }
    try {
        const hh::InstallData inst = hh::resolve_install(opt.data);
        opt.filesManifest          = inst.manifest;
        opt.expectVersion          = hh::kInstallBootVersion;
        // o produto e o jogo inteiro: sem o disco 2 junto, a instalacao esta incompleta
        if (!inst.merged)
            throw std::runtime_error("a instalacao em " + opt.data.string() +
                                     " nao tem o disco 2 (falta arquivos.manifest). Refaca a instalacao com o Builder "
                                     "informando os dois discos.");
        // mods de recursos: mods\assets ao lado do executavel (opcional; mesma arvore de data\disc)
        if (opt.modsDir.empty()) opt.modsDir = exeDir() / "mods" / "assets";
    } catch (const std::exception& e) {
        std::printf("PARADA: %s\n", e.what());
        return 1;
    }
    // --headless (verificacao da instalacao pelo Builder e pela regressao): o mesmo executavel e
    // o mesmo nucleo, sem janela nem ritmo de tempo real; exige um limite de VBlanks.
    if (headless && !opt.vblankLimit) {
        std::fprintf(stderr, "--headless exige --vblanks\n");
        return 2;
    }
    TempSaves tempSaves;
    // HH15.1: tempo logico (--tempo experimental) padrao na janela (portao hh15_tempo); o --headless fica no estavel
    if (!headless && !timeSet) opt.time = hh::TimeProvider::Experimental;
    // HH16.0: gravacao so na janela, com os controles nativos e sem roteiro; reproducao no tempo logico, como a gravacao
    if (!recordPath.empty() || !replayPath.empty()) {
        const char* why = !recordPath.empty() && !replayPath.empty()   ? "--gravar e --reproduzir juntos"
                          : !recordPath.empty() && headless             ? "--gravar exige a janela (sem --headless)"
                          : std::getenv("HH_INPUT_SCRIPT")              ? "--gravar/--reproduzir com HH_INPUT_SCRIPT"
                          : opt.controls != hh::ControlsProvider::Native ? "--gravar/--reproduzir exigem --controles nativo"
                          // revisao Codex HH16.P1: a gravacao e a reproducao correm no mesmo tempo, sempre o logico
                          : timeSet && opt.time != hh::TimeProvider::Experimental
                              ? "--gravar/--reproduzir correm no tempo logico (--tempo experimental)"
                              : nullptr;
        if (why) {
            std::fprintf(stderr, "%s\n", why);
            return 2;
        }
        opt.time = hh::TimeProvider::Experimental;
    }
    // o --headless (verificacao do produto: o roteiro newgame_area1_nativo) usa os provedores nativos, com os saves num
    // cartao temporario (abaixo), sem audio no dispositivo e o render por software (verificacao sem depender da GPU)
    if (headless && !renderSet) opt.render = hh::RenderProvider::Software;  // HH13: verificacao sem depender da GPU
    if (opt.internalHeight != 480 && opt.render != hh::RenderProvider::Native) {
        std::fprintf(stderr, "[render] --resolucao so vale no render nativo (Vulkan): ignorada\n");
        opt.internalHeight = 480;
    }
    hh::VideoSettings video;  // graficos.toml (menu do jogo ou RecompLauncher); a linha de comando vence
    if (!headless) {
        std::string warn;
        video = hh::read_video_settings(exeDir(), &warn);
        if (!warn.empty()) std::fprintf(stderr, "[video] %s\n", warn.c_str());
        if (!fullscreenSet) fullscreen = video.fullscreen.value_or(false);
        if (!vsyncSet) vsync = video.vsync.value_or(true);
        if (!heightSet && opt.render == hh::RenderProvider::Native) opt.internalHeight = video.height.value_or(480);
    }
    // idioma do jogo: --idioma, senao o da gravacao reproduzida, senao idioma.toml (so com a janela)
    const bool languageSet = language.has_value();
    size_t     nextLanguage = language.value_or(0);
    if (!languageSet && !replayPath.empty()) {
        language = hh::recorded_language(readFile(replayPath.c_str()));
        if (!language) return std::fprintf(stderr, "a gravacao pede um idioma desconhecido\n"), 2;
        nextLanguage = *language;
    } else if (!languageSet && !headless) {
        std::string warn;
        language = hh::read_game_language(exeDir(), &warn);
        if (!warn.empty()) std::fprintf(stderr, "[idioma] %s\n", warn.c_str());
        nextLanguage = language.value_or(0);
    }
    const size_t languageIndex = language.value_or(0);
    opt.language               = hh::kGameLanguages[languageIndex].console;
    opt.translation            = hh::kGameLanguages[languageIndex].pack;
    if (language) opt.textLanguage = hh::language_tag(hh::kGameLanguages[languageIndex]);
    if (languageIndex) std::fprintf(stderr, "[idioma] textos do jogo: %s\n", hh::kGameLanguages[languageIndex].code);
    opt.videoAudio = !headless;  // HH12: audio dos filmes nativos so com a janela (headless: saida nula)
    opt.audioDevice = !headless;
    // modo portatil gravado pelo Recompiler (instalacao.toml ao lado do executavel; vale ao abrir o jogo direto)
    {
        std::string warn;
        const auto  ic = hh::native::install::read_config(exeDir(), &warn);
        if (!warn.empty()) std::fprintf(stderr, "[saves] %s\n", warn.c_str());
        if (ic.saves == hh::native::install::SavesLocation::Portable) savesPortable = true;
    }
    if (opt.saves == hh::SavesProvider::Native && opt.savesRoot.empty()) {
        if (savesPortable) opt.savesRoot = exeDir() / "saves";
        else if (headless) {
            tempSaves.dir = fs::temp_directory_path() / ("hh-saves-headless-" + std::to_string(_getpid()));
            std::error_code ec;
            fs::remove_all(tempSaves.dir, ec);
            opt.savesRoot = tempSaves.dir;
        } else opt.savesRoot = defaultSavesRoot();
    }
    std::FILE* log = nullptr;
    if (!logPath.empty()) {
        if (!hashEvery || !(log = std::fopen(logPath.c_str(), "w"))) {
            std::fprintf(stderr, "nao foi possivel gravar o log %s (exige --hash-every)\n", logPath.c_str());
            return 2;
        }
    }

    // F5: gravacao de diagnostico (bug_report.h). Relatorios ao lado dos saves: Documentos\DC-Recomp\Head Hunter\reports,
    // ou reports\ ao lado do executavel no modo portatil.
    std::unique_ptr<hh::diag::ReportWindow> report;
    if (!headless) {
        hh::diag::ReportWindow::Options ro;
        const fs::path base = savesPortable ? exeDir() : defaultSavesRoot().parent_path();
        ro.dir       = !reportsDir.empty() ? reportsDir : base / "reports";
        ro.shownDir  = reportsDir.empty() && base.filename() == L"Head Hunter" ? "Documents\\DC-Recomp\\Head Hunter\\reports" : "";
        ro.dialogs   = !opt.vblankLimit;  // execucao automatica: sem caixa de mensagem
        ro.about     = std::string("Versao: ") + HH_VERSION_TEXT + "\n";
        ro.about    += std::string("Render pedido: ") + (opt.render == hh::RenderProvider::Native ? "Vulkan" : "software") +
                       "; tempo: " + (opt.time == hh::TimeProvider::Experimental ? "logico" : "ciclos") +
                       "; saves: " + (savesPortable ? "portatil" : "padrao") + "\n";
        ro.about += "Opcoes:";
        for (int i = 1; i < argc; ++i) ro.about += std::string(" ") + argv[i];
        ro.about += argc > 1 ? "\n" : " nenhuma\n";
        ro.about += "Video: " + std::string(fullscreen ? "tela cheia" : "janela") + "; V-Sync " + (vsync ? "ligado" : "desligado") +
                    "; resolucao interna " + std::to_string(opt.internalHeight) +
                    "; idioma do jogo " + hh::kGameLanguages[languageIndex].code + "\n";
        report = std::make_unique<hh::diag::ReportWindow>(std::move(ro));
    }

    // Entrada. Nativo: InputSystem com o roteiro (espectador; ponte do runtime/input), nenhum
    // dispositivo no headless (controle presente e neutro) ou o teclado da janela + controles.
    // Legado: roteiro ou teclado da janela + XInput do runtime/input.
    hh::KeyEventInput*               keys = nullptr;
    std::unique_ptr<ni::InputSystem> input;
    const char*                      script = std::getenv("HH_INPUT_SCRIPT");
    if (!replayPath.empty()) script = replayPath.c_str();  // HH16.0: a reproducao e um roteiro por leitura
    // HH16.1: a gravacao fechada termina com "# fim da sessao, ultima leitura N"; a reproducao para na leitura seguinte,
    // no mesmo ponto da gravacao (a sessao acaba num VBlank qualquer, fora da grade dos hashes). Sem o comentario (a
    // sessao caiu), vale o --vblanks.
    std::optional<uint64_t> replayEnd;
    if (!replayPath.empty()) {
        static const std::string kFim = "# fim da sessao, ultima leitura ";
        std::istringstream       in(readFile(replayPath.c_str()));
        for (std::string l; std::getline(in, l);)
            if (l.rfind(kFim, 0) == 0) {
                char*          endp = nullptr;
                const uint64_t n    = std::strtoull(l.c_str() + kFim.size(), &endp, 10);
                if (endp != l.c_str() + kFim.size()) replayEnd = n;  // "ultima leitura 18446744073709551615" = nenhuma
            }
    }
    std::atomic<bool>     stop{false};
    std::atomic<bool>     replayDone{false};
    std::atomic<uint64_t> lastSample{UINT64_MAX};  // ultima leitura do controle (informada no fim, controles nativos)
    struct Recording {  // HH16.0: o arquivo da gravacao, fechado com o comentario de fim
        std::FILE*                                                    f = nullptr;
        std::unique_ptr<hh::transitional::input_bridge::ReadRecorder> rec;
        std::atomic<bool>                                             failed{false};  // E/S falhou (disco cheio...)
        // fecha com o comentario de fim; false se alguma escrita falhou (revisao Codex HH16.P1: nada silencioso)
        bool close() {
            if (rec) rec->comment("fim da sessao, ultima leitura " + std::to_string(rec->last_sample()));
            rec.reset();
            if (f && std::fclose(f) != 0) failed = true;
            f = nullptr;
            return !failed;
        }
        ~Recording() { close(); }
    } recording;
    struct StateLog {  // HH16.0: --estado, o hash da regiao de variaveis a cada K leituras do controle
        const uint32_t            kIni = 0x147B20, kFim = 0x32EF60;  // .data/.bss do 1ST_READ (deslocamento na RAM)
        std::FILE*                f     = nullptr;
        uint64_t                  every = 60;
        std::atomic<bool>         failed{false};
        void at(uint64_t sample) {  // na thread do jogo, no ponto de amostragem
            if (!f || sample % every) return;
            const hh::Sh4Context* c = hh::sh4_session_context();
            if (!c || !c->ram) return;
            uint64_t h = 1469598103934665603ull;  // FNV-1a em palavras de 64 bits
            for (uint32_t o = kIni; o < kFim; o += 8) {
                uint64_t w;
                std::memcpy(&w, c->ram + o, 8);
                h = (h ^ w) * 1099511628211ull;
            }
            if (std::fprintf(f, "estado %llu %016llx\n", (unsigned long long)sample, (unsigned long long)h) < 0 ||
                std::fflush(f) != 0)
                failed = true;
        }
        bool close() {
            if (f && std::fclose(f) != 0) failed = true;
            f = nullptr;
            return !failed;
        }
        ~StateLog() { close(); }
    } stateLog;
    if (!statePath.empty()) {
        if (!stateEvery || !(stateLog.f = std::fopen(statePath.c_str(), "w"))) {
            std::fprintf(stderr, "nao foi possivel gravar o estado %s (--estado-cada > 0)\n", statePath.c_str());
            return 2;
        }
        stateLog.every = stateEvery;
    }
    if (opt.controls == hh::ControlsProvider::Native) {
        try {
            if (script && *script) {
                input = std::make_unique<ni::InputSystem>();
                input->set_test_source(hh::transitional::input_bridge::from_runtime_source(
                    std::shared_ptr<hh::InputSource>(hh::make_scripted_input(readFile(script)))));
            } else if (headless) {
                input = std::make_unique<ni::InputSystem>();
            } else {
                input = std::make_unique<ni::InputSystem>(loadActionMap());
                if (input->map().options.backend == "xinput") input->enable_xinput();
                if (!recordPath.empty()) {
                    // nunca sobrescreve uma gravacao: criacao exclusiva ("x", C11), sem janela entre conferir e abrir
                    // (revisao Codex HH16.P1)
                    if (!(recording.f = std::fopen(recordPath.c_str(), "wx")))
                        throw std::runtime_error("a gravacao " + recordPath +
                                                 " ja existe ou nao pode ser criada (nunca e sobrescrita)");
                    std::FILE* f      = recording.f;
                    auto*      failed = &recording.failed;
                    recording.rec = std::make_unique<hh::transitional::input_bridge::ReadRecorder>([f, failed](const std::string& l) {
                        // uma queda nao perde o que ja foi gravado (fflush por linha); falha de E/S fica registrada
                        if (std::fputs((l + "\n").c_str(), f) < 0 || std::fflush(f) != 0) *failed = true;
                    });
                    recording.rec->comment("HH16.0 gravacao: indice = leitura do controle (porta A)");
                    if (const std::string l = hh::language_comment(languageIndex); !l.empty()) recording.rec->comment(l);
                    auto* rec = recording.rec.get();
                    input->set_filter([rec](const ni::SampleContext& ctx, const ni::ControllerState& s) {
                        return rec->filter(ctx.sample, s);
                    });
                } else {  // roteiro.txt do relatorio (F5): so observa, o jogo recebe o estado sem mudanca
                    input->set_filter([r = report.get()](const ni::SampleContext& ctx, const ni::ControllerState& s) {
                        r->observe(ctx.sample, s);
                        return s;
                    });
                }
            }
            // o estado e tirado no mesmo ponto na gravacao e na reproducao: uma vez por latch (revisao Codex HH16.P2;
            // a fonte de teste tambem e chamada pela sondagem de presenca, que o observador nao ve)
            input->set_latch_observer(
                [sl = &stateLog, end = replayEnd, &stop, &replayDone, &lastSample](const ni::SampleContext& ctx) {
                    lastSample = ctx.sample;
                    sl->at(ctx.sample);
                    if (end && ctx.sample > *end && !replayDone.exchange(true)) stop = true;  // fim da gravacao
                });
        } catch (const std::exception& e) {
            std::printf("PARADA: %s\n", e.what());
            return 1;
        }
        opt.input = input.get();
    } else if (script || headless) {
        hh::input_configure_from_env();
    } else {
        auto k = hh::make_key_event_input();
        keys   = k.get();
        std::vector<std::unique_ptr<hh::InputSource>> v;
        v.push_back(std::move(k));
        v.push_back(hh::make_xinput_input());
        hh::input_set_source(hh::make_combined_input(std::move(v)));
    }

    Shared            shared;
    std::string       presentError;  // falha de apresentacao (thread da janela)
    hh::PauseGate     pause;         // menu aberto: o jogo espera entre dois VBlanks
    opt.stop    = &stop;
    opt.onFrame = [&](const hh::HostFrame& f) {
        if (log && f.vblank % hashEvery == 0) {
            uint64_t h = 1469598103934665603ull;  // FNV-1a, como no hh-run
            for (uint32_t x : f.argb)
                for (int k = 0; k < 4; ++k) h = (h ^ ((x >> (8 * k)) & 0xFF)) * 1099511628211ull;
            std::fprintf(log, "quadro %llu: %ux%u hash %016llx\n", (unsigned long long)f.vblank, f.width, f.height,
                         (unsigned long long)h);
        }
        if (headless) return;
        report->on_frame(f);
        {
            std::lock_guard lk(shared.mu);
            shared.frame = f;
            ++shared.seq;
        }
        pause.wait();
    };

    hh::HostResult result;
    if (headless) {
        opt.realtime = false;
        result       = hh::host_run(opt);
    } else {
        if (!SDL_Init(SDL_INIT_VIDEO | (input ? SDL_INIT_GAMEPAD : 0))) {
            std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
            return 1;
        }
        auto windowFlags = [&] { return SDL_WINDOW_RESIZABLE | (fullscreen ? SDL_WINDOW_FULLSCREEN : 0); };
        SDL_Window*   win = nullptr;
        SDL_Renderer* ren = nullptr;
        auto          openSdl = [&] {  // a apresentacao de sempre: a imagem de 640x480 pelo SDL_Renderer
            win = SDL_CreateWindow("Head Hunter (Preview)", 1280, 960, windowFlags());
            ren = win ? SDL_CreateRenderer(win, nullptr) : nullptr;
            if (!ren || !SDL_SetRenderLogicalPresentation(ren, 640, 480, SDL_LOGICAL_PRESENTATION_LETTERBOX)) return false;
            SDL_SetRenderVSync(ren, vsync ? 1 : 0);  // sem vsync o quadro ainda aparece; nao e erro
            return true;
        };
        std::unique_ptr<hh::VulkanPresenter> direct;  // --resolucao acima de 480
        bool canUpscale = opt.render == hh::RenderProvider::Native;
        if (opt.internalHeight != 480) {
            std::string why;
            if (hh::vulkan_presenter_prepare(&why)) {
                win = SDL_CreateWindow("Head Hunter (Preview)", 1280, 960, windowFlags() | SDL_WINDOW_VULKAN);
                if (win) direct = hh::make_vulkan_presenter(win, &why);
                else why = SDL_GetError();
            }
            if (!direct) {
                std::fprintf(stderr, "[apresentacao] Vulkan direta indisponivel (%s): resolucao interna de 480\n", why.c_str());
                if (win) SDL_DestroyWindow(win), win = nullptr;
                opt.internalHeight = 480;
                canUpscale         = false;
            }
        }
        if (!direct && !openSdl()) {
            std::fprintf(stderr, "janela: %s\n", SDL_GetError());
            return 1;
        }

        report->attach(win, ren);

        bool running = true;
        // Menu do jogo. O que a linha de comando fixou muda so nesta execucao, sem gravar.
        auto saveVideo = [&](const hh::VideoSettings& v) {
            std::string err;
            return hh::save_video_settings(exeDir(), v, &err) ? std::string() : err;
        };
        hh::MenuWindow*         menuPtr = nullptr;
        hh::MenuWindow::Options mo;
        mo.actions.fullscreen = [&](bool on) -> std::string {
            if (!SDL_SetWindowFullscreen(win, on)) return SDL_GetError();
            menuPtr->menu().state.fullscreen = fullscreen = on;
            return fullscreenSet ? "" : saveVideo({.fullscreen = on});
        };
        mo.actions.vsync = [&](bool on) -> std::string {
            if (ren && !SDL_SetRenderVSync(ren, on ? 1 : 0)) return SDL_GetError();
            menuPtr->menu().state.vsync = vsync = on;  // a apresentacao direta le a cada quadro
            return vsyncSet ? "" : saveVideo({.vsync = on});
        };
        mo.actions.height = [&](uint32_t h) -> std::string {
            std::string err = saveVideo({.height = h});
            if (err.empty()) menuPtr->menu().state.nextHeight = h;
            return err;
        };
        mo.actions.language = [&](uint32_t i) -> std::string {
            std::string err;
            if (!hh::save_game_language(exeDir(), i, &err)) return err;
            menuPtr->menu().state.nextLanguage = i;
            return "";
        };
        mo.actions.controls = [&](const std::string& a, bool pad) {
            return input->map().controls_of(a, pad, pad ? input->active_gamepad_guid() : "");
        };
        mo.actions.rebind = [&](const std::string& a, const std::string& c, bool pad) {
            return editActionMap(*input, [&](std::string& text, std::string* err) {
                return ni::ActionMap::rebind(text, a, c, pad, pad ? input->active_gamepad_guid() : "", err);
            });
        };
        mo.actions.restore = [&](bool pad) {
            return editActionMap(*input, [&](std::string& text, std::string* err) {
                return ni::ActionMap::restore_defaults(text, pad, pad ? input->active_gamepad_guid() : "", err);
            });
        };
        mo.actions.quit = [&] { running = false; };
        mo.key_name     = keyName;
        auto inUse      = [&](const std::string& control, bool pad) {
            if (!input) return false;
            for (const std::string& a : ni::ActionMap::menu_actions(pad))
                for (const std::string& c : mo.actions.controls(a, pad))
                    if (c == control) return true;
            return false;
        };
        mo.key_in_use    = [&](const std::string& c) { return inUse(c, false); };
        mo.button_in_use = [&](const std::string& c) { return inUse(c, true); };
        mo.paused        = [&](bool on) {
            std::fprintf(stderr, "[menu] %s\n", on ? "aberto (jogo em pausa)" : "fechado");
            // o que estava apertado nao fica preso no jogo, e o botao que fechou o menu nao vira comando
            if (input) input->release_keyboard(), input->release_gamepad_buttons();
            else if (keys) keys->releaseAll();
            pause.set(on);
        };
        mo.language = language;  // o escolhido no jogo; sem escolha, o do sistema
        hh::MenuWindow menu(mo);  // copia: inUse usa mo.actions depois
        menuPtr      = &menu;
        menu.menu().state = {.fullscreen = fullscreen, .vsync = vsync, .height = opt.internalHeight,
                             .nextHeight = heightSet ? opt.internalHeight : video.height.value_or(480), .language = uint32_t(languageIndex), .nextLanguage = uint32_t(nextLanguage), .vulkan = canUpscale,
                             .remap = input && !(script && *script), .fullscreenForced = fullscreenSet,
                             .vsyncForced = vsyncSet, .heightForced = heightSet,
                             .languageForced = languageSet || !replayPath.empty()};
        menu.attach(win);

        std::atomic<bool> finished{false};
        std::thread       game([&] {
            result   = hh::host_run(opt);
            finished = true;  // limite, saida do jogo ou erro: a janela fecha
        });

        hh::HostFrame frame;         // o quadro que a janela mostra
        int           failures = 0;  // apresentacoes diretas seguidas que falharam
        SDL_Texture* tex = nullptr;
        uint32_t     tw = 0, th = 0;
        uint64_t     shown   = 0;
        bool         redraw  = true;
        while (running) {
            SDL_Event e;
            while (SDL_PollEvent(&e)) {
                if (e.type == SDL_EVENT_QUIT) running = false;
                // com o aviso do F5 na tela ha duas janelas: fechar a do jogo tem de bastar
                else if (e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && e.window.windowID == SDL_GetWindowID(win)) running = false;
                else if (report->key(e)) continue;  // F5: nunca chega ao jogo
                else if (menu.event(e)) continue;
                else if ((e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) && !e.key.repeat) {
                    if (const std::string n = keyName(e.key.key); !n.empty()) {
                        if (input) input->key(n, e.type == SDL_EVENT_KEY_DOWN);
                        else if (keys) keys->key(n, e.type == SDL_EVENT_KEY_DOWN);
                    }
                } else if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                    if (input) input->release_keyboard();
                    else if (keys) keys->releaseAll();
                } else if (e.type == SDL_EVENT_WINDOW_EXPOSED || e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
                    redraw = true;
                } else if (input) {
                    gamepadEvent(*input, e);
                }
            }
            menu.tick();
            bool fresh = false;
            {
                std::lock_guard lk(shared.mu);
                if (shared.seq != shown && shared.frame.width && shared.frame.height) {
                    std::swap(frame, shared.frame);  // a thread do jogo escreve o quadro inteiro de novo
                    shown = shared.seq, fresh = redraw = true;
                }
            }
            const bool drawn = vsync || redraw;
            if (!drawn) SDL_Delay(1);  // sem V-Sync so apresenta quadro novo ou janela mudada
            else if (direct) {
                if (direct->present(frame, shown, vsync)) failures = 0, redraw = false;
                else if (++failures >= 30) {  // nao voltou: a apresentacao SDL ate o fim da sessao
                    std::fprintf(stderr, "[apresentacao] Vulkan direta falhou: apresentacao SDL em 640x480\n");
                    direct.reset();
                    report->detach();  // o aviso do F5 e filho da janela que sai; o menu tambem
                    menu.detach();
                    SDL_DestroyWindow(win);
                    if (!openSdl()) presentError = std::string("janela: ") + SDL_GetError();
                    else report->attach(win, ren), menu.attach(win);
                    fresh = frame.width && frame.height, redraw = true;
                } else SDL_Delay(10);
            }
            if (!direct && presentError.empty() && (vsync || redraw)) {
                if (fresh) {
                    if (!tex || tw != frame.width || th != frame.height) {
                        if (tex) SDL_DestroyTexture(tex);
                        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                                int(frame.width), int(frame.height));
                        tw = frame.width, th = frame.height;
                    }
                    if (!tex || !SDL_UpdateTexture(tex, nullptr, frame.argb.data(), int(frame.width * 4)))
                        presentError = std::string("textura do quadro: ") + SDL_GetError();
                }
                SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
                if (!SDL_RenderClear(ren) || (tex && !SDL_RenderTexture(ren, tex, nullptr, nullptr)) ||
                    !SDL_RenderPresent(ren))
                    presentError = std::string("apresentacao: ") + SDL_GetError();
                redraw = false;
            }
            report->on_present(drawn);
            if (!presentError.empty() || finished.load()) running = false;
        }
        // janela fechada durante a gravacao: salva antes de esperar o jogo (que pode estar travado)
        if (!finished) report->end(presentError.empty() ? "a janela foi fechada" : "falha da janela", presentError);
        stop = true;  // o jogo para no proximo VBlank ou ponto de poll (hh_host)
        pause.set(false);
        game.join();
        report->end(result.end == hh::HostEnd::Error ? "o jogo parou com erro" : "o jogo terminou", result.error);
        if (tex) SDL_DestroyTexture(tex);
        if (direct) std::fputs(direct->stats().c_str(), stderr);
        direct.reset();  // antes da janela (a superficie e dela)
        menu.detach();
        if (ren) SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win);
        SDL_Quit();
    }
    if (log && std::fclose(log) != 0) presentError = "falha ao gravar o log " + logPath;
    if (!recording.close() && presentError.empty())  // HH16.0: a gravacao incompleta nunca passa por sessao valida
        presentError = "falha ao gravar a entrada em " + recordPath + " (gravacao incompleta)";
    if (!stateLog.close() && presentError.empty()) presentError = "falha ao gravar o estado em " + statePath;

    if (lastSample != UINT64_MAX)
        std::fprintf(stderr, "[entrada] ultima leitura %llu\n", (unsigned long long)lastSample.load());
    if (!presentError.empty()) {
        std::printf("PARADA: %s\n", presentError.c_str());
        return 1;
    }
    switch (result.end) {
    case hh::HostEnd::Limit: std::printf("ok: limite de VBlanks atingido (%llu)\n", (unsigned long long)result.vblanks); return 0;
    case hh::HostEnd::Stopped:
        if (replayDone)
            std::printf("fim da gravacao reproduzido: leitura %llu, VBlank %llu\n", (unsigned long long)*replayEnd,
                        (unsigned long long)result.vblanks);
        else std::printf("janela fechada no VBlank %llu\n", (unsigned long long)result.vblanks);
        return 0;
    case hh::HostEnd::GameExit: std::printf("o jogo pediu para sair (codigo %08X)\n", result.exitCode); return 3;
    default: std::printf("PARADA: %s\n", result.error.c_str()); return 1;
    }
}
