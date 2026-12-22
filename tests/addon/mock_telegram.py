#!/usr/bin/env python3
"""mock_telegram.py - a pretend Telegram Bot API for testing the TGRELAY add-on

  python mock_telegram.py <port> <folder>

Answers /bot<token>/getUpdates and /bot<token>/sendMessage on 127.0.0.1.
- getUpdates hands out the updates in <folder>/updates.json once (then
  waits up to "timeout" seconds and answers with none).
- sendMessage appends the posted text to <folder>/sent.txt.
- <folder>/requests.txt logs each request (method, form fields - not the token).
Stop it with Ctrl+C (or kill).
"""
import json, os, sys, time, urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

PORT, DIR = int(sys.argv[1]), sys.argv[2]
state = {'served': False}


class H(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def do_POST(self):
        n = int(self.headers.get('Content-Length') or 0)
        form = {k: v[0] for k, v in urllib.parse.parse_qs(self.rfile.read(n).decode('utf-8')).items()}
        method = self.path.rsplit('/', 1)[-1]
        with open(os.path.join(DIR, 'requests.txt'), 'a', encoding='utf-8') as f:
            f.write(method + ' ' + json.dumps(form, ensure_ascii=False) + '\n')
        if method == 'sendMessage':
            with open(os.path.join(DIR, 'sent.txt'), 'a', encoding='utf-8') as f:
                f.write(form.get('chat_id', '') + '|' + form.get('text', '') + '\n')
            body = {'ok': True, 'result': {'message_id': 1}}
        elif method == 'getUpdates':
            if not state['served'] and os.path.exists(os.path.join(DIR, 'updates.json')):
                state['served'] = True
                body = {'ok': True, 'result': json.load(open(os.path.join(DIR, 'updates.json'), encoding='utf-8'))}
            else:
                time.sleep(min(int(form.get('timeout', '0')), 3))
                body = {'ok': True, 'result': []}
        else:
            self.send_response(404); self.end_headers(); return
        data = json.dumps(body).encode()
        self.send_response(200)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)


ThreadingHTTPServer(('127.0.0.1', PORT), H).serve_forever()
