// SPDX-License-Identifier: MIT
// Derivado de recomp-BStinger runtime/pvr/ta.h (MIT, Copyright (c) 2026 Blue Stinger
// Recompiled contributors; ver third_party/licenses/recomp-BStinger-LICENSE.txt).
#pragma once
// Tile Accelerator (TA) do PowerVR2: recebe as listas de exibicao (parametros de
// 32/64 bytes) pela FIFO na area 4, separa por lista e sinaliza o fim de cada lista.
#include "cpu/sh4_context.h"

#include <vector>

namespace hh {

// Um parametro do TA (palavra de controle + dados), 8 ou 16 palavras.
struct TaParam {
    uint32_t list = 0;   // 0 opaca, 1 modificador opaco, 2 translucida, 3 modificador transl., 4 punch-through
    uint32_t words = 0;  // 8 ou 16
    uint32_t pass = 0;   // passada do quadro: quantos TA_LIST_CONT desde o TA_LIST_INIT
    uint32_t w[16] = {};
};

void                         ta_reset();
void                         ta_list_init();      // TA_LIST_INIT: comeca listas novas
void                         ta_list_continue();  // TA_LIST_CONT: as listas da passada seguinte
const std::vector<TaParam>&  ta_params();         // parametros recebidos desde o ultimo init
uint32_t                     ta_bytes();          // bytes recebidos pela FIFO desde o ultimo init

// Destino das store queues/DMA na area 4: FIFO de poligonos (0x10000000), caminho direto
// de textura (0x11000000, escreve na VRAM pelo caminho de 64 bits). 32 bytes por vez.
bool ta_fifo_write(Sh4Context* c, uint32_t target, const uint32_t* data);
// HH13.6: com destino nativo, os 32 bytes que chegam a area 4 (FIFO de poligonos, caminho de textura) vao para ele e o TA e
// a VRAM do runtime nao os veem; nullptr desliga. Parametros emprestados: ta_params()/ta_bytes() devolvem os do provedor
// nativo do Kamui durante o render dele.
using TaSink = bool (*)(Sh4Context* c, uint32_t target, const uint32_t* data);
void ta_set_sink(TaSink sink);
void ta_set_override(const std::vector<TaParam>* params, const uint32_t* bytes);
// Diagnostico HH_TA_FONTES (HH13.6): caminho da proxima escrita ("sq", "dma", "cpu") e contagem por destino.
void ta_note_via(const char* via);
void ta_note_bytes(Sh4Context* c, const char* dest, uint32_t n);

// Conversor YUV (0x10800000): escrever TA_YUV_TEX_BASE ou TA_YUV_TEX_CTRL recomeca a
// conversao com os valores atuais; TA_YUV_TEX_CNT le ta_yuv_count().
void     ta_yuv_reset(uint32_t base, uint32_t ctrl);
void     ta_yuv_write(Sh4Context* c, const uint32_t* data);  // 32 bytes de macrobloco
uint32_t ta_yuv_count();

} // namespace hh
