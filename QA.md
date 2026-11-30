# Validação manual de QA — MVP ClimaAcolhe

Registro dos testes manuais realizados em **19/10 e 26/10/2026**, conforme o relato de QA fornecido à equipe. Este documento consolida o relato; não representa uma nova execução dos testes.

## Itens validados

- Regras do IPTD e limites de prioridade.
- Respostas obrigatórias e cálculo do índice.
- Login demonstrativo, sessão e logout.
- Cadastro de moradias e persistência local.
- Check-in térmico e painel de prioridades.
- Filtros e registro de intervenções.
- Ausência de duplicidade nos dados demonstrativos.
- Responsividade nas larguras de 320, 390, 768 e 1280 px.

## Pendências

- Testes em outros navegadores e dispositivos físicos.
- Testes de utilização simultânea por múltiplos operadores.

## Referência

Seção 6 do documento final do projeto, citada no relato de QA.

## Entrega final — C e MySQL (03/11/2026)

Os itens acima registram o MVP anterior. Nesta entrega a persistência local foi
substituída pela API em C e pelo MySQL. Os testes desta seção foram executados
com dados fictícios em um ambiente separado do site em produção.

- Compilação com GCC, `-std=c11 -Wall -Wextra -Werror -O2`, sem erros ou avisos.
- 51 verificações HTTP com MySQL real: autenticação, JWT alterado, logout,
  acesso sem sessão, cadastro duplicado, campos inválidos, datas, histórico,
  caracteres acentuados, parâmetros SQL e respostas de erro.
- Conferência das faixas do IPTD, incluindo os limites 3/4 e 6/7, e rejeição de
  pontuação enviada pelo navegador que não corresponde às respostas.
- Fluxo pelo navegador: login, cadastro de moradia, prévia de 9 pontos enquanto
  preenche, check-in salvo, painel com prioridade alta e registro de intervenção.
- Filtro de moradia, detalhamento do cálculo e histórico conferidos nas telas.
- Reinício da API: moradia, check-in e intervenção continuaram no MySQL e
  puderam ser consultados novamente pela mesma interface.
- Navegação sem painel de controle ou conta administrativa.

Continuam pendentes os testes em dispositivos físicos, em outros navegadores e
com vários operadores simultâneos. A versão final foi validada para uso local.

## Revisão antes da apresentação — 30/11/2026

Foi revisada a versão deste repositório. O site em produção e seus dados não
foram alterados durante esta revisão.

### Correção encontrada

Se a consulta inicial de moradias falhasse, o formulário ficava sem o evento
que impede o envio padrão do navegador. Foi acrescentado um bloqueio de envio
durante o carregamento. Se a inicialização falhar, os campos ficam desativados
e a mensagem de erro continua visível. A página pode ser recarregada após
restabelecer a conexão.

O teste de regressão reproduziu o problema antes da alteração e confirmou
depois: envio bloqueado durante a espera, controles desativados após falha e
mensagem exibida. A verificação foi executada com DOM simulado.

### Verificações executadas

- GCC com `-std=c11 -Wall -Wextra -Werror -O2`: compilação sem avisos ou erros.
- 51 testes HTTP aprovados com uma instância MySQL separada e dados fictícios.
  Incluem login, JWT adulterado, revogação de sessão, cadastro duplicado,
  validações, limites do IPTD, histórico e persistência das operações.
- Nove grupos de testes JavaScript aprovados em ambiente isolado, incluindo
  todas as 216 combinações do IPTD, datas impossíveis, limites dos campos,
  ordenação da fila, concluídos e desempate do último check-in.
- Sintaxe dos 12 arquivos JavaScript do aplicativo conferida.
- Os testes estão em `tests/`; os comandos e páginas estão no README.

A tentativa de abrir a página local no navegador integrado nesta revisão
terminou em timeout. Portanto, os testes JavaScript acima não equivalem a uma
nova validação visual das telas. Permanecem pendentes a conferência visual no
computador da apresentação, outros navegadores, dispositivos físicos e uso
simultâneo por vários operadores.

### Roteiro para o ensaio final

1. Iniciar o MySQL e o programa C pelos comandos do README e abrir localhost.
2. Entrar com a conta de exemplo; conferir também a mensagem de senha incorreta.
3. Cadastrar uma moradia fictícia com um código ainda não utilizado.
4. Preencher o check-in e conferir a prévia antes de salvar.
5. Conferir pontuação, prioridade, filtros e histórico no painel.
6. Registrar uma intervenção e conferir a situação atualizada.
7. Sair e confirmar que é necessário entrar novamente para consultar os dados.
