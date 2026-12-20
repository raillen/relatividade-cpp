// Scripts do jogo em Luau.
//
// Uma VM Luau com sandbox: os scripts nao acessam arquivos, rede nem o SO, e nao
// podem mexer nas bibliotecas padrao. O jogo expoe uma tabela `relatividade` com
// as funcoes que os scripts podem chamar, e chama funcoes que os scripts definem
// (ex.: on_gravity_changed) quando algo acontece.
#pragma once

#include <glm/glm.hpp>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

struct lua_State;

namespace rel {

class Scripts {
public:
    Scripts();
    ~Scripts();
    Scripts(const Scripts&) = delete;
    Scripts& operator=(const Scripts&) = delete;

    bool init();
    void shutdown();

    // Compila e roda um script de arquivo ou de texto. Em caso de erro devolve
    // false e escreve a mensagem (com linha) em `error`.
    bool run_file(const std::filesystem::path& path, std::string* error = nullptr);
    bool run_source(const std::string& chunk_name, const std::string& source, std::string* error = nullptr);

    // Chama on_gravity_changed(nome, cima) se o script a definiu.
    // Devolve o texto que a funcao retornar (para a interface), se houver.
    std::optional<std::string> gravity_changed(const std::string& name, const glm::vec3& up);

    // Mensagens que os scripts mandaram com relatividade.log(...).
    const std::vector<std::string>& log() const { return log_; }

    // Para testes: avalia uma expressao numerica.
    std::optional<double> eval_number(const std::string& expression);

private:
    static int lua_log(lua_State* L);

    lua_State* vm_ = nullptr;      // estado principal (bibliotecas, somente leitura)
    lua_State* thread_ = nullptr;  // onde os scripts rodam, com globais proprias
    int thread_ref_ = 0;
    std::vector<std::string> log_;
};

}  // namespace rel
