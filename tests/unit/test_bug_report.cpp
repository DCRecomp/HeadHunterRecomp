// SPDX-License-Identifier: MIT
// Relatorio de diagnostico do jogador (F5, app/bug_report.h).
#include "bug_report.h"
#include "test.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>

namespace fs = std::filesystem;
using namespace hh::diag;

namespace {

uint32_t le(const std::string& s, size_t at, int n) {
    uint32_t v = 0;
    for (int i = 0; i < n; ++i) v |= uint32_t(uint8_t(s.at(at + size_t(i)))) << (8 * i);
    return v;
}

// CRC-32 bit a bit, separado da implementacao com tabela
uint32_t crc(const std::string& s) {
    uint32_t c = ~0u;
    for (unsigned char b : s) {
        c ^= b;
        for (int k = 0; k < 8; ++k) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0);
    }
    return ~c;
}

// Le pelo diretorio central, como os programas de zip; {} se algo nao confere.
std::map<std::string, std::string> unzip(const std::string& z) {
    std::map<std::string, std::string> m;
    if (z.size() < 22 || le(z, z.size() - 22, 4) != 0x06054B50) return {};
    const uint32_t n = le(z, z.size() - 12, 2);
    size_t         p = le(z, z.size() - 6, 4);
    if (p + le(z, z.size() - 10, 4) != z.size() - 22) return {};
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t size = le(z, p + 24, 4), len = le(z, p + 28, 2), at = le(z, p + 42, 4);
        const std::string name = z.substr(p + 46, len), data = z.substr(at + 30 + le(z, at + 26, 2) + le(z, at + 28, 2), size);
        if (le(z, p, 4) != 0x02014B50 || le(z, at, 4) != 0x04034B50 || le(z, p + 16, 4) != crc(data) ||
            le(z, at + 14, 4) != crc(data) || z.substr(at + 30, len) != name)
            return {};
        m[name] = data;
        p += 46 + len;
    }
    return m;
}

struct TempDir {
    fs::path p = fs::temp_directory_path() / "hh-test-bug-report";
    TempDir() { fs::remove_all(p); }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(p, ec);
    }
};

std::string slurp(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}

hh::HostFrame frame(uint64_t v) {
    hh::HostFrame f;
    f.width = 3, f.height = 2, f.vblank = v, f.reads = v * 2;
    f.argb.assign(6, 0xFF112233);
    return f;
}

size_t rows(const std::string& s) { return size_t(std::count(s.begin(), s.end(), '\n')) - 1; }

} // namespace

HH_TEST(report_zip_is_valid) {
    const auto m = unzip(make_zip({{"a.txt", "conteudo"}, {"vazio.txt", ""}, {"b.bin", std::string("\0\xFFz", 3)}}));
    HH_CHECK(m.size() == 3 && m.at("a.txt") == "conteudo" && m.at("vazio.txt").empty() && m.at("b.bin").size() == 3);
}

HH_TEST(report_hides_the_windows_user) {
    const std::vector<std::string> u = {"Ana Maria", "ana"};
    HH_CHECK(sanitize("C:\\Users\\bob\\x.txt", u) == "C:\\Users\\<usuario>\\x.txt");
    HH_CHECK(sanitize("c:/users/Bob Lee/x", u) == "c:/users/<usuario>/x");
    HH_CHECK(sanitize("\"C:\\\\Users\\\\bob\\\\x\"", u) == "\"C:\\\\Users\\\\<usuario>\\\\x\"");
    HH_CHECK(sanitize("abre D:\\Docs\\ANA\\s e D:\\Ana Maria\\t", u) == "abre D:\\Docs\\<usuario>\\s e D:\\<usuario>\\t");
    HH_CHECK(sanitize("em C:\\Users\\Ana Maria falhou", u) == "em C:\\Users\\<usuario> falhou");
    HH_CHECK(sanitize("D:\\banana\\anabela\\x ana", u) == "D:\\banana\\anabela\\x ana");  // so o componente inteiro
}

HH_TEST(report_keeps_ten_seconds_before_and_the_cause) {
    TempDir  t;
    uint64_t now = 0;
    Recorder r([&] { return now; });
    hh::HostDiagnostics d;
    d.recentFiles = {"STAGE/TUNEL.BIN"}, d.disc = 1, d.padReads = 777;
    uint64_t v = 0;
    for (; now < 20000; now += 20) r.on_frame(frame(++v), d);  // 20 s antes do F5
    r.route_line("0 A");
    r.start(t.p.parent_path() / "hh-test-bug-report-msg.txt");
    HH_CHECK(r.active());
    std::fprintf(stderr, "aviso em C:\\Users\\bob\\jogo\n");
    for (int i = 0; i < 50; ++i, now += 20) r.on_frame(frame(++v), d);
    now += 5000;  // o jogo travou por 5 s
    HH_CHECK(r.elapsed_ms() == 6000);
    Recorder::End e;
    e.reason = "F5", e.about = "Versao: teste\nOpcoes: --data C:\\Users\\bob\\data\n";
    const fs::path out = r.finish(t.p, e);
    HH_CHECK(!r.active() && out.extension() == ".zip" && out.filename().string().rfind("HeadHunter-report-", 0) == 0);
    const auto m = unzip(slurp(out));
    HH_CHECK(m.size() == 5);
    if (m.size() != 5) return;
    const std::string &q = m.at("quadros.tsv"), &s = m.at("relatorio.txt");
    HH_CHECK(rows(q) >= 549 && rows(q) <= 551);  // 500 de antes + 50
    HH_CHECK(s.find("O JOGO NAO AVANCA") != std::string::npos && s.find("STAGE/TUNEL.BIN") != std::string::npos);
    HH_CHECK(s.find("leitura do controle 777") != std::string::npos);  // com o controle nativo HostFrame::reads fica em 0
    HH_CHECK(s.find("bob") == std::string::npos && m.at("mensagens.txt") == "aviso em C:\\Users\\<usuario>\\jogo\n");
    HH_CHECK(m.at("roteiro.txt") == "0 A\n" && m.at("captura.bmp").size() == 54 + 24 && m.at("captura.bmp")[54] == 0x33);
    for (const auto& f : fs::directory_iterator(t.p)) HH_CHECK(f.path().extension() == ".zip");  // sem .tmp

    // outra gravacao no mesmo segundo nao sobrescreve; o fim por erro leva a mensagem da parada
    r.start();
    r.on_frame(frame(++v), d);
    e.reason = "o jogo parou com erro", e.error = "render sem suporte em PC=8C16C86E";
    const fs::path two = r.finish(t.p, e);
    HH_CHECK(two != out && fs::exists(out));
    const std::string s2 = unzip(slurp(two))["relatorio.txt"];
    HH_CHECK(s2.find("PARADA: render sem suporte em PC=8C16C86E") != std::string::npos && s2.find("NAO AVANCA") == std::string::npos);
}

HH_TEST(report_failure_is_explicit) {
    TempDir t;
    fs::create_directories(t.p);
    std::ofstream(t.p / "arquivo") << "x";
    Recorder r([] { return uint64_t(1); });
    bool     idle = false, blocked = false;
    try {
        r.finish(t.p, {});
    } catch (const std::exception&) { idle = true; }
    r.start();
    try {
        r.finish(t.p / "arquivo" / "sub", {});
    } catch (const std::exception&) { blocked = true; }
    HH_CHECK(idle && blocked && !r.active());
}
