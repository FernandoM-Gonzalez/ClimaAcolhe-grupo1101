#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mysql/mysql.h>
#include "banco.h"

/* O servidor atende as requisicoes em uma thread, usando esta conexao. */
static MYSQL *conexao = NULL;

static MYSQL_STMT *executar(const char *sql, const char **parametros,
                            unsigned quantidade, unsigned *erro) {
    MYSQL_BIND vinculos[9];
    unsigned long tamanhos[9];
    MYSQL_STMT *consulta;
    if (erro) *erro = 0;
    if (!conexao || quantidade > 9) return NULL;
    consulta = mysql_stmt_init(conexao);
    if (!consulta) return NULL;
    if (mysql_stmt_prepare(consulta, sql, (unsigned long)strlen(sql))) goto falha;
    if (mysql_stmt_param_count(consulta) != quantidade) goto falha;
    memset(vinculos, 0, sizeof(vinculos));
    for (unsigned i = 0; i < quantidade; i++) {
        tamanhos[i] = (unsigned long)strlen(parametros[i]);
        vinculos[i].buffer_type = MYSQL_TYPE_STRING;
        vinculos[i].buffer = (void *)parametros[i];
        vinculos[i].buffer_length = tamanhos[i];
        vinculos[i].length = &tamanhos[i];
    }
    if (quantidade && mysql_stmt_bind_param(consulta, vinculos)) goto falha;
    if (mysql_stmt_execute(consulta)) goto falha;
    return consulta;
falha:
    if (erro) *erro = mysql_stmt_errno(consulta);
    fprintf(stderr, "Falha na consulta MySQL (%u).\n", mysql_stmt_errno(consulta));
    mysql_stmt_close(consulta);
    return NULL;
}

int banco_conectar(const char *host, const char *usuario, const char *senha,
                   const char *nome, unsigned porta) {
    unsigned tempo = 5;
    banco_fechar();
    conexao = mysql_init(NULL);
    if (!conexao) return 0;
    mysql_options(conexao, MYSQL_OPT_CONNECT_TIMEOUT, &tempo);
    mysql_options(conexao, MYSQL_OPT_READ_TIMEOUT, &tempo);
    mysql_options(conexao, MYSQL_OPT_WRITE_TIMEOUT, &tempo);
    mysql_options(conexao, MYSQL_SET_CHARSET_NAME, "utf8mb4");
    if (!mysql_real_connect(conexao, host, usuario, senha, nome, porta, NULL, 0) ||
        mysql_set_character_set(conexao, "utf8mb4") ||
        mysql_query(conexao, "SET time_zone = '+00:00'")) {
        fprintf(stderr, "Nao foi possivel conectar ao MySQL.\n");
        banco_fechar();
        return 0;
    }
    return 1;
}

void banco_fechar(void) {
    if (conexao) mysql_close(conexao);
    conexao = NULL;
}

static int consultar_usuario(const char *sql, const char *valor, Usuario *saida) {
    const char *parametros[] = {valor};
    MYSQL_BIND campos[5];
    unsigned long tamanhos[5];
    unsigned long capacidades[] = {sizeof(saida->id), sizeof(saida->nome),
        sizeof(saida->email), sizeof(saida->sal), sizeof(saida->senha_hash)};
    char *destinos[] = {saida->id, saida->nome, saida->email, saida->sal, saida->senha_hash};
    MYSQL_STMT *consulta = executar(sql, parametros, 1, NULL);
    int resultado;
    memset(saida, 0, sizeof(*saida));
    if (!consulta) return -1;
    memset(campos, 0, sizeof(campos));
    for (unsigned i = 0; i < 5; i++) {
        campos[i].buffer_type = MYSQL_TYPE_STRING;
        campos[i].buffer = destinos[i];
        campos[i].buffer_length = capacidades[i] - 1;
        campos[i].length = &tamanhos[i];
    }
    if (mysql_stmt_bind_result(consulta, campos) || mysql_stmt_store_result(consulta)) {
        mysql_stmt_close(consulta);
        return -1;
    }
    resultado = mysql_stmt_fetch(consulta);
    mysql_stmt_close(consulta);
    if (resultado == MYSQL_NO_DATA) return 0;
    if (resultado != 0) return -1;
    for (unsigned i = 0; i < 5; i++) {
        if (tamanhos[i] >= capacidades[i]) return -1;
        destinos[i][tamanhos[i]] = '\0';
    }
    return 1;
}

int banco_usuario_email(const char *email, Usuario *saida) {
    return consultar_usuario("SELECT id,nome,email,sal,senha_hash FROM usuarios WHERE email=?", email, saida);
}

int banco_usuario_id(const char *id, Usuario *saida) {
    return consultar_usuario("SELECT id,nome,email,sal,senha_hash FROM usuarios WHERE id=?", id, saida);
}

int banco_criar_sessao(const char *jti, const char *usuario_id, long long expira_em) {
    char validade[24];
    const char *parametros[] = {jti, usuario_id, validade};
    MYSQL_STMT *consulta;
    snprintf(validade, sizeof(validade), "%lld", expira_em);
    consulta = executar("INSERT INTO sessoes(jti,usuario_id,expira_em) VALUES(?,?,?)", parametros, 3, NULL);
    if (!consulta) return 0;
    mysql_stmt_close(consulta);
    return 1;
}

int banco_sessao_valida(const char *jti, const char *usuario_id) {
    const char *parametros[] = {jti, usuario_id};
    MYSQL_STMT *consulta = executar(
        "SELECT jti FROM sessoes WHERE jti=? AND usuario_id=? AND expira_em>UNIX_TIMESTAMP()",
        parametros, 2, NULL);
    int valida;
    if (!consulta) return -1;
    if (mysql_stmt_store_result(consulta)) { mysql_stmt_close(consulta); return -1; }
    valida = mysql_stmt_num_rows(consulta) == 1;
    mysql_stmt_close(consulta);
    return valida;
}

int banco_encerrar_sessao(const char *jti) {
    const char *parametros[] = {jti};
    MYSQL_STMT *consulta = executar("DELETE FROM sessoes WHERE jti=?", parametros, 1, NULL);
    if (!consulta) return 0;
    mysql_stmt_close(consulta);
    return 1;
}

#define DATA_M "DATE_FORMAT(m.criado_em,'%Y-%m-%dT%H:%i:%s.000Z')"
#define DATA_C "DATE_FORMAT(c.criado_em,'%Y-%m-%dT%H:%i:%s.000Z')"
#define DATA_I "DATE_FORMAT(i.criado_em,'%Y-%m-%dT%H:%i:%s.000Z')"
#define MORADIAS "SELECT m.id,m.codigo,m.bairro,m.referencia,m.moradores," DATA_M " FROM moradias m"
#define CHECKINS "SELECT c.id,m.codigo,c.calor,c.sono,c.ar,c.sombra,c.agua,c.sensivel,c.total," DATA_C " FROM checkins c JOIN moradias m ON m.id=c.moradia_id"
#define INTERVENCOES "SELECT i.id,m.codigo,DATE_FORMAT(i.data,'%Y-%m-%d'),i.situacao,i.acao," DATA_I " FROM intervencoes i JOIN moradias m ON m.id=i.moradia_id"

static cJSON *montar_registro(const char *tipo, char valores[10][4097]) {
    cJSON *registro = cJSON_CreateObject();
    if (!registro || !cJSON_AddStringToObject(registro, "id", valores[0]) ||
        !cJSON_AddStringToObject(registro, "codigo", valores[1])) goto falha;
    if (!strcmp(tipo, "moradias")) {
        if (!cJSON_AddStringToObject(registro, "bairro", valores[2]) ||
            !cJSON_AddStringToObject(registro, "referencia", valores[3]) ||
            !cJSON_AddNumberToObject(registro, "moradores", atoi(valores[4])) ||
            !cJSON_AddStringToObject(registro, "createdAt", valores[5])) goto falha;
    } else if (!strcmp(tipo, "checkins")) {
        int calor = atoi(valores[2]), sono = atoi(valores[3]), ar = atoi(valores[4]);
        int sombra = atoi(valores[5]), agua = atoi(valores[6]), sensivel = atoi(valores[7]);
        int total = calor + sono + ar + sombra + agua + 2 * sensivel;
        cJSON *componentes = cJSON_AddObjectToObject(registro, "componentes");
        if (!componentes || !cJSON_AddNumberToObject(componentes, "calor", calor) ||
            !cJSON_AddNumberToObject(componentes, "sono", sono) ||
            !cJSON_AddNumberToObject(componentes, "moradia", ar + sombra) ||
            !cJSON_AddNumberToObject(componentes, "agua", agua) ||
            !cJSON_AddNumberToObject(componentes, "pessoas", 2 * sensivel) ||
            !cJSON_AddNumberToObject(registro, "calor", calor) ||
            !cJSON_AddNumberToObject(registro, "sono", sono) ||
            !cJSON_AddBoolToObject(registro, "ar", ar) ||
            !cJSON_AddBoolToObject(registro, "sombra", sombra) ||
            !cJSON_AddNumberToObject(registro, "agua", agua) ||
            !cJSON_AddBoolToObject(registro, "sensivel", sensivel) ||
            !cJSON_AddNumberToObject(registro, "total", total) ||
            !cJSON_AddStringToObject(registro, "prioridade", total >= 7 ? "Alta" : total >= 4 ? "Média" : "Baixa") ||
            !cJSON_AddStringToObject(registro, "createdAt", valores[9])) goto falha;
    } else {
        if (!cJSON_AddStringToObject(registro, "data", valores[2]) ||
            !cJSON_AddStringToObject(registro, "situacao", valores[3]) ||
            !cJSON_AddStringToObject(registro, "acao", valores[4]) ||
            !cJSON_AddStringToObject(registro, "createdAt", valores[5])) goto falha;
    }
    return registro;
falha:
    cJSON_Delete(registro);
    return NULL;
}

static cJSON *consultar_registros(const char *tipo, const char *id) {
    char sql[1024], valores[10][4097];
    const char *parametros[] = {id};
    MYSQL_BIND campos[10];
    unsigned long tamanhos[10];
    MYSQL_STMT *consulta;
    MYSQL_RES *metadados;
    cJSON *lista = NULL;
    unsigned quantidade;
    int resultado;
    if (!strcmp(tipo, "moradias"))
        snprintf(sql, sizeof(sql), "%s%s", MORADIAS, id ? " WHERE m.id=?" : " ORDER BY m.criado_em,m.id");
    else if (!strcmp(tipo, "checkins"))
        snprintf(sql, sizeof(sql), "%s%s", CHECKINS, id ? " WHERE c.id=?" : " ORDER BY c.criado_em,c.id");
    else if (!strcmp(tipo, "intervencoes"))
        snprintf(sql, sizeof(sql), "%s%s", INTERVENCOES, id ? " WHERE i.id=?" : " ORDER BY i.criado_em,i.id");
    else return NULL;
    consulta = executar(sql, parametros, id ? 1 : 0, NULL);
    if (!consulta) return NULL;
    metadados = mysql_stmt_result_metadata(consulta);
    if (!metadados) { mysql_stmt_close(consulta); return NULL; }
    quantidade = mysql_num_fields(metadados);
    if (quantidade > 10) goto falha;
    memset(campos, 0, sizeof(campos));
    for (unsigned i = 0; i < quantidade; i++) {
        campos[i].buffer_type = MYSQL_TYPE_STRING;
        campos[i].buffer = valores[i];
        campos[i].buffer_length = sizeof(valores[i]) - 1;
        campos[i].length = &tamanhos[i];
    }
    if (mysql_stmt_bind_result(consulta, campos) || mysql_stmt_store_result(consulta)) goto falha;
    lista = cJSON_CreateArray();
    if (!lista) goto falha;
    while ((resultado = mysql_stmt_fetch(consulta)) == 0) {
        cJSON *registro;
        for (unsigned i = 0; i < quantidade; i++) {
            if (tamanhos[i] >= sizeof(valores[i])) goto falha;
            valores[i][tamanhos[i]] = '\0';
        }
        registro = montar_registro(tipo, valores);
        if (!registro) goto falha;
        if (!cJSON_AddItemToArray(lista, registro)) { cJSON_Delete(registro); goto falha; }
    }
    if (resultado != MYSQL_NO_DATA) goto falha;
    mysql_free_result(metadados);
    mysql_stmt_close(consulta);
    return lista;
falha:
    cJSON_Delete(lista);
    mysql_free_result(metadados);
    mysql_stmt_close(consulta);
    return NULL;
}

cJSON *banco_listar(const char *tipo) {
    return consultar_registros(tipo, NULL);
}

static const char *texto(const cJSON *dados, const char *campo) {
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(dados, campo);
    return cJSON_IsString(item) ? item->valuestring : NULL;
}

static int numero(const cJSON *dados, const char *campo, int minimo, int maximo) {
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(dados, campo);
    return cJSON_IsNumber(item) && item->valuedouble == item->valueint &&
        item->valueint >= minimo && item->valueint <= maximo ? item->valueint : -1;
}

int banco_salvar(const char *tipo, const cJSON *dados, cJSON **registro) {
    const char *codigo = texto(dados, "codigo");
    const char *parametros[9];
    char numeros[7][12], id[24];
    const char *sql;
    MYSQL_STMT *consulta;
    cJSON *lista;
    unsigned quantidade, erro = 0;
    *registro = NULL;
    if (!codigo) return 422;
    if (!strcmp(tipo, "moradias")) {
        int moradores = numero(dados, "moradores", 1, 30);
        parametros[0] = codigo;
        parametros[1] = texto(dados, "bairro");
        parametros[2] = texto(dados, "referencia");
        if (!parametros[1] || !parametros[2] || moradores < 0) return 422;
        snprintf(numeros[0], sizeof(numeros[0]), "%d", moradores);
        parametros[3] = numeros[0];
        sql = "INSERT INTO moradias(codigo,bairro,referencia,moradores) VALUES(?,?,?,?)";
        quantidade = 4;
    } else if (!strcmp(tipo, "checkins")) {
        int calor = numero(dados, "calor", 0, 2), sono = numero(dados, "sono", 0, 2);
        int agua = numero(dados, "agua", 0, 2);
        const cJSON *ar = cJSON_GetObjectItemCaseSensitive(dados, "ar");
        const cJSON *sombra = cJSON_GetObjectItemCaseSensitive(dados, "sombra");
        const cJSON *sensivel = cJSON_GetObjectItemCaseSensitive(dados, "sensivel");
        int valores[] = {calor, sono, cJSON_IsTrue(ar), cJSON_IsTrue(sombra), agua, cJSON_IsTrue(sensivel), 0};
        if (calor < 0 || sono < 0 || agua < 0 || !cJSON_IsBool(ar) ||
            !cJSON_IsBool(sombra) || !cJSON_IsBool(sensivel)) return 422;
        valores[6] = calor + sono + valores[2] + valores[3] + agua + 2 * valores[5];
        for (unsigned i = 0; i < 7; i++) {
            snprintf(numeros[i], sizeof(numeros[i]), "%d", valores[i]);
            parametros[i] = numeros[i];
        }
        parametros[7] = codigo;
        sql = "INSERT INTO checkins(moradia_id,calor,sono,ar,sombra,agua,sensivel,total) SELECT id,?,?,?,?,?,?,? FROM moradias WHERE codigo=?";
        quantidade = 8;
    } else if (!strcmp(tipo, "intervencoes")) {
        parametros[0] = texto(dados, "data");
        parametros[1] = texto(dados, "situacao");
        parametros[2] = texto(dados, "acao");
        parametros[3] = codigo;
        if (!parametros[0] || !parametros[1] || !parametros[2]) return 422;
        sql = "INSERT INTO intervencoes(moradia_id,data,situacao,acao) SELECT id,?,?,? FROM moradias WHERE codigo=?";
        quantidade = 4;
    } else return 422;
    if (!conexao || mysql_query(conexao, "START TRANSACTION")) return 500;
    consulta = executar(sql, parametros, quantidade, &erro);
    if (!consulta) {
        mysql_rollback(conexao);
        if (erro == 1062) return 409;
        if (erro == 1452 || erro == 3819 || erro == 1406 || erro == 1292 || erro == 1264) return 422;
        return 500;
    }
    if (mysql_stmt_affected_rows(consulta) != 1) {
        mysql_stmt_close(consulta);
        mysql_rollback(conexao);
        return 422;
    }
    snprintf(id, sizeof(id), "%llu", (unsigned long long)mysql_stmt_insert_id(consulta));
    mysql_stmt_close(consulta);
    lista = consultar_registros(tipo, id);
    if (lista) {
        *registro = cJSON_DetachItemFromArray(lista, 0);
        cJSON_Delete(lista);
    }
    if (!*registro || mysql_commit(conexao)) {
        cJSON_Delete(*registro);
        *registro = NULL;
        mysql_rollback(conexao);
        return 500;
    }
    return 201;
}
