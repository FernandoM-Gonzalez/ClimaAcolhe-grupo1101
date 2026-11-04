#include "auth.h"
#include <ctype.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* O cabecalho informa que o token usa JWT com assinatura HMAC-SHA256. */
static const char CABECALHO[] = "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9";

static int valor_hexadecimal(char letra) {
    if (letra >= '0' && letra <= '9') return letra - '0';
    if (letra >= 'a' && letra <= 'f') return letra - 'a' + 10;
    return -1;
}

static int ler_hexadecimal(const char *texto, unsigned char *saida, size_t tamanho) {
    if (strlen(texto) != tamanho * 2) return 0;
    for (size_t i = 0; i < tamanho; i++) {
        int primeiro = valor_hexadecimal(texto[i * 2]);
        int segundo = valor_hexadecimal(texto[i * 2 + 1]);
        if (primeiro < 0 || segundo < 0) return 0;
        saida[i] = (unsigned char)(primeiro * 16 + segundo);
    }
    return 1;
}

int senha_confere(const char *senha, const Usuario *usuario) {
    unsigned char sal[16], esperado[32], calculado[32];
    if (!senha || strlen(senha) > 128 ||
        !ler_hexadecimal(usuario->sal, sal, sizeof sal) ||
        !ler_hexadecimal(usuario->senha_hash, esperado, sizeof esperado)) return 0;
    if (!PKCS5_PBKDF2_HMAC(senha, (int)strlen(senha), sal, sizeof sal,
                           210000, EVP_sha256(), sizeof calculado, calculado)) return 0;
    int confere = CRYPTO_memcmp(esperado, calculado, sizeof calculado) == 0;
    OPENSSL_cleanse(calculado, sizeof calculado);
    return confere;
}

static int base64_url(const unsigned char *dados, size_t tamanho,
                     char *saida, size_t capacidade) {
    size_t necessario = 4 * ((tamanho + 2) / 3);
    if (necessario + 1 > capacidade) return 0;
    int quantidade = EVP_EncodeBlock((unsigned char *)saida, dados, (int)tamanho);
    for (int i = 0; i < quantidade; i++) {
        if (saida[i] == '+') saida[i] = '-';
        if (saida[i] == '/') saida[i] = '_';
    }
    while (quantidade > 0 && saida[quantidade - 1] == '=') quantidade--;
    saida[quantidade] = '\0';
    return 1;
}

static int assinar(const char *texto, const char *segredo, char assinatura[45]) {
    unsigned char resumo[EVP_MAX_MD_SIZE];
    unsigned int quantidade = 0;
    if (!HMAC(EVP_sha256(), segredo, (int)strlen(segredo),
              (const unsigned char *)texto, strlen(texto), resumo, &quantidade)) return 0;
    return quantidade == 32 && base64_url(resumo, quantidade, assinatura, 45);
}

int token_criar(const Usuario *usuario, const char *segredo, char token[1024],
                char jti[33], long long *expira_em) {
    unsigned char aleatorio[16];
    char conteudo[700], assinatura[45];
    long long agora = (long long)time(NULL);
    if (strlen(segredo) < 32 || !RAND_bytes(aleatorio, sizeof aleatorio)) return 0;
    for (size_t i = 0; i < sizeof aleatorio; i++) {
        snprintf(jti + i * 2, 3, "%02x", aleatorio[i]);
    }
    cJSON *dados = cJSON_CreateObject();
    if (!dados) return 0;
    cJSON_AddStringToObject(dados, "iss", "climaacolhe");
    cJSON_AddStringToObject(dados, "aud", "climaacolhe-web");
    cJSON_AddStringToObject(dados, "sub", usuario->id);
    cJSON_AddStringToObject(dados, "jti", jti);
    cJSON_AddNumberToObject(dados, "iat", (double)agora);
    cJSON_AddNumberToObject(dados, "exp", (double)(agora + 3600));
    char *json = cJSON_PrintUnformatted(dados);
    cJSON_Delete(dados);
    if (!json) return 0;
    int valido = base64_url((const unsigned char *)json, strlen(json), conteudo, sizeof conteudo);
    cJSON_free(json);
    if (!valido) return 0;
    int quantidade = snprintf(token, 1024, "%s.%s", CABECALHO, conteudo);
    if (quantidade < 0 || quantidade > 970 || !assinar(token, segredo, assinatura)) return 0;
    snprintf(token + quantidade, 1024 - (size_t)quantidade, ".%s", assinatura);
    *expira_em = agora + 3600;
    return 1;
}

static int texto_igual(const cJSON *objeto, const char *campo, const char *esperado) {
    const cJSON *valor = cJSON_GetObjectItemCaseSensitive(objeto, campo);
    return cJSON_IsString(valor) && strcmp(valor->valuestring, esperado) == 0;
}

int token_ler(const char *token, const char *segredo, char usuario_id[24], char jti[33]) {
    char copia[1024], assinatura[45], base64[704];
    unsigned char conteudo[704];
    size_t tamanho = token ? strlen(token) : 0;
    if (!tamanho || tamanho >= sizeof copia || strlen(segredo) < 32) return 0;
    memcpy(copia, token, tamanho + 1);
    char *primeiro = strchr(copia, '.');
    char *segundo = primeiro ? strchr(primeiro + 1, '.') : NULL;
    if (!segundo || strchr(segundo + 1, '.') || strlen(segundo + 1) != 43) return 0;
    *segundo = '\0';
    if (!assinar(copia, segredo, assinatura) ||
        CRYPTO_memcmp(assinatura, segundo + 1, 43) != 0) return 0;
    *primeiro = '\0';
    if (strcmp(copia, CABECALHO) != 0) return 0;

    tamanho = strlen(primeiro + 1);
    if (!tamanho || tamanho % 4 == 1 || tamanho > 690) return 0;
    for (size_t i = 0; i < tamanho; i++) {
        char letra = primeiro[1 + i];
        if (!isalnum((unsigned char)letra) && letra != '-' && letra != '_') return 0;
        base64[i] = letra == '-' ? '+' : letra == '_' ? '/' : letra;
    }
    size_t preenchido = tamanho;
    while (preenchido % 4) base64[preenchido++] = '=';
    base64[preenchido] = '\0';
    int quantidade = EVP_DecodeBlock(conteudo, (unsigned char *)base64, (int)preenchido);
    if (quantidade < 0) return 0;
    quantidade -= (int)(preenchido - tamanho);
    if (quantidade <= 0 || memchr(conteudo, 0, (size_t)quantidade)) return 0;
    conteudo[quantidade] = '\0';
    cJSON *dados = cJSON_ParseWithLengthOpts((char *)conteudo, (size_t)quantidade + 1, NULL, 1);
    const cJSON *sub = cJSON_GetObjectItemCaseSensitive(dados, "sub");
    const cJSON *identificador = cJSON_GetObjectItemCaseSensitive(dados, "jti");
    const cJSON *inicio = cJSON_GetObjectItemCaseSensitive(dados, "iat");
    const cJSON *fim = cJSON_GetObjectItemCaseSensitive(dados, "exp");
    long long agora = (long long)time(NULL);
    int valido = cJSON_IsObject(dados) && texto_igual(dados, "iss", "climaacolhe") &&
        texto_igual(dados, "aud", "climaacolhe-web") && cJSON_IsString(sub) &&
        strlen(sub->valuestring) > 0 && strlen(sub->valuestring) <= 20 &&
        sub->valuestring[0] != '0' && cJSON_IsString(identificador) &&
        strlen(identificador->valuestring) == 32 && cJSON_IsNumber(inicio) && cJSON_IsNumber(fim);
    if (valido) {
        valido = inicio->valuedouble > 0 && inicio->valuedouble <= (double)(agora + 60) &&
            fim->valuedouble > (double)agora && fim->valuedouble <= (double)(agora + 3600);
    }
    if (valido) {
        valido = inicio->valuedouble == (double)(long long)inicio->valuedouble &&
            fim->valuedouble == (double)(long long)fim->valuedouble &&
            fim->valuedouble > inicio->valuedouble && fim->valuedouble - inicio->valuedouble <= 3600;
        for (size_t i = 0; sub->valuestring[i]; i++) {
            if (!isdigit((unsigned char)sub->valuestring[i])) valido = 0;
        }
        for (size_t i = 0; i < 32; i++) {
            if (valor_hexadecimal(identificador->valuestring[i]) < 0) valido = 0;
        }
    }
    if (valido) {
        snprintf(usuario_id, 24, "%s", sub->valuestring);
        snprintf(jti, 33, "%s", identificador->valuestring);
    }
    cJSON_Delete(dados);
    return valido;
}
