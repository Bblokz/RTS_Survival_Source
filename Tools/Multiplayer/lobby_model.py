"""Schema 2. Canonical setup and the lobby snapshot in an Unreal memory archive."""
from pathlib import Path
from struct import pack
from start_model import PROTOCOL, FORMAT, text


def vectors():
    choices = [bytes((1, seat, 1, 19, 64, 0)) for seat in (1, 2)]
    content = ''.join(f'{word:08X}' for word in (1, 2, 3, 4))
    nonce = ''.join(f'{word:08X}' for word in (5, 6, 7, 8))
    setup = pack('<BII', 2, PROTOCOL, FORMAT) + text(content)
    setup += text('/Game/RTS_Survival/Maps/COOP/Coop_Berlin') + text(nonce)
    setup += pack('<IBBBBB', 7, 1, 0, 0, 1, 0)
    for seat, choice in enumerate(choices, 1):
        setup += bytes((seat, seat)) + choice[:-1] + text('Tank_Pz38t') + choice[-1:]
    yield setup.hex().upper()
    view = pack('<5IBBI', 1, 2, 3, 4, 2, 3, 2, 0)
    for name in ('Host', 'Guest'):
        view += bytes([len(name)]) + name.encode('utf-16-le')
    view += bytes((1, 1, 3, 0)) + b''.join(choices)
    yield view.hex().upper()


if __name__ == '__main__':
    assert list(vectors()) == Path(__file__).with_name('lobby_known_bytes.txt').read_text().splitlines()
    print('2 lobby vectors passed')
