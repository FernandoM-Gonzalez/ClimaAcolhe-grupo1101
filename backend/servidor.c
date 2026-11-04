#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <microhttpd.h>
#include <mysql/mysql.h>
#include <cjson/cJSON.h>
#include <openssl/crypto.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include "banco.h"
#include "auth.h"

#define LIMITE_CORPO 8192

typedef struct {
    char corpo[LIMITE_CORPO + 1];
    size_t tamanho;
    int erro;
    int respondida;
} Requisicao;

static volatile sig_atomic_t executando = 1;
static unsigned short porta = 8080;
static const char *chave_jwt;

/* A biblioteca HTTP cuida das conexoes. Estas funcoes montam as respostas. */
static enum MHD_Result responder(struct MHD_Connection *conexao, unsigned int status,
                                 const char *tipo, const char *corpo, size_t tamanho) {
    struct MHD_Response *resposta = MHD_create_response_from_buffer(
        tamanho, (void *)(corpo ? corpo : ""), MHD_RESPMEM_MUST_COPY);
    if (!resposta) return MHD_NO;
    MHD_add_response_header(resposta, "Content-Type", tipo);
    MHD_add_response_header(resposta, "Cache-Control", "no-store");
    MHD_add_response_header(resposta, "X-Content-Type-Options", "nosniff");
    MHD_add_response_header(resposta, "X-Frame-Options", "DENY");
    MHD_add_response_header(resposta, "Connection", "close");
    enum MHD_Result resultado = MHD_queue_response(conexao, status, resposta);
    MHD_destroy_response(resposta);
    return resultado;
}

static enum MHD_Result responder_json(struct MHD_Connection *conexao, int status, cJSON *dados) {
    char *texto = dados ? cJSON_PrintUnformatted(dados) : NULL;
    const char *falha = "{\"error\":{\"code\":\"SERVER_ERROR\",\"message\":\"Memória indisponível.\",\"fields\":{}}}";
    enum MHD_Result resultado = responder(conexao, texto ? (unsigned int)status : 500,
        "application/json; charset=utf-8", texto ? texto : falha, strlen(texto ? texto : falha));
    cJSON_free(texto);
    cJSON_Delete(dados);
    return resultado;
}

static enum MHD_Result erro(struct MHD_Connection *conexao, int status, const char *codigo,
                           const char *mensagem, cJSON *campos) {
    cJSON *resposta = cJSON_CreateObject(), *detalhe = cJSON_CreateObject();
    cJSON_AddStringToObject(detalhe, "code", codigo);
    cJSON_AddStringToObject(detalhe, "message", mensagem);
    cJSON_AddItemToObject(detalhe, "fields", campos ? campos : cJSON_CreateObject());
    cJSON_AddItemToObject(resposta, "error", detalhe);
    return responder_json(conexao, status, resposta);
}

static char *aparar(char *texto) {
    while (*texto && isspace((unsigned char)*texto)) texto++;
    size_t tamanho = strlen(texto);
    while (tamanho && isspace((unsigned char)texto[tamanho - 1])) texto[--tamanho] = '\0';
    return texto;
}

/* Conta caracteres UTF-8, inclusive acentos, e recusa sequencias invalidas. */
static int caracteres(const char *texto) {
    int total = 0;
    const unsigned char *p = (const unsigned char *)texto;
    while (*p) {
        unsigned int valor;
        int bytes;
        if (*p < 0x80) {
            if (*p < 32 && *p != '\n' && *p != '\r' && *p != '\t') return -1;
            valor = *p; bytes = 1;
        } else if ((*p & 0xe0) == 0xc0) { valor = *p & 31; bytes = 2; }
        else if ((*p & 0xf0) == 0xe0) { valor = *p & 15; bytes = 3; }
        else if ((*p & 0xf8) == 0xf0) { valor = *p & 7; bytes = 4; }
        else return -1;
        for (int i = 1; i < bytes; i++) {
            if (!p[i] || (p[i] & 0xc0) != 0x80) return -1;
            valor = (valor << 6) | (p[i] & 63);
        }
        if ((bytes == 2 && valor < 0x80) || (bytes == 3 && valor < 0x800) ||
            (bytes == 4 && valor < 0x10000) || valor > 0x10ffff ||
            (valor >= 0xd800 && valor <= 0xdfff)) return -1;
        p += bytes; total++;
    }
    return total;
}

static void marcar(cJSON *campos, const char *nome, const char *mensagem) {
    if (!cJSON_GetObjectItemCaseSensitive(campos, nome)) cJSON_AddStringToObject(campos, nome, mensagem);
}

static char *validar_texto(cJSON *dados, const char *nome, int minimo, int maximo,
                          int opcional, cJSON *campos) {
    cJSON *campo = cJSON_GetObjectItemCaseSensitive(dados, nome);
    if (!campo && opcional) campo = cJSON_AddStringToObject(dados, nome, "");
    if (!cJSON_IsString(campo)) {
        marcar(campos, nome, "Informe um texto válido."); return NULL;
    }
    char *texto = aparar(campo->valuestring);
    int tamanho = caracteres(texto);
    if (tamanho < minimo || tamanho > maximo) {
        marcar(campos, nome, "Confira o tamanho e o conteúdo deste campo."); return NULL;
    }
    if (texto != campo->valuestring) memmove(campo->valuestring, texto, strlen(texto) + 1);
    return campo->valuestring;
}

static void validar_numero(cJSON *dados, const char *nome, int minimo, int maximo, cJSON *campos) {
    cJSON *campo = cJSON_GetObjectItemCaseSensitive(dados, nome);
    double valor = campo ? campo->valuedouble : 0;
    if (!cJSON_IsNumber(campo) || !(valor >= minimo && valor <= maximo) || valor != (int)valor)
        marcar(campos, nome, "Informe um número inteiro dentro do intervalo permitido.");
}

static int data_valida(const char *data) {
    if (strlen(data) != 10 || data[4] != '-' || data[7] != '-') return 0;
    for (int i = 0; i < 10; i++) if (i != 4 && i != 7 && !isdigit((unsigned char)data[i])) return 0;
    int ano, mes, dia;
    if (sscanf(data, "%4d-%2d-%2d", &ano, &mes, &dia) != 3 || ano < 1000 || mes < 1 || mes > 12) return 0;
    const int dias[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    int limite = dias[mes - 1] + (mes == 2 && ano % 4 == 0 && (ano % 100 != 0 || ano % 400 == 0));
    if (dia < 1 || dia > limite) return 0;
    /* Datas do formulario seguem o horario de Brasilia; o banco guarda criacao em UTC. */
    time_t agora = time(NULL) - 3 * 3600;
    struct tm calendario;
    char hoje[11];
    if (!gmtime_r(&agora, &calendario) || !strftime(hoje, sizeof(hoje), "%Y-%m-%d", &calendario)) return 0;
    return strcmp(data, hoje) <= 0;
}

static cJSON *validar_formulario(cJSON *dados, const char *tipo) {
    cJSON *campos = cJSON_CreateObject();
    if (!campos) return NULL;
    const char *permitidos = !strcmp(tipo, "login") ? "|email|senha|" :
        !strcmp(tipo, "moradias") ? "|codigo|bairro|referencia|moradores|" :
        !strcmp(tipo, "checkins") ? "|codigo|calor|sono|ar|sombra|agua|sensivel|" :
        "|codigo|data|situacao|acao|";
    for (cJSON *campo = dados->child; campo; campo = campo->next) {
        char busca[128];
        if (!campo->string || strlen(campo->string) > 100) {
            marcar(campos, "formulario", "Campo desconhecido."); continue;
        }
        snprintf(busca, sizeof(busca), "|%s|", campo->string);
        if (strchr(campo->string, '|') || !strstr(permitidos, busca))
            marcar(campos, "formulario", "O formulário contém campo desconhecido.");
        for (cJSON *anterior = dados->child; anterior != campo; anterior = anterior->next)
            if (!strcmp(anterior->string, campo->string)) marcar(campos, "formulario", "O formulário contém campo repetido.");
    }
    if (!strcmp(tipo, "login")) {
        char *email = validar_texto(dados, "email", 3, 254, 0, campos);
        if (email) {
            for (char *p = email; *p; p++) if (*p >= 'A' && *p <= 'Z') *p = (char)(*p + 'a' - 'A');
            char *arroba = strchr(email, '@');
            char *ponto = arroba ? strrchr(arroba + 1, '.') : NULL;
            if (strlen(email) > 254 || !arroba || arroba == email || strchr(arroba + 1, '@') ||
                !ponto || ponto == arroba + 1 || !ponto[1] || strpbrk(email, " \r\n\t"))
                marcar(campos, "email", "Informe um e-mail válido.");
        }
        cJSON *senha = cJSON_GetObjectItemCaseSensitive(dados, "senha");
        if (!cJSON_IsString(senha) || strlen(senha->valuestring) < 6 || strlen(senha->valuestring) > 128 ||
            caracteres(senha->valuestring) < 0) marcar(campos, "senha", "Informe uma senha de 6 a 128 caracteres.");
        return campos;
    }
    char *codigo = validar_texto(dados, "codigo", 7, 10, 0, campos);
    if (codigo) {
        for (char *p = codigo; *p; p++) *p = (char)toupper((unsigned char)*p);
        int valido = !strncmp(codigo, "MOR-", 4), positivo = 0;
        for (size_t i = 4; codigo[i]; i++) {
            if (!isdigit((unsigned char)codigo[i])) valido = 0;
            if (codigo[i] >= '1' && codigo[i] <= '9') positivo = 1;
        }
        if (!valido || !positivo) marcar(campos, "codigo", "Use MOR- e de 3 a 6 números, maiores que zero (ex.: MOR-001).");
    }
    if (!strcmp(tipo, "moradias")) {
        validar_texto(dados, "bairro", 2, 80, 0, campos);
        validar_texto(dados, "referencia", 0, 160, 1, campos);
        validar_numero(dados, "moradores", 1, 30, campos);
    } else if (!strcmp(tipo, "checkins")) {
        const char *numeros[] = {"calor", "sono", "agua"};
        const char *booleanos[] = {"ar", "sombra", "sensivel"};
        for (int i = 0; i < 3; i++) {
            validar_numero(dados, numeros[i], 0, 2, campos);
            if (!cJSON_IsBool(cJSON_GetObjectItemCaseSensitive(dados, booleanos[i])))
                marcar(campos, booleanos[i], "Selecione sim ou não.");
        }
    } else {
        char *data = validar_texto(dados, "data", 10, 10, 0, campos);
        if (data && !data_valida(data)) marcar(campos, "data", "Informe uma data válida, até hoje.");
        char *situacao = validar_texto(dados, "situacao", 1, 20, 0, campos);
        if (situacao && strcmp(situacao, "Pendente") && strcmp(situacao, "Em atendimento") && strcmp(situacao, "Concluído"))
            marcar(campos, "situacao", "Selecione uma situação válida.");
        validar_texto(dados, "acao", 10, 1000, 0, campos);
    }
    return campos;
}

static cJSON *usuario_json(const Usuario *usuario) {
    cJSON *dados = cJSON_CreateObject();
    cJSON_AddStringToObject(dados, "id", usuario->id);
    cJSON_AddStringToObject(dados, "nome", usuario->nome);
    cJSON_AddStringToObject(dados, "email", usuario->email);
    return dados;
}

static cJSON *ler_json(const Requisicao *requisicao) {
    if (memchr(requisicao->corpo, '\0', requisicao->tamanho)) return NULL;
    /* cJSON representa strings C: um NUL escapado nao pode truncar campos. */
    for (size_t i = 0; i < requisicao->tamanho; i++) {
        if (requisicao->corpo[i] == '\\' && i + 1 < requisicao->tamanho) {
            i++;
            if (requisicao->corpo[i] == 'u' && i + 4 < requisicao->tamanho &&
                !strncmp(requisicao->corpo + i + 1, "0000", 4)) return NULL;
        }
    }
    cJSON *dados = cJSON_ParseWithLengthOpts(requisicao->corpo, requisicao->tamanho + 1, NULL, 1);
    if (!cJSON_IsObject(dados)) { cJSON_Delete(dados); return NULL; }
    return dados;
}

static enum MHD_Result atender_api(struct MHD_Connection *conexao, const char *url,
                                   const char *metodo, const Requisicao *requisicao) {
    if (((!strcmp(url, "/api/v1/auth/login") || !strcmp(url, "/api/v1/auth/logout")) && strcmp(metodo, "POST")) ||
        ((!strcmp(url, "/api/v1/auth/me") || !strcmp(url, "/api/v1/health")) && strcmp(metodo, "GET")))
        return erro(conexao, 405, "METHOD_NOT_ALLOWED", "Método não permitido.", NULL);
    int login = !strcmp(url, "/api/v1/auth/login") && !strcmp(metodo, "POST");
    int saude = !strcmp(url, "/api/v1/health") && !strcmp(metodo, "GET");
    int sair = !strcmp(url, "/api/v1/auth/logout") && !strcmp(metodo, "POST");
    Usuario usuario;
    memset(&usuario, 0, sizeof(usuario));
    char usuario_id[24] = "", jti[33] = "";
    if (!login && !saude) {
        const char *autorizacao = MHD_lookup_connection_value(conexao, MHD_HEADER_KIND, "Authorization");
        if (!autorizacao || strncmp(autorizacao, "Bearer ", 7) || strlen(autorizacao + 7) > 1023 ||
            !token_ler(autorizacao + 7, chave_jwt, usuario_id, jti))
            return erro(conexao, 401, "AUTH_REQUIRED", "Entre novamente para continuar.", NULL);
        int valida = banco_sessao_valida(jti, usuario_id);
        if (valida != 1) return erro(conexao, valida < 0 ? 500 : 401,
            valida < 0 ? "DATABASE_ERROR" : "AUTH_REQUIRED",
            valida < 0 ? "Não foi possível consultar a sessão." : "Sua sessão terminou. Entre novamente.", NULL);
    }
    if (saude) {
        cJSON *dados = cJSON_CreateObject();
        cJSON_AddStringToObject(dados, "status", "ok");
        cJSON_AddStringToObject(dados, "database", "mysql");
        int conectado = banco_usuario_email("coordenador@climaacolhe.org", &usuario);
        if (conectado < 0) {
            cJSON_Delete(dados);
            return erro(conexao, 500, "DATABASE_ERROR", "Banco de dados indisponível.", NULL);
        }
        cJSON_AddBoolToObject(dados, "connected", 1);
        return responder_json(conexao, 200, dados);
    }
    if (sair) {
        if (requisicao->tamanho) return erro(conexao, 400, "INVALID_REQUEST", "O encerramento de sessão não recebe formulário.", NULL);
        if (!banco_encerrar_sessao(jti)) return erro(conexao, 500, "DATABASE_ERROR", "Não foi possível encerrar a sessão.", NULL);
        return responder(conexao, 204, "application/json", NULL, 0);
    }
    if (!strcmp(url, "/api/v1/auth/me") && !strcmp(metodo, "GET")) {
        int encontrado = banco_usuario_id(usuario_id, &usuario);
        if (encontrado != 1) return erro(conexao, encontrado < 0 ? 500 : 401,
            encontrado < 0 ? "DATABASE_ERROR" : "AUTH_REQUIRED", "Não foi possível consultar o acesso.", NULL);
        cJSON *dados = cJSON_CreateObject(); cJSON_AddItemToObject(dados, "user", usuario_json(&usuario));
        return responder_json(conexao, 200, dados);
    }
    const char *tipo = !strcmp(url, "/api/v1/moradias") ? "moradias" :
        !strcmp(url, "/api/v1/checkins") ? "checkins" :
        !strcmp(url, "/api/v1/intervencoes") ? "intervencoes" : NULL;
    if (!login && !tipo) return erro(conexao, 404, "NOT_FOUND", "Recurso não encontrado.", NULL);
    if (!strcmp(metodo, "GET")) {
        cJSON *registros = banco_listar(tipo);
        if (!registros) return erro(conexao, 500, "DATABASE_ERROR", "Não foi possível consultar os registros.", NULL);
        cJSON *dados = cJSON_CreateObject(); cJSON_AddItemToObject(dados, tipo, registros);
        return responder_json(conexao, 200, dados);
    }
    const char *conteudo = MHD_lookup_connection_value(conexao, MHD_HEADER_KIND, "Content-Type");
    if (!conteudo || strncasecmp(conteudo, "application/json", 16) ||
        (conteudo[16] && conteudo[16] != ';'))
        return erro(conexao, 415, "JSON_REQUIRED", "Envie o formulário como JSON.", NULL);
    cJSON *entrada = ler_json(requisicao);
    if (!entrada) return erro(conexao, 400, "INVALID_JSON", "O formulário contém JSON inválido.", NULL);
    cJSON *campos = validar_formulario(entrada, login ? "login" : tipo);
    enum MHD_Result resultado;
    if (!campos) resultado = erro(conexao, 500, "SERVER_ERROR", "Memória indisponível.", NULL);
    else if (campos->child) {
        resultado = erro(conexao, 422, "VALIDATION_ERROR", "Revise os campos indicados.", campos);
        campos = NULL;
    } else if (login) {
        int encontrado = banco_usuario_email(cJSON_GetObjectItemCaseSensitive(entrada, "email")->valuestring, &usuario);
        if (encontrado < 0) resultado = erro(conexao, 500, "DATABASE_ERROR", "Não foi possível consultar o acesso.", NULL);
        else if (!encontrado || !senha_confere(cJSON_GetObjectItemCaseSensitive(entrada, "senha")->valuestring, &usuario))
            resultado = erro(conexao, 401, "INVALID_CREDENTIALS", "E-mail ou senha incorretos.", NULL);
        else {
            char token[1024] = "";
            long long expira;
            if (!token_criar(&usuario, chave_jwt, token, jti, &expira) || !banco_criar_sessao(jti, usuario.id, expira))
                resultado = erro(conexao, 500, "SESSION_ERROR", "Não foi possível iniciar a sessão.", NULL);
            else {
                cJSON *dados = cJSON_CreateObject();
                cJSON_AddStringToObject(dados, "accessToken", token);
                cJSON_AddNumberToObject(dados, "expiresIn", expira - (long long)time(NULL));
                cJSON_AddItemToObject(dados, "user", usuario_json(&usuario));
                resultado = responder_json(conexao, 200, dados);
            }
            OPENSSL_cleanse(token, sizeof(token));
        }
    } else {
        cJSON *registro = NULL;
        int status = banco_salvar(tipo, entrada, &registro);
        if (status == 201) {
            const char *nome = !strcmp(tipo, "moradias") ? "moradia" : !strcmp(tipo, "checkins") ? "checkin" : "intervencao";
            cJSON *dados = cJSON_CreateObject(); cJSON_AddItemToObject(dados, nome, registro);
            resultado = responder_json(conexao, 201, dados);
        } else {
            cJSON_Delete(registro);
            cJSON *detalhes = cJSON_CreateObject();
            if (status == 409) {
                marcar(detalhes, "codigo", "Este código já foi cadastrado.");
                resultado = erro(conexao, 409, "DUPLICATE_MORADIA", "Esta moradia já está cadastrada.", detalhes);
            } else if (status == 422) {
                marcar(detalhes, "codigo", "Selecione uma moradia cadastrada.");
                resultado = erro(conexao, 422, "MORADIA_NOT_FOUND", "Cadastre a moradia antes deste atendimento.", detalhes);
            } else {
                cJSON_Delete(detalhes);
                resultado = erro(conexao, 500, "DATABASE_ERROR", "Não foi possível salvar o registro.", NULL);
            }
        }
    }
    cJSON_Delete(campos);
    cJSON *senha = cJSON_GetObjectItemCaseSensitive(entrada, "senha");
    if (cJSON_IsString(senha)) OPENSSL_cleanse(senha->valuestring, strlen(senha->valuestring));
    cJSON_Delete(entrada);
    OPENSSL_cleanse(&usuario, sizeof(usuario));
    return resultado;
}

static enum MHD_Result servir_arquivo(struct MHD_Connection *conexao, const char *url, const char *metodo) {
    if (strcmp(metodo, "GET")) return erro(conexao, 405, "METHOD_NOT_ALLOWED", "Método não permitido.", NULL);
    const char *caminho = !strcmp(url, "/") ? "/index.html" : url;
    const char *permitidos[] = {
        "/index.html", "/inicio.html", "/login.html", "/cadastro.html", "/checkin.html",
        "/painel.html", "/intervencao.html", "/style.css", "/assets/logo.svg",
        "/js/config.js", "/js/storage.js", "/js/auth.js", "/js/iptd.js", "/js/api.js",
        "/js/painel.js", "/js/validation.js", "/js/weather.js", "/js/ui.js", "/js/app.js", "/js/login-redirecionar.js"
    };
    int permitido = 0;
    for (size_t i = 0; i < sizeof(permitidos) / sizeof(*permitidos); i++)
        if (!strcmp(caminho, permitidos[i])) permitido = 1;
    if (!permitido) return erro(conexao, 404, "NOT_FOUND", "Arquivo não encontrado.", NULL);
    FILE *arquivo = fopen(caminho + 1, "rb");
    if (!arquivo) return erro(conexao, 404, "NOT_FOUND", "Arquivo não encontrado.", NULL);
    if (fseek(arquivo, 0, SEEK_END)) { fclose(arquivo); return erro(conexao, 500, "FILE_ERROR", "Falha ao ler o arquivo.", NULL); }
    long tamanho = ftell(arquivo);
    rewind(arquivo);
    if (tamanho < 0 || tamanho > 1024 * 1024) { fclose(arquivo); return erro(conexao, 500, "FILE_ERROR", "Arquivo inválido.", NULL); }
    char *corpo = malloc((size_t)tamanho + 1);
    if (!corpo) { fclose(arquivo); return erro(conexao, 500, "SERVER_ERROR", "Memória indisponível.", NULL); }
    if (fread(corpo, 1, (size_t)tamanho, arquivo) != (size_t)tamanho) {
        fclose(arquivo); free(corpo); return erro(conexao, 500, "FILE_ERROR", "Falha ao ler o arquivo.", NULL);
    }
    fclose(arquivo);
    const char *extensao = strrchr(caminho, '.');
    const char *tipo = !strcmp(extensao, ".css") ? "text/css; charset=utf-8" :
        !strcmp(extensao, ".js") ? "application/javascript; charset=utf-8" :
        !strcmp(extensao, ".svg") ? "image/svg+xml" : "text/html; charset=utf-8";
    enum MHD_Result resultado = responder(conexao, 200, tipo, corpo, (size_t)tamanho);
    free(corpo);
    return resultado;
}

static int verificar_cabecalhos(struct MHD_Connection *conexao, const char *metodo) {
    char local[96], ip[96];
    snprintf(local, sizeof(local), "localhost:%u", porta);
    snprintf(ip, sizeof(ip), "127.0.0.1:%u", porta);
    const char *host = MHD_lookup_connection_value(conexao, MHD_HEADER_KIND, "Host");
    if (!host || (strcasecmp(host, local) && strcmp(host, ip))) return 403;
    if (!strcmp(metodo, "POST")) {
        const char *origem = MHD_lookup_connection_value(conexao, MHD_HEADER_KIND, "Origin");
        snprintf(local, sizeof(local), "http://localhost:%u", porta);
        snprintf(ip, sizeof(ip), "http://127.0.0.1:%u", porta);
        if (origem && strcmp(origem, local) && strcmp(origem, ip)) return 403;
    }
    const char *comprimento = MHD_lookup_connection_value(conexao, MHD_HEADER_KIND, "Content-Length");
    if (comprimento) {
        char *fim;
        errno = 0;
        unsigned long tamanho = strtoul(comprimento, &fim, 10);
        if (!isdigit((unsigned char)*comprimento) || *fim || errno) return 400;
        if (tamanho > LIMITE_CORPO) return 413;
    }
    return 0;
}

static enum MHD_Result atender(void *contexto, struct MHD_Connection *conexao,
    const char *url, const char *metodo, const char *versao,
    const char *dados, size_t *tamanho_dados, void **contexto_requisicao) {
    (void)contexto; (void)versao;
    Requisicao *requisicao = *contexto_requisicao;
    if (!requisicao) {
        requisicao = calloc(1, sizeof(*requisicao));
        if (!requisicao) return MHD_NO;
        *contexto_requisicao = requisicao;
        requisicao->erro = verificar_cabecalhos(conexao, metodo);
        if (!strcmp(metodo, "GET") || !strcmp(metodo, "POST") || !strcmp(metodo, "OPTIONS")) {
            if (strstr(url, "..") || strchr(url, '\\')) requisicao->erro = 400;
        } else requisicao->erro = 405;
        if (!requisicao->erro) return MHD_YES;
    }
    if (requisicao->respondida) { *tamanho_dados = 0; return MHD_YES; }
    if (*tamanho_dados) {
        if (*tamanho_dados > LIMITE_CORPO - requisicao->tamanho) requisicao->erro = 413;
        else if (!requisicao->erro) {
            memcpy(requisicao->corpo + requisicao->tamanho, dados, *tamanho_dados);
            requisicao->tamanho += *tamanho_dados;
        }
        *tamanho_dados = 0;
        return MHD_YES;
    }
    requisicao->respondida = 1;
    if (requisicao->erro) return erro(conexao, requisicao->erro, "INVALID_REQUEST",
        requisicao->erro == 413 ? "O formulário excede o limite de 8 KB." :
        requisicao->erro == 403 ? "Origem não autorizada." :
        requisicao->erro == 405 ? "Método não permitido." : "Requisição inválida.", NULL);
    if (!strcmp(metodo, "OPTIONS")) return responder(conexao, 204, "application/json", NULL, 0);
    if (strncmp(url, "/api/", 5)) return servir_arquivo(conexao, url, metodo);
    if (mysql_thread_init()) return erro(conexao, 500, "DATABASE_ERROR", "Banco de dados indisponível.", NULL);
    enum MHD_Result resultado = atender_api(conexao, url, metodo, requisicao);
    mysql_thread_end();
    return resultado;
}

static void concluir(void *contexto, struct MHD_Connection *conexao, void **contexto_requisicao,
                     enum MHD_RequestTerminationCode motivo) {
    (void)contexto; (void)conexao; (void)motivo;
    Requisicao *requisicao = *contexto_requisicao;
    if (requisicao) { OPENSSL_cleanse(requisicao, sizeof(*requisicao)); free(requisicao); }
    *contexto_requisicao = NULL;
}

static void interromper(int sinal) { (void)sinal; executando = 0; }

static const char *ambiente(const char *nome, const char *padrao) {
    const char *valor = getenv(nome);
    return valor && *valor ? valor : padrao;
}

static int numero_porta(const char *texto, unsigned short *valor) {
    char *fim;
    errno = 0;
    unsigned long numero = strtoul(texto, &fim, 10);
    if (!isdigit((unsigned char)*texto) || *fim || errno || !numero || numero > 65535) return 0;
    *valor = (unsigned short)numero;
    return 1;
}

int main(int argc, char **argv) {
    unsigned short porta_banco;
    chave_jwt = getenv("CLIMA_CHAVE_JWT");
    const char *usuario_banco = getenv("DB_USER");
    const char *senha_banco = getenv("DB_PASSWORD");
    if (argc > 2 || (argc == 2 && !numero_porta(argv[1], &porta)) ||
        !numero_porta(ambiente("DB_PORT", "3306"), &porta_banco)) {
        fprintf(stderr, "Uso: ./climaacolhe [porta de 1 a 65535]. Confira tambem DB_PORT.\n"); return 1;
    }
    if (!chave_jwt || strlen(chave_jwt) < 32 || strlen(chave_jwt) > 4096 ||
        !usuario_banco || !*usuario_banco || !senha_banco) {
        fprintf(stderr, "Defina DB_USER, DB_PASSWORD e CLIMA_CHAVE_JWT (32 a 4096 caracteres).\n"); return 1;
    }
    if (mysql_library_init(0, NULL, NULL)) {
        fprintf(stderr, "Nao foi possivel iniciar a biblioteca MySQL.\n"); return 1;
    }
    if (!banco_conectar(ambiente("DB_HOST", "127.0.0.1"), usuario_banco, senha_banco,
        ambiente("DB_NAME", "climaacolhe_final"), porta_banco)) {
        fprintf(stderr, "Nao foi possivel conectar ao MySQL. Confira as variaveis DB_ e importe banco.sql.\n");
        mysql_library_end(); return 1;
    }
    struct sockaddr_in endereco;
    memset(&endereco, 0, sizeof(endereco));
    endereco.sin_family = AF_INET;
    endereco.sin_port = htons(porta);
    endereco.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    signal(SIGINT, interromper);
    signal(SIGTERM, interromper);
    struct MHD_Daemon *servidor = MHD_start_daemon(MHD_USE_INTERNAL_POLLING_THREAD, porta,
        NULL, NULL, atender, NULL,
        MHD_OPTION_SOCK_ADDR, (struct sockaddr *)&endereco,
        MHD_OPTION_CONNECTION_LIMIT, (unsigned int)16,
        MHD_OPTION_CONNECTION_TIMEOUT, (unsigned int)10,
        MHD_OPTION_CONNECTION_MEMORY_LIMIT, (size_t)32768,
        MHD_OPTION_NOTIFY_COMPLETED, concluir, NULL,
        MHD_OPTION_END);
    if (!servidor) {
        fprintf(stderr, "Nao foi possivel abrir a porta %u.\n", porta);
        banco_fechar(); mysql_library_end(); return 1;
    }
    printf("ClimaAcolhe: http://localhost:%u\nPressione Ctrl+C para encerrar.\n", porta);
    fflush(stdout);
    while (executando) sleep(1);
    MHD_stop_daemon(servidor);
    banco_fechar();
    mysql_library_end();
    return 0;
}
