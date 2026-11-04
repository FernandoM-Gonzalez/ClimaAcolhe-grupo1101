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
