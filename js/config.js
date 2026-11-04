(function () {
  "use strict";
  window.ClimaAcolhe = window.ClimaAcolhe || {};
  // O C serve as páginas e a API na mesma origem; somente ele acessa o MySQL.
  const CONFIG = { apiMode: "api", apiBaseUrl: "/api/v1", requestTimeoutMs: 10000 };
  // Conta de exemplo cadastrada pelo banco.sql, para apresentar o projeto.
  const DEMO_CREDENTIALS = {
    email: "coordenador@climaacolhe.org",
    senha: "Clima123!",
  };
  window.ClimaAcolhe.config = { CONFIG, DEMO_CREDENTIALS };
})();
