# files for the guest at http://10.0.2.2:8000/, and what it sends back (POST) goes to stdout and to a file
import http.server, sys, os
os.chdir(sys.argv[1])
class H(http.server.SimpleHTTPRequestHandler):
    def do_POST(self):
        d = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        open(os.path.join(sys.argv[2], "posted.txt"), "ab").write(b"\n--- " + self.path.encode() + b"\n" + d)
        self.send_response(200); self.end_headers(); self.wfile.write(b"ok\n")
    def log_message(self, *a): pass
http.server.ThreadingHTTPServer(("127.0.0.1", 8000), H).serve_forever()
