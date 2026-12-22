// SPDX-License-Identifier: MIT
// Troca de um valor num arquivo TOML do jogador sem reescrever o resto: comentarios, ordem e chaves desconhecidas ficam.
// Usado pelo menu do jogo (controles.toml, graficos.toml).
#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace hh::native::toml_edit {

// Troca (ou acrescenta) `chave = value` na secao `table` ({} = raiz; {"perfis", "<guid>"} = [perfis."<guid>"]). `value` e
// o texto TOML do valor ("true", "\"Z\"", "[\"Z\", \"X\"]"). A chave existente vale sem diferenca de maiusculas. O
// resultado e lido de novo e comparado com o esperado: se algo alem do valor mudar, `text` fica como estava e a funcao
// devolve false, com o motivo.
bool set_value(std::string& text, const std::vector<std::string>& table, const std::string& key, const std::string& value,
               std::string* error);

// Gravacao atomica (temporario ao lado + troca). false = o arquivo anterior continua inteiro.
bool write_file(const std::filesystem::path& path, const std::string& text, std::string* error);

} // namespace hh::native::toml_edit
