"""Prüft einen laufenden nfsu-lobby: Anmelden, Liste lesen, Vermitteln, Abmelden (Protokoll engine/net/lobby_protocol.h).

  uv run --no-project python -I lobby_server/probe.py <host> [port]

Endet mit 0, wenn alles stimmt. Legt für einen Augenblick eine Sitzung "probe" in der Liste an und meldet sie wieder ab.
"""

import secrets
import socket
import struct
import sys

MAGIC, VERSION = b"NFLB", 1
REGISTER, REGISTERED, UNREGISTER, LIST, LISTING, JOIN, JOININFO, INTRODUCE = 1, 2, 3, 4, 5, 6, 7, 8


def packet(kind: int, nonce: int, body: bytes = b"", pad: int = 0) -> bytes:
    data = MAGIC + struct.pack("<HBBI", VERSION, kind, 0, nonce) + body
    return data.ljust(pad, b"\0")


def ask(sock: socket.socket, target: tuple[str, int], data: bytes, want: int) -> bytes:
    sock.sendto(data, target)
    reply, _ = sock.recvfrom(2048)
    assert reply[:4] == MAGIC and reply[6] == want, f"Antwort Typ {reply[6]}, erwartet {want}"
    return reply[12:]


def main() -> int:
    host = sys.argv[1]
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 26191
    target = (socket.gethostbyname(host), port)
    host_sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    host_sock.settimeout(3)
    player_sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    player_sock.settimeout(3)
    key = secrets.randbits(64)
    body = struct.pack("<QBBBI", key, 1, 4, 0, 1) + bytes([5]) + b"probe"
    reg = ask(host_sock, target, packet(REGISTER, 1, body), REGISTERED)
    session_id, refresh, seen_ip, seen_port = struct.unpack("<IHIH", reg[:12])  # later bytes are flags
    print(f"angemeldet: Sitzung {session_id}, Takt {refresh} s")
    try:
        listing = ask(player_sock, target, packet(LIST, 2, struct.pack("<H", 0), pad=128), LISTING)
        page, pages, total, count = struct.unpack("<HHHB", listing[:7])
        assert total >= 1 and count >= 1, "Sitzung fehlt in der Liste"
        print(f"Liste: {total} Sitzung(en), {pages} Seite(n)")
        info = ask(player_sock, target, packet(JOIN, 3, struct.pack("<I", session_id)), JOININFO)
        got_id, ip, jport = struct.unpack("<IIH", info)
        assert got_id == session_id and ip != 0, "Join liefert keine Adresse"
        intro, _ = host_sock.recvfrom(2048)
        assert intro[6] == INTRODUCE, "der Host bekommt kein Introduce"
        print("Vermittlung: JoinInfo und Introduce angekommen")
    finally:
        host_sock.sendto(packet(UNREGISTER, 4, struct.pack("<Q", key)), target)
    print("ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
