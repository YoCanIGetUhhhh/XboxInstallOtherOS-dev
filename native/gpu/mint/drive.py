# started inside of Mint's live system as root (python3 -OO): goes through the real installer page by page, like a user
import os, sys, threading, time, urllib.request
sys.argv = ["/usr/lib/live-installer/main.py"]; sys.path.insert(0, "/usr/lib/live-installer"); os.chdir("/usr/lib/live-installer")
os.environ.setdefault("LC_CTYPE", "en_US.UTF-8"); os.environ["WEBKIT_DISABLE_COMPOSITING_MODE"] = "1"
import gi; gi.require_version("Gtk", "3.0"); from gi.repository import Gtk, GLib
T0 = time.time()
def post(text):
    def go():
        try: urllib.request.urlopen("http://10.0.2.2:8000/step", ("%6.1f %s\n" % (time.time() - T0, text)).encode(), timeout=10).read()
        except Exception as e: print("post", e)
    threading.Thread(target=go, daemon=True).start()
def dialog():
    for w in Gtk.Window.list_toplevels():
        if isinstance(w, Gtk.MessageDialog) and w.get_visible(): return w
def steps(win):
    o = win.builder.get_object; nxt = o("button_next"); page = lambda: o("notebook1").get_current_page()
    def next_page(): GLib.idle_add(lambda: nxt.clicked() and False)
    def where(): post("page %d: %s; Next usable: %s, language %s, timezone %s, keyboard %s" % (page(), o("help_label").get_text(), nxt.get_sensitive(), win.setup.language, win.setup.timezone, win.setup.keyboard_layout))
    yield 14; where(); next_page(); yield 14; where(); next_page(); yield 14; where(); next_page(); yield 4
    o("entry_name").set_text("Test User"); yield 1; o("entry_password").set_text("test"); o("entry_confirm").set_text("test"); yield 12
    where(); post("computer %s, user %s" % (o("entry_hostname").get_text(), o("entry_username").get_text())); next_page(); yield 6
    m = o("combo_disk").get_model(); post("disks: %s; chosen %d; automated %s" % ([list(r)[:2] for r in m], o("combo_disk").get_active(), o("radio_automated").get_active()))
    if not o("radio_automated").get_active(): o("radio_automated").set_active(True); yield 2
    if o("combo_disk").get_active() < 0: yield 10; o("combo_disk").set_active(0)
    yield 14; where(); next_page(); yield 12
    d = dialog(); post("question: %s" % (d.get_property("text") if d else "none")); yield 4
    if d: d.response(Gtk.ResponseType.YES)
    yield 14; where(); post("swap file %s, %s MB" % (win.setup.swapfile, win.setup.swapfile_size)); next_page(); yield 14; where(); post("button: %s" % nxt.get_label()); next_page(); T = time.time()
    last = ""; n = 0
    while not (dialog() and win.done) and time.time() - T < 5400:
        yield 5; s = "%3d%% %s" % (o("progressbar").get_fraction() * 100, o("label_install_progress").get_text()); n += 1
        if s[5:] != last or n % 12 == 0: post(s); last = s[5:]
    d = dialog(); post("END after %.0f s: %s" % (time.time() - T, d.get_property("text") if d else "no dialog")); yield 25
    os.system("(df -h /target; du -shx /target; tail -15 /var/log/live-installer.log) > /tmp/end.txt 2>&1; wget -qO- --post-file=/tmp/end.txt http://10.0.2.2:8000/end; sync; sleep 2; poweroff")
    yield 600
def drive(win):
    g = steps(win)
    def go():
        try: w = next(g)
        except StopIteration: return False
        except Exception as e: post("BROKEN: %r" % e); raise
        GLib.timeout_add(int(w * 1000), go); return False
    GLib.timeout_add(3000, go)
src = open("main.py").read(); i = src.rindex("    Gtk.main()"); src = src[:i] + "    drive(win)\n" + src[i:]
exec(compile(src, "/usr/lib/live-installer/main.py", "exec", optimize=2), {"__name__": "__main__", "__file__": "/usr/lib/live-installer/main.py", "drive": drive})
