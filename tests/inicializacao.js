// Dependencias simuladas: o arquivo app.js testado continua sendo o do projeto.
window.ClimaAcolhe = {
  api: { api: { listMoradias: () => new Promise((resolve, reject) => { falhar = reject; }) } },
  config: {}, iptd: {}, painel: {}, validation: {},
  ui: {
    montarPagina: async () => true,
    notificar: mensagem => { document.querySelector("#feedback").textContent = mensagem; }
  }
};
let falhar;
setTimeout(async () => {
  const evento = new Event("submit", { bubbles: true, cancelable: true });
  document.querySelector("form").dispatchEvent(evento);
  const bloqueado = evento.defaultPrevented;
  falhar(new Error("Falha simulada de conexão"));
  // Aguarda a rejeicao chegar ao tratamento de erro da inicializacao.
  await new Promise(resolve => setTimeout(resolve, 0));
  const desativados = [...document.querySelectorAll("form input, form button")].every(c => c.disabled);
  const aviso = document.querySelector("#feedback").textContent === "Falha simulada de conexão";
  document.querySelector("#resultado").textContent = bloqueado && desativados && aviso
    ? "3 verificações passaram; 0 falhas."
    : `FALHOU: envio bloqueado=${bloqueado}; controles desativados=${desativados}; aviso=${aviso}.`;
}, 0);
