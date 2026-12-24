"""Optional Linux host helper. Only this process needs GEMINI_API_KEY."""
import json
import os
import socket
import sys
import urllib.request

URL = "https://generativelanguage.googleapis.com/v1beta/decisions"
FLAGS = "ABCDE"


def request_body(data):
    blue, red, *state = map(int, data.split())
    if len(state) != 15:
        raise ValueError("expected five flags")
    context = (
        f"Domination. Blue score {blue}, red {red}. Each owned flag earns points. "
        "Owner -1 neutral, 0 blue, 1 red. Progress from -1800 red to +1800 blue. "
        "Columns: flag, owner, progress, contested (1 means yes).\n"
    )
    for i, flag in enumerate(FLAGS):
        context += flag + " " + " ".join(map(str, state[i*3:i*3+3])) + "\n"
    questions = {
        team: {
            "type": "choice",
            "instructions": (
                f"Which flag should {team} reserves reinforce or capture next? "
                "Protect threatened ownership and avoid fully secure friendly flags."
            ),
            "criteria": {f: "Reinforce or capture flag " + f for f in FLAGS},
        }
        for team in ("blue", "red")
    }
    return {"model": "gemini-decision-2", "input": context, "questions": questions}


def decide(data, key):
    req = urllib.request.Request(URL, json.dumps(request_body(data)).encode(),
                                 {"x-goog-api-key": key, "Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=1) as response:
        answers = json.load(response)["answers"]
    choices = [answers[team]["choice"] for team in ("blue", "red")]
    if not all(isinstance(c, str) and len(c) == 1 and c in FLAGS for c in choices):
        raise ValueError("invalid recommendation")
    return "".join(choices).encode()


def serve(path, key):
    os.umask(0o077)
    with socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as sock:
        sock.bind(path)
        try:
            while True:
                data, peer = sock.recvfrom(256)
                try:
                    sock.sendto(decide(data, key), peer)
                except (OSError, ValueError, TypeError, KeyError):
                    print("Pilot advice unavailable, continuing locally", file=sys.stderr)
        finally:
            os.unlink(path)


if __name__ == "__main__":
    serve(os.environ["BITTITAN_PILOT_SOCKET"], os.environ["GEMINI_API_KEY"])
