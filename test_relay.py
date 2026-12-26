import unittest
from unittest.mock import patch
import relay


def send(player, layout=1, room='abcdefgh', info='ID 12'):
    return relay.sync(f'{room}\n{player:016x}\n{layout:016x}\n{info}'.encode())


class RelayTest(unittest.TestCase):
    def setUp(self):
        relay.rooms.clear()

    def test_exchange(self):
        self.assertEqual(send(1)[1], b'Waiting for friend')
        self.assertEqual(send(2, info='ID 32\nGroups 4')[1], b'Friend\nID 12')
        self.assertEqual(send(1)[1], b'Friend\nID 32\nGroups 4')
        self.assertEqual(send(3)[1], b'Room full')
        self.assertEqual(send(3, room='different')[1], b'Waiting for friend')

    def test_layout(self):
        send(1)
        self.assertEqual(send(2, 2)[1], b'Level layouts differ')
        self.assertEqual(send(1)[1], b'Level layouts differ')

    def test_timeout(self):
        with patch('relay.time.monotonic', side_effect=[0, 3, 6]):
            send(1)
            send(2, info='ID 3')
            self.assertEqual(send(3)[1], b'Friend\nID 3')

    def test_invalid(self):
        for info in ['', 'a' * 61, 'bad\x00', 'a\n' * 5 + 'a']:
            self.assertEqual(send(1, info=info)[0], 400)
        self.assertFalse(relay.rooms)
