"""Two-player relay for trusted private networks."""
import argparse
import re
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from threading import Lock

rooms = {}
lock = Lock()
LIMIT = 262144


def parse(data):
    head, info, *rows = data.split(b'\n')
    room, client, layout, seq, ack, x, y = head.split()
    if not (re.fullmatch(rb'[\w-]{8,64}', room)
            and re.fullmatch(rb'[0-9a-f]{16}', client)
            and re.fullmatch(rb'[0-9a-f]{16}', layout)
            and all(re.fullmatch(rb'[0-9]{1,10}', n) for n in (seq, ack))
            and all(re.fullmatch(rb'-?[0-9]{1,9}', n) for n in (x, y))
            and re.fullmatch(rb'[ -~]{1,240}', info)):
        raise ValueError
    edits = {}
    for row in rows:
        key, value = row.split(b' ', 1)
        if (not re.fullmatch(rb'(?:b|[a-f0-9]{16})_[0-9]{1,12}', key)
                or key in edits or len(value) > 16384
                or not re.fullmatch(rb'-|1,[1-9][0-9]{0,4},[!-:<-~]+', value)):
            raise ValueError
        edits[key] = value
    return room, client, layout, int(seq), int(ack), x+b' '+y, info, edits


def sync(data):
    try:
        code, client, layout, seq, ack, cursor, info, edits = parse(data)
    except ValueError:
        return 400, b'Invalid packet'
    with lock:
        now = time.monotonic()
        for name, room in list(rooms.items()):
            if now - room['seen'] > 30:
                del rooms[name]
        if code not in rooms:
            if seq != 1:
                return 409, b'Session expired'
            if len(rooms) >= 128:
                return 503, b'Busy'
            rooms[code] = dict(layout=layout, players={}, seen=now, error=None)
        room = rooms[code]
        players = room['players']
        if room['error']:
            return 409, room['error']
        if layout != room['layout']:
            return 409, b'Layouts differ'
        if client not in players:
            if len(players) == 2:
                return 409, b'Room full'
            if seq != 1:
                return 409, b'Session expired'
            players[client] = dict(seq=0, pending={}, seen=now)
        me = players[client]
        peer = next((p for p in players.values() if p is not me), None)
        if seq != me['seq'] + 1 or ack > (peer['seq'] if peer else 0):
            return 409, b'Out of sequence'
        if peer and now - peer['seen'] > 30:
            room['error'] = b'Friend disconnected'
            return 409, room['error']
        incoming = {}
        if peer:
            incoming = {k: v for k, v in peer['pending'].items() if v[0] > ack}
            if incoming.keys() & edits.keys():
                room['error'] = b'Edit conflict'
                return 409, room['error']
            peer['pending'] = incoming
        pending = me['pending'] | {k: (seq, v) for k, v in edits.items()}
        if sum(len(k)+len(v)+2 for k, (_, v) in pending.items()) > LIMIT:
            room['error'] = b'Edit queue full'
            return 409, room['error']
        me.update(seq=seq, pending=pending, seen=now, cursor=cursor, info=info)
        room['seen'] = now
        if not peer:
            return 200, b'0 0 0 0\nWaiting for friend'
        header = str(peer['seq']).encode()+b' '+peer['cursor']+b' '+str(len(pending)).encode()
        return 200, b'\n'.join([header, peer['info']] + [
            k+b' '+v for k, (_, v) in incoming.items()])


class Handler(BaseHTTPRequestHandler):
    timeout = 5

    def do_POST(self):
        if self.path != '/edit2':
            return self.send_error(404)
        length = self.headers.get('Content-Length', '')
        if not re.fullmatch('[0-9]{1,6}', length) or int(length) > LIMIT:
            return self.send_error(400)
        data = self.rfile.read(int(length))
        if len(data) != int(length):
            return self.send_error(400)
        status, body = sync(data)
        self.send_response(status)
        self.send_header('Content-Type', 'text/plain')
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Cache-Control', 'no-store')
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--bind', default='127.0.0.1')
    parser.add_argument('--port', type=int, default=8765)
    args = parser.parse_args()
    with ThreadingHTTPServer((args.bind, args.port), Handler) as server:
        server.serve_forever()
