#include "View.h"
#include "../box/link/minij_link.h"
#include <RemoteAssets.h>
#include <cmath>

namespace sf0
{
using namespace juce::gl;
namespace
{
struct V { float x = 0, y = 0, z = 0; V operator+ (V o) const { return { x + o.x, y + o.y, z + o.z }; } V operator- (V o) const { return { x - o.x, y - o.y, z - o.z }; } V operator* (float s) const { return { x * s, y * s, z * s }; } };
float dot (V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V cross (V a, V b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
V unit (V a) { return a * (1.0f / std::sqrt (std::max (1.0e-12f, dot (a, a)))); }
struct M { float m[16] { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 }; };       // (columns one after another)
M operator* (const M& a, const M& b) { M r; for (int c = 0; c < 4; ++c) for (int i = 0; i < 4; ++i) { float s = 0; for (int k = 0; k < 4; ++k) s += a.m[k * 4 + i] * b.m[c * 4 + k]; r.m[c * 4 + i] = s; } return r; }
M placed (V to, float spin = 0.0f, V scale = { 1, 1, 1 }) { M r; const float c = std::cos (spin), s = std::sin (spin); r.m[0] = c * scale.x; r.m[1] = s * scale.x; r.m[4] = -s * scale.y; r.m[5] = c * scale.y; r.m[10] = scale.z; r.m[12] = to.x; r.m[13] = to.y; r.m[14] = to.z; return r; }
M lookAt (V eye, V at, V up) { const V f = unit (at - eye), s = unit (cross (f, up)), u = cross (s, f); M r; r.m[0] = s.x; r.m[4] = s.y; r.m[8] = s.z; r.m[12] = -dot (s, eye); r.m[1] = u.x; r.m[5] = u.y; r.m[9] = u.z; r.m[13] = -dot (u, eye); r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z; r.m[14] = dot (f, eye); return r; }
M lens (float fovy, float aspect, float n, float f) { M r; for (auto& v : r.m) v = 0; const float t = 1.0f / std::tan (fovy * 0.5f); r.m[0] = t / aspect; r.m[5] = t; r.m[10] = (f + n) / (n - f); r.m[11] = -1; r.m[14] = 2 * f * n / (n - f); return r; }
M flat (float w, float h, float n, float f) { M r; r.m[0] = 1 / w; r.m[5] = 1 / h; r.m[10] = -2 / (f - n); r.m[14] = -(f + n) / (f - n); return r; }
constexpr float kPi = 3.14159265f, kFov = 24.0f * kPi / 180.0f;
constexpr float kKnobY = 92.1f, kFaderY = 52.1f, kKeyY = 12.1f, kLampY = 24.2f, kFace = 12.0f;
const V kMiddle { 52.0f, 60.5f, 4.0f };
struct Rgb { float r, g, b; };
Rgb lin (juce::uint32 c) { auto f = [] (int v) { return std::pow ((float) v / 255.0f, 2.2f); }; return { f ((int) (c >> 16 & 255)), f ((int) (c >> 8 & 255)), f ((int) (c & 255)) }; }
V lampAt (int light)
{
    if (light >= 48) return { View::colX (3 - (light - 48)), kLampY, kFace - 0.1f };
    const int c = light / 12, i = light % 12, place = (12 - i) % 12;                // (0 the lower left, with the clock, 11 the foot)
    const float a = (-150.0f + 30.0f * (float) place) * kPi / 180.0f;
    return { View::colX (c) + 10.2f * std::sin (a), kKnobY + 10.2f * std::cos (a), kFace - 0.1f };
}

// Where the eye stands, for a window of that shape
struct Stand { V eye, right, up, fwd; M view, proj; float tanY = 0, aspect = 1; };
Stand stand (const View::Eye& e, float aspect)
{
    const float t = e.turn * kPi / 180.0f, u = e.tilt * kPi / 180.0f;
    const V side { std::sin (t) * std::cos (u), -std::cos (t) * std::cos (u), std::sin (u) };
    // as far off as has its corners just inside the window
    const V back = side * -1.0f, right = unit (cross (back, { 0, 0, 1 })), up = cross (right, back);
    const float ty = std::tan (kFov * 0.5f), tx = ty * aspect; float away = 0.0f;
    for (int k = 0; k < 8; ++k)
    {
        const V p = V { k & 1 ? 109.0f : -5.0f, k & 2 ? 130.0f : -5.0f, k & 4 ? 22.0f : -20.0f } - kMiddle;
        const float d = dot (p, side);
        away = std::max (away, std::max (std::abs (dot (p, right)) / (tx * 0.96f), std::abs (dot (p, up)) / (ty * 0.96f)) + d);
    }
    away /= juce::jlimit (0.4f, 4.0f, e.near_);
    Stand s; s.eye = kMiddle + side * away; s.right = right; s.up = up; s.fwd = back; s.tanY = ty; s.aspect = aspect;
    s.view = lookAt (s.eye, kMiddle, { 0, 0, 1 }); s.proj = lens (kFov, aspect, std::max (20.0f, away - 260.0f), away + 1400.0f);
    return s;
}
bool onPlane (const Stand& s, juce::Point<float> p, float w, float h, float z, float& x, float& y)
{
    const V d = s.fwd + s.right * ((2.0f * p.x / w - 1.0f) * s.tanY * s.aspect) + s.up * ((1.0f - 2.0f * p.y / h) * s.tanY);
    if (std::abs (d.z) < 1.0e-5f) return false;
    const float t = (z - s.eye.z) / d.z; if (t <= 0) return false;
    x = s.eye.x + d.x * t; y = s.eye.y + d.y * t; return true;
}

const char* const kVert = R"(#version 150
in vec3 aPos; in vec3 aNorm; uniform mat4 uModel, uVP; out vec3 vAt; out vec3 vN; out vec3 vOwn;
void main() { vec4 p = uModel * vec4 (aPos * 0.005, 1.0); vAt = p.xyz; vOwn = aPos * 0.005; vN = mat3 (uModel) * aNorm; gl_Position = uVP * p; }
)";
const char* const kFrag = R"(#version 150
in vec3 vAt; in vec3 vN; in vec3 vOwn; out vec4 oC;
uniform vec3 uBase, uEmit, uEye, uSun; uniform float uRough, uKind, uAwake; uniform mat4 uSunVP; uniform sampler2DShadow uShade;
uniform vec3 uLampAt[52]; uniform vec3 uLamp[52]; uniform vec4 uThings[12];
float hash (vec2 p) { return fract (sin (dot (p, vec2 (127.1, 311.7))) * 43758.5453); }
float noise (vec2 p) { vec2 i = floor (p), f = fract (p); f = f * f * (3.0 - 2.0 * f); return mix (mix (hash (i), hash (i + vec2 (1, 0)), f.x), mix (hash (i + vec2 (0, 1)), hash (i + vec2 (1, 1)), f.x), f.y); }
float shade (vec3 p, vec3 n)
{
    vec4 q = uSunVP * vec4 (p + n * 0.35, 1.0); vec3 s = q.xyz * 0.5 + 0.5; if (any (lessThan (s, vec3 (0.0))) || any (greaterThan (s, vec3 (1.0)))) return 1.0;
    float sum = 0.0, a = 6.2831853 * hash (gl_FragCoord.xy);
    for (int i = 0; i < 12; ++i) { float r = sqrt ((float (i) + 0.5) / 12.0) * 2.6 / 2048.0, t = a + 2.39996 * float (i); sum += texture (uShade, vec3 (s.xy + r * vec2 (cos (t), sin (t)), s.z - 0.0012)); }
    return sum / 12.0;
}
float ggx (vec3 n, vec3 v, vec3 l, float r) { vec3 h = normalize (v + l); float a = r * r, nh = max (dot (n, h), 0.0), nl = max (dot (n, l), 0.0), nv = max (dot (n, v), 0.02); float d = nh * nh * (a * a - 1.0) + 1.0; float k = (r + 1.0) * (r + 1.0) / 8.0; float f = 0.04 + 0.96 * pow (1.0 - max (dot (h, v), 0.0), 5.0); return a * a / (3.14159 * d * d) * f / (4.0 * (nl * (1.0 - k) + k) * (nv * (1.0 - k) + k)) * nl; }
void main()
{
    vec3 n = normalize (vN), v = normalize (uEye - vAt), base = uBase; float rough = uRough;
    if (! gl_FrontFacing) n = -n;
    float far = length (uEye - vAt), px = max (length (dFdx (vAt)), length (dFdy (vAt)));
    if (uKind > 0.5 && uKind < 2.5)
    {
        // printed: the layers up its sides (0.2 mm), and on its face the plate's grain. As fine as the eye can tell, and no finer
        float seen = clamp (1.6 - px / 0.09, 0.0, 1.0);
        if (abs (n.z) < 0.8) n = normalize (n + vec3 (0, 0, 0.32 * sin (vOwn.z * 6.2831853 / 0.2)) * seen);
        else { vec2 g = vec2 (noise (vAt.xy * 3.1), noise (vAt.yx * 3.1 + 17.0)) - 0.5; n = normalize (n + vec3 (g * 0.16 * clamp (1.7 - px / 0.25, 0.0, 1.0), 0)); }
        base *= 0.94 + 0.12 * noise (vAt.xy * 0.9 + vAt.z * 5.0);
    }
    float lit = shade (vAt, normalize (vN) * (gl_FrontFacing ? 1.0 : -1.0));
    // what stands on the lid keeps some of the sky off it
    float open = 1.0;
    if (uKind < 0.5 || uKind > 0.5) for (int i = 0; i < 12; ++i)
    {
        vec4 t = uThings[i]; vec2 d = abs (vAt.xy - t.xy); float out_ = t.w > 0.0 ? length (max (d - vec2 (t.z, t.w) + 2.0, 0.0)) - 2.0 : length (d) - t.z;
        float above = clamp ((18.0 - vAt.z) / 6.0, 0.0, 1.0); open *= 1.0 - 0.42 * above * exp (-max (out_, 0.0) * 0.42);
    }
    if (uKind > 2.5) open = mix (0.35, 1.0, clamp (max (max (-4.0 - vAt.x, vAt.x - 108.0), max (-4.0 - vAt.y, vAt.y - 129.0)) / 34.0, 0.0, 1.0));       // (the table, under and round it)
    vec3 sky = mix (vec3 (0.20, 0.17, 0.13), vec3 (0.62, 0.68, 0.78), n.z * 0.5 + 0.5) * 0.74;
    vec3 sun = vec3 (3.1, 2.75, 2.25), fill = normalize (vec3 (0.75, -0.35, 0.42));
    vec3 c = base * (sky * open + sun * lit * max (dot (n, uSun), 0.0) * 0.55 + vec3 (0.34, 0.42, 0.55) * max (dot (n, fill), 0.0) * open);
    c += (sun * lit * ggx (n, v, uSun, rough) + vec3 (0.4, 0.5, 0.65) * ggx (n, v, fill, rough) * open);
    c += vec3 (0.55, 0.62, 0.72) * 0.05 * pow (1.0 - max (dot (n, v), 0.0), 4.0) * open;
    c *= uAwake;
    // the lights' own light on what is round them
    if (uKind < 2.5) for (int i = 0; i < 52; ++i)
    {
        if (uLamp[i].x + uLamp[i].y + uLamp[i].z < 0.002) continue;
        vec3 d = uLampAt[i] + vec3 (0, 0, 0.9) - vAt; float r2 = dot (d, d); vec3 l = d / sqrt (r2);
        c += uLamp[i] * (base + 0.03) * (max (dot (n, l), 0.0) * 0.9 + 0.1) * 5.5 / (1.2 + r2);
    }
    c += uEmit;
    if (uKind > 2.5) c = mix (c, vec3 (0.0105, 0.0098, 0.0082), smoothstep (90.0, 330.0, length (vAt.xy - vec2 (52.0, 62.0))));
    c = c * (2.51 * c + 0.03) / (c * (2.43 * c + 0.59) + 0.14);
    oC = vec4 (pow (clamp (c, 0.0, 1.0), vec3 (1.0 / 2.2)) + (hash (gl_FragCoord.xy + 7.0) - 0.5) / 255.0, 1.0);
}
)";
const char* const kShadeVert = "#version 150\nin vec3 aPos; uniform mat4 uModel, uVP; void main() { gl_Position = uVP * uModel * vec4 (aPos * 0.005, 1.0); }\n";
const char* const kShadeFrag = "#version 150\nvoid main() {}\n";
const char* const kGlowVert = "#version 150\nin vec3 aPos; uniform mat4 uVP; uniform vec3 uAt, uRight, uUp; uniform float uSize; out vec2 vUv; void main() { vUv = aPos.xy * 0.005; gl_Position = uVP * vec4 (uAt + (uRight * vUv.x + uUp * vUv.y) * uSize, 1.0); }\n";
const char* const kGlowFrag = "#version 150\nin vec2 vUv; out vec4 oC; uniform vec3 uColour; void main() { float r = length (vUv); if (r > 1.0) discard; oC = vec4 (uColour * (exp (-r * r * 9.0) * 0.55 + exp (-r * 5.0) * 0.16) * (1.0 - r), 1.0); }\n";
}

struct View::Impl : juce::OpenGLRenderer
{
    explicit Impl (View& v) : owner (v)
    {
        juce::OpenGLPixelFormat f; f.depthBufferBits = 24; f.multisamplingLevel = 4;
        gl.setPixelFormat (f); gl.setOpenGLVersionRequired (juce::OpenGLContext::openGL3_2); gl.setMultisamplingEnabled (true);
        gl.setRenderer (this); gl.setComponentPaintingEnabled (false); gl.setContinuousRepainting (false);
        gl.attachTo (owner);
    }
    ~Impl() override { gl.detach(); }

    struct Shape { GLuint vao = 0, vb = 0, ib = 0; GLsizei n = 0; };
    using Program = std::unique_ptr<juce::OpenGLShaderProgram>;
    Program program (const char* v, const char* f)
    {
        auto p = std::make_unique<juce::OpenGLShaderProgram> (gl);
        if (p->addVertexShader (v) && p->addFragmentShader (f)) { glBindAttribLocation (p->getProgramID(), 0, "aPos"); glBindAttribLocation (p->getProgramID(), 1, "aNorm"); if (p->link()) return p; }
        const juce::ScopedLock g (lock); why = p->getLastError(); return {};
    }
    struct Vert { GLshort p[3]; GLbyte n[4]; };                 // (as the file has them: ten bytes)
    Shape made (const void* v, size_t bytes, const juce::uint32* i, int n, bool floats = false)
    {
        Shape s; s.n = n; glGenVertexArrays (1, &s.vao); glBindVertexArray (s.vao);
        glGenBuffers (1, &s.vb); glBindBuffer (GL_ARRAY_BUFFER, s.vb); glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) bytes, v, GL_STATIC_DRAW);
        glGenBuffers (1, &s.ib); glBindBuffer (GL_ELEMENT_ARRAY_BUFFER, s.ib); glBufferData (GL_ELEMENT_ARRAY_BUFFER, n * 4, i, GL_STATIC_DRAW);
        glEnableVertexAttribArray (0);
        if (floats) glVertexAttribPointer (0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
        else { glVertexAttribPointer (0, 3, GL_SHORT, GL_FALSE, 12, nullptr); glEnableVertexAttribArray (1); glVertexAttribPointer (1, 3, GL_BYTE, GL_TRUE, 12, (void*) 6); }
        glBindVertexArray (0); return s;
    }
    // a round pin, its foot at 0 and its top at 1, a bevel round it
    Shape pin()
    {
        std::vector<GLshort> v; std::vector<juce::uint32> ix; constexpr int N = 20;
        auto add = [&] (float x, float y, float z, float nx, float ny, float nz) { for (float q : { x, y, z }) v.push_back ((GLshort) juce::roundToInt (q * 200)); GLshort w[3] {}; auto* b = (GLbyte*) w; b[0] = (GLbyte) (nx * 127); b[1] = (GLbyte) (ny * 127); b[2] = (GLbyte) (nz * 127); for (auto q : w) v.push_back (q); };
        struct Ring { float r, z, nr, nz; }; const Ring rings[] { { 1, 0, 1, 0 }, { 1, .82f, 1, 0 }, { 1, .82f, .7f, .7f }, { .8f, 1, .7f, .7f }, { .8f, 1, 0, 1 }, { 0, 1, 0, 1 } };
        for (auto& g : rings) for (int i = 0; i <= N; ++i) { const float a = 2 * kPi * (float) i / N; add (g.r * std::cos (a), g.r * std::sin (a), g.z, g.nr * std::cos (a), g.nr * std::sin (a), g.nz); }
        for (int k = 0; k < 6; k += 2) for (int i = 0; i < N; ++i) { const auto a = (juce::uint32) (k * (N + 1) + i), b = a + N + 1; for (auto q : { a, a + 1, b + 1, a, b + 1, b }) ix.push_back (q); }
        return made (v.data(), v.size() * 2, ix.data(), (int) ix.size());
    }
    Shape sheet() { const GLshort v[] { -200, -200, 0, 0, 127, 0, 200, -200, 0, 0, 127, 0, 200, 200, 0, 0, 127, 0, -200, 200, 0, 0, 127, 0 }; const juce::uint32 i[] { 0, 1, 2, 0, 2, 3 }; return made (v, sizeof (v), i, 6); }

    void newOpenGLContextCreated() override
    {
        main = program (kVert, kFrag); dark = program (kShadeVert, kShadeFrag); glow = program (kGlowVert, kGlowFrag);
        if (! main || ! dark || ! glow) return;
        juce::MemoryInputStream in (RemoteAssets::minij_mesh, (size_t) RemoteAssets::minij_meshSize, false);
        juce::GZIPDecompressorInputStream z (&in, false, juce::GZIPDecompressorInputStream::zlibFormat); juce::MemoryBlock all; z.readIntoMemoryBlock (all);
        const auto* p = (const char*) all.getData(); const auto* end = p + all.getSize();
        if (all.getSize() < 8 || memcmp (p, "MJM1", 4) != 0) { const juce::ScopedLock g (lock); why = "its shapes are missing"; return; }
        int n; memcpy (&n, p + 4, 4); p += 8;
        for (int k = 0; k < n && k < 8 && end - p >= 16; ++k)
        {
            juce::uint32 nv, ni; memcpy (&nv, p + 8, 4); memcpy (&ni, p + 12, 4); p += 16;
            if ((size_t) (end - p) < nv * 10u + ni * 4u) break;
            std::vector<GLshort> v ((size_t) nv * 6); for (size_t i = 0; i < nv; ++i) memcpy (v.data() + i * 6, p + i * 10, 10);
            std::vector<juce::uint32> ix (ni); memcpy (ix.data(), p + nv * 10u, ni * 4u);
            parts[(size_t) k] = made (v.data(), v.size() * 2, ix.data(), (int) ni); p += nv * 10u + ni * 4u;
        }
        round = pin(); plane = sheet();
        glGenTextures (1, &shadeTex); glBindTexture (GL_TEXTURE_2D, shadeTex); glTexImage2D (GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, kShade, kShade, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        for (auto q : { GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER }) glTexParameteri (GL_TEXTURE_2D, q, GL_LINEAR);
        for (auto q : { GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T }) glTexParameteri (GL_TEXTURE_2D, q, GL_CLAMP_TO_EDGE);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE); glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        glGenFramebuffers (1, &shadeFbo); glBindFramebuffer (GL_FRAMEBUFFER, shadeFbo); glFramebufferTexture2D (GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadeTex, 0); glDrawBuffer (GL_NONE); glReadBuffer (GL_NONE);
        glBindFramebuffer (GL_FRAMEBUFFER, gl.getFrameBufferID());
        ok = true;
    }
    void openGLContextClosing() override
    {
        auto drop = [] (Shape& s) { if (s.vao) { glDeleteVertexArrays (1, &s.vao); glDeleteBuffers (1, &s.vb); glDeleteBuffers (1, &s.ib); s = {}; } };
        for (auto& s : parts) drop (s);
        drop (round); drop (plane);
        if (shadeFbo) glDeleteFramebuffers (1, &shadeFbo);
        if (shadeTex) glDeleteTextures (1, &shadeTex);
        shadeFbo = shadeTex = 0; main = nullptr; dark = nullptr; glow = nullptr; ok = false;
    }

    enum { lid, bone, darkInk, orange, tub, knob, fader, key };
    struct Draw { const Shape* s; M at; juce::uint32 colour; float rough, kind; Rgb emit { 0, 0, 0 }; bool shades = true; };
    void scene (const Look& k, std::vector<Draw>& d)
    {
        const M home;
        d.push_back ({ &parts[lid], home, 0xff6b7048, .52f, 1 }); d.push_back ({ &parts[bone], home, 0xffe9e1cd, .5f, 1, {}, false }); d.push_back ({ &parts[darkInk], home, 0xff373b22, .5f, 1, {}, false });
        d.push_back ({ &parts[orange], home, 0xffe2672a, .5f, 1, {}, false }); d.push_back ({ &parts[tub], home, 0xffc9b48a, .55f, 1 });
        d.push_back ({ &plane, placed ({ 52, 62.5f, 1.5f }, 0, { 53, 63, 1 }), 0xff1c4a36, .4f, 0, {}, false });       // the board, through the slots
        for (int c = 0; c < 4; ++c)
        {
            const float x = colX (c); const auto i = (size_t) c;
            d.push_back ({ &parts[knob], placed ({ x, kKnobY, 12.9f }, -k.knob[i] * kPi / 180.0f), 0xffe2672a, .42f, 2 });
            d.push_back ({ &parts[fader], placed ({ x, kFaderY - 15.0f + 30.0f * k.fader[i], 12.6f }), 0xffe9e1cd, .46f, 2 });
            d.push_back ({ &parts[key], placed ({ x, kKeyY, 11.75f - 3.6f * k.key[i] }), 0xffe9e1cd, .44f, 2 });
        }
    }
    void renderOpenGL() override
    {
        if (! ok) return;
        Look k; Eye e; juce::Rectangle<int> size; { const juce::ScopedLock g (lock); k = look; e = eye; size = box; }
        const float scale = (float) gl.getRenderingScale(); const int w = juce::roundToInt ((float) size.getWidth() * scale), h = juce::roundToInt ((float) size.getHeight() * scale);
        if (w < 8 || h < 8) return;
        std::vector<Draw> all; scene (k, all);
        const auto st = stand (e, (float) w / (float) h); const M vp = st.proj * st.view;
        const V sun = unit ({ -0.52f, 0.46f, 0.92f }); const M sunVP = flat (112, 112, 10, 420) * lookAt (V { 52, 62, 0 } + sun * 210.0f, { 52, 62, 0 }, { 0, 1, 0 });
        auto set = [] (juce::OpenGLShaderProgram& p, const char* n) { return glGetUniformLocation (p.getProgramID(), n); };

        glBindFramebuffer (GL_FRAMEBUFFER, shadeFbo); glViewport (0, 0, kShade, kShade); glDepthMask (GL_TRUE); glEnable (GL_DEPTH_TEST); glDepthFunc (GL_LEQUAL); glDisable (GL_BLEND); glDisable (GL_CULL_FACE); glDisable (GL_SCISSOR_TEST);
        glClear (GL_DEPTH_BUFFER_BIT); dark->use(); glUniformMatrix4fv (set (*dark, "uVP"), 1, GL_FALSE, sunVP.m);
        for (auto& d : all) if (d.shades) { glUniformMatrix4fv (set (*dark, "uModel"), 1, GL_FALSE, d.at.m); glBindVertexArray (d.s->vao); glDrawElements (GL_TRIANGLES, d.s->n, GL_UNSIGNED_INT, nullptr); }

        glBindFramebuffer (GL_FRAMEBUFFER, gl.getFrameBufferID()); glViewport (0, 0, w, h);
        glClearColor (0.112f, 0.108f, 0.097f, 1); glClear (GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        auto& p = *main; p.use();
        glActiveTexture (GL_TEXTURE0); glBindTexture (GL_TEXTURE_2D, shadeTex); glUniform1i (set (p, "uShade"), 0);
        glUniformMatrix4fv (set (p, "uVP"), 1, GL_FALSE, vp.m); glUniformMatrix4fv (set (p, "uSunVP"), 1, GL_FALSE, sunVP.m);
        glUniform3f (set (p, "uEye"), st.eye.x, st.eye.y, st.eye.z); glUniform3f (set (p, "uSun"), sun.x, sun.y, sun.z); glUniform1f (set (p, "uAwake"), 0.46f * (0.4f + 0.6f * k.awake));
        float at[52 * 3], lamp[52 * 3];
        for (int i = 0; i < 52; ++i) { const V q = lampAt (i); at[i * 3] = q.x; at[i * 3 + 1] = q.y; at[i * 3 + 2] = q.z; for (int c = 0; c < 3; ++c) lamp[i * 3 + c] = std::pow ((float) k.lights[(size_t) (i * 3 + c)] / 255.0f, 2.2f); }
        glUniform3fv (set (p, "uLampAt"), 52, at); glUniform3fv (set (p, "uLamp"), 52, lamp);
        float things[12 * 4];
        for (int c = 0; c < 4; ++c)
        {
            const float x = colX (c); const float v[3][4] { { x, kKnobY, 7.8f, 0 }, { x, kFaderY - 15.0f + 30.0f * k.fader[(size_t) c], 5.5f, 8.5f }, { x, kKeyY, 9.1f, 9.1f } };
            memcpy (things + c * 12, v, sizeof (v));
        }
        glUniform4fv (set (p, "uThings"), 12, things);
        auto draw = [&] (const Draw& d)
        {
            const auto c = lin (d.colour); glUniformMatrix4fv (set (p, "uModel"), 1, GL_FALSE, d.at.m); glUniform3f (set (p, "uBase"), c.r, c.g, c.b); glUniform3f (set (p, "uEmit"), d.emit.r, d.emit.g, d.emit.b);
            glUniform1f (set (p, "uRough"), d.rough); glUniform1f (set (p, "uKind"), d.kind); glBindVertexArray (d.s->vao); glDrawElements (GL_TRIANGLES, d.s->n, GL_UNSIGNED_INT, nullptr);
        };
        draw ({ &plane, placed ({ 52, 62, -21.0f }, 0, { 900, 900, 1 }), 0xff34322b, .75f, 3 });
        for (auto& d : all) draw (d);
        for (int i = 0; i < 52; ++i)
        {
            const float* c = lamp + i * 3; const V q = lampAt (i); const float r = i < 48 ? 0.95f : 1.05f;
            draw ({ &round, placed ({ q.x, q.y, 6.0f }, 0, { r, r, kFace - 6.0f - 0.02f }), 0xffaebbb9, .25f, 0, { c[0] * 5.0f, c[1] * 5.0f, c[2] * 5.0f } });
        }
        // the lights' bloom, over what they stand by
        glEnable (GL_BLEND); glBlendFunc (GL_ONE, GL_ONE); glDepthMask (GL_FALSE); glow->use();
        glUniformMatrix4fv (set (*glow, "uVP"), 1, GL_FALSE, vp.m); glUniform3f (set (*glow, "uRight"), st.right.x, st.right.y, st.right.z); glUniform3f (set (*glow, "uUp"), st.up.x, st.up.y, st.up.z); glUniform1f (set (*glow, "uSize"), 5.5f);
        glBindVertexArray (plane.vao);
        for (int i = 0; i < 52; ++i)
        {
            const auto* c = k.lights.data() + i * 3; if (c[0] + c[1] + c[2] < 8) continue;
            const V q = lampAt (i) + unit (st.eye - lampAt (i)) * 3.0f; glUniform3f (set (*glow, "uAt"), q.x, q.y, q.z); glUniform3f (set (*glow, "uColour"), c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f);
            // (the sheet's corners are at 200: a unit square in this shader's measure)
            glUniform1f (set (*glow, "uSize"), 5.5f); glDrawElements (GL_TRIANGLES, plane.n, GL_UNSIGNED_INT, nullptr);
        }
        glDepthMask (GL_TRUE); glDisable (GL_BLEND); glBindVertexArray (0); glUseProgram (0);
        if (wantsPicture.exchange (false))
        {
            std::vector<juce::uint8> b ((size_t) (w * h * 4)); glPixelStorei (GL_PACK_ALIGNMENT, 1); glReadPixels (0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, b.data());
            juce::Image im (juce::Image::RGB, w, h, false); { juce::Image::BitmapData t (im, juce::Image::BitmapData::writeOnly); for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { const auto* q = b.data() + ((h - 1 - y) * w + x) * 4; t.setPixelColour (x, y, juce::Colour (q[0], q[1], q[2])); } }
            { const juce::ScopedLock g (lock); taken = im; } takenNow.signal();
        }
    }

    static constexpr int kShade = 2048;
    View& owner; juce::OpenGLContext gl; juce::CriticalSection lock; Look look; Eye eye; juce::Rectangle<int> box; juce::String why;
    Program main, dark, glow; std::array<Shape, 8> parts {}; Shape round, plane; GLuint shadeFbo = 0, shadeTex = 0; std::atomic<bool> ok { false }, wantsPicture { false };
    juce::Image taken; juce::WaitableEvent takenNow;
};

View::View() { setOpaque (true); impl = std::make_unique<Impl> (*this); }
View::~View() { impl = nullptr; }
void View::set (const Look& l)
{
    if (l == look) return;
    look = l; { const juce::ScopedLock g (impl->lock); impl->look = l; impl->box = getLocalBounds(); }
    impl->gl.triggerRepaint();
}
void View::setEye (Eye n)
{
    n.tilt = juce::jlimit (12.0f, 89.0f, n.tilt); n.near_ = juce::jlimit (0.5f, 3.0f, n.near_); n.turn = std::remainder (n.turn, 360.0f);
    e = n; { const juce::ScopedLock g (impl->lock); impl->eye = n; impl->box = getLocalBounds(); }
    impl->gl.triggerRepaint();
}
View::Hit View::at (juce::Point<float> p) const
{
    const auto s = stand (e, (float) getWidth() / (float) juce::jmax (1, getHeight())); float x, y;
    // (what stands highest under the pointer first: the tops, then the feet and what is round them)
    for (const float z : { 21.5f, 17.0f, 12.0f })
    {
        if (! onPlane (s, p, (float) getWidth(), (float) getHeight(), z, x, y)) continue;
        for (int c = 0; c < 4; ++c)
        {
            const float dx = x - colX (c), dk = std::hypot (dx, y - kKnobY); const bool low = z < 13.0f;
            if (dk < (low ? 12.4f : z > 18.0f ? 7.4f : 8.4f)) return { aKnob, c };
            if (std::abs (dx) < (low ? 10.0f : 7.6f) && std::abs (y - kKeyY) < (low ? 10.0f : 7.6f) && z < 21.0f) return { aKey, c };
            if (std::abs (dx) < (low ? 9.0f : 6.0f) && std::abs (y - (kFaderY - 15.0f + 30.0f * look.fader[(size_t) c])) < 9.0f && z < 21.6f) return { aFader, c };
            if (low && std::abs (dx) < 9.0f && std::abs (y - kFaderY) < 25.0f) return { aFader, c };
        }
    }
    return {};
}
float View::faderPlace (juce::Point<float> p) const
{
    float x = 0, y = 0; onPlane (stand (e, (float) getWidth() / (float) juce::jmax (1, getHeight())), p, (float) getWidth(), (float) getHeight(), 18.0f, x, y); return y / 30.0f;
}
float View::columnX (int c) const
{
    const auto s = stand (e, (float) getWidth() / (float) juce::jmax (1, getHeight())); const V d = V { colX (c), -4.0f, 12.0f } - s.eye;
    return (dot (d, s.right) / (dot (d, s.fwd) * s.tanY * s.aspect) * 0.5f + 0.5f) * (float) getWidth();
}
juce::String View::trouble() const { const juce::ScopedLock g (impl->lock); return impl->why; }
juce::Image View::picture (int ms)
{
    impl->takenNow.reset(); impl->wantsPicture = true; { const juce::ScopedLock g (impl->lock); impl->box = getLocalBounds(); }
    impl->gl.triggerRepaint();
    for (const auto t0 = juce::Time::getMillisecondCounter(); (int) (juce::Time::getMillisecondCounter() - t0) < ms;) { if (impl->takenNow.wait (0)) { const juce::ScopedLock g (impl->lock); return impl->taken; } juce::MessageManager::getInstance()->runDispatchLoopUntil (20); impl->gl.triggerRepaint(); }
    return {};
}
}
