# Mini-J app icon: Jumbo-J's sixteen black knobs brought down to nine places on Mini-J's own olive box, its orange knobs the J
# and its cream keys the rest.   python3 tools/mini-icon.py assets/icon-mini.png   (pip install cairocffi pillow)
import sys, math, cairocffi as cairo
from PIL import Image, ImageFilter
out = sys.argv[1]; S = 1024
hexa = lambda h: tuple(int(h[i:i+2], 16) / 255 for i in (0, 2, 4))
OLIVE, TAN, RUST, BONE, DARK, LIGHT = map(hexa, ('6a7046', 'b39c72', 'd9632a', 'e6dec8', '12281c', 'fff0cf'))
mix = lambda a, b, t: tuple(x + (y - x) * t for x, y in zip(a, b))
W_, K_ = (1, 1, 1), (0, 0, 0)

def squircle(c, x, y, w, h, r):
    k = 0.5522847 * 1.28
    c.new_path()
    c.move_to(x + r, y); c.line_to(x + w - r, y); c.curve_to(x + w - r + r*k*0.78, y, x + w, y + r - r*k*0.78, x + w, y + r)
    c.line_to(x + w, y + h - r); c.curve_to(x + w, y + h - r + r*k*0.78, x + w - r + r*k*0.78, y + h, x + w - r, y + h)
    c.line_to(x + r, y + h); c.curve_to(x + r - r*k*0.78, y + h, x, y + h - r + r*k*0.78, x, y + h - r)
    c.line_to(x, y + r); c.curve_to(x, y + r - r*k*0.78, x + r - r*k*0.78, y, x + r, y); c.close_path()
def layer():
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, S, S); return s, cairo.Context(s)
def to_pil(s): return Image.frombuffer('RGBA', (S, S), bytes(s.get_data()), 'raw', 'BGRa', 0, 1).copy()
def down(x0, y0, x1, y1, *stops):
    g = cairo.LinearGradient(x0, y0, x1, y1)
    for at, col in stops: g.add_color_stop_rgba(at, *(col if len(col) == 4 else col + (1,)))
    return g

X0, Y0, W, R = 100, 100, 824, 186
s, c = layer(); squircle(c, X0, Y0 + 14, W, W, R); c.set_source_rgba(0, 0, 0, 0.55); c.fill()
shadow = to_pil(s).filter(ImageFilter.GaussianBlur(18))
# --- the case, its tan edge, and the face
s, c = layer()
squircle(c, X0, Y0, W, W, R); c.set_source(down(0, Y0, 0, Y0 + W, (0, mix(TAN, W_, .18)), (1, mix(TAN, K_, .38)))); c.fill()
squircle(c, X0 + 14, Y0 + 14, W - 28, W - 28, R - 12); c.set_source(down(0, Y0, 0, Y0 + W, (0, mix(OLIVE, W_, .16)), (1, mix(OLIVE, K_, .22)))); c.fill_preserve()
c.set_line_width(3); c.set_source(down(0, Y0, 0, Y0 + W, (0, W_ + (.35,)), (.4, W_ + (.05,)), (1, K_ + (.35,)))); c.stroke()
case = to_pil(s)

J = {(0, 2), (1, 2), (2, 2), (2, 1), (2, 0), (1, 0)}
P = X0 + 74; step = (W - 148) / 3.0; rad = step * 0.335
at = lambda r, k: (P + step * (k + .5), P + step * (r + .5))
def scallop(c, x, y, r, n=12, deep=.055):
    c.new_path()
    for i in range(361):
        a = math.radians(i); q = r * (1 - deep + deep * math.cos(n * a)); (c.line_to if i else c.move_to)(x + q * math.sin(a), y - q * math.cos(a))
    c.close_path()

# --- soft shadows, and the light round the knobs
s, c = layer()
for r in range(3):
    for k in range(3):
        x, y = at(r, k)
        if (r, k) in J: c.arc(x, y + rad * .22, rad * 1.05, 0, 2 * math.pi)
        else: squircle(c, x - rad * .86, y - rad * .72, rad * 1.72, rad * 1.72, rad * .3)
        c.set_source_rgba(0, 0, 0, .55); c.fill()
under = to_pil(s).filter(ImageFilter.GaussianBlur(12))
def ring(width, alpha):
    s, c = layer()
    for r, k in J:
        x, y = at(r, k); c.arc(x, y, rad * 1.27, 0, 2 * math.pi); c.set_line_width(width); c.set_source_rgba(*LIGHT, alpha); c.stroke()
    return to_pil(s)
glow, lit = ring(30, .85).filter(ImageFilter.GaussianBlur(17)), ring(11, 1)
s, c = layer()
for r, k in J:
    x, y = at(r, k); c.arc(x, y, rad * 1.27, 0, 2 * math.pi); c.set_line_width(25); c.set_source_rgba(*DARK, .85); c.stroke()
groove = to_pil(s)
# --- knobs and keys
s, c = layer()
for r in range(3):
    for k in range(3):
        x, y = at(r, k)
        if (r, k) in J:
            scallop(c, x, y + rad * .10, rad * 1.02); c.set_source_rgb(*mix(RUST, K_, .55)); c.fill()
            scallop(c, x, y, rad); c.set_source(down(x - rad * .5, y - rad, x + rad * .5, y + rad, (0, mix(RUST, W_, .20)), (1, mix(RUST, K_, .20)))); c.fill()
            c.arc(x, y, rad * .74, 0, 2 * math.pi); c.set_source(down(x, y - rad * .74, x, y + rad * .74, (0, mix(RUST, W_, .30)), (1, mix(RUST, K_, .04)))); c.fill_preserve()
            c.set_line_width(3); c.set_source_rgba(*mix(RUST, W_, .55), .55); c.stroke()
        else:
            q = rad * .80
            squircle(c, x - q - 8, y - q - 8, 2 * q + 16, 2 * q + 16, rad * .30); c.set_source_rgba(*DARK, .9); c.fill()
            squircle(c, x - q, y - q, 2 * q, 2 * q, rad * .24); c.set_source(down(0, y - q, 0, y + q, (0, mix(BONE, W_, .10)), (1, mix(BONE, K_, .30)))); c.fill()
            i = q * .74
            squircle(c, x - i, y - i - q * .07, 2 * i, 2 * i, rad * .22); c.set_source(down(0, y - i, 0, y + i, (0, mix(BONE, K_, .10)), (1, mix(BONE, W_, .22)))); c.fill()
parts = to_pil(s)
img = Image.new('RGBA', (S, S), (0, 0, 0, 0))
for l in (shadow, case, under, groove, glow, lit, parts): img = Image.alpha_composite(img, l)
img.save(out)
