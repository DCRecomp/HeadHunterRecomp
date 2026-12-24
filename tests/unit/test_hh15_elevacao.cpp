// SPDX-License-Identifier: MIT
// HH15.10: a infraestrutura da elevacao (transitional/elevacao) sobre "geradas" de teste nos slots dos enderecos das
// elevadas: a instalacao recusa elevada sem slot; o modo ativo chama a elevada (resultado e custo do caminho original);
// as premissas do literal pool sao conferidas; o modo conferir aceita uma gerada equivalente e acusa, pelo motivo
// certo, a gerada que escreve a mais na RAM, que escreve outro valor, que custa outros ciclos ou outros back-edges, que
// devolve outro r0, que muda macl, e a elevada que chegaria sozinha a um atendimento; uma chamada em que a gerada e
// atendida so conta; um erro no meio do ensaio o encerra (diario desfeito, ensaio desligado).
#include "test.h"

#include "cpu/sh4_mem.h"
#include "cpu/sh4_runtime.h"
#include "elevacao.h"
#include "game/angulo.h"
#include "mods/mod_api.h"
#include "time_adapter.h"

#include <cstdio>
#include <cstring>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

namespace ev = hh::transitional::elevacao;
namespace ng = hh::native::game;

namespace {

constexpr uint32_t kAngulo = 0x8C06F62Cu, kGlobal = 0x8C073980u, kPalavra = 0x8C14B61Cu;
constexpr uint32_t kDado = 0x8C200000u;  // o angulo

struct Fatal : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// mutacao da "gerada" de teste
enum class Mut { Nenhuma, EscritaExtra, OutroValor, SoNaRam, Ciclos, Voltas, Retorno, Macl, SemVolta, SoNoBackEdge, RamNoBackEdge };
Mut g_mut = Mut::Nenhuma;

float lerf(hh::Sh4Context* c, uint32_t a) {
    const uint32_t u = hh::sh4_read32(c, a);
    float          f;
    std::memcpy(&f, &u, 4);
    return f;
}
void escf(hh::Sh4Context* c, uint32_t a, float f) {
    uint32_t u;
    std::memcpy(&u, &f, 4);
    hh::sh4_write32(c, a, u);
}

// back-edge da gerada de teste: o HH_POLL (a retomada e o caminho lento quando o contador pede)
void backEdge(hh::Sh4Context* c, uint32_t retomada) {
    if (g_mut == Mut::SemVolta) return;
    ++c->polls;
    // revisao Codex HH15.11b5: o angulo diferente na RAM so durante o back-edge (registradores e valor final iguais)
    const uint32_t p = c->r[3], salvo = g_mut == Mut::RamNoBackEdge ? hh::sh4_read32(c, p) : 0;
    if (g_mut == Mut::RamNoBackEdge) hh::sh4_write32(c, p, salvo ^ 0x00800000u);
    if (g_mut == Mut::SoNoBackEdge) c->r[3] ^= 1;  // um temporario diferente so no back-edge (restaurado depois)
    if (c->cycles >= c->next_event || c->polls >= c->next_poll) {
        c->pc = retomada;
        hh::sh4_poll_slow(c);
    }
    if (g_mut == Mut::RamNoBackEdge) hh::sh4_write32(c, p, salvo);
    if (g_mut == Mut::SoNoBackEdge) c->r[3] ^= 1;
}

// o que a gerada de 8C06F62C faz (custo, back-edges, o quadro de 4 bytes, escrita a cada volta, e os registradores de
// cada teste: r3 = p, r0 = a constante (mova), fr3 = ela, fr2 = o angulo lido), com as mutacoes
void gerada_angulo(hh::Sh4Context* c) {
    c->cycles += 4;
    c->r[15] -= 4;
    hh::sh4_write32(c, c->r[15], c->r[4]);
    const uint32_t p = c->r[4];
    c->r[3]          = p;
    auto teste       = [&](uint32_t k) {
        c->r[0] = k, c->fr[3] = hh::sh4_read32(c, k), c->fr[2] = hh::sh4_read32(c, p);
        return lerf(c, p);
    };
    auto corpo = [&](float sinal) {
        c->cycles += 6;
        c->r[0] = 0x8C06F670u, c->fr[3] = hh::sh4_read32(c, 0x8C06F670u);
        escf(c, p, lerf(c, p) + sinal * ng::kVolta);
        c->fr[2] = hh::sh4_read32(c, p);
        c->cycles += 6;
    };
    c->cycles += 6;
    while (teste(0x8C06F674u) < -ng::kPi) c->t = 1, backEdge(c, 0x8C06F634u), corpo(1);
    c->cycles += 8;
    while (teste(0x8C06F678u) > ng::kPi) c->t = 1, backEdge(c, 0x8C06F650u), corpo(-1);
    if (g_mut == Mut::OutroValor) escf(c, p, lerf(c, p) * 0.5f), c->fr[2] = hh::sh4_read32(c, p);  // mesmas voltas
    c->cycles += 3 + (g_mut == Mut::Ciclos ? 1 : 0);
    c->polls += g_mut == Mut::Voltas ? 1 : 0;
    if (g_mut == Mut::EscritaExtra) hh::sh4_write8(c, 0x8C300000u, 0x5A);
    if (g_mut == Mut::Macl) c->macl = 1;
    c->r[15] += 4;
    c->t = 0;
    if (g_mut == Mut::SoNaRam) escf(c, p, lerf(c, p) * 0.5f);  // outro valor so na RAM (fr2 ja fixado)
}

void gerada_global(hh::Sh4Context* c) {
    c->cycles += 4;
    c->r[3] = hh::sh4_read32(c, 0x8C07398Cu);
    c->r[0] = hh::sh4_read32(c, c->r[3]) + (g_mut == Mut::Retorno ? 1 : 0);
}

hh::Sh4Func g_slotAngulo = &gerada_angulo, g_slotGlobal = &gerada_global;

void outra(hh::Sh4Context*) {}  // a "gerada" das outras elevadas (nao chamadas aqui)

// slots para todas as elevadas (as duas primeiras com as geradas de teste); sem o da 8C073980, se pedido
void slots(bool comGlobal) {
    static std::vector<hh::Sh4Func>    fns(ev::lista().size(), &outra);
    static std::vector<hh::mods::Slot> s;
    s.clear();
    s.push_back({kAngulo, &g_slotAngulo, &gerada_angulo});
    if (comGlobal) s.push_back({kGlobal, &g_slotGlobal, &gerada_global});
    for (size_t i = 0; i < ev::lista().size(); ++i)
        if (ev::lista()[i].endereco != kAngulo && ev::lista()[i].endereco != kGlobal)
            s.push_back({ev::lista()[i].endereco, &fns[i], &outra});
    hh::mods::set_slots(s.data(), s.size());
}

struct Maquina {
    std::vector<uint8_t> ram = std::vector<uint8_t>(16u << 20);
    hh::Sh4Context       c{};
    Maquina() {
        c.ram        = ram.data();
        c.r[15]      = 0x8C800000u;
        c.next_event = UINT64_MAX, c.next_poll = UINT64_MAX;
        c.fpscr      = 0x00040001u;  // DN, RM para zero (o do jogo), PR = SZ = 0
        c.pr         = 0x8C010000u;
        // o literal pool que as elevadas supoem (as constantes do angulo conferidas a parte: 2pi, -pi, pi)
        for (const ev::Elevada& e : ev::lista())
            for (const ev::Premissa& p : e.premissas) hh::sh4_write32(&c, p.endereco, p.valor);
        HH_CHECK(hh::sh4_read32(&c, 0x8C06F670u) == 0x40C90FDBu && hh::sh4_read32(&c, 0x8C07398Cu) == kPalavra);
    }
    void angulo(float a) {
        escf(&c, kDado, a);
        c.r[4] = kDado;
        g_slotAngulo(&c);
    }
};

// true se `f` parou com o erro que contem `what`
bool fatal(const std::function<void()>& f, const char* what) {
    hh::sh4_set_fatal_handler([](hh::Sh4Context*, const char* w, uint32_t, uint32_t) { throw Fatal(w); });
    bool hit = false;
    try {
        f();
        std::printf("    sem erro (esperado: %s)\n", what);
    } catch (const Fatal& e) {
        hit = std::string(e.what()).find(what) != std::string::npos;
        if (!hit) std::printf("    erro: %s (esperado: %s)\n", e.what(), what);
    }
    hh::sh4_set_fatal_handler(nullptr);
    return hit;
}

bool throws(const std::function<void()>& f, const char* what) {
    try {
        f();
    } catch (const std::runtime_error& e) {
        return std::string(e.what()).find(what) != std::string::npos;
    }
    return false;
}

} // namespace

HH_TEST(hh15_elevacao_slot_e_modo_ativo) {
    HH_CHECK(ng::normalizar_angulo(4.0f) == 4.0f - ng::kVolta);
    HH_CHECK(ng::normalizar_angulo(-13.0f) == (-13.0f + ng::kVolta) + ng::kVolta);  // uma volta de cada vez
    hh::mods::reset();
    slots(false);
    HH_CHECK(throws([] { ev::install(ev::Modo::Ativo); }, "ler_global_8C14B61C nao e funcao gerada"));
    slots(true);
    ev::install(ev::Modo::Ativo);
    HH_CHECK(g_slotAngulo != &gerada_angulo && g_slotGlobal != &gerada_global);
    Maquina m;
    ev::verificar_premissas(&m.c);
    m.angulo(4.0f);  // uma volta subtraida
    HH_CHECK(lerf(&m.c, kDado) == 4.0f - ng::kVolta && m.c.cycles == 21 + 12 && m.c.polls == 1);
    m.angulo(1.0f);  // ja no intervalo: nada escrito, custo minimo
    HH_CHECK(lerf(&m.c, kDado) == 1.0f && m.c.cycles == 2 * 21 + 12 && m.c.polls == 1);
    hh::sh4_write32(&m.c, kPalavra, 0x12345678u);
    g_slotGlobal(&m.c);
    HH_CHECK(m.c.r[0] == 0x12345678u);
    m.c.fpscr |= hh::kFpscrPR;
    HH_CHECK(fatal([&] { m.angulo(4.0f); }, "FPU fora do contrato"));
    m.c.fpscr &= ~hh::kFpscrPR;
    hh::sh4_write32(&m.c, 0x8C06F674u, 0xC0490FDAu);  // o pool de outro executavel
    HH_CHECK(fatal([&] { ev::verificar_premissas(&m.c); }, "premissa de normalizar_angulo 8C06F62C diferente em 8C06F674"));
    ev::install(ev::Modo::Gerado);
    HH_CHECK(g_slotAngulo == &gerada_angulo && g_slotGlobal == &gerada_global);
    hh::mods::reset();
}

// HH15.11e: o memmove com um ponteiro fora da RAM principal volta para a gerada (o caso da rota: destino 0, a area 0
// pelo caminho de hardware); dentro da RAM a elevada copia. Antes da delegacao, a elevada parava com "escrita fora da RAM".
namespace {
constexpr uint32_t kMemmove = 0x8C12453Cu;
int                g_geradaMemmove = 0;
void gerada_memmove(hh::Sh4Context* c) { ++g_geradaMemmove, c->r[0] = c->r[4]; }
hh::Sh4Func g_slotMemmove = &gerada_memmove;
void slots_memmove() {
    static std::vector<hh::Sh4Func>    fns(ev::lista().size(), &outra);
    static std::vector<hh::mods::Slot> s;
    s.clear();
    s.push_back({kMemmove, &g_slotMemmove, &gerada_memmove});
    for (size_t i = 0; i < ev::lista().size(); ++i)
        if (ev::lista()[i].endereco != kMemmove) s.push_back({ev::lista()[i].endereco, &fns[i], &outra});
    hh::mods::set_slots(s.data(), s.size());
}
size_t indice(uint32_t endereco) {
    for (size_t i = 0; i < ev::lista().size(); ++i)
        if (ev::lista()[i].endereco == endereco) return i;
    return SIZE_MAX;
}
} // namespace

HH_TEST(hh15_elevacao_delegacao_fora_do_contrato) {
    hh::mods::reset();
    slots_memmove();
    ev::install(ev::Modo::Ativo);
    HH_CHECK(g_slotMemmove != &gerada_memmove);
    Maquina m;
    const uint32_t src = 0x8C300000u, dst = 0x8C310000u;
    for (uint32_t k = 0; k < 16; ++k) hh::sh4_write8(&m.c, src + k, uint8_t(0xA0 + k));
    auto chamar = [&](uint32_t d, uint32_t s, uint32_t n) {
        m.c.r[4] = d, m.c.r[5] = s, m.c.r[6] = n;
        g_slotMemmove(&m.c);
    };
    g_geradaMemmove = 0;
    chamar(dst, src, 16);  // dentro da RAM: a elevada
    HH_CHECK(g_geradaMemmove == 0 && hh::sh4_read8(&m.c, dst + 15) == 0xAF && m.c.r[0] == dst);
    const uint64_t ciclos = m.c.cycles;
    chamar(0, src, 16);  // destino na area 0: a gerada, sem nenhum efeito da elevada
    HH_CHECK(g_geradaMemmove == 1 && m.c.r[0] == 0 && m.c.cycles == ciclos);
    chamar(dst, 0x00001000u, 16);  // origem fora da RAM
    HH_CHECK(g_geradaMemmove == 2);
    chamar(dst, src, 0);  // n = 0 nao toca memoria: a elevada
    HH_CHECK(g_geradaMemmove == 2);
    // revisao Codex HH15.11e: um intervalo cujo fim da a volta nos 32 bits e cai na RAM (0x8CFFFFFF + 0xFF000001 =
    // 0x8C000000; a origem num espelho) sai da RAM no meio: a gerada
    const uint64_t antesVolta = m.c.cycles;
    chamar(0x8CFFFFFFu, 0x8DFFFFFFu, 0xFF000002u);
    HH_CHECK(g_geradaMemmove == 3 && m.c.cycles == antesVolta);
    // revisao Codex HH15.11e: destino sobre os empilhamentos de r11-r13: voltam os valores copiados, como na gerada
    {
        const uint32_t sp = m.c.r[15];
        hh::sh4_write32(&m.c, src, 0x11111111u), hh::sh4_write32(&m.c, src + 4, 0x22222222u);
        hh::sh4_write32(&m.c, src + 8, 0x33333333u);
        m.c.r[11] = 0xB11u, m.c.r[12] = 0xB12u, m.c.r[13] = 0xB13u;
        chamar(sp - 12, src, 12);
        HH_CHECK(g_geradaMemmove == 3 && m.c.r[15] == sp && m.c.r[0] == sp - 12);
        HH_CHECK(m.c.r[11] == 0x11111111u && m.c.r[12] == 0x22222222u && m.c.r[13] == 0x33333333u);
    }
    // conferir: a chamada delegada roda so a gerada, uma vez, e e contada a parte (sem conferencia)
    ev::install(ev::Modo::Conferir);
    const size_t i = indice(kMemmove);
    HH_CHECK(i != SIZE_MAX);
    chamar(0, src, 16);
    HH_CHECK(g_geradaMemmove == 4 && ev::stats(i).delegadas == 1 && ev::stats(i).conferidas == 0 &&
             ev::stats().delegadas == 1 && !ev::em_ensaio());
    HH_CHECK(ev::summary().find("delegadas 1") != std::string::npos);
    ev::install(ev::Modo::Gerado);
    hh::mods::reset();
}

// HH15.11f: a divisao sem sinal (8C123BEC) deixa o SR como o laco da gerada (div0u, 32 x rotcl/div1, rotcl): M = 0,
// T = 0 e Q = 1 - bit 0 do quociente (o strtol, de contrato completo, a chama); com divisor zero, T = 1 (o tst r0,r0 da
// entrada; revisao Codex HH15.11f) e M/Q intactos
namespace {
constexpr uint32_t kDividirSemSinal = 0x8C123BECu;
hh::Sh4Func        g_slotDividirSemSinal = &outra;
void slots_dividir_sem_sinal() {
    static std::vector<hh::Sh4Func>    fns(ev::lista().size(), &outra);
    static std::vector<hh::mods::Slot> s;
    s.clear();
    s.push_back({kDividirSemSinal, &g_slotDividirSemSinal, &outra});
    for (size_t i = 0; i < ev::lista().size(); ++i)
        if (ev::lista()[i].endereco != kDividirSemSinal) s.push_back({ev::lista()[i].endereco, &fns[i], &outra});
    hh::mods::set_slots(s.data(), s.size());
}
} // namespace

HH_TEST(hh15_elevacao_divisao_sem_sinal_sr) {
    hh::mods::reset();
    slots_dividir_sem_sinal();
    ev::install(ev::Modo::Ativo);
    HH_CHECK(g_slotDividirSemSinal != &outra);
    Maquina        m;
    constexpr uint32_t kMQ = hh::kSrM | hh::kSrQ;
    auto dividir = [&](uint32_t a, uint32_t b, uint32_t t, uint32_t mq) {
        m.c.r[1] = a, m.c.r[0] = b, m.c.t = t, m.c.sr = (m.c.sr & ~kMQ) | mq;
        g_slotDividirSemSinal(&m.c);
    };
    dividir(100, 7, 1, kMQ);  // q = 14, par: Q = 1
    HH_CHECK(m.c.r[0] == 14 && m.c.r[1] == 14 && m.c.t == 0 && (m.c.sr & kMQ) == hh::kSrQ);
    dividir(99, 9, 1, kMQ);  // q = 11, impar: Q = 0
    HH_CHECK(m.c.r[0] == 11 && m.c.t == 0 && (m.c.sr & kMQ) == 0);
    hh::sh4_write32(&m.c, 0x8C30FA50u, 0);
    dividir(5, 0, 0, kMQ);  // divisor zero
    HH_CHECK(m.c.r[0] == 0 && m.c.t == 1 && (m.c.sr & kMQ) == kMQ && hh::sh4_read32(&m.c, 0x8C30FA50u) == 0x44Eu);
    ev::install(ev::Modo::Gerado);
    hh::mods::reset();
}

HH_TEST(hh15_elevacao_conferir_acusa_cada_divergencia) {
    hh::mods::reset();
    slots(true);
    ev::install(ev::Modo::Conferir);
    Maquina m;
    g_mut = Mut::Nenhuma;
    m.angulo(-13.0f);  // duas voltas somadas
    m.angulo(9.0f);
    m.angulo(0.5f);
    g_slotGlobal(&m.c);
    HH_CHECK(ev::stats().chamadas == 4 && ev::stats().conferidas == 4 && ev::stats().completas == 4);
    HH_CHECK(ev::stats(0).conferidas == 3 && ev::stats(1).conferidas == 1);
    HH_CHECK(ev::stats().ramNasVoltas == 2 && ev::stats().semRamNasVoltas == 0);  // -13 e 9 tem back-edges; 0,5 nao
    HH_CHECK(lerf(&m.c, kDado) == 0.5f);  // a trajetoria e a da gerada
    const struct {
        Mut         mut;
        const char* motivo;
    } casos[] = {
        {Mut::EscritaExtra, "RAM (a gerada escreveu o que a elevada nao)"},
        {Mut::OutroValor, "fr2"},  // o valor final fica em fr2 (o contrato completo o acusa antes da escrita)
        {Mut::SoNaRam, "escrita da elevada"},
        {Mut::SoNoBackEdge, "r3 (back-edge 0)"},
        {Mut::RamNoBackEdge, "no back-edge 0"},
        {Mut::Ciclos, "ciclos"},
        {Mut::Voltas, "back-edges"},
        {Mut::Retorno, "retorno r0"},
        {Mut::Macl, "mach/macl"},
    };
    for (const auto& k : casos) {
        g_mut = k.mut;
        HH_CHECK(fatal([&] { k.mut == Mut::Retorno ? g_slotGlobal(&m.c) : m.angulo(9.0f); }, k.motivo));
    }
    // o atendimento: da gerada (o tick no back-edge) so conta; so da elevada e divergencia
    g_mut                = Mut::Nenhuma;
    const uint64_t antes = ev::stats().comAtendimento;
    m.c.next_poll        = m.c.polls + 1;
    m.angulo(9.0f);
    HH_CHECK(ev::stats().comAtendimento == antes + 1);
    g_mut         = Mut::SemVolta;
    m.c.next_poll = m.c.polls + 1;
    HH_CHECK(fatal([&] { m.angulo(9.0f); }, "atendimento (so a elevada"));
    m.c.next_poll = UINT64_MAX;
    // premissa alterada no meio da sessao (o jogo gravou no pool)
    g_mut = Mut::Nenhuma;
    hh::sh4_write32(&m.c, 0x8C07398Cu, 0x8C14B620u);
    HH_CHECK(fatal([&] { g_slotGlobal(&m.c); }, "premissa de ler_global_8C14B61C"));
    hh::sh4_write32(&m.c, 0x8C07398Cu, kPalavra);
    // erro no meio do ensaio: o ensaio termina, o angulo nao muda e a proxima chamada confere
    m.c.fpscr |= hh::kFpscrPR;
    HH_CHECK(fatal([&] { m.angulo(9.0f); }, "FPU fora do contrato"));
    HH_CHECK(!ev::em_ensaio() && lerf(&m.c, kDado) == 9.0f);
    m.c.fpscr &= ~hh::kFpscrPR;
    const uint64_t conferidas = ev::stats().conferidas;
    m.angulo(9.0f);
    HH_CHECK(ev::stats().conferidas == conferidas + 1);
    HH_CHECK(ev::summary().find("[elevacao] conferir: " + std::to_string(ev::lista().size()) + " funcoes") == 0 &&
             ev::summary().find("[elevacao]   8C073980 ler_global_8C14B61C: chamadas") != std::string::npos);
    ev::install(ev::Modo::Gerado);
    hh::mods::reset();
}

// Issue 10: a carga da Factory Area compara nomes (8C0DD3A4: strlen nos dois) dezenas de milhares de vezes sem esperar
// por nada, e o monitor de progresso parava o jogo. O trabalho do strlen nao conta; o laco que o chama conta.
namespace {
// `voltas` voltas de um laco que chama o strlen elevado com um texto de 40 bytes; o texto do erro, vazio se nao parou
std::string laco_de_nomes(uint64_t limite, uint64_t voltas, bool elevado, uint64_t* feitas = nullptr) {
    namespace ta = hh::transitional::time;
    constexpr uint32_t kTexto = 0x8C300000u, kLaco = 0x8C0193F8u, kVolta = 0x8C0DD3B6u;
    ta::Options        opt;
    opt.stall_units = limite, opt.experimental = true;
    ta::install(opt);
    std::string erro;
    {
        Maquina m;
        for (uint32_t i = 0; i < 40; ++i) hh::sh4_write8(&m.c, kTexto + i, 'a');
        hh::sh4_write8(&m.c, kTexto + 40, 0);
        hh::sh4_write16(&m.c, kVolta - 4, 0x430Bu);  // jsr @r3: a volta da chamada, para o texto da parada
        m.c.pr = kVolta;
        hh::sh4_set_session_context(&m.c);
        const auto f = ev::lista()[indice(0x8C1247E8u)].funcao;
        uint64_t   n = 0;
        try {
            for (; n < voltas; ++n) {
                m.c.r[4] = kTexto;
                if (elevado) {
                    f(&m.c);
                    HH_CHECK(m.c.r[0] == 40);
                } else
                    for (int i = 0; i < 40; ++i) ev::volta(&m.c, 0x8C1247ECu);  // o mesmo custo, sem o desconto
                ev::volta(&m.c, kLaco);
            }
        } catch (const std::runtime_error& e) {
            erro = e.what();
        }
        if (feitas) *feitas = n;
        HH_CHECK(m.c.polls >= n * 41);  // o desconto e so do monitor: os pontos de controle ficam iguais
        hh::sh4_set_session_context(nullptr);
    }
    ta::uninstall();
    return erro;
}
} // namespace

HH_TEST(hh15_strlen_nao_conta_como_falta_de_progresso) {
    // 4 100 000 pontos com limite de 1 000 000: 100 000 sao do laco, o resto e do strlen
    HH_CHECK(laco_de_nomes(1000000, 100000, true).empty());
    // negativo: o mesmo trabalho fora do strlen para
    HH_CHECK(laco_de_nomes(1000000, 100000, false).find("falta de progresso") != std::string::npos);
}

HH_TEST(hh15_laco_preso_que_chama_strlen_ainda_para) {
    uint64_t          n    = 0;
    const std::string erro = laco_de_nomes(1000000, UINT64_MAX, true, &n);
    HH_CHECK(erro.find("falta de progresso") != std::string::npos);
    HH_CHECK(n >= 999000 && n <= 1010000);  // para pelas voltas do proprio laco
    HH_CHECK(erro.find("Chamadas provaveis: 8C0DD3B6") != std::string::npos);
}
