#pragma once
// Pieces the smithy's screens share (Smithy, Counter, Forge, RankUp, Shop): ForgeBits.kt's ItemIcons,
// BurstView and SmithPanel, the kit's small boxes and buttons as those screens use them, and the strings
// the engine hands back ("a|b|c" rows).
//
// Mesh: what the Canvas can't draw (turned pictures, shapes, added light). It flushes the Canvas, draws its
// own triangles with its own small shader (premultiplied colour; `add` 1 adds light like Android's
// BlendMode.PLUS, 0 blends normally, under the one blend the Canvas uses), and gives the GL state back.
// Only GL calls the Canvas already makes are used, so the PC's GL list (pc_gl_calls.inc) needs nothing new.
#include "../Screens.h"

#include <GLES3/gl3.h>
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

namespace ui {
namespace forge {

// ------------------------------------------------------------------ strings

inline std::vector<std::string> split(const std::string& s, char sep = '|') {
    std::vector<std::string> out; std::string cur;
    for (char c : s) { if (c == sep) { out.push_back(cur); cur.clear(); } else cur += c; }
    out.push_back(cur);
    return out;
}
using Row = std::vector<std::string>;
inline std::vector<Row> rowsOf(const std::vector<std::string>& lines) {
    std::vector<Row> out;
    for (auto& l : lines) out.push_back(split(l));
    return out;
}
inline std::string at(const Row& f, size_t i, const std::string& def = "") { return i < f.size() ? f[i] : def; }
inline bool parseInt(const std::string& s, int& out) {
    if (s.empty()) return false;
    char* e = nullptr; long v = strtol(s.c_str(), &e, 10);
    if (*e) return false;
    out = (int) v; return true;
}
inline int toInt(const std::string& s, int def = 0) { int v; return parseInt(s, v) ? v : def; }
inline bool parseFloat(const std::string& s, float& out) {
    if (s.empty()) return false;
    char* e = nullptr; float v = strtof(s.c_str(), &e);
    if (*e) return false;
    out = v; return true;
}
inline float toFloat(const std::string& s, float def = 0) { float v; return parseFloat(s, v) ? v : def; }
inline std::string fmt(const char* f, ...) {
    char b[512]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); return b;
}
inline std::string upper(std::string s) { for (auto& c : s) c = (char) toupper((unsigned char) c); return s; }
inline std::string cap(std::string s) { if (!s.empty()) s[0] = (char) toupper((unsigned char) s[0]); return s; }
inline std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\n"), b = s.find_last_not_of(" \t\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
inline std::string replaceAll(std::string s, const std::string& from, const std::string& to) {
    for (size_t i = 0; (i = s.find(from, i)) != std::string::npos; i += to.size()) s.replace(i, from.size(), to);
    return s;
}
inline int iround(float v) { return (int) std::lround(v); }
inline const char* MID = " \xC2\xB7 ";   // " · "
inline std::string dot() { return std::string(" ") + MID + " "; }   // "  ·  "

// The forge's own dice (the engine's rand() is left alone).
inline float frand() { static std::minstd_rand g(20261214u); return (float) (g() - g.min()) / (float) (g.max() - g.min()); }

// ItemIcons (ForgeBits.kt): assets/ui/icons/<name>.png, named as the forge names things ("Dane Axe" -> dane_axe).
inline std::string slug(const std::string& name) { std::string s = trim(name); for (auto& c : s) { c = (char) tolower((unsigned char) c); if (c == ' ') c = '_'; } return s; }
inline std::string barIcon(const std::string& metal) { return "bar_" + slug(metal); }
inline std::string stoneIcon(const std::string& grade) { return "stone_" + slug(grade); }
inline const Texture& icon(Ui& ui, const std::string& name) {
    static Texture none;
    if (name.empty()) return none;
    if (name.find('/') != std::string::npos) return ui.tex(name);
    return ui.tex("ui/icons/" + name + ".png");
}

// ------------------------------------------------------------------ kit pieces

// The Kotlin screens' buttons: btn_fantasy (gold), ui_button_gold_small, pause_row_button (steel), all with
// the plain text colour.
inline ButtonStyle fantasy(float size = 12) { return {"ui_button_gold", "ui_button_gold_pressed", col::text, size}; }
inline ButtonStyle goldSmall(float size = 12) { return {"ui_button_gold_small", "ui_button_gold_small_pressed", col::text, size}; }
inline ButtonStyle steel(float size = 12) { return {"ui_button_steel", "ui_button_steel_pressed", col::text, size}; }

// A picture over the whole screen, centre-cropped (ImageView CENTER_CROP).
inline Rect coverRect(Ui& ui, const Texture& t) {
    float W = (float) ui.width(), H = (float) ui.height();
    if (!t.ok()) return {0, 0, W, H};
    float k = std::max(W / t.w, H / t.h);
    return Rect::centered(W * 0.5f, H * 0.5f, t.w * k, t.h * k);
}
inline void cover(Ui& ui, const Texture& t, Color tint = col::white) {
    float W = (float) ui.width(), H = (float) ui.height();
    ui.c.fill({0, 0, W, H}, col::black);
    if (t.ok()) ui.c.image(t, coverRect(ui, t), tint);
}

// Text centred on a height (the way UiKit's buttons centre their labels).
inline float textMid(Ui& ui, const std::string& s, float x, float cy, float sizeDp, Color c, Align a = Align::LEFT) {
    return ui.text(s, x, cy - ui.lineH(sizeDp) * 0.42f, sizeDp, c, a);
}
// Text on a baseline (Android's Canvas.drawText), with a drop shadow.
inline void textBaseline(Ui& ui, const std::string& s, float x, float base, float sizeDp, Color c, Align a = Align::CENTER) {
    float top = base - ui.font.ascent * ui.dp(sizeDp) / ui.font.bakeSize;
    ui.textShadow(s, x, top, sizeDp, c, a);
}
// One line, cut with an ellipsis to fit.
inline std::string ellipsize(Ui& ui, const std::string& s, float sizeDp, float maxW) {
    if (ui.textWidth(s, sizeDp) <= maxW) return s;
    std::string t = s;
    while (!t.empty() && ui.textWidth(t + "\xE2\x80\xA6", sizeDp) > maxW) {
        t.pop_back();
        while (!t.empty() && ((unsigned char) t.back() & 0xC0) == 0x80) t.pop_back();
    }
    return t + "\xE2\x80\xA6";
}
// Wrapped lines, at most maxLines (the last ellipsized); 0 = no limit.
inline std::vector<std::string> lines(Ui& ui, const std::string& s, float sizeDp, float w, int maxLines = 0) {
    if (s.empty()) return {};
    auto ls = ui.font.wrap(s, ui.dp(sizeDp), w);
    if (maxLines > 0 && (int) ls.size() > maxLines) {
        std::string rest;
        for (size_t i = maxLines - 1; i < ls.size(); i++) rest += (rest.empty() ? "" : " ") + ls[i];
        ls.resize(maxLines);
        ls.back() = ellipsize(ui, rest, sizeDp, w);
    }
    return ls;
}
inline float linesH(Ui& ui, const std::string& s, float sizeDp, float w, int maxLines = 0) {
    return lines(ui, s, sizeDp, w, maxLines).size() * ui.lineH(sizeDp);
}
inline float drawLines(Ui& ui, const std::string& s, float x, float y, float w, float sizeDp, Color c, int maxLines = 0, Align a = Align::LEFT, bool shadow = false) {
    float yy = y;
    for (auto& l : lines(ui, s, sizeDp, w, maxLines)) {
        float xx = a == Align::LEFT ? x : a == Align::CENTER ? x + w * 0.5f : x + w;
        if (shadow) ui.textShadow(l, xx, yy, sizeDp, c, a); else ui.text(l, xx, yy, sizeDp, c, a);
        yy += ui.lineH(sizeDp);
    }
    return yy - y;
}

// A small kit box (creator_box = ui_box; slot_selected / UiKit.Box.LIT = ui_box_lit), lighter under the pointer
// when it takes a click.
inline void box(Ui& ui, Rect r, bool lit, bool hoverable = false, float alpha = 1) {
    Color tint = hoverable && ui.hovered(r) ? Color{255, 245, 225, 255} : col::white;
    ui.panel(r, lit ? "ui_box_lit" : "ui_box", tint.alpha(alpha));
}

// UiKit.sign: a box with the gold plus or minus on it.
inline bool signButton(Ui& ui, Rect r, bool plus, const char* base = "ui_box", bool enabled = true) {
    bool held = enabled && !ui.blocked_ && ui.in.down && r.has(ui.in.mx, ui.in.my);
    const char* n = base;
    if (held && std::string(base) == "ui_button_steel") n = "ui_button_steel_pressed";
    ui.panel(r, n, !enabled ? Color{150, 150, 150, 200} : ui.hovered(r) ? Color{255, 245, 225, 255} : col::white);
    float s = ui.dp(16);
    ui.c.imageFit(ui.tex(plus ? "ui_plus" : "ui_minus"), Rect::centered(r.cx(), r.cy() + (held ? ui.dp(1) : 0), s, s),
                  enabled ? col::white : Color{120, 120, 120, 200});
    return enabled && ui.clicked(r);
}

// The gold tab plate along the top of the smithy's screens (tab_active), its title on the left.
// Returns where the title ends (px).
inline float topBar(Ui& ui, Rect r, const std::string& title) {
    ui.panel(r, "ui_tab_gold");
    float x = r.x + ui.dp(20);
    return x + textMid(ui, title, x, r.cy(), 16, col::gold);
}

// A small gold heading over a list (10 sp, bold, spaced).
inline float heading(Ui& ui, const std::string& s, float x, float y) {
    ui.text(s, x, y + ui.dp(4), 10, col::gold);
    return ui.lineH(10) + ui.dp(8);
}

// ------------------------------------------------------------------ the heat of steel (ForgeAnvilView)

// Steel by its heat: black-grey, blood red, cherry, orange, yellow, white.
inline Color heatColour(float t) {
    static const float stops[7] = {0, 0.25f, 0.42f, 0.58f, 0.72f, 0.86f, 1};
    static const Color cols[7] = {{58, 57, 60, 255}, {70, 22, 14, 255}, {150, 26, 10, 255}, {215, 58, 12, 255},
                                  {255, 118, 26, 255}, {255, 196, 84, 255}, {255, 250, 222, 255}};
    float x = std::clamp(t, 0.0f, 1.0f);
    int i = 0;
    while (i < 5 && x > stops[i + 1]) i++;
    float f = std::clamp((x - stops[i]) / (stops[i + 1] - stops[i]), 0.0f, 1.0f);
    const Color &a = cols[i], &b = cols[i + 1];
    return {(uint8_t) (a.r + (b.r - a.r) * f), (uint8_t) (a.g + (b.g - a.g) * f), (uint8_t) (a.b + (b.b - a.b) * f), 255};
}
inline Color rgba(int r, int g, int b, int a = 255) {
    auto c = [](int v) { return (uint8_t) std::clamp(v, 0, 255); };
    return {c(r), c(g), c(b), c(a)};
}
inline Color withA(Color c, float a01) { c.a = (uint8_t) std::clamp(a01 * 255.0f, 0.0f, 255.0f); return c; }
inline Color mix(Color a, Color b, float f) {
    f = std::clamp(f, 0.0f, 1.0f);
    return {(uint8_t) (a.r + (b.r - a.r) * f), (uint8_t) (a.g + (b.g - a.g) * f), (uint8_t) (a.b + (b.b - a.b) * f), (uint8_t) (a.a + (b.a - a.a) * f)};
}
inline Color scaleRgb(Color c, float k) { return rgba((int) (c.r * k), (int) (c.g * k), (int) (c.b * k), c.a); }

// ------------------------------------------------------------------ Mesh

struct Xf {   // x' = a x + c y + tx, y' = b x + d y + ty
    float a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;
    void map(float x, float y, float& ox, float& oy) const { ox = a * x + c * y + tx; oy = b * x + d * y + ty; }
    // this after o (o is applied first): as Android's canvas.translate/scale/rotate stack up.
    Xf operator*(const Xf& o) const {
        Xf r;
        r.a = a * o.a + c * o.b; r.b = b * o.a + d * o.b;
        r.c = a * o.c + c * o.d; r.d = b * o.c + d * o.d;
        r.tx = a * o.tx + c * o.ty + tx; r.ty = b * o.tx + d * o.ty + ty;
        return r;
    }
    static Xf move(float x, float y) { Xf r; r.tx = x; r.ty = y; return r; }
    static Xf scaleAt(float sx, float sy, float px, float py) { Xf r; r.a = sx; r.d = sy; r.tx = px - sx * px; r.ty = py - sy * py; return r; }
    static Xf rotateAt(float deg, float px, float py) {
        float t = deg * 3.14159265f / 180.0f, cs = std::cos(t), sn = std::sin(t);
        Xf r; r.a = cs; r.b = sn; r.c = -sn; r.d = cs;
        r.tx = px - cs * px + sn * py; r.ty = py - sn * px - cs * py;
        return r;
    }
};

class Mesh {
public:
    Xf xf;   // applied to every point given
    Texture white, glowTex, ringTex, noiseTex, vignetteTex;

    void begin(Ui& ui) {
        init();
        ui_ = &ui;
        W_ = (float) ui.width(); H_ = (float) ui.height();
        ui.c.pushClip({0, 0, W_, H_});   // flushes what the Canvas has batched
        glGetIntegerv(GL_CURRENT_PROGRAM, &sProg_); glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &sVao_); glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &sBuf_);
        glUseProgram(prog_);
        glUniform2f(uScreen_, W_, H_);
        glUniform1i(uTex_, 0);
        glActiveTexture(GL_TEXTURE0);
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        cur_ = 0;
        xf = Xf();
    }
    void end() {
        flush();
        glUseProgram(sProg_); glBindVertexArray(sVao_); glBindBuffer(GL_ARRAY_BUFFER, sBuf_);
        if (ui_) ui_->c.popClip();
        ui_ = nullptr;
    }
    // A screen rectangle (not transformed) the next draws keep inside.
    void clip(Rect r) {
        flush();
        glEnable(GL_SCISSOR_TEST);
        glScissor((GLint) std::floor(r.x), (GLint) std::floor(H_ - r.y - r.h), (GLsizei) std::ceil(std::max(0.0f, r.w)), (GLsizei) std::ceil(std::max(0.0f, r.h)));
    }
    void unclip() { clip({0, 0, W_, H_}); }

    struct P { float x, y; };
    // A four-cornered shape (corners in order), its picture's corners and their colours.
    void quad(const Texture& t, const P p[4], const P uv[4], const Color c[4], float add) {
        if (!bind(t)) return;
        V v[4];
        for (int i = 0; i < 4; i++) {
            float x, y; xf.map(p[i].x, p[i].y, x, y);
            v[i] = {x, y, uv[i].x, uv[i].y, c[i].r, c[i].g, c[i].b, c[i].a, add};
        }
        verts_.insert(verts_.end(), {v[0], v[1], v[2], v[0], v[2], v[3]});
    }
    void quad(const Texture& t, Rect r, float u0, float v0, float u1, float v1, Color c, float add) {
        P p[4] = {{r.x, r.y}, {r.right(), r.y}, {r.right(), r.bottom()}, {r.x, r.bottom()}};
        P uv[4] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}};
        Color cs[4] = {c, c, c, c};
        quad(t, p, uv, cs, add);
    }
    void rect(Rect r, Color c, float add = 0) { quad(white, r, 0, 0, 1, 1, c, add); }
    void gradient(Rect r, Color a, Color b, bool horizontal, float add = 0) {
        P p[4] = {{r.x, r.y}, {r.right(), r.y}, {r.right(), r.bottom()}, {r.x, r.bottom()}};
        P uv[4] = {{0.5f, 0.5f}, {0.5f, 0.5f}, {0.5f, 0.5f}, {0.5f, 0.5f}};
        Color cs[4] = {a, horizontal ? b : a, b, horizontal ? a : b};
        quad(white, p, uv, cs, add);
    }
    void image(const Texture& t, Rect r, Color c = col::white, float add = 0) { quad(t, r, 0, 0, 1, 1, c, add); }
    // Soft round light (a radial gradient from c at the centre to nothing at the edge).
    void glow(float cx, float cy, float rx, float ry, Color c, float add = 1) {
        if (rx <= 0 || ry <= 0 || c.a == 0) return;
        quad(glowTex, {cx - rx, cy - ry, rx * 2, ry * 2}, 0, 0, 1, 1, c, add);
    }
    void ring(float cx, float cy, float r, Color c, float add = 1) {
        if (r <= 0 || c.a == 0) return;
        quad(ringTex, {cx - r, cy - r, r * 2, r * 2}, 0, 0, 1, 1, c, add);
    }
    // A straight stroke w wide (square ends).
    void line(float x0, float y0, float x1, float y1, float w, Color c, float add = 0) {
        float dx = x1 - x0, dy = y1 - y0, L = std::sqrt(dx * dx + dy * dy);
        if (L < 1e-3f) { dx = 0; dy = 1; L = 1; w = std::max(w, 1.0f); }
        float nx = -dy / L * w * 0.5f, ny = dx / L * w * 0.5f;
        P p[4] = {{x0 + nx, y0 + ny}, {x1 + nx, y1 + ny}, {x1 - nx, y1 - ny}, {x0 - nx, y0 - ny}};
        P uv[4] = {{0.5f, 0.5f}, {0.5f, 0.5f}, {0.5f, 0.5f}, {0.5f, 0.5f}};
        Color cs[4] = {c, c, c, c};
        quad(white, p, uv, cs, add);
    }
    // A raised metal pin or wire (UiKit.metalLine): a dark edge, the metal, a bright core.
    void metal(float x0, float y0, float x1, float y1, float w, bool gold, float alpha = 1) {
        Color edge = gold ? rgba(90, 62, 20) : rgba(40, 42, 48), body = gold ? rgba(214, 168, 76) : rgba(168, 174, 184), hi = gold ? rgba(255, 236, 170) : rgba(236, 240, 246);
        line(x0, y0, x1, y1, w, withA(edge, 0.9f * alpha));
        line(x0, y0, x1, y1, w * 0.7f, withA(body, alpha));
        line(x0, y0, x1, y1, w * 0.28f, withA(hi, 0.85f * alpha));
    }

    void flush() {
        if (verts_.empty()) return;
        glBindTexture(GL_TEXTURE_2D, cur_);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr) (verts_.size() * sizeof(V)), verts_.data(), GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, (GLsizei) verts_.size());
        verts_.clear();
    }

private:
    struct V { float x, y, u, v; uint8_t r, g, b, a; float add; };
    bool bind(const Texture& t) {
        if (!t.ok()) return false;
        if (t.id != cur_) { flush(); cur_ = t.id; }
        return true;
    }
    static Texture upload(const std::vector<uint8_t>& px, int w, int h, bool repeat) {
        Texture t; t.w = w; t.h = h;
        glGenTextures(1, &t.id);
        glBindTexture(GL_TEXTURE_2D, t.id);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glBindTexture(GL_TEXTURE_2D, 0);
        return t;
    }
    void init() {
        if (prog_) return;
        const char* vs = "#version 300 es\n"
                         "layout(location=0) in vec2 aPos; layout(location=1) in vec2 aUv; layout(location=2) in vec4 aCol; layout(location=3) in float aAdd;\n"
                         "uniform vec2 uScreen; out vec2 vUv; out vec4 vCol;\n"
                         "void main(){ vUv = aUv; vCol = vec4(aCol.rgb * aCol.a, aCol.a * (1.0 - aAdd));\n"
                         "  gl_Position = vec4(aPos.x / uScreen.x * 2.0 - 1.0, 1.0 - aPos.y / uScreen.y * 2.0, 0.0, 1.0); }\n";
        const char* fs = "#version 300 es\nprecision mediump float;\n"
                         "uniform sampler2D uTex; in vec2 vUv; in vec4 vCol; out vec4 o;\n"
                         "void main(){ o = texture(uTex, vUv) * vCol; }\n";
        auto compile = [](GLenum type, const char* src) {
            GLuint sh = glCreateShader(type); glShaderSource(sh, 1, &src, nullptr); glCompileShader(sh); return sh;
        };
        prog_ = glCreateProgram();
        glAttachShader(prog_, compile(GL_VERTEX_SHADER, vs));
        glAttachShader(prog_, compile(GL_FRAGMENT_SHADER, fs));
        glLinkProgram(prog_);
        uScreen_ = glGetUniformLocation(prog_, "uScreen");
        uTex_ = glGetUniformLocation(prog_, "uTex");
        GLint sVao = 0, sBuf = 0;
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &sVao); glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &sBuf);
        glGenVertexArrays(1, &vao_);
        glGenBuffers(1, &vbo_);
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(V), (void*) 0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(V), (void*) 8);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(V), (void*) 16);
        glEnableVertexAttribArray(3); glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(V), (void*) 20);
        glBindVertexArray((GLuint) sVao);
        glBindBuffer(GL_ARRAY_BUFFER, (GLuint) sBuf);
        GLint sTex = 0; glGetIntegerv(GL_TEXTURE_BINDING_2D, &sTex);
        // White; a soft round light; a thin ring; forge scale (dark mottling, its alpha the darkening); a vignette.
        white = upload({255, 255, 255, 255}, 1, 1, false);
        {
            const int N = 64; std::vector<uint8_t> px(N * N * 4);
            for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
                float dx = (x + 0.5f) / N * 2 - 1, dy = (y + 0.5f) / N * 2 - 1, r = std::sqrt(dx * dx + dy * dy);
                float f = std::clamp(1.0f - r, 0.0f, 1.0f);
                f = f * f * (3 - 2 * f) * 0.5f + f * 0.5f;
                uint8_t v = (uint8_t) (f * 255);
                memset(&px[(y * N + x) * 4], v, 4);
            }
            glowTex = upload(px, N, N, false);
        }
        {
            const int N = 128; std::vector<uint8_t> px(N * N * 4);
            for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
                float dx = (x + 0.5f) / N * 2 - 1, dy = (y + 0.5f) / N * 2 - 1, r = std::sqrt(dx * dx + dy * dy);
                float f = std::clamp(1.0f - std::fabs(r - 0.93f) / 0.05f, 0.0f, 1.0f);
                memset(&px[(y * N + x) * 4], (uint8_t) (f * 255), 4);
            }
            ringTex = upload(px, N, N, false);
        }
        {
            const int W = 256, H = 64;
            std::vector<float> base(W * H, 0.0f);
            std::minstd_rand g(5);
            for (int o = 0; o < 5; o++) {
                int n = 4 << o, st = n + 1, rowsN = n / 4 + 2;
                std::vector<float> grid(st * rowsN);
                for (auto& v : grid) v = (float) (g() - g.min()) / (float) (g.max() - g.min());
                auto atg = [&](int i, int j) { return grid[std::min(j, rowsN - 1) * st + (i % st)]; };
                for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
                    float fx = x * n / 256.0f, fy = y * n / 256.0f;
                    int ix = (int) fx, iy = (int) fy; float tx = fx - ix, ty = fy - iy;
                    float v = (atg(ix, iy) * (1 - tx) + atg(ix + 1, iy) * tx) * (1 - ty) + (atg(ix, iy + 1) * (1 - tx) + atg(ix + 1, iy + 1) * tx) * ty;
                    base[y * W + x] += v / (1 << o);
                }
            }
            std::vector<uint8_t> px(W * H * 4, 0);
            for (int i = 0; i < W * H; i++) {
                float v = std::clamp(0.55f + 0.45f * (base[i] / 1.9f), 0.0f, 1.0f);
                px[i * 4 + 3] = (uint8_t) ((1 - v) * 255);   // black, premultiplied: the alpha is how much darker
            }
            noiseTex = upload(px, W, H, true);
        }
        {
            const int N = 128; std::vector<uint8_t> px(N * N * 4, 0);
            for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
                float dx = (x + 0.5f) / N * 2 - 1, dy = (y + 0.5f) / N * 2 - 1, r = std::sqrt(dx * dx + dy * dy);
                float f = std::clamp((r - 0.55f) / 0.45f, 0.0f, 1.0f);
                px[(y * N + x) * 4 + 3] = (uint8_t) (f * 170);
            }
            vignetteTex = upload(px, N, N, false);
        }
        glBindTexture(GL_TEXTURE_2D, (GLuint) sTex);
    }
    Ui* ui_ = nullptr;
    float W_ = 1, H_ = 1;
    GLuint prog_ = 0, vao_ = 0, vbo_ = 0, cur_ = 0;
    GLint uScreen_ = -1, uTex_ = -1, sProg_ = 0, sVao_ = 0, sBuf_ = 0;
    std::vector<V> verts_;
};
inline Mesh& mesh() { static Mesh m; return m; }

// ------------------------------------------------------------------ BurstView

// A burst of light off the anvil and a shower of sparks, for work that came out well; a few dull sparks
// for work that didn't; a dull red crack for a critical fail. Drawn over a screen; takes no clicks.
class Burst {
public:
    void burst(float x, float y, float dp, float strength = 1) {
        fx_ = x; fy_ = y; flash_ = 1; red_ = false;
        for (int i = 0, n = (int) (150 * strength); i < n; i++) {
            float a = frand() * 6.2832f;
            float v = (260 + frand() * 900) * dp / 2.5f * (0.8f + 0.2f * strength);
            float life = 0.6f + frand() * 1.0f;
            sparks_.push_back({x, y, std::cos(a) * v, std::sin(a) * v - 260 * dp / 2.5f, life, life, frand() < 0.6f});
        }
    }
    void fizzle(float x, float y, float dp) {
        for (int i = 0; i < 16; i++) {
            float a = -3.1416f * frand(), v = (120 + frand() * 260) * dp / 2.5f, life = 0.3f + frand() * 0.4f;
            sparks_.push_back({x, y, std::cos(a) * v, std::sin(a) * v, life, life, false});
        }
    }
    void crack(float x, float y, float dp) {
        fx_ = x; fy_ = y; flash_ = 1; red_ = true;
        for (int i = 0; i < 70; i++) {
            float a = -3.1416f * frand(), v = (160 + frand() * 520) * dp / 2.5f, life = 0.5f + frand() * 0.9f;
            sparks_.push_back({x, y, std::cos(a) * v, std::sin(a) * v * 0.6f, life, life, false});
        }
    }
    bool active() const { return flash_ > 0 || !sparks_.empty(); }
    void draw(Ui& ui, float dt) {
        if (!active()) return;
        dt = std::clamp(dt, 0.0f, 0.05f);
        float dp = ui.s, W = (float) ui.width(), H = (float) ui.height();
        Mesh& m = mesh();
        m.begin(ui);
        if (flash_ > 0) {
            // The light: a white-gold bloom that swells and fades, and a ring running out from it.
            float grow = 1 - flash_, r = (140 + 520 * grow) * dp;
            if (red_) { m.glow(fx_, fy_, r, r, rgba(200, 30, 20, (int) (170 * flash_))); m.glow(fx_, fy_, r * 0.45f, r * 0.45f, rgba(255, 120, 90, (int) (230 * flash_))); }
            else { m.glow(fx_, fy_, r, r, rgba(255, 200, 90, (int) (190 * flash_))); m.glow(fx_, fy_, r * 0.45f, r * 0.45f, rgba(255, 250, 225, (int) (255 * flash_))); }
            m.ring(fx_, fy_, (60 + 700 * grow) * dp, red_ ? rgba(255, 70, 50, (int) (220 * flash_)) : rgba(255, 226, 150, (int) (220 * flash_)));
            // The whole room lights for an instant.
            if (flash_ > 0.75f) m.rect({0, 0, W, H}, red_ ? rgba(200, 20, 10, (int) (120 * (flash_ - 0.75f) * 4)) : rgba(255, 240, 200, (int) (150 * (flash_ - 0.75f) * 4)), 1);
            flash_ -= dt / 0.9f;
        }
        float g = 900 * dp / 2.5f;
        for (size_t i = 0; i < sparks_.size();) {
            auto& s = sparks_[i];
            s.life -= dt;
            if (s.life <= 0) { sparks_[i] = sparks_.back(); sparks_.pop_back(); continue; }
            s.vy += g * dt; s.x += s.vx * dt; s.y += s.vy * dt;
            float k = s.life / s.max;
            Color c = s.gold ? rgba(255, (int) (150 + 90 * k), (int) (40 + 150 * k), (int) (255 * std::min(1.0f, k * 2)))
                             : rgba(230, (int) (90 + 60 * k), 40, (int) (200 * std::min(1.0f, k * 2)));
            m.line(s.x, s.y, s.x - s.vx * 0.022f, s.y - s.vy * 0.022f, (s.gold ? 2.4f : 1.6f) * dp, c, 1);
            i++;
        }
        m.end();
    }
private:
    struct Spark { float x, y, vx, vy, life, max; bool gold; };
    std::vector<Spark> sparks_;
    float flash_ = 0, fx_ = 0, fy_ = 0;
    bool red_ = false;
};

// ------------------------------------------------------------------ SmithPanel

// The smith's own two, down the side of the forge's screens: Smithing (the anvil) and Luck (the horseshoe),
// and under each what it does to the work in hand; the body at the anvil (Strength, Dexterity) once body()
// is called.
struct SmithPanel {
    std::string t1, a1, t2, a2, bt, ba;
    bool body = false;
    void set(const std::string& st, const std::string& sa, const std::string& lt, const std::string& la) { t1 = st; a1 = sa; t2 = lt; a2 = la; }
    void setBody(const std::string& t, const std::string& a) { bt = t; ba = a; body = true; }
    void draw(Ui& ui, Rect r) {
        ui.panel(r, "ui_box");
        float x = r.x + ui.dp(8), w = r.w - ui.dp(16), y = r.y + ui.dp(6);
        ui.c.pushClip(r);
        auto block = [&](const char* ic, const std::string& t, const std::string& a, float iconDp, float titleDp) {
            float s = ui.dp(iconDp);
            ui.c.imageFit(icon(ui, ic), {x, y, s, s});
            textMid(ui, t, x + s + ui.dp(6), y + s * 0.5f, titleDp, col::goldLight);
            y += s + ui.dp(1);
            y += drawLines(ui, a, x, y, w, 9, col::text);
        };
        float ic = body ? 22 : 28;
        block("smithing", t1, a1, ic, 11);
        y += ui.dp(6);
        block("luck", t2, a2, ic, 11);
        if (body) { y += ui.dp(5); block("great_hammer", bt, ba, 22, 10); }
        ui.c.popClip();
    }
};

// ------------------------------------------------------------------ the anvil (ForgeAnvilView)

// What the smith and forge bring (ForgeCraft::anvilRow, "A|..."): the work the piece takes, the heat.
struct Spec {
    int strikes = 3; float work = 2.4f, perBlow = 1; int minBlows = 2, maxBlows = 8;
    float spot = 1, cool = 1.7f, heatRate = 0.3f, burnGrace = 0.35f, coolPerBlow = 0.11f;
    int strength = 0, dexterity = 0, forgeLevel = 1, typicalBlows = 3;
    float smithReach = 1, soften = 1, floor = 0;
    static bool parse(const Row& f, Spec& s) {
        if (f.size() < 18 || f[0] != "A") return false;
        Spec o;
        bool ok = parseInt(f[1], o.strikes) && parseFloat(f[2], o.work) && parseFloat(f[3], o.perBlow) && parseInt(f[4], o.minBlows) &&
                  parseInt(f[5], o.maxBlows) && parseFloat(f[6], o.spot) && parseFloat(f[7], o.cool) && parseFloat(f[8], o.heatRate) &&
                  parseFloat(f[9], o.burnGrace) && parseFloat(f[10], o.coolPerBlow) && parseInt(f[11], o.strength) && parseInt(f[12], o.dexterity) &&
                  parseInt(f[13], o.forgeLevel) && parseInt(f[14], o.typicalBlows) && parseFloat(f[15], o.smithReach) && parseFloat(f[16], o.soften) &&
                  parseFloat(f[17], o.floor);
        if (ok) s = o;
        return ok;
    }
    static bool parse(const std::string& row, Spec& s) { return parse(split(row), s); }
};

// The anvil: the strike minigame, in the smithy (assets/ui/forge/, rendered by tools/forge/smithy.py). The
// tongs bring the hot bar out of the fire onto the anvil; each blow, one part of it flares white-hot and
// starts to cool. Click that heart of the heat (or Space, at the pointer): the closer to its centre, and the
// hotter it still is, the better the blow. The piece is done when its WORK is done. Hold the mouse on the
// fire behind the anvil to put the bar back in the coals; let go to take it out; too long at white and it
// burns. After the last blow the bar is quenched; frame() then returns true once, and results() holds each
// blow's accuracy (0..1, burns counted). Rules and timing as ForgeAnvilView.kt.
class Anvil {
public:
    bool active() const { return phase_ != Phase::OVER || pendingDone_; }
    const std::vector<float>& results() const { return out_; }

    void start(const std::string& title, int strikes, float spot, float cool) {
        Spec s;
        s.strikes = strikes; s.work = strikes * 0.8f; s.minBlows = std::max(2, strikes - 2); s.maxBlows = strikes * 2 + 2;
        s.spot = spot; s.cool = cool; s.typicalBlows = strikes;
        start(title, s);
    }
    void start(const std::string& title, const Spec& in) {
        title_ = title;
        spec_ = in;
        spec_.strikes = std::clamp(in.strikes, 1, 8); spec_.work = std::max(0.1f, in.work); spec_.perBlow = std::clamp(in.perBlow, 0.5f, 3.0f);
        spec_.minBlows = std::clamp(in.minBlows, 1, 14); spec_.maxBlows = std::clamp(in.maxBlows, std::max(1, in.minBlows), 14);
        spec_.spot = std::clamp(in.spot, 0.4f, 2.0f); spec_.cool = std::clamp(in.cool, 0.6f, 3.0f); spec_.heatRate = std::clamp(in.heatRate, 0.1f, 2.0f);
        spec_.burnGrace = std::clamp(in.burnGrace, 0.1f, 3.0f); spec_.coolPerBlow = std::clamp(in.coolPerBlow, 0.0f, 0.4f);
        spec_.soften = std::clamp(in.soften, 1.0f, 2.0f); spec_.floor = std::clamp(in.floor, 0.0f, 0.3f);
        barHeat_ = HEAT_OUT; work_ = 0; burns_ = 0; white_ = 0; inFire_ = false; fireIn_ = 0;
        results_.clear(); sparks_.clear(); flakes_.clear(); puffs_.clear(); marks_.clear(); drips_.clear();
        verdict_.clear(); flash_ = 0; punch_ = 0;
        queued_ = NAN; hissed_ = false; hitX_ = NAN;
        phase_ = Phase::INTRO; phaseT_ = 0;
        pendingDone_ = false; out_.clear();
    }

    // Steps, takes the clicks, draws over the whole screen. True on the frame it's finished.
    bool frame(Ui& ui, float dtIn) {
        if (pendingDone_) { pendingDone_ = false; return true; }
        if (phase_ == Phase::OVER) return false;
        float dt = std::min(0.05f, std::max(0.0f, dtIn));
        W_ = (float) ui.width(); H_ = (float) ui.height(); dp_ = ui.s;
        loadArt(ui);
        place();
        clock_ += dt;
        input(ui, dt);
        step(dt);
        draw(ui, dt);
        if (pendingDone_ && phase_ == Phase::OVER) { pendingDone_ = false; return true; }
        return false;
    }

private:
    enum class Phase { INTRO, HEAT, HIT, FIRE, RETURN, QUENCH, REVEAL, OVER };
    struct P { float x, y; };
    static constexpr float INTRO = 0.8f, FLARE = 0.25f, GUARD = 0.12f, RECOVER = 0.45f;
    static constexpr float HEAT_OUT = 0.85f, HEAT_LOW = 0.55f, HEAT_HIGH = 0.92f, BURN_COST = 0.88f, BAR_COOLING = 0.012f, FIRE_MOVE = 0.22f;

    // ui/forge/layout.json, as tools/forge/smithy.py wrote it (fractions of the 1600 x 720 picture).
    P lay(const char* k) const {
        static const struct { const char* k; float u, v; } L[] = {
            {"barLeft", 0.37796f, 0.71197f}, {"barRight", 0.62548f, 0.71557f}, {"barTop", 0.50146f, 0.69972f}, {"barBottom", 0.50145f, 0.72769f},
            {"barFront", 0.50138f, 0.70963f}, {"barBack", 0.50155f, 0.69003f}, {"hit", 0.50712f, 0.6998f}, {"grip", 0.73161f, 0.63886f},
            {"jaw", 0.37516f, 0.71193f}, {"hearth", 0.4949f, 0.1315f}, {"hearthEdge", 0.58478f, 0.13191f}, {"water", 0.93512f, 0.829f},
            {"waterEdge", 1.07612f, 0.83131f}};
        for (auto& e : L) if (!strcmp(e.k, k)) return px(e.u, e.v);
        return {W_ / 2, H_ / 2};
    }
    P px(float u, float v) const { return {ox_ + u * aw_ * sc_, oy_ + v * ah_ * sc_}; }
    void place() {
        sc_ = std::max(W_ / aw_, H_ / ah_);
        ox_ = (W_ - aw_ * sc_) / 2; oy_ = (H_ - ah_ * sc_) / 2;
    }
    void loadArt(Ui& ui) {
        if (art_) return;
        room_ = &ui.tex("ui/forge/smithy.jpg"); barLight_ = &ui.tex("ui/forge/barlight.jpg"); hearth_ = &ui.tex("ui/forge/hearth.jpg");
        hammer_ = &ui.tex("ui/forge/hammer.png"); tongs_ = &ui.tex("ui/forge/tongs.png");
        if (room_->ok()) { aw_ = (float) room_->w; ah_ = (float) room_->h; }
        art_ = true;
    }
    bool hasArt() const { return room_ && room_->ok(); }

    float worked() const { return spec_.work <= 0 ? 1.0f : std::min(1.0f, work_ / spec_.work); }
    float barLeft() const { return lay("barLeft").x; }
    float barRight() const { P l = lay("barLeft"), r = lay("barRight"); return r.x + (r.x - l.x) * 0.105f * worked(); }
    float barY() const { return (lay("barTop").y + lay("barBottom").y) / 2; }
    float barHalf() const { return std::max(3 * dp_, (lay("barBottom").y - lay("barTop").y) / 2) * (1 - 0.24f * worked()); }
    float barDepth() const { return std::max(2 * dp_, lay("barFront").y - lay("barBack").y) * (1 + 0.18f * worked()); }
    float spotR() const { return W_ * 0.4f * 0.07f * spec_.spot; }
    float greatR() const { return spotR() * 0.6f; }
    float outerR() const { return greatR() + spotR() * 1.8f * spec_.soften; }
    float heartNow() const { return barLeft() + spotX_ * (barRight() - barLeft()); }

    void newSpot() {
        float prev = results_.empty() ? -1 : spotX_;
        do spotX_ = 0.12f + frand() * 0.70f; while (prev >= 0 && std::fabs(spotX_ - prev) < 0.2f);
        if (std::isnan(hitX_)) hitX_ = heartNow();
        heat_ = 0; queued_ = NAN;
        phase_ = Phase::HEAT; phaseT_ = 0;
    }
    float heatAt(float t) const { return t < FLARE ? t / FLARE : std::max(0.0f, 1 - (t - FLARE) / spec_.cool); }
    float posAt(float x) const {
        float d = std::fabs(x - heartNow()), g = greatR(), o = outerR();
        float p = d <= g ? 1 - 0.25f * d / g : 0.75f * (1 - (d - g) / (o - g));
        return std::max(spec_.floor, std::clamp(p, 0.0f, 1.0f));
    }
    bool inFireZone(float x, float y) const {
        P h = lay("hearth"); float r = std::fabs(lay("hearthEdge").x - h.x);
        float reach = std::max(barHalf() * 2.2f, H_ * 0.09f);
        return std::fabs(x - h.x) < std::max(r * 2.4f, 120 * dp_) && y < barY() - reach - 8 * dp_;
    }

    void input(Ui& ui, float dt) {
        const Input& in = ui.in;
        bool click = in.pressed, space = in.typed.find(' ') != std::string::npos;
        if (phase_ == Phase::FIRE && (in.released || !in.down)) outOfFire();
        if (!click && !space && !in.enter) return;
        float x = in.mx, y = in.my;
        switch (phase_) {
            case Phase::QUENCH: case Phase::REVEAL:
                if (phase_ == Phase::REVEAL || phaseT_ > 0.25f) finish();   // tapped through
                break;
            case Phase::HEAT: {
                if (!click && !space) break;
                if (click && inFireZone(x, y)) {   // into the fire: this blow's spot is let go
                    inFire_ = true; white_ = 0; queued_ = NAN;
                    phase_ = Phase::FIRE; phaseT_ = 0;
                    break;
                }
                float t = phaseT_ + dt * 0.5f;   // the press came some time in the last frame
                if (t < GUARD) { if (std::isnan(queued_)) { queued_ = x; queuedY_ = y; } break; }   // too soon to be a reaction: held
                hammer(x, y, heatAt(t));
                break;
            }
            default: break;
        }
    }
    float heatWorth(float t) const { return t >= HEAT_LOW ? 1.0f : 0.45f + 0.55f * std::clamp((t - 0.3f) / (HEAT_LOW - 0.3f), 0.0f, 1.0f); }
    void hammer(float x, float y, float h) {
        float reach = std::max(barHalf() * 2.2f, H_ * 0.09f), by = barY();
        bool onBar = y > by - reach && y < by + reach && x > barLeft() - 20 * dp_ && x < barRight() + 20 * dp_;
        heartX_ = heartNow();
        strike(x, onBar ? by - barHalf() : y, (onBar ? posAt(x) : spec_.floor) * (0.6f + 0.4f * h) * heatWorth(barHeat_));
    }
    void outOfFire() {
        if (phase_ != Phase::FIRE) return;
        inFire_ = false;
        phase_ = Phase::RETURN; phaseT_ = 0;
    }
    void burn() {
        burns_++;
        verdict_ = "BURNT"; hitAcc_ = 0;
        heartX_ = NAN;
        P h = lay("hearth");
        for (int i = 0; i < 60; i++) {
            float a = 3.14159f * (1 + frand()), v = (200 + frand() * 500) * dp_ / 2.2f;
            sparks_.push_back({h.x + (frand() - 0.5f) * 60 * dp_, h.y, std::cos(a) * v * 0.6f, std::sin(a) * v, 0.8f, 0.8f, true});
        }
        outOfFire();
        verdictT_ = 0;
    }
    void finish() {
        if (phase_ == Phase::OVER) return;
        hissed_ = true;
        phase_ = Phase::OVER;
        float k = std::pow(BURN_COST, (float) burns_);
        out_.clear();
        for (float r : results_) out_.push_back(r * k);
        pendingDone_ = true;
    }
    void strike(float x, float y, float acc) {
        hitAcc_ = acc; hitX_ = x; hitY_ = y;
        results_.push_back(acc);
        verdictT_ = 0;
        if (acc > 0) work_ += spec_.perBlow * (0.35f + 0.65f * std::min(1.0f, acc));
        barHeat_ = std::max(0.0f, barHeat_ - spec_.coolPerBlow);
        int pct = iround(acc * 100);
        verdict_ = acc >= 0.92f ? "PERFECT" : acc >= 0.75f ? "GREAT" : acc >= 0.5f ? "GOOD" : acc >= 0.25f ? "ROUGH" : acc > 0 ? "GLANCING" : "MISS";
        if (acc > 0) verdict_ += "  " + std::to_string(pct) + "%";
        if (acc > 0) {
            marks_.push_back(std::clamp((x - barLeft()) / (barRight() - barLeft()), 0.0f, 1.0f));
            int n = (int) (18 + 70 * acc);
            for (int i = 0; i < n; i++) {
                float a = 3.14159f * (1 + frand()), v = (160 + frand() * 620 * (0.4f + acc)) * dp_ / 2.2f, life = 0.35f + frand() * 0.75f;
                sparks_.push_back({x, y, std::cos(a) * v, std::sin(a) * v * (0.45f + frand() * 0.8f), life, life, frand() < 0.35f + 0.5f * acc});
            }
            for (int i = 0, m = (int) (4 + 8 * acc); i < m; i++)
                flakes_.push_back({x + (frand() - 0.5f) * 30 * dp_, y, (frand() - 0.5f) * 160 * dp_, -(60 + frand() * 140) * dp_, 1.2f, frand() * 6});
            shake_ = 7 * dp_ * (0.3f + acc);
            flash_ = 0.4f + 0.6f * acc;
            punch_ = acc >= 0.92f ? 1.0f : 0.4f * acc;
        }
        phase_ = Phase::HIT; phaseT_ = 0;
    }

    float bodyHeat() const {
        switch (phase_) {
            case Phase::INTRO: return barHeat_ + 0.04f * (1 - std::min(1.0f, phaseT_));
            case Phase::QUENCH: return barHeat_ * std::max(0.0f, 1 - std::max(0.0f, phaseT_ - 0.55f) / 0.35f);
            case Phase::REVEAL: case Phase::OVER: return 0;
            default: return barHeat_;
        }
    }
    float spotHeat() const {
        if (phase_ == Phase::HEAT) return heat_;
        if (phase_ == Phase::HIT) return std::max(0.0f, 0.7f - phaseT_) / 0.7f * 0.8f;
        return 0;
    }

    void step(float dt) {
        phaseT_ += dt; verdictT_ += dt;
        shake_ = std::max(0.0f, shake_ - 40 * dp_ * dt);
        flash_ = std::max(0.0f, flash_ - dt * 3.5f);
        punch_ = std::max(0.0f, punch_ - dt * 7);
        switch (phase_) {
            case Phase::INTRO: if (phaseT_ > INTRO) newSpot(); break;
            case Phase::HEAT:
                barHeat_ = std::max(0.0f, barHeat_ - BAR_COOLING * dt);
                heat_ = heatAt(phaseT_);
                if (!std::isnan(queued_) && phaseT_ >= GUARD) hammer(queued_, queuedY_, heat_);
                else if (phaseT_ > FLARE && heat_ <= 0) { heartX_ = heartNow(); strike(heartX_, barY() - barHalf(), 0); verdict_ = "TOO COLD"; }
                break;
            case Phase::HIT:
                barHeat_ = std::max(0.0f, barHeat_ - BAR_COOLING * dt);
                if (phaseT_ > RECOVER) {
                    int n = (int) results_.size();
                    if ((work_ >= spec_.work - 1e-4f && n >= spec_.minBlows) || n >= spec_.maxBlows) { phase_ = Phase::QUENCH; phaseT_ = 0; } else newSpot();
                }
                break;
            case Phase::FIRE:
                fireIn_ = std::min(1.0f, fireIn_ + dt / FIRE_MOVE);
                if (fireIn_ >= 1) {
                    barHeat_ = std::min(1.0f, barHeat_ + spec_.heatRate * dt);
                    if (barHeat_ >= 0.999f) { white_ += dt; if (white_ > spec_.burnGrace) { burn(); break; } }
                    P h = lay("hearth");
                    if (frand() < dt * 30) sparks_.push_back({h.x + (frand() - 0.5f) * 80 * dp_, h.y, (frand() - 0.5f) * 80 * dp_, -(80 + frand() * 160) * dp_, 0.6f, 0.6f, barHeat_ > 0.85f});
                }
                break;
            case Phase::RETURN:
                fireIn_ = std::max(0.0f, fireIn_ - dt / FIRE_MOVE);
                if (fireIn_ <= 0) newSpot();
                break;
            case Phase::QUENCH: {
                P w = lay("water");
                if (phaseT_ >= 0.55f && !hissed_) {
                    hissed_ = true;
                    for (int i = 0; i < 26; i++) puffs_.push_back({w.x + (frand() - 0.5f) * 110 * dp_, w.y - frand() * 8 * dp_, (5 + frand() * 8) * dp_, 0.6f + frand() * 0.4f, (frand() - 0.5f) * 50 * dp_});
                }
                if (phaseT_ > 0.55f && phaseT_ < 1.6f && frand() < 0.7f)
                    puffs_.push_back({w.x + (frand() - 0.5f) * 80 * dp_, w.y, (4 + frand() * 6) * dp_, 0.5f + frand() * 0.5f, (frand() - 0.5f) * 40 * dp_});
                if (phaseT_ > 1.55f) { phase_ = Phase::REVEAL; phaseT_ = 0; }
                break;
            }
            case Phase::REVEAL:
                if (phaseT_ < 0.5f && frand() < 0.5f) {
                    P o = barOffset();
                    drips_.push_back({barLeft() + frand() * (barRight() - barLeft()) + o.x, barY() + o.y, 0, 0.6f});
                }
                if (phaseT_ > 1.6f) finish();
                break;
            case Phase::OVER: break;
        }
        if (frand() < dt * 9) {
            P h = lay("hearth"), e = lay("hearthEdge");
            float r = std::fabs(e.x - h.x);
            embers_.push_back({h.x + (frand() - 0.5f) * r * 1.6f, h.y + 6 * dp_, (18 + frand() * 30) * dp_, 1.6f + frand() * 1.6f, frand() * 6});
        }
    }

    float flicker() const { return 0.55f + 0.2f * std::sin(clock_ * 7.3f) + 0.15f * std::sin(clock_ * 13.1f + 1.3f) + 0.1f * std::sin(clock_ * 23.7f + 0.4f); }
    static float glowOf(float body, float spot) {
        auto g = [](float t) { float v = std::clamp((t - 0.3f) / 0.7f, 0.0f, 1.0f); return v * v; };
        return g(body) * 0.9f + g(spot) * 0.5f;
    }

    P barOffset() const {
        const float PI = 3.14159265f;
        switch (phase_) {
            case Phase::INTRO: {
                float k = std::min(1.0f, phaseT_ / (INTRO * 0.85f)), e = 1 - (1 - k) * (1 - k);
                return {(1 - e) * (-W_ * 0.55f), (1 - e) * (-H_ * 0.12f) - std::sin(e * PI) * H_ * 0.05f};
            }
            case Phase::FIRE: case Phase::RETURN: {
                P h = lay("hearth"); P mid{(barLeft() + barRight()) / 2, barY()};
                float e = fireIn_ * fireIn_ * (3 - 2 * fireIn_), lift = std::sin(e * PI) * H_ * 0.06f;
                return {(h.x - mid.x) * e, (h.y + 26 * dp_ - mid.y) * e - lift};
            }
            case Phase::REVEAL: {
                P w = lay("water"); P mid{(barLeft() + barRight()) / 2, barY()};
                float k = std::min(1.0f, phaseT_ / 0.55f), e = 1 - k * k * (3 - 2 * k), lift = std::sin((1 - e) * PI) * H_ * 0.10f;
                return {(w.x - mid.x) * e, (w.y - mid.y - H_ * 0.02f) * e - lift};
            }
            case Phase::QUENCH: {
                P w = lay("water"); P mid{(barLeft() + barRight()) / 2, barY()};
                float k = std::min(1.0f, phaseT_ / 0.55f), e = k * k * (3 - 2 * k), lift = std::sin(e * PI) * H_ * 0.10f;
                float dip = phaseT_ > 0.55f ? std::min(1.0f, (phaseT_ - 0.55f) / 0.25f) * H_ * 0.06f : 0;
                return {(w.x - mid.x) * e, (w.y - mid.y - H_ * 0.02f) * e - lift + dip};
            }
            default: return {0, 0};
        }
    }

    // --- drawing
    Rect picRect() const { return {ox_, oy_, aw_ * sc_, ah_ * sc_}; }

    void draw(Ui& ui, float dt) {
        Mesh& m = mesh();
        ui.c.fill({0, 0, W_, H_}, col::black);
        m.begin(ui);
        Xf base;
        if (shake_ > 0) base = Xf::move((frand() - 0.5f) * shake_, (frand() - 0.5f) * shake_);
        if (punch_ > 0) { float k = 1 + 0.018f * punch_; base = base * Xf::scaleAt(k, k, hitX_, hitY_); }
        m.xf = base;
        drawRoom(m);
        drawSteel(m, base);
        m.xf = base;
        drawHammer(m, base);
        m.xf = base;
        drawFx(m, dt);
        m.xf = Xf();
        // The vignette, and a dark band under the words at the top.
        float R = std::sqrt(W_ * W_ + H_ * H_) * 0.55f;
        m.image(m.vignetteTex, Rect::centered(W_ / 2, H_ * 0.55f, R * 2, R * 2));
        m.gradient({0, 0, W_, 110 * dp_}, rgba(0, 0, 0, 170), rgba(0, 0, 0, 0), false);
        m.end();
        drawHud(ui);
    }

    void drawRoom(Mesh& m) {
        if (!hasArt()) { m.gradient({0, 0, W_, H_}, rgba(18, 12, 10), rgba(44, 22, 12), false); return; }
        Rect pr = picRect();
        m.image(*room_, pr);
        float stoked = (phase_ == Phase::FIRE || phase_ == Phase::RETURN) ? fireIn_ : 0;
        float call = (phase_ == Phase::HEAT && barHeat_ < HEAT_LOW) ? 0.25f * (0.5f + 0.5f * std::sin(clock_ * 5)) : 0;
        m.image(*hearth_, pr, withA(col::white, std::min(1.0f, 0.18f * flicker() + 0.45f * stoked + call)), 1);
        float away = (phase_ == Phase::QUENCH || phase_ == Phase::OVER) ? std::min(1.0f, phaseT_ / 0.4f) : 0;
        float k = (glowOf(bodyHeat(), spotHeat()) + flash_ * 0.6f) * (1 - away) * (1 - fireIn_);
        if (k > 0.01f) m.image(*barLight_, pr, withA(heatColour(std::max(bodyHeat(), spotHeat() * 0.9f)), std::min(1.0f, k)), 1);
    }

    // Draws a pass over the bar's two faces (its top seen at an angle, its front), in slices across it, each
    // corner coloured by cf(x, y); xs are where the slices fall (sorted).
    template <class F>
    void barPass(Mesh& m, const std::vector<float>& xs, float l, float r, float y, float hh, float d, float tip, const Texture& tex, float add, F cf,
                 bool topFace = true, bool frontFace = true, float uScale = 0, float vScale = 0) {
        float xb = r - tip, ytip = y - hh * 0.35f - d * 0.5f;
        auto edges = [&](float x, float& tu, float& tl, float& fl) {
            if (x <= xb) { tu = y - hh - d; tl = y - hh; fl = y + hh; return; }
            float f = std::clamp((x - xb) / std::max(1e-3f, tip), 0.0f, 1.0f);
            tu = (y - hh - d) + (ytip - (y - hh - d)) * f; tl = (y - hh) + (ytip - (y - hh)) * f; fl = (y + hh) + (ytip - (y + hh)) * f;
        };
        for (size_t i = 0; i + 1 < xs.size(); i++) {
            float x0 = xs[i], x1 = xs[i + 1];
            if (x1 - x0 < 0.01f) continue;
            float a0, b0, c0, a1, b1, c1;
            edges(x0, a0, b0, c0); edges(x1, a1, b1, c1);
            auto uv = [&](float x, float yy) { return Mesh::P{uScale > 0 ? x / uScale : 0.5f, vScale > 0 ? yy / vScale : 0.5f}; };
            if (topFace) {
                Mesh::P p[4] = {{x0, a0}, {x1, a1}, {x1, b1}, {x0, b0}};
                Mesh::P t[4] = {uv(x0, a0), uv(x1, a1), uv(x1, b1), uv(x0, b0)};
                Color c[4] = {cf(x0, a0, true), cf(x1, a1, true), cf(x1, b1, true), cf(x0, b0, true)};
                m.quad(tex, p, t, c, add);
            }
            if (frontFace) {
                Mesh::P p[4] = {{x0, b0}, {x1, b1}, {x1, c1}, {x0, c0}};
                Mesh::P t[4] = {uv(x0, b0), uv(x1, b1), uv(x1, c1), uv(x0, c0)};
                Color c[4] = {cf(x0, b0, false), cf(x1, b1, false), cf(x1, c1, false), cf(x0, c0, false)};
                m.quad(tex, p, t, c, add);
            }
        }
    }

    void drawSteel(Mesh& m, const Xf& base) {
        P off = barOffset();
        float l = barLeft(), r = barRight(), y = barY(), hh = barHalf(), d = barDepth();
        bool clipped = (phase_ == Phase::QUENCH && phaseT_ > 0.45f) || (phase_ == Phase::REVEAL && phaseT_ < 0.3f);
        if (clipped) m.clip({0, 0, W_, lay("water").y + 2 * dp_});
        Xf xf = base * Xf::move(off.x, off.y);
        if (phase_ == Phase::FIRE || phase_ == Phase::RETURN) {
            float e = fireIn_ * fireIn_ * (3 - 2 * fireIn_);
            xf = xf * Xf::scaleAt(1 - 0.45f * e, 1 - 0.45f * e, (l + r) / 2, y);
        }
        if (phase_ == Phase::QUENCH || phase_ == Phase::REVEAL) {
            float k = std::min(1.0f, phaseT_ / 0.55f);
            float e = phase_ == Phase::REVEAL ? 1 - k * k * (3 - 2 * k) : k * k * (3 - 2 * k);
            float mid = (l + r) / 2;
            xf = xf * Xf::rotateAt(38 * e, mid + (r - l) * 0.15f, y) * Xf::scaleAt(1 - 0.2f * e, 1 - 0.1f * e, mid, y);
        }
        m.xf = xf;
        float tip = hh * (1.0f + 1.6f * worked());
        float bh = bodyHeat(), sh = spotHeat();
        float sw = spotR() * 1.5f / std::max(1.0f, r - l);
        float sx = l + spotX_ * (r - l);
        bool hotSpot = phase_ == Phase::HEAT || phase_ == Phase::HIT;
        float k = phase_ == Phase::HEAT ? heat_ : std::max(0.0f, 0.45f - phaseT_) / 0.45f * 0.8f;
        float reach = outerR(), gR = greatR();
        // Where the slices fall: evenly, and at every edge a gradient has.
        std::vector<float> xs;
        for (int i = 0; i <= 64; i++) xs.push_back(l + (r - l) * i / 64.0f);
        xs.push_back(r - tip);
        if (hotSpot) for (float o : {-reach, -(gR + (reach - gR) * 0.5f), -gR, gR, gR + (reach - gR) * 0.5f, reach}) xs.push_back(sx + o);
        for (auto& x : xs) x = std::clamp(x, l, r);
        std::sort(xs.begin(), xs.end());
        // Its heat along its length: the body's, with the hot spot's flare; the front a shade darker.
        auto heatAtX = [&](float x) {
            float t = (x - l) / std::max(1.0f, r - l);
            float g = std::exp(-((t - spotX_) * (t - spotX_)) / (2 * sw * sw));
            float ends = 1 - 0.12f * (1 - std::min(t, 1 - t) * 2);
            return heatColour(std::max(bh * ends, sh * g * (0.75f + 0.25f * sh) + bh * ends * (1 - g)));
        };
        barPass(m, xs, l, r, y, hh, d, tip, m.white, 0, [&](float x, float, bool top) { Color c = heatAtX(x); return top ? c : scaleRgb(c, 0.62f); });
        // Scale on the surface.
        Color sc = withA(col::white, std::clamp(0.55f + 0.45f * (1 - bh), 0.0f, 1.0f));
        barPass(m, xs, l, r, y, hh, d, tip, m.noiseTex, 0, [&](float, float, bool) { return sc; }, true, true, 256, 64);
        // The marks of every blow so far: a darker, cooler dent where the hammer's face came down.
        for (float mk : marks_) m.glow(l + mk * (r - l), y - hh - d * 0.5f, spotR() * 0.6f, d * 0.5f, rgba(30, 8, 0, 60), 0);
        // The edge catching the light.
        m.line(l, y - hh, r - tip, y - hh, 1.2f * dp_, withA(heatColour(std::min(1.0f, bh + 0.12f)), 200 / 255.0f));
        // Cold, it's steel: a cool grey with a hint of temper colour, and the light running down the blade.
        if (phase_ == Phase::REVEAL || phase_ == Phase::OVER) {
            float y0 = y - hh - d, y1 = y + hh;
            barPass(m, xs, l, r, y, hh, d, tip, m.white, 0, [&](float, float yy, bool) {
                float t = (yy - y0) / std::max(1.0f, y1 - y0);
                Color c = t < 0.4f ? mix(rgba(150, 154, 162), rgba(96, 98, 106), t / 0.4f) : mix(rgba(96, 98, 106), rgba(52, 52, 58), (t - 0.4f) / 0.6f);
                c.a = 235; return c;
            });
            barPass(m, xs, l, r, y, hh, d, tip, m.white, 0, [&](float x, float, bool) {
                float t = (x - l) / std::max(1.0f, r - l);
                return t < 0.5f ? mix(rgba(200, 160, 90, 60), rgba(0, 0, 0, 0), t / 0.5f) : mix(rgba(0, 0, 0, 0), rgba(90, 110, 200, 50), (t - 0.5f) / 0.5f);
            });
            Color s2 = withA(col::white, 140 / 255.0f);
            barPass(m, xs, l, r, y, hh, d, tip, m.noiseTex, 0, [&](float, float, bool) { return s2; }, true, true, 256, 64);
            float t = (phaseT_ - 0.6f) / 0.8f;
            if (phase_ == Phase::REVEAL && t > 0 && t < 1.2f) {
                float swp = l - 40 * dp_ + (r - l + 80 * dp_) * t, half = 36 * dp_;
                std::vector<float> xs2 = xs;
                for (float o : {-half, 0.0f, half}) xs2.push_back(std::clamp(swp + o, l, r));
                std::sort(xs2.begin(), xs2.end());
                barPass(m, xs2, l, r, y, hh, d, tip, m.white, 1, [&](float x, float, bool) {
                    float f = 1 - std::fabs(x - swp) / half;
                    return withA(rgba(255, 252, 240), std::clamp(f, 0.0f, 1.0f) * 230 / 255.0f);
                });
            }
        }
        // Bloom: hot steel bleeds light past its edges.
        float glow = glowOf(bh, 0);
        if (glow > 0.01f) {
            Color c = heatColour(bh);
            float cx = (l + r) / 2;
            m.glow(cx, y - d * 0.4f, (r - l) * 0.5f + 14 * dp_, hh + d + 14 * dp_, withA(c, 150 * glow / 255.0f * 0.8f));
            m.glow(cx, y, (r - l) * 0.75f, (r - l) * 0.75f * 0.35f, withA(c, 90 * glow / 255.0f));
        }
        // The hot spot: the steel itself flaring white, inside the bar, with its light spilling out round it.
        if (hotSpot && k > 0.01f) {
            float rr = spotR() * (1.6f + 0.4f * std::sin(phaseT_ * 18) * k);
            m.glow(sx, y - hh, rr * 2.4f, rr * 2.4f, rgba(255, 120, 30, (int) (90 * k)));
            m.glow(sx, y - hh, rr * 1.1f, rr * 1.1f, rgba(255, 220, 140, (int) (170 * k)));
            // Along the bar it's the scoring itself: solid white-hot out to the GREAT zone's edge, fading to
            // nothing where a blow scores nothing (further with Dexterity).
            Color hot = heatColour(0.72f + 0.28f * k);
            Color core = withA(hot, std::min(1.0f, k * 1.3f)), edge = rgba(255, 150, 50, (int) (150 * k)), none = rgba(255, 150, 50, 0);
            float midR = gR + (reach - gR) * 0.5f;
            barPass(m, xs, l, r, y, hh, d, tip, m.white, 0, [&](float x, float, bool) {
                float dd = std::fabs(x - sx);
                if (dd <= gR) return core;
                if (dd <= midR) return mix(core, edge, (dd - gR) / std::max(1e-3f, midR - gR));
                if (dd <= reach) return mix(edge, none, (dd - midR) / std::max(1e-3f, reach - midR));
                return none;
            });
            m.glow(sx, y - d * 0.5f, gR * 1.3f, (hh + d * 0.5f) * 1.3f, withA(hot, 200 * k / 255.0f));
        }
        // The tongs on its left end, moving with it.
        if (hasArt()) {
            m.image(*tongs_, picRect());
            if (bh > 0.3f) { P j = lay("jaw"); m.glow(j.x, j.y, 16 * dp_, 16 * dp_, rgba(255, 120, 40, (int) (90 * glowOf(bh, 0)))); }
        }
        if (clipped) m.unclip();
    }

    void drawHammer(Mesh& m, const Xf& base) {
        if (!hasArt()) return;
        if (phase_ != Phase::HEAT && phase_ != Phase::HIT) return;
        P hitP = lay("hit"), grip = lay("grip");
        float targetX, raise;
        if (phase_ == Phase::HIT) {
            float t = phaseT_;
            raise = t < 0.06f ? 1 - t / 0.06f : t < 0.16f ? 0 : std::min(1.0f, (t - 0.16f) / (RECOVER - 0.18f));
            targetX = hitX_;
        } else {
            raise = 1 + 0.04f * std::sin(clock_ * 3);
            float sx = heartNow();
            float from = std::isnan(hitX_) ? sx : hitX_;
            targetX = from + (sx - from) * std::min(1.0f, phaseT_ * 4);
        }
        float dx = targetX - hitP.x, ang = 52 * raise;
        m.xf = base * Xf::rotateAt(ang, grip.x + dx, grip.y) * Xf::move(dx, 0);
        m.image(*hammer_, picRect());
    }

    void drawFx(Mesh& m, float dt) {
        float g = 1100 * dp_ / 2.5f, faceY = barY() + barHalf(), bl = barLeft(), br = barRight();
        for (size_t i = 0; i < sparks_.size();) {
            auto& s = sparks_[i];
            s.life -= dt;
            if (s.life <= 0) { sparks_[i] = sparks_.back(); sparks_.pop_back(); continue; }
            s.vy += g * dt; s.x += s.vx * dt; s.y += s.vy * dt;
            if (s.vy > 0 && s.y > faceY && s.x > bl - 40 * dp_ && s.x < br + 40 * dp_ && s.y < faceY + 12 * dp_) { s.vy = -s.vy * 0.3f; s.vx *= 0.7f; }
            float k = s.life / s.max;
            Color c = s.hot ? heatColour(0.75f + 0.25f * k) : heatColour(0.6f + 0.3f * k);
            m.line(s.x, s.y, s.x - s.vx * 0.018f, s.y - s.vy * 0.018f, 1.8f * dp_, withA(c, std::min(1.0f, k * 2)), 1);
            i++;
        }
        for (size_t i = 0; i < flakes_.size();) {
            auto& f = flakes_[i];
            f.life -= dt;
            if (f.life <= 0) { flakes_[i] = flakes_.back(); flakes_.pop_back(); continue; }
            f.vy += g * 0.8f * dt; f.x += f.vx * dt; f.y += f.vy * dt; f.spin += dt * 9;
            float s = (1.5f + std::fabs(std::sin(f.spin)) * 2) * dp_;
            m.rect({f.x - s, f.y - 1.2f * dp_, 2 * s, 2.4f * dp_}, rgba(40, 34, 30, (int) (200 * std::min(1.0f, f.life * 2))));
            i++;
        }
        if (flash_ > 0) {
            float rr = 120 * dp_ * (0.6f + flash_);
            m.glow(hitX_, hitY_, rr, rr, rgba(255, 140, 50, (int) (60 * flash_)));
            m.glow(hitX_, hitY_, rr * 0.45f, rr * 0.45f, rgba(255, 236, 190, (int) (200 * flash_)));
        }
        // After a blow: where the heart was (a white-hot steel pin) against where the hammer came down (a gold
        // pin in the blow's colour), joined by a fine wire, for a moment.
        if (phase_ == Phase::HIT && phaseT_ < RECOVER && !std::isnan(heartX_)) {
            float a = std::clamp(1 - phaseT_ / RECOVER, 0.0f, 1.0f);
            float ty = barY() - barHalf() - barDepth() - 6 * dp_;
            bool apart = hitAcc_ > 0 && std::fabs(hitX_ - heartX_) > 2 * dp_;
            if (apart) m.metal(heartX_, ty - 8 * dp_, hitX_, ty - 8 * dp_, 1.8f * dp_, false, a * 0.75f);
            m.metal(heartX_, ty - 16 * dp_, heartX_, ty, 4 * dp_, false, a);
            m.line(heartX_, ty - 16 * dp_, heartX_, ty, 1.8f * dp_, withA(rgba(255, 250, 230), a));
            if (apart) {
                m.metal(hitX_, ty - 16 * dp_, hitX_, ty, 4 * dp_, true, a);
                m.line(hitX_, ty - 16 * dp_, hitX_, ty, 1.6f * dp_, withA(hitAcc_ >= 0.5f ? rgba(240, 160, 60) : rgba(220, 90, 70), 230 * a / 255.0f));
            }
        }
        for (size_t i = 0; i < embers_.size();) {
            auto& e = embers_[i];
            e.life -= dt;
            if (e.life <= 0 || e.y < 0) { embers_[i] = embers_.back(); embers_.pop_back(); continue; }
            e.y -= e.vy * dt;
            float x = e.x + std::sin(clock_ * 2.2f + e.phase) * 6 * dp_;
            m.glow(x, e.y, 2.6f * dp_, 2.6f * dp_, rgba(255, 120 + (int) (60 * std::sin(e.phase)), 30, (int) (230 * std::min(1.0f, e.life))));
            i++;
        }
        for (size_t i = 0; i < drips_.size();) {
            auto& q = drips_[i];
            q.life -= dt;
            if (q.life <= 0) { drips_[i] = drips_.back(); drips_.pop_back(); continue; }
            q.vy += g * dt; q.y += q.vy * dt;
            m.glow(q.x, q.y, 2.2f * dp_, 3.6f * dp_, rgba(190, 205, 220, (int) (180 * std::min(1.0f, q.life * 3))), 0);
            i++;
        }
        for (size_t i = 0; i < puffs_.size();) {
            auto& p = puffs_[i];
            p.life -= dt * 0.55f;
            if (p.life <= 0) { puffs_[i] = puffs_.back(); puffs_.pop_back(); continue; }
            p.r += 30 * dp_ * dt; p.y -= 85 * dp_ * dt; p.x += (p.drift + std::sin(clock_ * 3 + p.y * 0.05f) * 20 * dp_) * dt;
            m.glow(p.x, p.y, p.r, p.r, rgba(210, 210, 216, (int) (70 * p.life)), 0);
            i++;
        }
    }

    void drawHud(Ui& ui) {
        float w = W_;
        textBaseline(ui, upper(title_), w / 2, 36 * dp_, 20, col::goldLight);
        bool cold = barHeat_ < HEAT_LOW;
        Color lc = col::text;
        std::string line;
        switch (phase_) {
            case Phase::INTRO: line = "The steel comes out of the fire..."; break;
            case Phase::FIRE: line = barHeat_ >= 0.999f ? "White hot! Let go before it burns" : fireIn_ < 1 ? "Into the coals..." : "Heating. Let go to take it out"; break;
            case Phase::RETURN: line = "Back on the anvil."; break;
            case Phase::QUENCH: line = "Into the quench.  (Click to go on)"; break;
            case Phase::REVEAL: case Phase::OVER: line = "Quenched.  (Click to go on)"; break;
            default:
                if (cold) { lc = rgba(255, 150, 110); line = "The steel's cooling: hold the fire behind the anvil to heat it"; }
                else line = "Blow " + std::to_string(results_.size() + (phase_ == Phase::HEAT ? 1 : 0)) + dot() + "Click the white-hot heart (or Space)" + dot() + "Hold the fire to reheat";
        }
        textBaseline(ui, line, w / 2, 60 * dp_, 13, lc);
        // Blows struck so far, bright for good ones.
        Mesh& m = mesh();
        float dotsY = 80 * dp_;
        int n = (int) results_.size();
        float gap = std::min(22 * dp_, w * 0.5f / std::max(1, n));
        auto dotCol = [](float av) { return av >= 0.92f ? rgba(255, 240, 170) : av >= 0.5f ? rgba(240, 150, 50) : av > 0 ? rgba(160, 50, 30) : rgba(70, 60, 60); };
        m.begin(ui);
        for (int i = 0; i < n; i++) if (results_[i] >= 0.5f) {
            float x = w / 2 + (i - (n - 1) / 2.0f) * gap;
            m.glow(x, dotsY, 12 * dp_, 12 * dp_, withA(dotCol(results_[i]), 160 / 255.0f));
        }
        m.end();
        for (int i = 0; i < n; i++) {
            float x = w / 2 + (i - (n - 1) / 2.0f) * gap, av = results_[i];
            const char* sp = av >= 0.92f ? "ui_star" : av >= 0.5f ? "ui_stud_gold" : av > 0 ? "ui_gem_red" : "ui_stud_steel";
            float s = (av >= 0.92f ? 15 : 12) * dp_;
            ui.c.imageFit(ui.tex(sp), Rect::centered(x, dotsY, s, s));
        }
        // The bar's heat and the work done, side by side under them.
        if (phase_ != Phase::REVEAL && phase_ != Phase::OVER) {
            float sw = std::min(170 * dp_, w * 0.22f), sy = 100 * dp_;
            heatStrip(ui, w / 2 - 12 * dp_ - sw, sy, sw);
            workStrip(ui, w / 2 + 12 * dp_, sy, sw);
        }
        // Over the hearth when the steel's gone cold: where to hold.
        if (phase_ == Phase::HEAT && cold) {
            P h = lay("hearth");
            float a = (150 + 105 * (0.5f + 0.5f * std::sin(clock_ * 5))) / 255.0f;
            textBaseline(ui, "HOLD HERE TO HEAT", h.x, std::max(h.y + 70 * dp_, 150 * dp_), 15, withA(rgba(255, 190, 120), a));
        }
        // The blow's verdict, rising.
        if (verdictT_ < 1.3f && phase_ != Phase::REVEAL && phase_ != Phase::OVER && !verdict_.empty()) {
            float t = verdictT_, pop = 1 + 0.35f * std::max(0.0f, 1 - t / 0.15f);
            float size = (hitAcc_ >= 0.92f ? 32.0f : 25.0f) * pop;
            Color c = verdict_ == "BURNT" ? rgba(255, 90, 60) : hitAcc_ >= 0.92f ? rgba(255, 236, 150) : hitAcc_ >= 0.5f ? rgba(240, 170, 80) : rgba(220, 110, 90);
            textBaseline(ui, verdict_, w / 2, std::max(H_ * 0.46f, 175 * dp_) - t * 30 * dp_, size, withA(c, 1 - std::min(1.0f, t / 1.3f)));
        }
        if (phase_ == Phase::QUENCH || phase_ == Phase::REVEAL || phase_ == Phase::OVER) {
            float k = std::pow(BURN_COST, (float) burns_), avg = 0;
            for (float r : results_) avg += r;
            avg = results_.empty() ? 0 : avg / results_.size() * k;
            std::string s = "Your blows: " + std::to_string(iround(avg * 100)) + "% of perfect";
            if (burns_ > 0) s += "  (burnt " + (burns_ > 1 ? std::to_string(burns_) + " times" : std::string("once")) + ")";
            textBaseline(ui, s, w / 2, H_ * 0.30f, 16, col::goldLight);
        }
    }
    void trough(Ui& ui, float x, float y, float sw, float sh) { ui.panel({x - 3 * dp_, y - 3 * dp_, sw + 6 * dp_, sh + 6 * dp_}, "ui_bar_trough"); }
    void stripLabel(Ui& ui, const std::string& s, float x, float y) { textBaseline(ui, s, x, y, 10, col::goldLight); }
    void heatStrip(Ui& ui, float x, float y, float sw) {
        float sh = 8 * dp_;
        trough(ui, x, y, sw, sh);
        const int n = 12;
        for (int i = 0; i < n - 1; i++)
            ui.c.gradient({x + sw * i / (n - 1.0f), y, sw / (n - 1.0f) + 0.5f, sh}, heatColour(i / (n - 1.0f)), heatColour((i + 1) / (n - 1.0f)), true);
        ui.c.fill({x, y, sw * HEAT_LOW, sh}, rgba(0, 0, 0, 120));
        float hx = x + sw * std::clamp(bodyHeat(), 0.0f, 1.0f);
        Mesh& m = mesh();
        m.begin(ui);
        for (float b : {HEAT_LOW, HEAT_HIGH}) m.metal(x + sw * b, y - 3 * dp_, x + sw * b, y + sh + 3 * dp_, 2.6f * dp_, true);
        m.glow(hx, y + sh / 2, 12 * dp_, 12 * dp_, withA(heatColour(bodyHeat()), 220 / 255.0f));
        m.metal(hx, y - 5 * dp_, hx, y + sh + 5 * dp_, 3.4f * dp_, false);
        m.end();
        stripLabel(ui, phase_ == Phase::FIRE && barHeat_ >= 0.999f ? "HEAT  -  WHITE: LET GO" : "HEAT", x + sw / 2, y + sh + 16 * dp_);
    }
    void workStrip(Ui& ui, float x, float y, float sw) {
        float sh = 8 * dp_;
        trough(ui, x, y, sw, sh);
        float k = worked();
        if (k > 0) ui.c.gradient({x, y, sw * k, sh}, rgba(170, 110, 40), mix(rgba(170, 110, 40), rgba(255, 226, 140), k), true);
        stripLabel(ui, "WORK  " + std::to_string(iround(k * 100)) + "%", x + sw / 2, y + sh + 16 * dp_);
    }

    struct Spark { float x, y, vx, vy, life, max; bool hot; };
    struct Flake { float x, y, vx, vy, life, spin; };
    struct Puff { float x, y, r, life, drift; };
    struct Ember { float x, y, vy, life, phase; };
    struct Drip { float x, y, vy, life; };

    Spec spec_;
    std::string title_;
    Phase phase_ = Phase::OVER;
    float phaseT_ = 0, clock_ = 0;
    float queued_ = NAN, queuedY_ = 0;
    bool hissed_ = false, pendingDone_ = false;
    float heartX_ = NAN;
    std::vector<float> results_, out_;
    float spotX_ = 0.5f, heat_ = 0, hitX_ = NAN, hitY_ = 0, hitAcc_ = 0;
    std::string verdict_;
    float shake_ = 0, flash_ = 0, punch_ = 0;
    std::vector<float> marks_;
    float barHeat_ = HEAT_OUT, work_ = 0, white_ = 0, fireIn_ = 0;
    int burns_ = 0;
    bool inFire_ = false;
    float verdictT_ = 9;
    std::vector<Spark> sparks_; std::vector<Flake> flakes_; std::vector<Puff> puffs_; std::vector<Ember> embers_; std::vector<Drip> drips_;
    float W_ = 1, H_ = 1, dp_ = 1.6f, sc_ = 1, ox_ = 0, oy_ = 0, aw_ = 1600, ah_ = 720;
    bool art_ = false;
    const Texture *room_ = nullptr, *barLight_ = nullptr, *hearth_ = nullptr, *hammer_ = nullptr, *tongs_ = nullptr;
};

// The pips of RankUpScreen: one per attempt at this rank, lit as they're spent; the last ringed in gold
// (it can't fail). A rank gained sets them all ablaze.
struct Pips {
    int total = 0, filled = 0, newest = -1;
    double newestAt = 0, blazeAt = -10;
    void set(int t, int f, double now) {
        if (t == total && f == filled + 1) { newest = f - 1; newestAt = now; }
        total = t; filled = f;
    }
    void celebrate(double now) { blazeAt = now; }
    void draw(Ui& ui, Rect r, double now) {
        if (total <= 0) return;
        float dp = ui.s;
        float blaze = blazeAt > 0 ? 1 - (float) ((now - blazeAt) / 0.7) : 0;
        float gap = 5 * dp;
        float d = std::min(15 * dp, std::min(r.h - 6 * dp, (r.w - gap * (total - 1)) / total));
        float x = r.x + (r.w - (d * total + gap * (total - 1))) / 2 + d / 2, y = r.cy();
        Mesh& m = mesh();
        std::vector<std::pair<float, float>> lit;   // x, radius
        float x0 = x;
        for (int i = 0; i < total; i++) {
            float rr = d / 2;
            bool on = i < filled || blaze > 0;
            if (i == newest) { float t = std::clamp((float) ((now - newestAt) / 0.35), 0.0f, 1.0f); rr *= 1 + 0.9f * (1 - t); }
            if (on) lit.push_back({x, rr});
            x += d + gap;
        }
        float grow = 1 + 0.35f * std::max(0.0f, blaze);
        m.begin(ui);
        for (auto& [lx, rr] : lit) {
            float g = rr * 2.2f * grow;
            m.glow(lx, y, g, g, blaze > 0 ? rgba(255, 220, 120, 200) : rgba(255, 110, 30, 170));
        }
        m.end();
        x = x0;
        for (int i = 0; i < total; i++) {
            bool on = i < filled || blaze > 0;
            ui.c.imageFit(ui.tex(i == total - 1 ? "ui_badge_lit" : "ui_socket_ring"), Rect::centered(x, y, d * 1.15f, d * 1.15f), on ? col::white : Color{255, 255, 255, 170});
            x += d + gap;
        }
        for (auto& [lx, rr] : lit) { float s = rr * 1.7f * grow; ui.c.imageFit(ui.tex("hud_ultimate"), Rect::centered(lx, y, s, s)); }
    }
};

}  // namespace forge
}  // namespace ui
