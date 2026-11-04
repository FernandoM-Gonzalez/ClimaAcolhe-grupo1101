(function () {
  "use strict";
  window.ClimaAcolhe = window.ClimaAcolhe || {};
  // Só a sessão fica na aba. Moradias e históricos ficam no MySQL pelo C.
  const SESSION_KEY = "climaacolhe:session:v2";
  class StorageError extends Error {
    constructor() {
      super("O navegador não permitiu acessar a sessão. Permita o armazenamento deste site e tente novamente.");
      this.code = "STORAGE_ERROR";
    }
  }
  function clearStoredSession() {
    try { sessionStorage.removeItem(SESSION_KEY); }
    catch { throw new StorageError(); }
  }
  function readStoredSession() {
    let raw;
    try { raw = sessionStorage.getItem(SESSION_KEY); }
    catch { throw new StorageError(); }
    if (raw === null) return null;
    let session;
    try { session = JSON.parse(raw); } catch { session = null; }
    if (!session || session.version !== 2 || typeof session.accessToken !== "string"
        || !session.user || !Number.isFinite(session.expiresAt)) {
      clearStoredSession();
      return null;
    }
    return session;
  }
  function writeStoredSession(session) {
    try {
      sessionStorage.setItem(SESSION_KEY, JSON.stringify({ version: 2, ...session }));
    } catch { throw new StorageError(); }
  }
  window.ClimaAcolhe.storage = {
    readStoredSession, writeStoredSession, clearStoredSession, StorageError,
  };
})();
