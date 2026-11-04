(function () {
  "use strict";
  const { readStoredSession, writeStoredSession, clearStoredSession } = window.ClimaAcolhe.storage;
  class AuthError extends Error {
    constructor(message = "Sua sessão terminou. Entre novamente.", code = "AUTH_REQUIRED") {
      super(message);
      this.code = code;
      this.status = 401;
    }
  }
  function validUser(user) {
    return user && ["id", "nome", "email"].every(key => typeof user[key] === "string" && user[key].length > 0);
  }
  function readClaims(token, user) {
    const parts = typeof token === "string" && token.length <= 10000 ? token.split(".") : [];
    if (parts.length !== 3 || !parts.every(part => /^[A-Za-z0-9_-]+$/.test(part))) throw new AuthError();
    let claims;
    try {
      const base64 = parts[1].replace(/-/g, "+").replace(/_/g, "/");
      const bytes = Uint8Array.from(atob(base64 + "=".repeat((4 - base64.length % 4) % 4)), char => char.charCodeAt(0));
      claims = JSON.parse(new TextDecoder("utf-8", { fatal: true }).decode(bytes));
    } catch { throw new AuthError(); }
    const now = Math.floor(Date.now() / 1000);
    if (!validUser(user) || !claims || claims.sub !== user.id
        || claims.iss !== "climaacolhe" || claims.aud !== "climaacolhe-web"
        || !Number.isInteger(claims.exp) || claims.exp <= now
        || !Number.isInteger(claims.iat) || claims.iat > now + 60) throw new AuthError();
    // Esta leitura só controla a interface. A assinatura e a sessão são
    // verificadas pelo servidor em C em cada requisição protegida.
    return claims;
  }
  function saveLogin(response) {
    if (!Number.isInteger(response?.expiresIn) || response.expiresIn <= 0) throw new AuthError("O servidor retornou uma sessão inválida.");
    const claims = readClaims(response.accessToken, response.user);
    writeStoredSession({ accessToken: response.accessToken, user: response.user, expiresAt: claims.exp * 1000 });
  }
  function getAuthenticatedSession() {
    const session = readStoredSession();
    if (!session) return null;
    try {
      const claims = readClaims(session.accessToken, session.user);
      if (session.expiresAt !== claims.exp * 1000) throw new AuthError();
    } catch {
      clearStoredSession();
      return null;
    }
    return session;
  }
  function requireSession() {
    const session = getAuthenticatedSession();
    if (!session) throw new AuthError();
    return session;
  }
  window.ClimaAcolhe.auth = {
    AuthError, validUser, saveLogin, getAuthenticatedSession, requireSession,
    clearSession: clearStoredSession,
  };
})();
