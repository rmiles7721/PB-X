#!/usr/bin/env python3
"""The WEATHER add-on against a pretend Open-Meteo.  run_weather_test.py <weather.so> <src/addons/weather> <work folder>"""
import ctypes as C, http.server, json, os, re, shutil, sys, threading, datetime
so, src, work = sys.argv[1:4]
shutil.rmtree(work, ignore_errors=True); os.makedirs(work + '/ADDONS'); os.makedirs(work + '/TXTFILES')
shutil.copytree(src + '/WEATHER', work + '/ADDONS/WEATHER')
t0 = datetime.datetime(2026, 12, 24, 0)
W = {'current_units': {'visibility': 'ft'},
 'current': {'time': '2026-12-24T05:45', 'temperature_2m': 41.6, 'apparent_temperature': 36.2, 'relative_humidity_2m': 81, 'dew_point_2m': 36.1, 'weather_code': 2,
  'cloud_cover': 64, 'pressure_msl': 1018.6, 'wind_speed_10m': 6.7, 'wind_direction_10m': 225, 'wind_gusts_10m': 14.1, 'visibility': 91863.5, 'uv_index': 0.0},
 'hourly': {'time': [(t0 + datetime.timedelta(hours=i)).strftime('%Y-%m-%dT%H:%M') for i in range(168)], 'temperature_2m': [38 + i % 24 for i in range(168)],
  'weather_code': [[0, 56, 96, 45, 61, 3][i % 6] for i in range(168)], 'precipitation_probability': [i % 100 for i in range(168)]},
 'daily': {'time': [(t0 + datetime.timedelta(days=i)).strftime('%Y-%m-%d') for i in range(7)], 'weather_code': [2, 95, 71, 0, 56, 96, 3],
  'temperature_2m_max': [61.4, 82, 40, 39, 55, 60, 101], 'temperature_2m_min': [29, 30, 31, -3.6, 41, 42, 43], 'precipitation_probability_max': [33, 100, 0, 5, 6, 7, 8],
  'precipitation_sum': [0.12, 0, 0, 0, 0, 0, 0], 'wind_speed_10m_max': [7, 14, 17, 15, 10, 6, 3], 'wind_direction_10m_dominant': [270, 135, 180, 315, 270, 225, 359],
  'sunrise': ['2026-12-%02dT07:40' % (24 + i) for i in range(7)], 'sunset': ['2026-12-%02dT17:35' % (24 + i) for i in range(7)], 'uv_index_max': [4.2] * 7}}
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(s):
        b = json.dumps(W).encode(); s.send_response(200); s.send_header('Content-Length', str(len(b))); s.end_headers(); s.wfile.write(b)
    def log_message(s, *a): pass
srv = http.server.ThreadingHTTPServer(('127.0.0.1', 0), H); threading.Thread(target=srv.serve_forever, daemon=True).start()
ini = work + '/ADDONS/WEATHER/WEATHER.INI'
t = open(ini).read().replace('https://api.open-meteo.com/v1/forecast', 'http://127.0.0.1:%d/f' % srv.server_port).replace('Your Town', 'Villa Rica, GA')
t = re.sub(r'(?m)^Lat .*', 'Lat = 33.732', t); t = re.sub(r'(?m)^Lon .*', 'Lon = -84.919', t); t = t[:t.index('[Screen 1]')] + t[t.index('; Colours'):]
for i, l in enumerate(('EN', 'ES', 'DE')):
    pal = 'Green' if l == 'DE' else 'Red'
    for k, (f, tpl, x) in enumerate((('B', 'BAR.TPL', 'Row = 21\nCol = 8\nWidth = 66'), ('R', 'REPORT80.TPL', ''), ('P', 'REPORT40.TPL', ''))):
        t += '\n[Screen %d]\nFile = TXTFILES\\%s%s.ANS\nTemplate = %s\nLanguage = %s\nPalette = %s\n%s\n' % (i * 3 + k + 1, f, l, tpl, l, pal, x)
open(ini, 'w').write(t)
LOG = C.CFUNCTYPE(None, C.c_char_p)
class Host(C.Structure):
    _fields_ = [('api', C.c_uint), ('size', C.c_uint), ('sys', C.c_char_p), ('data', C.c_char_p), ('add', C.c_char_p), ('node', C.c_int), ('prog', C.c_char_p), ('log', LOG)] + [('f%d' % i, C.c_void_p) for i in range(6)]
class Addon(C.Structure):
    _fields_ = [('api', C.c_uint), ('size', C.c_uint), ('name', C.c_char_p), ('ver', C.c_char_p), ('desc', C.c_char_p), ('load', C.CFUNCTYPE(C.c_int, C.POINTER(Host))), ('unload', C.c_void_p),
                ('start', C.CFUNCTYPE(C.c_int)), ('stop', C.CFUNCTYPE(None)), ('event', C.c_void_p), ('run', C.CFUNCTYPE(C.c_int, C.c_char_p))]
said = []; log = LOG(lambda s: said.append(s))
w = os.path.abspath(work).encode()
h = Host(1, C.sizeof(Host), w + b'/', w + b'/DATA/', w + b'/ADDONS/', 0, b'pbxd', log)
lib = C.CDLL(os.path.abspath(so)); lib.pbx_addon_entry.restype = C.POINTER(Addon); a = lib.pbx_addon_entry().contents
bad = 0
def check(ok, what):
    global bad
    if not ok: print('FAILED', what); bad += 1
check(a.load(C.byref(h)) == 0, 'load'); check(a.run(b'') == 0, 'run %s' % said)
json.dump(W, open(work + '/weather.json', 'w'))
R = open(work + '/TXTFILES/REN.ANS', 'rb').read()
check(b'\x05' in R.split(b'\r\n')[0] and b'\x05' in open(work + '/TXTFILES/PEN.ANS', 'rb').read().split(b'\r\n')[0], 'no More prompt'); check(R[:1] == b'\f' and R.count(b'\r\n') > 20 and b'\x0b]006\x01' in R, 'report'); check(b'Villa Rica, GA' in R and b'41' in R, 'values')
for f in os.listdir(work + '/TXTFILES'):
    d = open(work + '/TXTFILES/' + f, 'rb').read()
    p = re.sub(rb'\x1b\[[0-9;]*[mH]|\f|\x05', b'', d).replace(b'\x0b]006\x01', b'\r\n')
    check(max(len(l) for l in p.split(b'\r\n')) <= (66 if f[0] == 'B' else 79 if f[0] == 'R' else 39), 'too wide: ' + f)
    check(b'{' not in p and b'|' not in p, 'word missing: ' + f)
import time
before = os.stat(work + '/TXTFILES/REN.ANS').st_mtime_ns; time.sleep(.05); a.start(); time.sleep(1); t1 = time.time(); a.stop(); check(time.time() - t1 < 2, 'stop is quick')
check(os.stat(work + '/TXTFILES/REN.ANS').st_mtime_ns > before, 'the service writes'); srv.shutdown(); srv.server_close()
said.clear(); keep = open(work + '/TXTFILES/REN.ANS', 'rb').read(); check(a.run(b'') == 1 and said, 'failure is told'); check(open(work + '/TXTFILES/REN.ANS', 'rb').read() == keep, 'old files stay')
print('weather: %s' % ('%d FAILED' % bad if bad else 'PASSED')); sys.exit(bad != 0)
