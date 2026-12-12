"""The original's SessionManager as the screens read it: a block of 0xba0 bytes, its playerIds (+0x90) -1 as the
constructor leaves them, its players list (+0x24: tail, current, count, head) of FIDPPlayer records (the name at +4,
the id at +0x184, the number at +0x5d8) and the local one at +0xc8. tests/netsession.h makes the port's the same."""


def make_manager(o, players=(), local=None):
    manager = o.alloc(0xba0)
    o.write(manager, bytes(0xba0))
    for i in range(6):
        o.u32(manager + 0x90 + 4 * i, 0xffffffff)
    set_players(o, manager, players, local)
    return manager


def set_players(o, manager, players, local=None):
    """players: (id, number, name bytes), in list order."""
    head = tail = 0
    o.u32(manager + 0xc8, 0)
    for pid, number, name in players:
        p = o.alloc(0x600)
        o.write(p, bytes(0x600))
        o.write(p + 4, name + b'\0')
        o.u32(p + 0x184, pid)
        o.u32(p + 0x5d8, number & 0xffffffff)
        link = o.alloc(0x10)
        o.write(link, bytes(0x10))
        o.u32(link + 8, p)
        if tail:
            o.u32(tail + 4, link)
        else:
            head = link
        tail = link
        if pid == local:
            o.u32(manager + 0xc8, p)
    o.write(manager + 0x24, struct_pack(tail, head, len(players), head))


def struct_pack(*words):
    import struct
    return struct.pack('<4I', *words)
