// SPDX-License-Identifier: MIT
// Derivado de recomp-BStinger builder/toolchain.h (MIT, Copyright (c) 2026 Blue Stinger
// Recompiled contributors; ver third_party/licenses/recomp-BStinger-LICENSE.txt).
#pragma once
// Localiza o compilador na maquina do usuario: Visual Studio (ou Build Tools) com o
// componente C++ x64, pelo vswhere; ambiente do vcvars64; CMake e Ninja que vem com ele;
// runtime do MSVC para copiar ao lado do jogo.
#include "child_process.h"

#include <atomic>
#include <filesystem>
#include <functional>
#include <string>

namespace hh::builder {

struct Toolchain {
    std::filesystem::path installRoot;  // raiz do Visual Studio / Build Tools
    std::filesystem::path vcvars;       // VC\Auxiliary\Build\vcvars64.bat
    std::filesystem::path cmake, ninja;
    std::filesystem::path crtDir;       // ...\redist\MSVC\<v>\x64\Microsoft.VC*.CRT
    std::string           msvcVersion;  // VCToolsVersion
    std::string           sdkVersion;   // WindowsSDKVersion
    Env                   env;          // ambiente completo depois do vcvars
};

struct ToolchainOptions {
    std::filesystem::path vswhere;  // vazio = local padrao do instalador
    std::filesystem::path vcvars;   // definido: pula o vswhere (instalacao fora do padrao)
    const std::atomic<bool>* cancel = nullptr;  // o botao de cancelar vale durante a espera
    // o vcvars leva poucos segundos; com o PC ocupado (antivirus, outra compilacao) ja passou de 2 minutos
    unsigned vcvarsTimeoutMs = 10 * 60 * 1000;
};

// Lanca std::runtime_error com mensagem para o usuario (o que falta e como instalar).
Toolchain find_toolchain(const ToolchainOptions& opt, const std::function<void(const std::string&)>& log);

// Texto de ajuda para quando o compilador nao e encontrado.
extern const char* const kToolchainHelp;

} // namespace hh::builder
