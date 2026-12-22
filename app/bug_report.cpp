// SPDX-License-Identifier: MIT
#include "bug_report.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <cwchar>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace fs = std::filesystem;

namespace hh::diag {
namespace {

uint32_t crc32(const std::string& s) {
    static const auto table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    uint32_t c = 0xFFFFFFFFu;
    for (unsigned char b : s) c = table[(c ^ b) & 0xFF] ^ (c >> 8);
    return ~c;
}

void put(std::string& o, uint32_t v, int bytes) {
    for (int i = 0; i < bytes; ++i) o += char(v >> (8 * i));
}

std::tm local_now() {
    const std::time_t t = std::time(nullptr);
    std::tm           tm{};
    localtime_s(&tm, &t);
    return tm;
}

std::string narrow(const wchar_t* w, UINT page) {
    const int n = WideCharToMultiByte(page, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string s(size_t(n), '\0');
    WideCharToMultiByte(page, 0, w, -1, s.data(), n, nullptr, nullptr);
    s.resize(size_t(n) - 1);
    return s;
}

bool same_ascii(char a, char b) {
    auto low = [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; };
    return low(a) == low(b);
}

std::string bmp(const std::vector<uint32_t>& argb, uint32_t w, uint32_t h) {
    if (!w || !h || argb.size() < size_t(w) * h) return {};
    const uint32_t row = (w * 3 + 3) & ~3u, size = row * h;
    std::string    o = "BM";
    put(o, 54 + size, 4), put(o, 0, 4), put(o, 54, 4);
    put(o, 40, 4), put(o, w, 4), put(o, h, 4), put(o, 1, 2), put(o, 24, 2), put(o, 0, 4), put(o, size, 4);
    put(o, 2835, 4), put(o, 2835, 4), put(o, 0, 4), put(o, 0, 4);
    o.reserve(o.size() + size);
    for (uint32_t y = h; y-- > 0;) {
        for (uint32_t x = 0; x < w; ++x) put(o, argb[size_t(y) * w + x], 3);
        for (uint32_t x = w * 3; x < row; ++x) o += '\0';
    }
    return o;
}

template <class... A>
std::string line(const char* f, A... a) {
    char b[512];
    std::snprintf(b, sizeof b, f, a...);
    return b;
}
using ull = unsigned long long;

} // namespace

std::string make_zip(const std::vector<std::pair<std::string, std::string>>& files) {
    const std::tm  tm   = local_now();
    const uint32_t time = uint32_t(tm.tm_hour << 11 | tm.tm_min << 5 | tm.tm_sec / 2);
    const uint32_t date = uint32_t((tm.tm_year - 80) << 9 | (tm.tm_mon + 1) << 5 | tm.tm_mday);
    std::string    out, dir;
    for (const auto& [name, data] : files) {
        const uint32_t at = uint32_t(out.size()), crc = crc32(data), size = uint32_t(data.size());
        std::string    h;  // campos comuns ao cabecalho local e ao central
        put(h, 20, 2), put(h, 0, 2), put(h, 0, 2), put(h, time, 2), put(h, date, 2);
        put(h, crc, 4), put(h, size, 4), put(h, size, 4), put(h, uint32_t(name.size()), 2), put(h, 0, 2);
        put(out, 0x04034B50, 4), out += h, out += name, out += data;
        put(dir, 0x02014B50, 4), put(dir, 20, 2), dir += h;
        put(dir, 0, 2), put(dir, 0, 2), put(dir, 0, 2), put(dir, 0, 4), put(dir, at, 4), dir += name;
    }
    const uint32_t at = uint32_t(out.size()), n = uint32_t(files.size());
    out += dir;
    put(out, 0x06054B50, 4), put(out, 0, 2), put(out, 0, 2), put(out, n, 2), put(out, n, 2);
    put(out, uint32_t(dir.size()), 4), put(out, at, 4), put(out, 0, 2);
    return out;
}

std::string sanitize(const std::string& text, const std::vector<std::string>& names) {
    static const std::string kUser = "<usuario>", kUsers = "users";
    auto        slash = [](char c) { return c == '\\' || c == '/'; };
    auto        end   = [&](char c) { return slash(c) || c == '"' || c == '\n' || c == '\r' || c == '\t'; };
    std::string out;
    bool        afterUsers = false;
    for (size_t i = 0; i < text.size();) {
        out += text[i];
        if (!slash(text[i++])) continue;
        while (i < text.size() && slash(text[i])) out += text[i++];  // barras dobradas
        size_t j = i;
        while (j < text.size() && !end(text[j])) ++j;
        auto starts = [&](const std::string& n) {
            return !n.empty() && i + n.size() <= text.size() &&
                   std::equal(n.begin(), n.end(), text.begin() + ptrdiff_t(i), same_ascii);
        };
        if (afterUsers) {
            // um nome pode ter espaco; so vai ate a barra se houver uma (senao, ate o primeiro espaco)
            if (j >= text.size() || !slash(text[j])) {
                const size_t sp = text.find(' ', i);
                j               = std::min(j, sp);
            }
            for (const std::string& n : names)
                if (starts(n)) j = std::max(std::min(j, text.size()), i + n.size());
            out += kUser, i = j, afterUsers = false;
            continue;
        }
        for (const std::string& n : names)
            if (starts(n)) {
                const size_t k = i + n.size();
                if (k >= text.size() || end(text[k]) || std::strchr(" :,;)'", text[k])) {
                    out += kUser, i = k;
                    break;
                }
            }
        afterUsers = j - i == kUsers.size() && starts(kUsers);
    }
    return out;
}

std::vector<std::string> user_names() {
    std::vector<std::string> v;
    auto add = [&](const std::wstring& w) {
        for (UINT page : {UINT(CP_UTF8), UINT(CP_ACP)})
            if (std::string s = narrow(w.c_str(), page); !s.empty() && std::find(v.begin(), v.end(), s) == v.end())
                v.push_back(std::move(s));
    };
    wchar_t b[1024];
    DWORD   n = 1024;
    if (GetUserNameW(b, &n)) add(b);
    n = GetEnvironmentVariableW(L"USERPROFILE", b, 1024);
    if (n && n < 1024) add(fs::path(b).filename().wstring());
    // o nome mais longo primeiro: "ana" nao pode cortar "ana maria"
    std::sort(v.begin(), v.end(), [](const std::string& a, const std::string& c) { return a.size() > c.size(); });
    return v;
}

std::string system_info() {
    std::string o;
    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    OSVERSIONINFOW v{};
    v.dwOSVersionInfoSize = sizeof v;
    if (HMODULE nt = GetModuleHandleW(L"ntdll.dll"))
        if (auto f = reinterpret_cast<RtlGetVersionFn>(reinterpret_cast<void*>(GetProcAddress(nt, "RtlGetVersion")))) f(&v);
    o += line("Windows: %lu.%lu build %lu%s\n", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber,
              v.dwBuildNumber >= 22000 ? " (Windows 11)" : "");
    wchar_t cpu[256] = L"?";
    DWORD   n        = sizeof cpu;
    RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString",
                 RRF_RT_REG_SZ, nullptr, cpu, &n);
    while (n > 2 * sizeof(wchar_t) && cpu[n / sizeof(wchar_t) - 2] == L' ') cpu[n / sizeof(wchar_t) - 2] = 0, n -= sizeof(wchar_t);
    o += line("Processador: %s, %lu processadores logicos\n", narrow(cpu, CP_UTF8).c_str(), GetActiveProcessorCount(ALL_PROCESSOR_GROUPS));
    MEMORYSTATUSEX m{};
    m.dwLength = sizeof m;
    if (GlobalMemoryStatusEx(&m))
        o += line("Memoria: %llu MB, livre %llu MB\n", ull(m.ullTotalPhys >> 20), ull(m.ullAvailPhys >> 20));
    // placas de video pelo registro (classe Display do Windows): sem importar o DXGI no produto
    for (int i = 0; i < 16; ++i) {
        wchar_t key[128], name[256] = L"", driver[64] = L"?";
        std::swprintf(key, 128, L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}\\%04d", i);
        uint64_t mem = 0;
        n            = sizeof name;
        if (RegGetValueW(HKEY_LOCAL_MACHINE, key, L"DriverDesc", RRF_RT_REG_SZ, nullptr, name, &n) != ERROR_SUCCESS) continue;
        n = sizeof driver;
        RegGetValueW(HKEY_LOCAL_MACHINE, key, L"DriverVersion", RRF_RT_REG_SZ, nullptr, driver, &n);
        n = sizeof mem;
        RegGetValueW(HKEY_LOCAL_MACHINE, key, L"HardwareInformation.qwMemorySize", RRF_RT_REG_QWORD, nullptr, &mem, &n);
        o += line("Placa de video instalada: %s, %llu MB, driver %s\n", narrow(name, CP_UTF8).c_str(), ull(mem >> 20),
                  narrow(driver, CP_UTF8).c_str());
    }
    return o;
}

Recorder::Recorder(Clock clock) : clock_(std::move(clock)) {}

void Recorder::on_frame(const HostFrame& f, const HostDiagnostics& d) {
    const uint64_t  now = clock_();
    std::lock_guard lk(mu_);
    Sample s;
    s.ms = now, s.vblank = f.vblank, s.reads = d.padReads;
    s.renders = d.renders, s.draws = d.draws, s.vkFailures = d.vkFailures, s.gpuMs = d.gpuMsTotal;
    s.audioQueued = d.audioQueued, s.underruns = d.audioUnderruns, s.dropped = d.audioDropped;
    s.movieFrames = d.movieFrames, s.movieSkipped = d.movieSkipped, s.files = d.filesOpened;
    if (active_) {
        if (taken_.size() < kMaxSamples) taken_.push_back(s);
        else truncated_ = true;
        frame_ = f;
    }
    while (!ring_.empty() && now - ring_.front().ms > kPrerollMs) ring_.pop_front();
    ring_.push_back(s);
    std::string kept = std::move(last_.summaries);
    last_            = d;
    if (last_.summaries.empty()) last_.summaries = std::move(kept);
}

void Recorder::route_line(const std::string& l) {
    std::lock_guard lk(mu_);
    if (route_.size() + l.size() < kMaxRoute) route_ += l + "\n";
    else routeTruncated_ = true;
}

void Recorder::on_present() {
    const uint64_t  now = clock_();
    std::lock_guard lk(mu_);
    if (active_ && lastPresent_) {
        const uint64_t d = now - lastPresent_;
        ++presents_, presentTotal_ += d, presentWorst_ = std::max(presentWorst_, d);
        if (d > 50) ++presentSlow_;
    }
    lastPresent_ = now;
}

bool Recorder::active() const {
    std::lock_guard lk(mu_);
    return active_;
}

uint64_t Recorder::elapsed_ms() const {
    const uint64_t  now = clock_();
    std::lock_guard lk(mu_);
    return active_ ? now - started_ : 0;
}

void Recorder::start(const fs::path& messages) {
    std::lock_guard lk(mu_);
    if (active_) return;
    started_ = clock_();
    taken_.assign(ring_.begin(), ring_.end());
    presents_ = presentSlow_ = presentWorst_ = presentTotal_ = 0;
    truncated_ = false, active_ = true;
    if (messages.empty()) return;
    // programa de janela aberto pelo Explorer: o stderr nao tem descritor; ganha um (para NUL) e passa a valer
    std::FILE* ignored = nullptr;
    if (_fileno(stderr) < 0 && freopen_s(&ignored, "NUL", "w", stderr) != 0) return;
    std::fflush(stderr);
    int fd = -1;
    if (_wsopen_s(&fd, messages.c_str(), _O_WRONLY | _O_CREAT | _O_TRUNC | _O_BINARY, _SH_DENYNO, _S_IREAD | _S_IWRITE) != 0) return;
    savedErr_ = _dup(_fileno(stderr));
    if (savedErr_ < 0 || _dup2(fd, _fileno(stderr)) != 0) {
        if (savedErr_ >= 0) _close(savedErr_);
        savedErr_ = -1;
    } else messages_ = messages;
    _close(fd);
}

std::string Recorder::stop_messages() {
    if (savedErr_ < 0) return {};
    std::fflush(stderr);
    _dup2(savedErr_, _fileno(stderr));
    _close(savedErr_);
    savedErr_ = -1;
    std::string text;
    {
        std::ifstream in(messages_, std::ios::binary);
        text.assign(std::istreambuf_iterator<char>(in), {});
    }
    std::error_code ec;
    fs::remove(messages_, ec);
    messages_.clear();
    std::fwrite(text.data(), 1, text.size(), stderr);  // o log de sempre continua completo
    return text;
}

std::string Recorder::frames_table(const std::vector<Sample>& v) const {
    std::string o = "ms\tvblank\tintervalo_ms\tleitura\trenders\tdesenhos\tgpu_ms\tfalhas_vulkan\taudio_na_fila\t"
                    "faltas_audio\taudio_descartado\tquadros_filme\tfilme_pulados\tarquivos_abertos\n";
    o.reserve(v.size() * 80);
    for (size_t i = 0; i < v.size(); ++i) {
        const Sample &s = v[i], &p = v[i ? i - 1 : 0];
        o += line("%lld\t%llu\t%llu\t%llu\t%llu\t%llu\t%.2f\t%llu\t%llu\t%llu\t%llu\t%llu\t%llu\t%llu\n",
                  (long long)(s.ms - started_), ull(s.vblank), ull(s.ms - p.ms), ull(s.reads), ull(s.renders - p.renders),
                  ull(s.draws - p.draws), s.gpuMs - p.gpuMs, ull(s.vkFailures), ull(s.audioQueued), ull(s.underruns),
                  ull(s.dropped), ull(s.movieFrames), ull(s.movieSkipped), ull(s.files));
    }
    return o;
}

std::string Recorder::summary(const std::vector<Sample>& v, uint64_t now, const End& end) const {
    std::string o = "Head Hunter Recompiled: gravacao de diagnostico\n\n[fim]\n";
    o += "Motivo: " + end.reason + "\n";
    if (!end.error.empty()) o += "PARADA: " + end.error + "\n";
    o += line("Duracao: %.1f s depois do F5, mais ate 10 s de antes\n", double(now - started_) / 1000);
    o += line("Limites: quadros %s, roteiro %s\n\n[ambiente]\n", truncated_ ? "CORTADOS em 1 hora" : "completos",
              routeTruncated_ ? "CORTADO em 8 MB" : "completo");
    o += end.about;
    o += "\n[onde o jogo esta]\n";
    if (v.empty()) o += "nenhum VBlank: o jogo nao chegou a mostrar um quadro\n";
    else {
        o += line("VBlank %llu, leitura do controle %llu, disco %d\n", ull(v.back().vblank), ull(v.back().reads), last_.disc);
        const uint64_t idle = now - v.back().ms;
        o += line("Ultimo VBlank ha %llu ms%s\n", ull(idle), idle > 1000 && end.error.empty() ? "  <== O JOGO NAO AVANCA" : "");
    }
    o += "Ultimo filme: " + (last_.movie.empty() ? std::string("nenhum") : last_.movie) +
         line(" (abertos %llu, ausentes %llu, erros %llu)\n", ull(last_.movieOpens), ull(last_.movieAbsent), ull(last_.movieErrors));
    o += "Ultimos arquivos abertos, do mais antigo ao mais novo:\n";
    for (const std::string& f : last_.recentFiles) o += "  " + f + "\n";

    o += "\n[tempos na gravacao]\n";
    uint64_t worst = 0, worstAt = 0, slow = 0, total = 0, n = 0;
    for (size_t i = 1; i < v.size(); ++i) {
        const uint64_t d = v[i].ms - v[i - 1].ms;
        ++n, total += d, slow += d > 33;
        if (d > worst) worst = d, worstAt = v[i].vblank;
    }
    if (n)
        o += line("Jogo: %.2f VBlanks/s (o certo e 59.94), pior intervalo %llu ms no VBlank %llu, acima de 33 ms: %llu de %llu\n",
                  total ? 1000.0 * double(n) / double(total) : 0.0, ull(worst), ull(worstAt), ull(slow), ull(n));
    if (presents_)
        o += line("Janela: %llu apresentacoes, media %.2f ms, pior %llu ms, acima de 50 ms: %llu\n", ull(presents_),
                  double(presentTotal_) / double(presents_), ull(presentWorst_), ull(presentSlow_));
    if (v.size() > 1) {
        const Sample &a = v.front(), &b = v.back();
        const uint64_t r = b.renders - a.renders;
        o += line("Render: %llu quadros 3D, GPU media %.2f ms, falhas do Vulkan %llu\n", ull(r),
                  r ? (b.gpuMs - a.gpuMs) / double(r) : 0.0, ull(b.vkFailures - a.vkFailures));
        o += line("Audio: %llu faltas, %llu blocos descartados\n", ull(b.underruns - a.underruns), ull(b.dropped - a.dropped));
        o += line("Filmes: %llu quadros, %llu pulados\n", ull(b.movieFrames - a.movieFrames), ull(b.movieSkipped - a.movieSkipped));
    }
    o += "\n[desde a abertura do jogo]\n";
    o += "Placa em uso: " + (last_.vkDevice.empty() ? std::string("render por software") : last_.vkDevice) + "\n";
    if (!last_.renderError.empty()) o += "Erro do render: " + last_.renderError + "\n";
    o += line("Audio: faltas %llu, descartados %llu, reaberturas %llu, erros de escrita %llu%s\n", ull(last_.audioUnderruns),
              ull(last_.audioDropped), ull(last_.audioReopens), ull(last_.audioWriteErrors), last_.audioLost ? ", DISPOSITIVO PERDIDO" : "");
    return o + last_.summaries;
}

fs::path Recorder::finish(const fs::path& dir, const End& end) {
    std::vector<Sample> taken;
    std::string         report, route;
    HostFrame           frame;
    const std::string   messages = stop_messages();
    {
        const uint64_t  now = clock_();
        std::lock_guard lk(mu_);
        if (!active_) throw std::runtime_error("nao ha gravacao em andamento");
        active_ = false;
        taken.swap(taken_);
        std::swap(frame, frame_);
        report = summary(taken, now, end);
        route  = route_;
    }
    std::vector<std::pair<std::string, std::string>> files;
    files.emplace_back("relatorio.txt", sanitize(report, end.users));
    files.emplace_back("quadros.tsv", frames_table(taken));
    if (!route.empty()) files.emplace_back("roteiro.txt", sanitize(route, end.users));
    files.emplace_back("mensagens.txt", sanitize(messages, end.users));
    if (std::string b = bmp(frame.argb, frame.width, frame.height); !b.empty()) files.emplace_back("captura.bmp", std::move(b));

    fs::create_directories(dir);
    const std::tm     tm   = local_now();
    const std::string base = line("HeadHunter-report-%04d%02d%02d-%02d%02d%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                                  tm.tm_hour, tm.tm_min, tm.tm_sec);
    fs::path out = dir / (base + ".zip");
    for (int i = 2; fs::exists(out); ++i) out = dir / (base + "-" + std::to_string(i) + ".zip");  // nunca sobrescreve
    const fs::path pending = fs::path(out).concat(".tmp");
    {
        std::ofstream     f(pending, std::ios::binary | std::ios::trunc);
        const std::string zip = make_zip(files);
        f.write(zip.data(), std::streamsize(zip.size()));
        f.close();
        if (!f) {
            std::error_code ec;
            fs::remove(pending, ec);
            throw std::runtime_error("nao foi possivel gravar o relatorio (disco cheio ou pasta protegida)");
        }
    }
    fs::rename(pending, out);
    return out;
}

} // namespace hh::diag
