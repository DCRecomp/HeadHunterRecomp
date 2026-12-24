// SPDX-License-Identifier: MIT
// Derivado de recomp-BStinger transitional/time_adapter.h (MIT, Copyright (c) 2026 Blue Stinger
// Recompiled contributors; ver third_party/licenses/recomp-BStinger-LICENSE.txt).
#pragma once
// N2a (docs/N2-PLANO.md): provedor de tempo nativo do runtime (--tempo nativo).
//
// O relogio logico (native::time::LogicalClock) e as filas de eventos (EventQueue) passam a
// dizer quando VBlank-In/Out, fim de render, fim de DMA do Maple e os blocos de leitura do
// GD-ROM vencem; TMU, SPG_STATUS, MDST e o RTC leem o relogio. A entrega a CPU continua nos
// pontos de sempre (poll, acesso aos registradores, nivel IRL): o comportamento tem de ser o
// mesmo do provedor legado.
//
// Durante o N2a o progresso ainda e o contador de ciclos estimados: ele entra aqui so como
// instante de compatibilidade (um tick por ciclo, kCompatTicksPerField por campo) e nao
// aparece na API nativa. Dois dominios de entrega, como antes: o do Holly (Holly/PVR/Maple) e
// o do GD-ROM, cada um sincronizado nos seus pontos.
#include <array>
#include <cstdint>
#include <string>

namespace hh {
struct Sh4Context;
}

namespace hh::transitional::time {

struct Options {
    // HH_TIME_TRACE: cada entrega (tipo, instante devido, instante de entrega), para o
    // criterio A2. Vazio desliga.
    std::string trace;
    // HH_TEMPO_MUTACAO (so testes negativos; cada uma introduz um defeito que os portoes tem
    // de pegar): "perder_vblank_out" descarta os VBlank-Out; "atrasar_render" entrega o fim de
    // render um quantum depois; "ignorar_cancelamento" deixa na fila os eventos cancelados;
    // "deriva" atrasa cada VBlank-In 1 000 ticks a mais que o anterior; "relogio_degraus" faz
    // o relogio consultavel (TMU, SPG, MDST) andar em degraus de 1/8 de campo. N2b-0/1:
    // "perder_vblank_in" e "vblank_extra" (IRQ ausente/extra a cada 97 VBlank-In),
    // "fundir_vblank" (dois VBlank-In num atendimento), "render_perdido" (o 500o fim de render
    // nao chega: a espera de render vai ao timeout), "lento" (2 ms de host por VBlank) e
    // "sem_espera" (o monitor ignora a espera do VBlank do jogo). Vazio desliga.
    std::string mutation;
    // N2b-1 (modo sombra): HH_PROGRESS_TRACE grava inicio/avanco/fim de cada episodio de espera
    // e as faltas de progresso. Vazio desliga.
    std::string progress_trace;
    // D8: limite da janela de trabalho sem espera (pontos de controle); 0 = so mede. Em modo
    // sombra a falta de progresso so e registrada; nunca muda a execucao.
    uint64_t stall_units = 0;
    // N2b-2 (--tempo experimental, docs/N2b2-RELATORIO.md): o instante logico deixa de vir dos
    // ciclos estimados. Ele so anda quando o contexto corrente chega a um ponto de espera
    // declarado, e so ate o proximo evento real (fila do Holly e do GD-ROM; nas esperas que leem
    // o SPG, a proxima mudanca de linha). TMU, SPG, MDST e RTC leem esse instante (D7). Falta de
    // progresso e fila vazia numa espera sao erros com threads, PCs e pontos de espera.
    bool experimental = false;
};

// D8: limite padrao da janela de trabalho sem espera (pontos de controle). O N2b-1 calibrou em 64 000 000 so com a
// primeira area; a carga da Factory Area (FACTORYAREA.AHF) e a da corrida (RACE.AHF) sao trabalho legitimo que termina
// sozinho em 79 692 753 e 73 112 164 pontos, 3/4 deles no strlen da busca de nomes (8C0DD3A4), e paravam o jogo (issue
// 10). O strlen saiu da janela (TimeProvider::finite_work) e o limite cobre as cargas ainda nao medidas. Um laco preso
// passa por qualquer limite: o maior so adia o erro em um ou dois segundos.
constexpr uint64_t kDefaultStallUnits = 256000000;

// Instala o provedor nativo no runtime (antes de boot_prepare). Lanca std::invalid_argument
// para mutacao desconhecida ou trace que nao abre.
void install(const Options& opt);
// --tempo legado: o provedor legado do runtime, inteiro, com o contador de passos de jogo (game_steps) por cima. Nada
// mais muda; installed() continua false.
void install_legacy_steps();
// Volta ao provedor legado e fecha o trace.
void uninstall();
bool installed();

struct Stats {
    std::array<uint64_t, 8> delivered{};  // por native::time::EventKind
    uint64_t                posted = 0, cancelled = 0;
    uint64_t                clockRegressions = 0;  // instante de compatibilidade menor que o relogio
    uint64_t                vblankCollapsed  = 0;  // dois VBlank-In entregues no mesmo atendimento (B4)
    // Passos de jogo: saidas da espera do VBlank do jogo (HH09.1: endereco a identificar; no BS,
    // 8C064A2C), uma por volta do laco
    // principal. Indice dos roteiros de entrada portateis entre modos de tempo (gameplay
    // assistido): ao contrario das leituras do controle, nao conta as cargas.
    uint64_t gameSteps = 0;
};
Stats stats();
// N2b-1: resumo do monitor de progresso (esperas, decisoes, janelas, faltas de progresso).
std::string progress_summary();
// Passos de jogo ate agora (Stats::gameSteps, sem copiar as estatisticas); 0 sem provedor.
uint64_t game_steps();
// Diagnostico: chamado na thread do jogo a cada passo de jogo, na saida da espera do VBlank do
// jogo (ponto logico igual nos dois modos de tempo). nullptr desliga.
void set_step_observer(void (*fn)(uint64_t step, void* ctx), void* ctx);

// N2 (docs/N2-PLANO.md 11.1): o SH-4 parado dentro de uma chamada substituida enquanto o hardware trabalha (o DMA do
// download da musica para a RAM de som, medido no Flycast). Anda `ticks` (base de compatibilidade, um por ciclo a
// 200 MHz) atendendo os eventos no caminho, como o laco de espera gerado. No tempo experimental o instante logico anda o
// mesmo tempo, de evento em evento, com a entrega no caminho (e tempo de hardware, nao trabalho: D11 nao se aplica).
// Devolve true (esperou; no estavel e no legado pelos ciclos, no experimental pelo instante logico).
bool hardware_wait(Sh4Context* c, uint64_t ticks);

} // namespace hh::transitional::time
