(function () {
  "use strict";
  const { api } = window.ClimaAcolhe.api;
  const { getAuthenticatedSession } = window.ClimaAcolhe.auth;
  const { initWeather } = window.ClimaAcolhe.weather;

  function elemento(tag, texto, classe) {
    const el = document.createElement(tag);
    if (texto !== undefined) el.textContent = texto;
    if (classe) el.className = classe;
    return el;
  }
  function notificar(texto, erro = false) {
    const aviso = document.querySelector("#feedback");
    if (!aviso) return;
    aviso.textContent = texto;
    aviso.className = erro ? "aviso feedback erro" : "aviso feedback sucesso";
    aviso.hidden = false;
    aviso.setAttribute("role", erro ? "alert" : "status");
    aviso.focus({ preventScroll: true });
    aviso.scrollIntoView({ block: "center" });
  }
  function prioridadeBadge(prioridade) {
    const classe = { Alta: "alta", "Média": "media", Baixa: "baixa" }[prioridade] || "";
    return elemento("span", prioridade || "Sem check-in", classe);
  }
  function formatarData(iso, incluirHora = false) {
    const data = new Date(typeof iso === "string" && iso.length === 10 ? `${iso}T12:00:00` : iso);
    return Number.isNaN(data.getTime()) ? "Data indisponível" : data.toLocaleString("pt-BR",
      incluirHora ? { dateStyle: "short", timeStyle: "short" } : { dateStyle: "short" });
  }
  async function montarPagina() {
    const pagina = document.body.dataset.page;
    if (window.location.protocol === "file:") {
      document.querySelector("main").hidden = false;
      document.querySelectorAll("form input, form select, form textarea, form button").forEach(campo => { campo.disabled = true; });
      notificar("Abra http://localhost:8080 com o servidor em C em execução para usar o projeto.", true);
      const abrir = elemento("a", "Abrir o ClimaAcolhe");
      abrir.href = "http://localhost:8080";
      document.querySelector("#feedback").append(document.createTextNode(" "), abrir);
      return false;
    }
    let sessao;
    try {
      sessao = await api.getSession();
    } catch (erro) {
      document.querySelector("main").hidden = false;
      document.querySelectorAll("form input, form select, form textarea, form button").forEach(campo => { campo.disabled = true; });
      notificar(erro.message || "Não foi possível verificar a sessão. Recarregue a página para tentar novamente.", true);
      return false;
    }
    const privada = pagina !== "login";
    if (privada && !sessao) {
      window.location.replace(`index.html?retorno=${pagina}.html`);
      return false;
    }
    document.querySelector("main").hidden = false;
    const nav = document.querySelector("nav");
    if (nav) {
      document.querySelector("#usuario").textContent = sessao.user.nome;
      document.querySelector("#sair").addEventListener("click", async function () {
        try { await api.logout(); }
        catch (erro) { if (await api.getSession()) { notificar(erro.message, true); return; } }
        window.location.assign("index.html");
      });
    }
    const avisoModo = document.querySelector("#mode-notice");
    if (avisoModo) avisoModo.textContent = "Servidor em C · dados salvos no MySQL.";
    initWeather();
    if (privada) {
      const checar = async function () {
        sessao = getAuthenticatedSession();
        if (!sessao) window.location.replace(`index.html?retorno=${pagina}.html&expirada=1`);
      };
      window.setInterval(function () { checar().catch(erro => notificar(erro.message, true)); }, 30000);
      window.addEventListener("focus", function () { checar().catch(erro => notificar(erro.message, true)); });
    }
    return true;
  }
  window.ClimaAcolhe.ui = { elemento, notificar, prioridadeBadge, formatarData, montarPagina };
})();
