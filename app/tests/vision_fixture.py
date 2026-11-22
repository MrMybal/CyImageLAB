import base64
import json
import os
import subprocess
import sys
from http.server import BaseHTTPRequestHandler, HTTPServer
from threading import Thread


FIXTURE_KEY = "cyimagelab-fixture-key"
REPLY = {
    "caption": "Deux pixels.",
    "annotations": [
        {"label": "Objet", "box": [500, 0, 1000, 500]},
        {"label": "Boîte invalide", "box": [-1, 0, 1100, 1000]},
        {"label": "Coordonnée booléenne", "box": [False, 0, 1000, 500]},
    ],
}


class VisionFixture(BaseHTTPRequestHandler):
    def response(self, body, content_type):
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path == "/api/tags":
            models = {"models": [{"name": "fixture-vision"}]}
        elif self.path == "/v1/models" and self.headers.get("x-api-key") == FIXTURE_KEY:
            models = {"data": [{"id": "fixture-vision"}], "has_more": False}
        else:
            self.send_error(400, "Unexpected model catalogue request")
            return
        self.response(json.dumps(models).encode(), "application/json")

    def do_POST(self):
        try:
            request = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
            assert request["model"] == "fixture-vision"
            assert request["stream"] is True
            user = next(message for message in request["messages"] if message["role"] == "user")
            if self.path == "/api/chat":
                assert self.headers.get("Authorization") is None
                payload, = user["images"]
                prompt = user["content"]
            elif self.path == "/v1/messages":
                assert self.headers.get("x-api-key") == FIXTURE_KEY
                source = next(block["source"] for block in user["content"] if block["type"] == "image")
                assert source["media_type"] == "image/png" and source["type"] == "base64"
                payload = source["data"]
                prompt = next(block["text"] for block in user["content"] if block["type"] == "text")
            else:
                assert self.path == "/v1/chat/completions" and self.headers.get("Authorization") is None
                image = next(block["image_url"]["url"] for block in user["content"] if block["type"] == "image_url")
                prefix, payload = image.split(",", 1)
                assert prefix == "data:image/png;base64"
                prompt = next(block["text"] for block in user["content"] if block["type"] == "text")
            assert base64.b64decode(payload, validate=True).startswith(b"\x89PNG\r\n\x1a\n")
            assert "français" in prompt
        except (AssertionError, KeyError, ValueError, StopIteration):
            self.send_error(400, "Unexpected vision request")
            return

        text = "```json\n" + json.dumps(REPLY, ensure_ascii=False) + "\n```"
        if self.path == "/api/chat":
            chunks = [{"message": {"content": text}, "done": False}, {"done": True, "done_reason": "stop"}]
            self.response("".join(json.dumps(chunk) + "\n" for chunk in chunks).encode(), "application/x-ndjson")
        elif self.path == "/v1/messages":
            chunks = [
                {"type": "content_block_start", "index": 0, "content_block": {"type": "text", "text": ""}},
                {"type": "content_block_delta", "index": 0, "delta": {"type": "text_delta", "text": text}},
                {"type": "content_block_stop", "index": 0},
                {"type": "message_delta", "delta": {"stop_reason": "end_turn"}},
                {"type": "message_stop"},
            ]
            self.response("".join(f"data: {json.dumps(chunk)}\n\n" for chunk in chunks).encode(), "text/event-stream")
        else:
            chunk = {"choices": [{"index": 0, "delta": {"content": text}, "finish_reason": None}]}
            stop = {"choices": [{"index": 0, "delta": {}, "finish_reason": "stop"}]}
            body = f"data: {json.dumps(chunk)}\n\ndata: {json.dumps(stop)}\n\ndata: [DONE]\n\n"
            self.response(body.encode(), "text/event-stream")


if __name__ == "__main__":
    with HTTPServer(("127.0.0.1", 0), VisionFixture) as server:
        thread = Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            root = f"http://127.0.0.1:{server.server_port}"
            env = {**os.environ, "CYIMAGELAB_TEST_VISION_KEY": FIXTURE_KEY}
            for provider, endpoint in (("openai-compatible", root + "/v1"), ("ollama", root), ("anthropic", root + "/v1")):
                subprocess.run([sys.argv[1], "--vision", endpoint, provider], check=True, timeout=12, env=env)
        finally:
            server.shutdown()
            thread.join()
