(function () {
  "use strict";
  const { calcularIPTD, classificarIPTD } = window.ClimaAcolhe.iptd;
  const { regras } = window.ClimaAcolhe.validation;
  const { montarFila } = window.ClimaAcolhe.painel;
  let aprovados = 0, falhas = 0;
  function conferir(condicao, mensagem) {
    if (!condicao) throw new Error(mensagem);
  }
  function teste(nome, executar) {
    const item = document.createElement("li");
    try { executar(); aprovados++; item.textContent = "PASSOU: " + nome; }
    catch (erro) { falhas++; item.textContent = "FALHOU: " + nome + ": " + erro.message; }
    document.querySelector("#testes").append(item);
  }
  teste("216 combinações de respostas e parcelas do IPTD", () => {
    for (let calor = 0; calor <= 2; calor++)
      for (let sono = 0; sono <= 2; sono++)
        for (let agua = 0; agua <= 2; agua++)
          for (const ar of [false, true])
            for (const sombra of [false, true])
              for (const sensivel of [false, true]) {
                const total = calor + sono + agua + Number(ar) + Number(sombra) + 2 * Number(sensivel);
                const resultado = calcularIPTD({ calor, sono, agua, ar, sombra, sensivel });
                conferir(resultado.total === total, "Soma incorreta");
                conferir(resultado.componentes.moradia === Number(ar) + Number(sombra), "Parcela da moradia");
                conferir(resultado.prioridade === (total >= 7 ? "Alta" : total >= 4 ? "Média" : "Baixa"), "Classificação incorreta");
              }
  });
  teste("limites 0, 3, 4, 6, 7 e 10", () => {
    for (const [total, esperado] of [[0,"Baixa"],[3,"Baixa"],[4,"Média"],[6,"Média"],[7,"Alta"],[10,"Alta"]])
      conferir(classificarIPTD(total) === esperado, "Limite " + total);
  });
  teste("índice inválido e resposta ausente são rejeitados", () => {
    for (const acao of [() => classificarIPTD(-1), () => classificarIPTD(11),
      () => classificarIPTD(1.5), () => calcularIPTD({})]) {
      let rejeitado = false;
      try { acao(); } catch { rejeitado = true; }
      conferir(rejeitado, "Entrada inválida foi aceita");
    }
  });
  teste("código da moradia e número de moradores", () => {
    conferir(!regras.codigo("MOR-001") && !regras.codigo("MOR-123456"), "Código válido recusado");
    for (const codigo of ["MOR-000", "MOR-12", "MOR-1234567", ""]) conferir(Boolean(regras.codigo(codigo)), codigo);
    for (const n of ["1", "30"]) conferir(!regras.moradores(n), n);
    for (const n of ["0", "31", "1.5", ""]) conferir(Boolean(regras.moradores(n)), n);
  });
  teste("datas impossíveis e futuras", () => {
    conferir(!regras.data("2024-02-29"), "Ano bissexto válido");
    for (const data of ["2026-02-29", "2026-02-30", "2099-01-01", ""]) conferir(Boolean(regras.data(data)), data);
  });
  teste("limites da descrição e situação da intervenção", () => {
    conferir(!regras.acao("a".repeat(10)) && !regras.acao("a".repeat(1000)), "Limite válido");
    conferir(Boolean(regras.acao("curta")) && Boolean(regras.acao("a".repeat(1001))), "Limite inválido");
    conferir(!regras.situacao("Em atendimento") && Boolean(regras.situacao("Outro")), "Situação");
  });
  const casas = [1,2,3].map(n => ({codigo: "MOR-00" + n, createdAt: "2026-11-01T10:00:00Z"}));
  const registros = [
    {codigo:"MOR-001",total:7,prioridade:"Alta",createdAt:"2026-11-01T10:00:00Z"},
    {codigo:"MOR-001",total:3,prioridade:"Baixa",createdAt:"2026-11-02T10:00:00Z"},
    {codigo:"MOR-002",total:10,prioridade:"Alta",createdAt:"2026-11-01T11:00:00Z"}
  ];
  teste("painel usa o último check-in e mantém o histórico", () => {
    const fila = montarFila(casas, registros, []);
    conferir(fila[0].codigo === "MOR-002", "Prioridade maior primeiro");
    const casa = fila.find(c => c.codigo === "MOR-001");
    conferir(casa.total === 3 && casa.historico.length === 2, "Último check-in e histórico");
    conferir(fila[2].total === null, "Moradia sem check-in");
  });
  teste("concluídos ficam depois dos casos abertos", () => {
    const fila = montarFila(casas, registros, [{codigo:"MOR-002",situacao:"Concluído",createdAt:"2026-11-03T10:00:00Z"}]);
    conferir(fila[2].codigo === "MOR-002", "Concluído deve ir ao final");
  });
  teste("empate no instante usa a última inclusão sem alterar as listas", () => {
    const snapshot = JSON.stringify(registros);
    const fila = montarFila(casas, [...registros, {...registros[1], total:4, prioridade:"Média"}], []);
    conferir(fila.find(c => c.codigo === "MOR-001").total === 4, "Desempate");
    conferir(JSON.stringify(registros) === snapshot, "A lista original foi alterada");
  });
  document.querySelector("#resultado").textContent = `${aprovados} testes passaram; ${falhas} falhas.`;
})();
