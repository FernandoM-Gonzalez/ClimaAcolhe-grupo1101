#ifndef CLIMAACOLHE_AUTH_H
#define CLIMAACOLHE_AUTH_H

#include "banco.h"

int senha_confere(const char *senha, const Usuario *usuario);
int token_criar(const Usuario *usuario, const char *segredo, char token[1024],
                char jti[33], long long *expira_em);
int token_ler(const char *token, const char *segredo, char usuario_id[24], char jti[33]);

#endif
