# Jumbo-J app icon (R9.2): the sixteen knobs of a Grid EN16, the lit ones spelling a J.  python3 tools/jumbo-icon.py assets/icon.png  (pip install cairocffi pillow)
import sys, math, cairocffi as cairo
from PIL import Image, ImageFilter
out = sys.argv[1]; S = 1024
FIRE = (1.0, 0x92/255, 0x1b/255); ICE = (0x2a/255, 0xe4/255, 0xe9/255); PAPER = (0.914, 0.902, 0.886)

def squircle(c, x, y, w, h, r):
    k = 0.5522847 * 1.28   # a little flatter than a circle's corner, as macOS draws them
    c.new_path()
    c.move_to(x + r, y); c.line_to(x + w - r, y); c.curve_to(x + w - r + r*k*0.78, y, x + w, y + r - r*k*0.78, x + w, y + r)
    c.line_to(x + w, y + h - r); c.curve_to(x + w, y + h - r + r*k*0.78, x + w - r + r*k*0.78, y + h, x + w - r, y + h)
    c.line_to(x + r, y + h); c.curve_to(x + r - r*k*0.78, y + h, x, y + h - r + r*k*0.78, x, y + h - r)
    c.line_to(x, y + r); c.curve_to(x, y + r - r*k*0.78, x + r - r*k*0.78, y, x + r, y); c.close_path()

def layer():
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, S, S); return s, cairo.Context(s)
def to_pil(s):
    return Image.frombuffer('RGBA', (S, S), bytes(s.get_data()), 'raw', 'BGRa', 0, 1).copy()

X0, Y0, W, R = 100, 100, 824, 186
# --- shadow under the case, a little warm at the foot (the stage's glow under the chassis)
s, c = layer(); squircle(c, X0, Y0 + 14, W, W, R); c.set_source_rgba(0, 0, 0, 0.55); c.fill()
shadow = to_pil(s).filter(ImageFilter.GaussianBlur(18))
s, c = layer(); squircle(c, X0 + 40, Y0 + 60, W - 80, W - 40, R); c.set_source_rgba(FIRE[0], FIRE[1], FIRE[2], 0.20); c.fill()
warm = to_pil(s).filter(ImageFilter.GaussianBlur(30))
# --- the case
s, c = layer()
squircle(c, X0, Y0, W, W, R)
g = cairo.LinearGradient(0, Y0, 0, Y0 + W); g.add_color_stop_rgb(0, 0.118, 0.141, 0.157); g.add_color_stop_rgb(1, 0.047, 0.058, 0.070)
c.set_source(g); c.fill_preserve()
c.set_line_width(3); g = cairo.LinearGradient(0, Y0, 0, Y0 + W); g.add_color_stop_rgba(0, 1, 1, 1, 0.20); g.add_color_stop_rgba(0.5, 1, 1, 1, 0.04); g.add_color_stop_rgba(1, 0, 0, 0, 0.5)
c.set_source(g); c.stroke()
# the plate the knobs stand on
PX, PW, PR = X0 + 58, W - 116, 112
squircle(c, PX, PX, PW, PW, PR)
g = cairo.LinearGradient(0, PX, 0, PX + PW); g.add_color_stop_rgb(0, 0.070, 0.086, 0.098); g.add_color_stop_rgb(1, 0.090, 0.106, 0.118)
c.set_source(g); c.fill_preserve(); c.set_line_width(2.5)
g = cairo.LinearGradient(0, PX, 0, PX + PW); g.add_color_stop_rgba(0, 0, 0, 0, 0.7); g.add_color_stop_rgba(1, 1, 1, 1, 0.10); c.set_source(g); c.stroke()
case = to_pil(s)

J = { (0,3):FIRE, (1,3):FIRE, (2,3):FIRE, (3,2):FIRE, (3,1):FIRE, (2,0):ICE }     # (row, column): the J, its hook's tip the other colour
step = PW / 4.0; rad = step * 0.325
def centre(r, col): return PX + step * (col + 0.5), PX + step * (r + 0.5)
# --- the lights under the lit knobs (blurred), and their rings
s, c = layer()
for (r, col), hue in J.items():
    x, y = centre(r, col); c.arc(x, y, rad * 1.42, 0, 2*math.pi); c.set_source_rgba(hue[0], hue[1], hue[2], 0.95); c.fill()
glow = to_pil(s).filter(ImageFilter.GaussianBlur(26))
s, c = layer()
for (r, col), hue in J.items():
    x, y = centre(r, col); c.arc(x, y, rad * 1.27, 0, 2*math.pi); c.set_source_rgba(hue[0], hue[1], hue[2], 1); c.fill()
ring = to_pil(s).filter(ImageFilter.GaussianBlur(5))
# --- the knobs
s, c = layer()
for r in range(4):
    for col in range(4):
        x, y = centre(r, col); lit = (r, col) in J
        c.arc(x, y + rad * 0.10, rad * 1.04, 0, 2*math.pi); c.set_source_rgba(0, 0, 0, 0.60); c.fill()          # its shadow on the plate
        g = cairo.LinearGradient(x - rad*0.5, y - rad, x + rad*0.4, y + rad); g.add_color_stop_rgb(0, 0.235, 0.240, 0.245); g.add_color_stop_rgb(1, 0.035, 0.040, 0.048)
        c.arc(x, y, rad, 0, 2*math.pi); c.set_source(g); c.fill_preserve(); c.set_line_width(2.2); c.set_source_rgba(1, 1, 1, 0.16 if lit else 0.10); c.stroke()
        a = 0.0 if lit else -2.2                                     # a lit knob's pointer up; the others at rest
        dx, dy = math.sin(a), -math.cos(a)
        c.set_line_cap(cairo.LINE_CAP_ROUND); c.set_line_width(rad * 0.17)
        c.move_to(x + dx*rad*0.22, y + dy*rad*0.22); c.line_to(x + dx*rad*0.84, y + dy*rad*0.84)
        c.set_source_rgba(PAPER[0], PAPER[1], PAPER[2], 1.0 if lit else 0.30); c.stroke()
knobs = to_pil(s)
img = Image.new('RGBA', (S, S), (0, 0, 0, 0))
for l in (shadow, warm, case, glow, ring, knobs): img = Image.alpha_composite(img, l)
img.save(out)

