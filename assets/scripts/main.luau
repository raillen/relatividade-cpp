--!strict
-- Script de exemplo em Luau. O jogo chama on_gravity_changed sempre que a
-- gravidade gira; o texto devolvido aparece no painel.
-- `relatividade` e a tabela que o C++ oferece aos scripts (ver src/script.cpp).

local mensagens: { [string]: string } = {
	["Chão"] = "Os pés no chão, por enquanto.",
	["Parede oeste"] = "A parede virou chão.",
	["Parede norte"] = "A parede do fundo também serve de chão.",
	["Teto"] = "Agora o teto é o chão.",
}

function on_gravity_changed(nome: string, cima: vector): string
	relatividade.log(`gravidade: {nome} (cima = {cima.x}, {cima.y}, {cima.z})`)
	return mensagens[nome] or nome
end

relatividade.log("main.luau carregado")
