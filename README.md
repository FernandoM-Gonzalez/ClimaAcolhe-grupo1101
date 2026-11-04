# ClimaAcolhe — Entrega final do Grupo 1101

O ClimaAcolhe é o nosso Projeto Integrador. A ideia é ajudar a associação a
cadastrar moradias, registrar como as pessoas estão sentindo o calor e organizar
os atendimentos pelo Índice de Prioridade Térmica Domiciliar (IPTD).

Nesta entrega usamos como base as telas e o JavaScript que já estavam neste
repositório. Acrescentamos um backend em C e um banco MySQL para guardar os
dados. Organizamos o C em funções e arquivos separados para facilitar a leitura.

## O que funciona

- Login da coordenação com JWT e encerramento da sessão.
- Cadastro e consulta de moradias.
- Check-in com prévia do IPTD no navegador e cálculo conferido no C.
- Painel de prioridades e histórico de intervenções.
- Validação dos campos no navegador e no servidor.
- Consulta de temperatura pela Open-Meteo, mantida do projeto anterior.

As moradias, os check-ins e as intervenções ficam no MySQL. O navegador guarda
somente a sessão da aba. O painel de prioridades é uma tela do projeto para
acompanhar atendimentos.

## Arquivos do backend

| Arquivo | Responsabilidade |
| --- | --- |
| `backend/servidor.c` | Receber as requisições e validar os formulários |
| `backend/banco.c` e `banco.h` | Consultar e salvar no MySQL |
| `backend/auth.c` e `auth.h` | Conferir a senha e o JWT |
| `backend/banco.sql` | Criar as cinco tabelas e a conta de exemplo |

## Preparar o ambiente

Esta versão é para apresentação local. É necessário um ambiente Linux com GCC
e MySQL 8; no Windows, os comandos podem ser usados no Ubuntu pelo WSL.
Exemplo de instalação no Ubuntu:

```sh
sudo apt update
sudo apt install build-essential mysql-server libmysqlclient-dev libmicrohttpd-dev libcjson-dev libssl-dev
```

Na pasta do repositório, importe o SQL:

```sh
sudo mysql < backend/banco.sql
sudo mysql
```

Dentro do MySQL, crie o usuário da aplicação. Substitua a senha do exemplo:

```sql
CREATE USER IF NOT EXISTS 'clima_aluno'@'127.0.0.1' IDENTIFIED BY 'escolha_uma_senha';
GRANT SELECT, INSERT ON climaacolhe_final.* TO 'clima_aluno'@'127.0.0.1';
GRANT DELETE ON climaacolhe_final.sessoes TO 'clima_aluno'@'127.0.0.1';
EXIT;
```

## Compilar e executar manualmente

No terminal, ainda na raiz do repositório, informe a senha escolhida acima:

```sh
export DB_HOST=127.0.0.1
export DB_PORT=3306
export DB_NAME=climaacolhe_final
export DB_USER=clima_aluno
export DB_PASSWORD='escolha_uma_senha'
export CLIMA_CHAVE_JWT="$(openssl rand -hex 32)"

gcc -std=c11 -Wall -Wextra -O2 backend/servidor.c backend/banco.c backend/auth.c -o climaacolhe $(mysql_config --cflags --libs) -lmicrohttpd -lcjson -lcrypto
./climaacolhe
```

Abra **http://localhost:8080** no navegador. Para encerrar, pressione `Ctrl+C`
no terminal. A aplicação atende apenas no próprio computador. É necessário
abrir as páginas por esse endereço para que o JavaScript consiga acessar o C.

Conta de exemplo criada no banco:

- E-mail: `coordenador@climaacolhe.org`
- Senha: `Clima123!`

O SQL começa sem moradias fictícias. Ao importar novamente, ele preserva a
senha de uma conta já existente. A senha do MySQL e a chave do JWT ficam nas
variáveis do terminal; não devem ser colocadas nos arquivos JavaScript.

## Bibliotecas consultadas

Além de C e SQL, usamos bibliotecas para a comunicação com o navegador:

- [libmicrohttpd](https://www.gnu.org/software/libmicrohttpd/): recebe HTTP e entrega as páginas.
- [cJSON](https://github.com/DaveGamble/cJSON): lê e monta os objetos JSON.
- [API C do MySQL](https://dev.mysql.com/doc/c-api/8.4/en/c-api-prepared-statement-interface.html): consultas preparadas com parâmetros.
- [OpenSSL](https://docs.openssl.org/3.0/man3/PKCS5_PBKDF2_HMAC/): hash de senha, números aleatórios e assinatura do JWT.
- [Open-Meteo](https://open-meteo.com/en/docs): informações de clima do frontend.

Os registros de validação estão em [QA.md](QA.md).

## HTML semântico

O projeto já utiliza HTML semântico: `header`, `nav`, `main` e `footer` nas
telas principais, formulários com `label`, `fieldset` e `legend`, além de
tabela com `caption`, `thead`, `tbody` e cabeçalhos de coluna.

A revisão complementou essa estrutura com:
- `fieldset` e `legend` para cada pergunta de Sim/Não do check-in;
- associação do `output` do IPTD ao formulário e aos controles do cálculo;
- `aria-current="page"` no link da página atual do menu;
- títulos `h3` nos artigos dos históricos;
- cabeçalhos de linha `th scope="row"` para identificar cada moradia;
- `div` no agrupamento visual dos filtros e da tabela, sem criar uma seção
  temática sem título.

Os ajustes de CSS preservam o estilo dos grupos, históricos e tabela.
