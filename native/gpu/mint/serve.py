# files for the guest at http://10.0.2.2:8000/, and what it sends back (POST) goes to stdout and to a file
import http.server, sys, os, time, re
os.chdir(sys.argv[1])
class H(http.server.SimpleHTTPRequestHandler):
    def do_POST(self):
        d = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        m = re.match(r"/(mark|file)/([\w.,: -]+)$", self.path.replace("%20", " "))
        if m and m[1] == "mark":      # for prof_report.py: from here on the guest does this
            open(os.path.join(sys.argv[2], "marks.txt"), "a").write("%.3f %s\n" % (time.time(), m[2]))
        elif m:
            open(os.path.join(sys.argv[2], m[2]), "wb").write(d)
        else:
            open(os.path.join(sys.argv[2], "posted.txt"), "ab").write(b"\n--- " + self.path.encode() + b"\n" + d)
        self.send_response(200); self.end_headers(); self.wfile.write(b"ok\n")
    def log_message(self, *a): pass
http.server.ThreadingHTTPServer(("127.0.0.1", 8000), H).serve_forever()
