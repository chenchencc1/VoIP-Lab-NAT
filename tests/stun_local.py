"""Local STUN binding responder. No external service or TURN credentials needed."""
import argparse
import os
import socket
import struct
import threading
import runpy
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--host", default="127.0.0.1", help="Local IPv4 address to bind")
parser.add_argument("--port", type=int, default=3478)
args = parser.parse_args()
sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
sock.bind((args.host, args.port))
ports = set()

def serve():
    while True:
        data, (host, port) = sock.recvfrom(4096)
        if len(data) < 20 or data[:2] != b"\0\1":
            continue
        ports.add(port)
        print("Mapped address:", host, port, flush=True)
        addr = struct.pack("!HHHH4s", 1, 8, 1, port, socket.inet_aton(host))
        if data[4:8] == bytes.fromhex("2112a442"):
            mask = int.from_bytes(data[4:8], "big")
            addr += struct.pack("!HHHHI", 32, 8, 1, port ^ (mask >> 16),
                                int.from_bytes(socket.inet_aton(host), "big") ^ mask)
        sock.sendto(struct.pack("!HH", 257, len(addr)) + data[4:20] + addr, (host, port))

print("STUN server started", flush=True)
serve()