"""Verifica a API em uma instalacao local com banco vazio e descartavel."""
import argparse
import datetime
import json
import urllib.error
import urllib.parse
import urllib.request

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--base-url', default='http://127.0.0.1:18081')
    parser.add_argument('--banco-de-teste', action='store_true', required=True,
                        help='Confirma que esta instalacao usa um banco descartavel.')
    args = parser.parse_args()
    address = urllib.parse.urlsplit(args.base_url)
    if address.scheme != 'http' or address.hostname not in ('127.0.0.1', 'localhost') or address.path not in ('', '/') or address.query or address.fragment or address.username:
        parser.error('Use somente a origem HTTP de uma instalacao local de teste.')
    BASE = args.base_url.rstrip('/')
    token = None
    passed = []

    def call(path, method='GET', payload=None, authenticated=True, raw=None):
        headers = {'Origin': BASE}
        if authenticated and token:
            headers['Authorization'] = 'Bearer ' + token
        if payload is not None or raw is not None:
            headers['Content-Type'] = 'application/json'
        request = urllib.request.Request(BASE + path, method=method, headers=headers,
            data=raw if raw is not None else None if payload is None else json.dumps(payload, ensure_ascii=False).encode())
        try:
            response = urllib.request.urlopen(request, timeout=15)
        except urllib.error.HTTPError as error:
            response = error
        with response:
            body = response.read()
            try:
                value = json.loads(body) if body else None
            except ValueError:
                value = body.decode('utf-8')
            return response.status, value

    def check(name, value):
        if not value:
            raise AssertionError(name)
        passed.append(name)
        print(json.dumps({'test': name, 'ok': True}), flush=True)

    try:
        check('pagina original servida', call('/')[0] == 200)
        check('banco responde', call('/api/v1/health')[1].get('connected') is True)
        check('fonte do backend nao e publica', call('/backend/servidor.c')[0] == 404)
        check('sem painel de controle', call('/control-api/status')[0] == 404)
        check('sem tela de administrador', call('/admin.html')[0] == 404)
        check('autenticacao obrigatoria', call('/api/v1/moradias', authenticated=False)[0] == 401)
        status, value = call('/api/v1/auth/login', 'POST', {'email': 'coordenador@climaacolhe.org', 'senha': 'errada123'}, False)
        check('senha incorreta rejeitada', status == 401)
        status, value = call('/api/v1/auth/login', 'POST', {'email': 'coordenador@climaacolhe.org', 'senha': 'Clima123!'}, False)
        check('login no MySQL', status == 200 and bool(value.get('accessToken')))
        token = value['accessToken']
        check('usuario sem perfil administrador', value['user']['nome'] == 'Coordenação' and 'role' not in value['user'])
        check('sessao autenticada', call('/api/v1/auth/me')[0] == 200)
        check('sem API administrativa', call('/api/v1/admin/usuarios')[0] == 404)
        check('banco de teste vazio', all(call('/api/v1/' + tabela)[1][tabela] == [] for tabela in ('moradias', 'checkins', 'intervencoes')))

        house = {'codigo': ' mor-900001 ', 'bairro': "Vila d'Água", 'referencia': "Perto da praça d'Água", 'moradores': 4}
        status, value = call('/api/v1/moradias', 'POST', house)
        check('cadastro persistido e normalizado', status == 201 and value['moradia']['codigo'] == 'MOR-900001')
        check('acentos e apostrofos preservados', value['moradia']['bairro'] == "Vila d'Água")
        check('codigo duplicado rejeitado', call('/api/v1/moradias', 'POST', house)[0] == 409)
        for code in ('MOR-000', 'MOR-12', 'MOR-1234567', "MOR-001' OR 1=1"):
            check('codigo invalido ' + code, call('/api/v1/moradias', 'POST', {**house, 'codigo': code})[0] == 422)
        check('numero fracionado rejeitado', call('/api/v1/moradias', 'POST', {**house, 'codigo': 'MOR-900003', 'moradores': 1.5})[0] == 422)
        check('bairro vazio rejeitado', call('/api/v1/moradias', 'POST', {**house, 'codigo': 'MOR-900003', 'bairro': ' '})[0] == 422)
        check('texto SQL e armazenado como texto', call('/api/v1/moradias', 'POST', {**house, 'codigo': 'MOR-900003', 'bairro': "Bairro'); DROP TABLE usuarios;--"})[0] == 201)

        answers = {'codigo': 'MOR-900001', 'calor': 0, 'sono': 0, 'agua': 0,
                   'ar': False, 'sombra': False, 'sensivel': False}
        for changes, total, priority in [({}, 0, 'Baixa'), ({'calor': 1, 'sono': 1, 'agua': 1}, 3, 'Baixa'),
            ({'calor': 1, 'sono': 1, 'agua': 2}, 4, 'Média'),
            ({'calor': 2, 'sono': 2, 'agua': 2}, 6, 'Média'),
            ({'calor': 2, 'sono': 2, 'agua': 2, 'ar': True}, 7, 'Alta'),
            ({'calor': 2, 'sono': 2, 'agua': 2, 'ar': True, 'sombra': True, 'sensivel': True}, 10, 'Alta')]:
            status, value = call('/api/v1/checkins', 'POST', {**answers, **changes})
            record = value.get('checkin', {})
            check('IPTD ' + str(total) + ' ' + priority, status == 201 and record.get('total') == total and record.get('prioridade') == priority)
            check('booleanos JSON no IPTD ' + str(total), all(type(record[k]) is bool for k in ('ar', 'sombra', 'sensivel')))
        check('historico de checkins mantido', len(call('/api/v1/checkins')[1]['checkins']) == 6)
        check('pontuacao enviada pelo cliente rejeitada', call('/api/v1/checkins', 'POST', {**answers, 'total': 10})[0] == 422)
        check('resposta ausente rejeitada', call('/api/v1/checkins', 'POST', {k: v for k, v in answers.items() if k != 'sensivel'})[0] == 422)
        check('booleano numerico rejeitado', call('/api/v1/checkins', 'POST', {**answers, 'ar': 1})[0] == 422)
        check('moradia inexistente rejeitada', call('/api/v1/checkins', 'POST', {**answers, 'codigo': 'MOR-999999'})[0] == 422)

        intervention = {'codigo': 'MOR-900001', 'data': (datetime.datetime.now(datetime.timezone.utc) - datetime.timedelta(hours=3)).date().isoformat(),
                        'situacao': 'Em atendimento', 'acao': "Orientação à família e distribuição de água."}
        status, value = call('/api/v1/intervencoes', 'POST', intervention)
        check('intervencao persistida', status == 201 and value['intervencao']['situacao'] == 'Em atendimento')
        check('conclusao persistida', call('/api/v1/intervencoes', 'POST', {**intervention, 'situacao': 'Concluído'})[0] == 201)
        check('historico de intervencoes mantido', len(call('/api/v1/intervencoes')[1]['intervencoes']) == 2)
        for date in ('2026-02-30', '2099-01-01'):
            check('data invalida ' + date, call('/api/v1/intervencoes', 'POST', {**intervention, 'data': date})[0] == 422)
        check('situacao invalida rejeitada', call('/api/v1/intervencoes', 'POST', {**intervention, 'situacao': 'qualquer'})[0] == 422)
        check('acao curta rejeitada', call('/api/v1/intervencoes', 'POST', {**intervention, 'acao': 'curta'})[0] == 422)
        check('JSON truncado rejeitado', call('/api/v1/moradias', 'POST', raw=b'{')[0] == 400)
        check('NUL escapado rejeitado', call('/api/v1/moradias', 'POST', raw=b'{"codigo":"MOR-900004","bairro":"aa\\u0000bb","moradores":2}')[0] == 400)
        original = token
        token = token[:-1] + ('a' if token[-1] != 'a' else 'b')
        check('JWT adulterado rejeitado', call('/api/v1/moradias')[0] == 401)
        token = original
        check('logout', call('/api/v1/auth/logout', 'POST')[0] == 204)
        check('logout revoga token no banco', call('/api/v1/moradias')[0] == 401)
        print(json.dumps({'passed': len(passed), 'allPassed': True}), flush=True)

    finally:
        if token:
            try:
                call('/api/v1/auth/logout', 'POST')
            except OSError:
                pass

if __name__ == '__main__':
    main()
