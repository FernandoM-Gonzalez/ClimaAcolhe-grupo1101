(function () {
  "use strict";
  const { CONFIG } = window.ClimaAcolhe.config;
  const { AuthError, validUser, saveLogin, getAuthenticatedSession, requireSession, clearSession } = window.ClimaAcolhe.auth;

  class ApiError extends Error {
    constructor(message, code = "API_ERROR", status = 0, fields = {}) {
      super(message);
      this.code = code;
      this.status = status;
      this.fields = fields;
    }
  }
  function invalidResponse() {
    return new ApiError("O servidor retornou uma resposta inválida.", "INVALID_RESPONSE");
  }
  async function request(path, { method = "GET", body, authenticated = true } = {}) {
    if (window.location.protocol === "file:") throw new ApiError("Abra http://localhost:8080 com o servidor em C em execução.", "SERVER_REQUIRED");
    const headers = { Accept: "application/json" };
    if (body !== undefined) headers["Content-Type"] = "application/json";
    if (authenticated) headers.Authorization = `Bearer ${requireSession().accessToken}`;
    const controller = new AbortController();
    const timeout = setTimeout(() => controller.abort(), CONFIG.requestTimeoutMs);
    try {
      const response = await fetch(`${CONFIG.apiBaseUrl}${path}`, {
        method, headers, body: body === undefined ? undefined : JSON.stringify(body),
        signal: controller.signal, cache: "no-store", credentials: "omit",
      });
      if (response.status === 401) {
        clearSession();
        throw new AuthError(authenticated ? "Sua sessão terminou. Entre novamente." : "E-mail ou senha incorretos.", authenticated ? "AUTH_REQUIRED" : "INVALID_CREDENTIALS");
      }
      let data = null;
      if (response.status !== 204) {
        try { data = await response.json(); }
        catch (error) { if (controller.signal.aborted) throw error; throw invalidResponse(); }
      }
      if (!response.ok) {
        const error = data?.error;
        throw new ApiError(typeof error?.message === "string" ? error.message : "Não foi possível concluir a operação.",
          typeof error?.code === "string" ? error.code : "SERVER_ERROR", response.status,
          error?.fields && typeof error.fields === "object" && !Array.isArray(error.fields) ? error.fields : {});
      }
      return data;
    } catch (error) {
      if (error instanceof ApiError || error instanceof AuthError || error.code === "STORAGE_ERROR") throw error;
      throw new ApiError(controller.signal.aborted ? "O servidor demorou para responder. Tente novamente." : "Não foi possível acessar o servidor em C. Verifique se ele está em execução.", controller.signal.aborted ? "TIMEOUT" : "NETWORK_ERROR");
    } finally { clearTimeout(timeout); }
  }
  async function list(collection) {
    const data = await request(`/${collection}`);
    if (!Array.isArray(data?.[collection])) throw invalidResponse();
    return data[collection];
  }
  async function create(collection, record, input) {
    const data = await request(`/${collection}`, { method: "POST", body: input });
    if (!data?.[record] || typeof data[record] !== "object" || Array.isArray(data[record])) throw invalidResponse();
    return data[record];
  }
  const api = {
    async login(email, senha) {
      const data = await request("/auth/login", { method: "POST", body: { email: email.trim().toLowerCase(), senha }, authenticated: false });
      saveLogin(data);
      return data;
    },
    async logout() {
      try {
        if (getAuthenticatedSession()) await request("/auth/logout", { method: "POST" });
      } finally { clearSession(); }
    },
    async getSession() {
      const session = getAuthenticatedSession();
      if (!session) return null;
      try {
        const data = await request("/auth/me");
        if (!validUser(data?.user) || data.user.id !== session.user.id) throw invalidResponse();
        return { user: data.user, expiresAt: session.expiresAt };
      } catch (error) {
        if (error.status === 401) return null;
        throw error;
      }
    },
    listMoradias: () => list("moradias"),
    listCheckins: () => list("checkins"),
    listIntervencoes: () => list("intervencoes"),
    createMoradia: input => create("moradias", "moradia", input),
    createCheckin: input => create("checkins", "checkin", input),
    createIntervencao: input => create("intervencoes", "intervencao", input),
  };
  window.ClimaAcolhe.api = { api, ApiError };
})();
