// SPDX-License-Identifier: MIT
// Descarga da saida padrao no fim do main. Com a saida num arquivo ou pipe, o printf fica no buffer e o CRT so o
// descarrega durante o ExitProcess, depois de o Windows encerrar as outras threads. As DLLs de video e audio ligadas ao
// programa criam threads ao carregar; nesse caso a ultima mensagem (o motivo da PARADA) as vezes se perdia, com o
// codigo de saida certo. Declarar no comeco do main: vale para todos os return.
#pragma once
#include <cstdio>

namespace hh {

struct StdoutFlush {
    StdoutFlush() = default;
    StdoutFlush(const StdoutFlush&) = delete;
    StdoutFlush& operator=(const StdoutFlush&) = delete;
    ~StdoutFlush() { std::fflush(stdout); }
};

} // namespace hh
