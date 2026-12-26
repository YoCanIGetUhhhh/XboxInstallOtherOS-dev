import gi, time
gi.require_version("Gtk", "3.0")
from gi.repository import Gtk, Gdk, GLib
# like a game: full screen, no pointer of the system, draws its own where the mouse is
s = {"n": 0, "x": 0, "y": 0, "min": 1e9, "max": -1, "click": 0}
w = Gtk.Window(); d = Gtk.DrawingArea(); w.add(d); w.set_title("game")
def draw(a, c):
    c.set_source_rgb(.1, .2, .1); c.paint(); c.set_source_rgb(1, 1, 0); c.set_font_size(24)
    c.move_to(40, 60); c.show_text("moves %(n)d  place %(x)d,%(y)d  from %(min)d to %(max)d  clicks %(click)d" % s)
    c.rectangle(s["x"] - 10, s["y"] - 1.5, 20, 3); c.rectangle(s["x"] - 1.5, s["y"] - 10, 3, 20); c.fill()
def move(a, e):
    s["n"] += 1; s["x"] = e.x_root; s["y"] = e.y_root; s["min"] = min(s["min"], e.x_root); s["max"] = max(s["max"], e.x_root); d.queue_draw()
def press(a, e): s["click"] += 1; d.queue_draw()
d.connect("draw", draw); w.connect("motion-notify-event", move); w.connect("button-press-event", press)
w.add_events(Gdk.EventMask.POINTER_MOTION_MASK | Gdk.EventMask.BUTTON_PRESS_MASK); w.fullscreen(); w.show_all()
w.get_window().set_cursor(Gdk.Cursor.new_from_name(w.get_display(), "none"))
GLib.timeout_add_seconds(60, Gtk.main_quit); Gtk.main(); print("game", s)
