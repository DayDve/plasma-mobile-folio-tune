#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 DayDve <daydve@smbit.pro>
# SPDX-License-Identifier: GPL-2.0-or-later
"""A greetd that logs nobody in, to try the greeter in a window.

fake-greetd.py SOCKET PASSWORD
"""
import json
import os
import socket
import struct
import sys
import time

path, password = sys.argv[1:3]
if os.path.exists(path):
    os.unlink(path)
server = socket.socket(socket.AF_UNIX)
server.bind(path)
server.listen()


def receive(conn):
    head = conn.recv(4, socket.MSG_WAITALL)
    if len(head) < 4:
        return None
    return json.loads(conn.recv(struct.unpack("=I", head)[0], socket.MSG_WAITALL))


while True:
    conn, _ = server.accept()
    state = None
    while (message := receive(conn)) is not None:
        shown = dict(message)
        if "response" in shown:
            shown["response"] = "*" * len(shown["response"])
        print("<", shown, flush=True)
        kind = message["type"]
        error = {"type": "error", "error_type": "error", "description": f"unexpected {kind}"}
        if kind == "create_session" and state is None:
            state = "asked"
            reply = {"type": "auth_message", "auth_message_type": "secret", "auth_message": "Password: "}
        elif kind == "post_auth_message_response" and state == "asked":
            time.sleep(1)
            if message.get("response") == password:
                state = "ready"
                reply = {"type": "success"}
            else:
                state = "failed"
                reply = {"type": "error", "error_type": "auth_error", "description": "pam_authenticate: AUTH_ERR"}
        elif kind == "start_session" and state == "ready":
            reply = {"type": "success"}
        elif kind == "cancel_session":
            state = None
            reply = {"type": "success"}
        else:
            reply = error
        print(">", reply, flush=True)
        data = json.dumps(reply).encode()
        conn.sendall(struct.pack("=I", len(data)) + data)
