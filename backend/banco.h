#ifndef CLIMAACOLHE_BANCO_H
#define CLIMAACOLHE_BANCO_H

#include <cjson/cJSON.h>

typedef struct {
    char id[24];
    char nome[101];
    char email[255];
    char sal[33];
    char senha_hash[65];
} Usuario;

int banco_conectar(const char *host, const char *usuario, const char *senha,
                   const char *nome, unsigned porta);
void banco_fechar(void);
/* Consultas de usuario: 1 encontrado, 0 ausente, -1 erro. */
int banco_usuario_email(const char *email, Usuario *saida);
int banco_usuario_id(const char *id, Usuario *saida);
int banco_criar_sessao(const char *jti, const char *usuario_id, long long expira_em);
/* Validade da sessao: 1 valida, 0 invalida, -1 erro. */
int banco_sessao_valida(const char *jti, const char *usuario_id);
int banco_encerrar_sessao(const char *jti);

/* tipo aceita somente moradias, checkins ou intervencoes. */
cJSON *banco_listar(const char *tipo);
/* 201 criado, 409 codigo repetido, 422 dados/moradia invalidos, 500 erro. */
int banco_salvar(const char *tipo, const cJSON *dados, cJSON **registro);

#endif
