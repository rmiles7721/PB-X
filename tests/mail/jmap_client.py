#!/usr/bin/env python3
"""JMAP test client for run_mail_test.sh:  jmap_client.py <https port> <http port>  (MAIL_CA)"""
import base64, http.client, json, os, ssl, sys
HP, PP = int(sys.argv[1]), int(sys.argv[2])
ctx = ssl.create_default_context(cafile=os.environ['MAIL_CA']); ctx.check_hostname = False
def ok(c, why):
    if not c: print('FAIL:', why); sys.exit(1)
def conn(): return http.client.HTTPSConnection('127.0.0.1', HP, context=ctx, timeout=20)
def req(method, path, body=None, user='captain.obvious', pw='pw2', ctype='application/json', raw=False):
    c = conn(); h = {'Content-Type': ctype}
    if user: h['Authorization'] = 'Basic ' + base64.b64encode((user + ':' + pw).encode()).decode()
    if body is not None and not isinstance(body, bytes): body = json.dumps(body).encode()
    c.request(method, path, body=body, headers=h); r = c.getresponse(); d = r.read(); c.close()
    return r.status, (d if raw else (json.loads(d) if d and r.getheader('Content-Type', '').endswith('json') else d)), r
U = ['urn:ietf:params:jmap:core', 'urn:ietf:params:jmap:mail', 'urn:ietf:params:jmap:submission']
def api(calls, user='captain.obvious', pw='pw2'):
    s, d, _ = req('POST', '/jmap/api/', {'using': U, 'methodCalls': calls}, user, pw)
    ok(s == 200, 'api status %s %s' % (s, d)); return d['methodResponses']

# login
s, d, r = req('GET', '/.well-known/jmap', user=None)
ok(s == 401 and 'Basic' in r.getheader('WWW-Authenticate'), 'no login -> 401')
s, d, r = req('GET', '/.well-known/jmap', user='captain.obvious', pw='wrong')
ok(s == 401, 'bad password -> 401')
c = http.client.HTTPConnection('127.0.0.1', PP, timeout=10)
c.request('GET', '/.well-known/jmap', headers={'Authorization': 'Basic ' + base64.b64encode(b'captain.obvious:pw2').decode()})
ok(c.getresponse().status == 403, 'plain HTTP login refused (LoginNeedsTLS)')
s, sess, _ = req('GET', '/.well-known/jmap')
ok(s == 200 and 'urn:ietf:params:jmap:mail' in sess['capabilities'], 'session')
A = sess['primaryAccounts']['urn:ietf:params:jmap:mail']
ok(sess['username'] == 'captain.obvious@test.bbs' and A in sess['accounts'], 'account')
ok(sess['apiUrl'].startswith('https://127.0.0.1:%d/' % HP), 'apiUrl ' + sess['apiUrl'])
# request errors
s, d, _ = req('POST', '/jmap/api/', {'using': ['urn:x:nope'], 'methodCalls': []})
ok(s == 400 and d['type'].endswith('unknownCapability'), 'unknownCapability')
s, d, _ = req('POST', '/jmap/api/', b'{nope', ctype='application/json')
ok(s == 400 and d['type'].endswith('notJSON'), 'notJSON')
r = api([['Core/echo', {'hello': True}, 'e'], ['Nope/get', {'accountId': A}, 'n'], ['Email/get', {'accountId': 'x', 'ids': []}, 'x']])
ok(r[0] == ['Core/echo', {'hello': True}, 'e'], 'echo')
ok(r[1][0] == 'error' and r[1][1]['type'] == 'unknownMethod', 'unknownMethod')
ok(r[2][1]['type'] == 'accountNotFound', 'accountNotFound')
# mailboxes, query + get with a back reference
r = api([['Mailbox/get', {'accountId': A, 'ids': None}, 'm'],
         ['Email/query', {'accountId': A, 'filter': {'inMailbox': 'inbox'}, 'sort': [{'property': 'receivedAt', 'isAscending': False}], 'calculateTotal': True}, 'q'],
         ['Email/get', {'accountId': A, '#ids': {'resultOf': 'q', 'name': 'Email/query', 'path': '/ids'},
                        'properties': ['subject', 'from', 'keywords', 'mailboxIds', 'hasAttachment', 'attachments', 'textBody', 'bodyValues', 'preview', 'threadId'],
                        'fetchTextBodyValues': True}, 'g']])
boxes = {m['role']: m for m in r[0][1]['list']}
ok(set(boxes) == {'inbox', 'drafts', 'sent', 'trash'}, 'mailboxes')
ok(boxes['inbox']['totalEmails'] == r[1][1]['total'] > 0, 'inbox count')
mails = r[2][1]['list']
ok(len(mails) == r[1][1]['total'], 'get by reference')
hello = [m for m in mails if m['subject'] == 'Hello Captain'][0]
ok(hello['from'] == [{'name': 'Ann Example', 'email': 'ann@example.com'}], 'from %r' % hello['from'])
tp = hello['textBody'][0]['partId']
ok('caf\u00e9 time' in hello['bodyValues'][tp]['value'], 'text body (UTF-8)')
ok(hello['mailboxIds'] == {'inbox': True}, 'mailboxIds')
withFile = [m for m in mails if m['subject'] == 'With a file'][0]
ok(withFile['hasAttachment'] and withFile['attachments'][0]['name'] == 'stuff.zip', 'attachment listed')
# download the attachment and the whole message
s, data, _ = req('GET', '/jmap/download/%s/%s/stuff.zip?accept=application/zip' % (A, withFile['attachments'][0]['blobId']), raw=True)
ok(s == 200 and data == b'PK\x03\x04 fake zip data', 'download attachment')
s, data, _ = req('GET', '/jmap/download/%s/B%s/m.eml' % (A, hello['id']), raw=True)
ok(s == 200 and b'Subject: Hello Captain' in data, 'download message')
s, data, _ = req('GET', '/jmap/download/%s/B%s/m.eml' % (A, hello['id']), user='joe.sysop', pw='secret', raw=True)
ok(s == 404, "someone else's account")
# flags
r = api([['Email/set', {'accountId': A, 'update': {hello['id']: {'keywords/$seen': True, 'keywords/$flagged': True}}}, 's'],
         ['Email/get', {'accountId': A, 'ids': [hello['id']], 'properties': ['keywords']}, 'g']])
ok(r[0][1]['updated'] == {hello['id']: None}, 'update')
ok(r[1][1]['list'][0]['keywords'] == {'$seen': True, '$flagged': True}, 'keywords %r' % r[1][1]['list'][0]['keywords'])
# changes
st = r[1][1]['state']
r = api([['Email/changes', {'accountId': A, 'sinceState': st}, 'c'], ['Email/changes', {'accountId': A, 'sinceState': 'old'}, 'c2']])
ok(r[0][1]['created'] == [] and r[0][1]['newState'] == st, 'no changes')
ok(r[1][1]['type'] == 'cannotCalculateChanges', 'cannotCalculateChanges')
# send: upload a file, make a draft, submit it, the draft goes
s, up, _ = req('POST', '/jmap/upload/%s/' % A, b'hello file', ctype='text/plain', raw=False)
ok(s == 201 and up['size'] == 10, 'upload')
me = [{'name': 'Captain Obvious', 'email': 'captain.obvious@test.bbs'}]
r = api([['Email/set', {'accountId': A, 'create': {'d1': {
            'mailboxIds': {'drafts': True}, 'keywords': {'$draft': True, '$seen': True}, 'from': me,
            'to': [{'name': 'Friend', 'email': 'jfriend@example.com'}], 'cc': [{'email': 'joe.sysop@test.bbs'}],
            'bcc': [{'email': 'secret@example.com'}], 'subject': 'Sent by JMAP',
            'textBody': [{'partId': 't', 'type': 'text/plain'}], 'bodyValues': {'t': {'value': 'Hi from a JMAP client\n'}},
            'attachments': [{'blobId': up['blobId'], 'type': 'text/plain', 'name': 'note.txt'}]}}}, 'c'],
         ['EmailSubmission/set', {'accountId': A, 'create': {'s1': {'emailId': '#d1', 'identityId': 'I1'}},
                                  'onSuccessDestroyEmail': ['#s1']}, 'sub'],
         ['Mailbox/get', {'accountId': A, 'ids': ['drafts']}, 'mb']])
ok('d1' in r[0][1]['created'], 'draft created %r' % r[0][1])
ok(r[1][0] == 'EmailSubmission/set' and 's1' in r[1][1]['created'], 'submitted %r' % r[1])
ok(r[2][0] == 'Email/set' and r[2][1]['destroyed'] == [r[0][1]['created']['d1']['id']], 'implicit Email/set %r' % r[2])
ok(r[3][1]['list'][0]['totalEmails'] == 0, 'draft gone')
# not as someone else
r = api([['Email/set', {'accountId': A, 'create': {'d2': {'mailboxIds': {'drafts': True}, 'from': [{'email': 'joe.sysop@test.bbs'}],
            'to': [{'email': 'x@example.com'}], 'subject': 'spoof', 'bodyValues': {'t': {'value': 'x'}}, 'textBody': [{'partId': 't'}]}}}, 'c'],
         ['EmailSubmission/set', {'accountId': A, 'create': {'s2': {'emailId': '#d2', 'identityId': 'I1'}}}, 's']])
ok(r[1][1]['notCreated']['s2']['type'] == 'forbiddenFrom', 'forbiddenFrom')
api([['Email/set', {'accountId': A, 'destroy': [r[0][1]['created']['d2']['id']]}, 'x']])
# Joe got his copy
r = api([['Email/query', {'accountId': 'ajoe-sysop', 'filter': {'subject': 'Sent by JMAP'}}, 'q'],
         ['Email/get', {'accountId': 'ajoe-sysop', '#ids': {'resultOf': 'q', 'name': 'Email/query', 'path': '/ids'}, 'properties': ['to', 'cc', 'bcc', 'attachments']}, 'g']],
        user='joe.sysop', pw='secret')
ok(len(r[1][1]['list']) == 1, 'local copy to Joe %r' % r)
ok(r[1][1]['list'][0]['bcc'] is None, 'Bcc taken out')
# destroy, then the message is gone
r = api([['Email/set', {'accountId': A, 'destroy': [hello['id']]}, 'd'], ['Email/get', {'accountId': A, 'ids': [hello['id']]}, 'g']])
ok(r[0][1]['destroyed'] == [hello['id']] and r[1][1]['notFound'] == [hello['id']], 'destroy')
# push
c = conn()
c.request('GET', '/jmap/eventsource/?types=*&closeafter=no&ping=0', headers={'Authorization': 'Basic ' + base64.b64encode(b'captain.obvious:pw2').decode()})
r = c.getresponse()
ok(r.status == 200 and r.getheader('Content-Type') == 'text/event-stream', 'eventsource')
ev = r.fp.readline() + r.fp.readline()
ok(b'event: state' in ev and b'StateChange' in ev, 'state event %r' % ev)
c.close()
print('jmap ok')
