"""Schema 5. Canonical setup and the lobby snapshot in an Unreal memory archive."""
from pathlib import Path
from struct import pack
from start_model import PROTOCOL, FORMAT, text


def vectors():
    # Faction, colour, commander, both cards, then the changed units: count and (type, subtype, variant) in unit order.
    units = [(), ((3, 5, 3), (3, 9, 2))]
    choices = [bytes((1, seat, 1, 19, 64, len(changed))) + b''.join(map(bytes, changed))
               for seat, changed in enumerate(units, 1)]
    content = ''.join(f'{word:08X}' for word in (1, 2, 3, 4))
    nonce = ''.join(f'{word:08X}' for word in (5, 6, 7, 8))
    setup = pack('<BII', 5, PROTOCOL, FORMAT) + text(content)
    setup += text('/Game/RTS_Survival/Maps/COOP/Coop_Berlin') + text(nonce)
    # Seed, events, vehicle balance, enemy colour, difficulty, personality, films skipped by both votes.
    setup += pack('<IBBBBBB', 7, 1, 0, 0, 1, 0, 1)
    for seat, choice in enumerate(choices, 1):
        setup += bytes((seat, seat)) + choice
    yield setup.hex().upper()
    # Lobby, revision, then the seats present, ready and voting to skip the films, and the lock.
    view = pack('<5IBBBI', 1, 2, 3, 4, 2, 3, 2, 1, 0)
    for name in ('Host', 'Guest'):
        view += bytes([len(name)]) + name.encode('utf-16-le')
    view += bytes((1, 1, 3, 0)) + b''.join(choices)
    yield view.hex().upper()
    # Additional private travel-grant fields in a memory archive, independent of UE RPC framing.
    public = bytes(range(32))
    words = [int.from_bytes(public[i:i+4], 'big') for i in range(0, 32, 4)]
    yield pack('<12I', 9, 10, 11, 12, *words).hex().upper()


    yield pack('<8I', *words).hex().upper()


if __name__ == '__main__':
    assert list(vectors()) == Path(__file__).with_name('lobby_known_bytes.txt').read_text().splitlines()
    print('4 lobby vectors passed')
