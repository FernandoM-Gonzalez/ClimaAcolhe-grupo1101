-- MySQL 8: crie as tabelas antes de iniciar o programa C.
CREATE DATABASE IF NOT EXISTS climaacolhe_final
  CHARACTER SET utf8mb4 COLLATE utf8mb4_0900_ai_ci;
USE climaacolhe_final;
SET NAMES utf8mb4;
SET time_zone = '+00:00';

CREATE TABLE IF NOT EXISTS usuarios (
  id INT UNSIGNED NOT NULL AUTO_INCREMENT PRIMARY KEY,
  nome VARCHAR(100) NOT NULL,
  email VARCHAR(254) NOT NULL UNIQUE,
  sal CHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
  senha_hash CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci;

CREATE TABLE IF NOT EXISTS sessoes (
  jti CHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL PRIMARY KEY,
  usuario_id INT UNSIGNED NOT NULL,
  expira_em BIGINT NOT NULL,
  FOREIGN KEY (usuario_id) REFERENCES usuarios(id) ON DELETE RESTRICT,
  INDEX ix_sessoes_usuario (usuario_id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci;

CREATE TABLE IF NOT EXISTS moradias (
  id INT UNSIGNED NOT NULL AUTO_INCREMENT PRIMARY KEY,
  codigo VARCHAR(10) CHARACTER SET ascii COLLATE ascii_bin NOT NULL UNIQUE,
  bairro VARCHAR(80) NOT NULL,
  referencia VARCHAR(160) NOT NULL DEFAULT '',
  moradores INT NOT NULL,
  criado_em DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
  CHECK (CHAR_LENGTH(TRIM(bairro)) BETWEEN 2 AND 80),
  CHECK (moradores BETWEEN 1 AND 30)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci;

CREATE TABLE IF NOT EXISTS checkins (
  id INT UNSIGNED NOT NULL AUTO_INCREMENT PRIMARY KEY,
  moradia_id INT UNSIGNED NOT NULL,
  calor INT NOT NULL,
  sono INT NOT NULL,
  ar BOOLEAN NOT NULL,
  sombra BOOLEAN NOT NULL,
  agua INT NOT NULL,
  sensivel BOOLEAN NOT NULL,
  total INT NOT NULL,
  criado_em DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
  FOREIGN KEY (moradia_id) REFERENCES moradias(id) ON DELETE RESTRICT,
  INDEX ix_checkins_moradia (moradia_id, criado_em, id),
  CHECK (calor BETWEEN 0 AND 2),
  CHECK (sono BETWEEN 0 AND 2),
  CHECK (agua BETWEEN 0 AND 2),
  CHECK (ar IN (0, 1)),
  CHECK (sombra IN (0, 1)),
  CHECK (sensivel IN (0, 1)),
  CHECK (total BETWEEN 0 AND 10),
  CHECK (total = calor + sono + ar + sombra + agua + 2 * sensivel)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci;

CREATE TABLE IF NOT EXISTS intervencoes (
  id INT UNSIGNED NOT NULL AUTO_INCREMENT PRIMARY KEY,
  moradia_id INT UNSIGNED NOT NULL,
  data DATE NOT NULL,
  situacao VARCHAR(20) COLLATE utf8mb4_0900_as_cs NOT NULL,
  acao TEXT NOT NULL,
  criado_em DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
  FOREIGN KEY (moradia_id) REFERENCES moradias(id) ON DELETE RESTRICT,
  INDEX ix_intervencoes_moradia (moradia_id, criado_em, id),
  CHECK (situacao IN ('Pendente', 'Em atendimento', 'Concluído')),
  CHECK (CHAR_LENGTH(TRIM(acao)) BETWEEN 10 AND 1000)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_0900_ai_ci;

-- Conta demonstrativa publica: coordenador@climaacolhe.org / Clima123!
-- PBKDF2-HMAC-SHA256: 210000 repeticoes, sal de 16 bytes, resultado de 32 bytes.
-- Se a conta ja existir, preserva o acesso sem esconder outros erros de SQL.
INSERT INTO usuarios (nome, email, sal, senha_hash) VALUES (
  'Coordenação', 'coordenador@climaacolhe.org',
  '636c696d6161636f6c68653131303131',
  '2ff5f94c2911387f52fa28566939d35a4fb87db384fd1fa75a7add62668deaee'
) ON DUPLICATE KEY UPDATE email = usuarios.email;
