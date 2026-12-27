"""Local STUN binding responder. No external service or TURN credentials needed."""
import os
import socket
import struct
import threading
import runpy
from pathlib import Path

sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
sock.bind(("127.0.0.1", 0))
ports = set()

def serve():
    while True:
        data, (host, port) = sock.recvfrom(4096)
        if len(data) < 20 or data[:2] != b"\0\1":
            continue
        ports.add(port)
        addr = struct.pack("!HHHH4s", 1, 8, 1, port, socket.inet_aton(host))
        if data[4:8] == bytes.fromhex("2112a442"):
            mask = int.from_bytes(data[4:8], "big")
            addr += struct.pack("!HHHHI", 32, 8, 1, port ^ (mask >> 16),
                                int.from_bytes(socket.inet_aton(host), "big") ^ mask)
        sock.sendto(struct.pack("!HH", 257, len(addr)) + data[4:20] + addr, (host, port))

threading.Thread(target=serve, daemon=True).start()
os.environ.pop("VOIP_TURN_SERVER", None)
os.environ["VOIP_TEST_STUN"] = "127.0.0.1:%d" % sock.getsockname()[1]
runpy.run_path(str(Path(__file__).with_name("check.py")))
assert {15060, 15062} <= ports and len(ports) >= 6, ports
print("STUN binding and ICE PASS", sorted(ports))
