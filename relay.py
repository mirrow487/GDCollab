"""Private two-player inspector relay. Run on a trusted network."""
import argparse
import re
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from threading import Lock

rooms = {}
lock = Lock()
packet = re.compile(rb'([a-zA-Z0-9_-]{8,64})\n([0-9a-f]{16})\n([0-9a-f]{16})\n([ -~]{1,60}(?:\n[ -~]{1,60}){0,4})')


def sync(data):
    match = packet.fullmatch(data)
    if not match or len(match[4]) > 240:
        return 400, b'Invalid packet'
    code, client, layout, info = match.groups()
    with lock:
        now = time.monotonic()
        for name, members in list(rooms.items()):
            for key, (_, _, seen) in list(members.items()):
                if now - seen >= 6:
                    del members[key]
            if not members:
                del rooms[name]
        if code not in rooms and len(rooms) >= 128:
            return 503, b'Busy'
        members = rooms.setdefault(code, {})
        if client not in members and len(members) >= 2:
            return 200, b'Room full'
        members[client] = layout, info, now
        for key, (other, selection, _) in members.items():
            if key != client:
                if other != layout:
                    return 200, b'Level layouts differ'
                return 200, b'Friend\n' + selection
        return 200, b'Waiting for friend'


class Handler(BaseHTTPRequestHandler):
    timeout = 5

    def do_POST(self):
        if self.path != '/sync':
            return self.send_error(404)
        length = self.headers.get('Content-Length', '')
        if not re.fullmatch('[0-9]{1,3}', length) or int(length) > 350:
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
