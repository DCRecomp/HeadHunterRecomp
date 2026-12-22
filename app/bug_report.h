// SPDX-License-Identifier: MIT
// Gravacao de diagnostico do jogador (F5 na janela): F5 comeca, F5 de novo termina e salva um .zip na maquina do jogador.
// Inspirada no BugReport do Blue Stinger (app/main_sdl.cpp, MIT). Nada e enviado pela internet. Sem SDL aqui: a janela
// (hh_window.cpp) desenha o aviso e chama estas funcoes.
//
// O .zip (sem compressao) tem:
//   relatorio.txt  versao, maquina, opcoes, onde o jogo esta, contadores, resumo dos tempos e o motivo do fim
//   quadros.tsv    uma linha por VBlank: tempos, audio, render, filme (com os 10 s anteriores ao F5)
//   roteiro.txt    os botoes desde a abertura do jogo, no formato do --reproduzir
//   mensagens.txt  o que o jogo escreveu no log durante a gravacao
//   captura.bmp    o ultimo quadro exibido
// Os caminhos perdem o nome do usuario do Windows (sanitize). O save do jogador e os arquivos do jogo nao entram.
#pragma once
#include "hh_host.h"

#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace hh::diag {

// Um .zip valido so com entradas guardadas (metodo 0): {nome ASCII, conteudo}.
std::string make_zip(const std::vector<std::pair<std::string, std::string>>& files);

// Troca o nome do usuario por <usuario>: o componente depois de "\Users\" e qualquer componente de caminho igual a um dos
// `names` (pasta Documentos redirecionada). Sem diferenca de maiusculas; aceita as duas barras.
std::string sanitize(const std::string& text, const std::vector<std::string>& names);
// O nome do usuario e o da pasta do perfil, em UTF-8 e na pagina de codigo do Windows.
std::vector<std::string> user_names();

// Windows, processador, memoria e placas de video (com a versao do driver), uma linha por item.
std::string system_info();

class Recorder {
public:
    using Clock = std::function<uint64_t()>;  // milissegundos, sempre crescente
    static constexpr uint64_t kPrerollMs  = 10000;
    static constexpr size_t   kMaxSamples = 216000;  // 1 hora de VBlanks
    static constexpr size_t   kMaxRoute   = 8u << 20;

    explicit Recorder(Clock clock);

    // Thread do jogo, a cada VBlank.
    void on_frame(const HostFrame& f, const HostDiagnostics& d);
    // Thread do jogo: uma linha do roteiro (mudanca dos botoes).
    void route_line(const std::string& line);
    // Thread da janela, a cada apresentacao.
    void on_present();

    bool     active() const;
    uint64_t elapsed_ms() const;

    // Comeca: guarda os 10 s anteriores e passa a copiar o stderr para `messages` (vazio = sem copia).
    void start(const std::filesystem::path& messages = {});

    struct End {
        std::string reason;  // "F5", "o jogo parou"...
        std::string error;   // texto da PARADA, se houve
        std::string about;   // versao, maquina, opcoes (texto ja pronto)
        std::vector<std::string> users;  // user_names()
    };
    // Termina e grava HeadHunter-report-<data>-<hora>.zip em `dir`; devolve o caminho. Lanca std::runtime_error se falhar.
    std::filesystem::path finish(const std::filesystem::path& dir, const End& end);

private:
    struct Sample {
        uint64_t ms = 0, vblank = 0, reads = 0, renders = 0, draws = 0, vkFailures = 0;
        uint64_t audioQueued = 0, underruns = 0, dropped = 0, movieFrames = 0, movieSkipped = 0, files = 0;
        double   gpuMs = 0;
    };
    std::string frames_table(const std::vector<Sample>& v) const;
    std::string summary(const std::vector<Sample>& v, uint64_t now, const End& end) const;

    Clock              clock_;
    mutable std::mutex mu_;
    bool               active_ = false, truncated_ = false, routeTruncated_ = false;
    uint64_t           started_ = 0, lastPresent_ = 0;
    uint64_t           presents_ = 0, presentSlow_ = 0, presentWorst_ = 0, presentTotal_ = 0;
    std::deque<Sample>  ring_;
    std::vector<Sample> taken_;
    std::string         route_;
    HostFrame           frame_;
    HostDiagnostics     last_;

    // copia do stderr durante a gravacao: o stderr vai para um arquivo e, no fim, volta para onde ia, com o que foi escrito
    std::filesystem::path messages_;
    int                   savedErr_ = -1;
    std::string           stop_messages();
};

} // namespace hh::diag
