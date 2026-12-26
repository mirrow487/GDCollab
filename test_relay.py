import unittest
from unittest.mock import patch
import relay

A = b'b_0 1,1,2,30,3,15'
B = b'0000000000000002_1 1,2,2,60,3,15,57,4.5'


def send(player, seq=1, ack=0, edits=(), layout=1, room='abcdefgh'):
    header = f'{room} {player:016x} {layout:016x} {seq} {ack} 20 -25\nID {player}'
    return relay.sync(b'\n'.join([header.encode(), *edits]))


class RelayTest(unittest.TestCase):
    def setUp(self):
        relay.rooms.clear()

    def test_simultaneous_and_ack(self):
        self.assertEqual(send(1, edits=[A])[1], b'0 0 0 0\nWaiting for friend')
        self.assertEqual(send(2, edits=[B])[1], b'1 20 -25 1\nID 1\n'+A)
        self.assertEqual(send(1, 2)[1], b'1 20 -25 1\nID 2\n'+B)
        self.assertEqual(send(2, 2, 1)[1], b'2 20 -25 1\nID 1')
        self.assertEqual(send(1, 3, 1)[1], b'2 20 -25 0\nID 2')

    def test_coalescing_and_delete(self):
        send(1, edits=[A])
        send(1, 2, edits=[b'b_0 -'])
        self.assertTrue(send(2)[1].endswith(b'\nb_0 -'))

    def test_conflict_stops_both(self):
        send(1, edits=[A])
        self.assertEqual(send(2, edits=[b'b_0 -']), (409, b'Edit conflict'))
        self.assertEqual(send(1, 2)[0], 409)

    def test_sequential_same_object(self):
        send(1, edits=[A])
        send(2)
        self.assertEqual(send(2, 2, 1, [b'b_0 -'])[0], 200)
        self.assertTrue(send(1, 2)[1].endswith(b'b_0 -'))

    def test_isolation(self):
        send(1)
        self.assertEqual(send(2, layout=2)[0], 409)
        send(2)
        self.assertEqual(send(3)[0], 409)
        self.assertEqual(send(3, room='different')[0], 200)

    def test_expiry_and_replay(self):
        with patch('relay.time.monotonic', side_effect=[0, 1, 32]):
            send(1)
            self.assertEqual(send(1)[0], 409)
            self.assertEqual(send(1, 2)[0], 409)

    def test_invalid(self):
        for row in [b'', b'b_0 bad', A+b';1,2,3,4', A+b'\x00', b'b_1 1,2,'+b'3'*17000]:
            self.assertEqual(send(1, edits=[row])[0], 400)
        self.assertFalse(relay.rooms)
