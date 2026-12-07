from http.server import BaseHTTPRequestHandler, HTTPServer
from threading import Thread


def start_preview(port):
    class PreviewHandler(BaseHTTPRequestHandler):
        frame = None

        def setup(self):
            self.request.settimeout(1)
            super().setup()

        def do_GET(self):
            path = self.path.partition('?')[0]
            if path == '/':
                body = b'''<!doctype html><meta charset="utf-8"><title>Game camera</title>
<img id="preview" alt="Waiting for camera" style="max-width:100%;height:auto">
<script>
const image = document.getElementById('preview');
function refresh() { image.src = '/frame.jpg?t=' + Date.now(); }
image.onload = image.onerror = () => setTimeout(refresh, 125);
refresh();
</script>'''
                content_type = 'text/html; charset=utf-8'
            elif path == '/frame.jpg':
                body = self.frame
                if body is None:
                    self.send_error(503, 'Waiting for camera')
                    return
                content_type = 'image/jpeg'
            else:
                self.send_error(404)
                return
            self.send_response(200)
            self.send_header('Content-Type', content_type)
            self.send_header('Content-Length', str(len(body)))
            self.send_header('Cache-Control', 'no-store')
            self.send_header('Cross-Origin-Resource-Policy', 'same-origin')
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, format, *args):
            pass  # 프레임마다 게임 로그가 쌓이는 것을 막는다.

    server = HTTPServer(('127.0.0.1', port), PreviewHandler)
    Thread(target=server.serve_forever, daemon=True).start()
    return server, PreviewHandler
