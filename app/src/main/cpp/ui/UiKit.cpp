#include "UiKit.h"

#include <android/imagedecoder.h>
#include <algorithm>
#include <cmath>
#include <cstring>

#include "../AndroidOut.h"

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../ThirdParty/stb_truetype.h"

namespace ui {

// ------------------------------------------------------------------ images

namespace {

std::vector<uint8_t> readAsset(AAssetManager* am, const std::string& path) {
    std::vector<uint8_t> out;
    AAsset* a = AAssetManager_open(am, path.c_str(), AASSET_MODE_BUFFER);
    if (!a) return out;
    size_t n = (size_t) AAsset_getLength(a);
    out.resize(n);
    if (n) memcpy(out.data(), AAsset_getBuffer(a), n);
    AAsset_close(a);
    return out;
}

// RGBA, alpha premultiplied (the decoder's default on Android and the PC's).
bool decode(const std::vector<uint8_t>& bytes, std::vector<uint8_t>& px, int& w, int& h) {
    AImageDecoder* d = nullptr;
    if (bytes.empty() || AImageDecoder_createFromBuffer(bytes.data(), bytes.size(), &d) != ANDROID_IMAGE_DECODER_SUCCESS) return false;
    AImageDecoder_setAndroidBitmapFormat(d, ANDROID_BITMAP_FORMAT_RGBA_8888);
    const AImageDecoderHeaderInfo* info = AImageDecoder_getHeaderInfo(d);
    w = AImageDecoderHeaderInfo_getWidth(info);
    h = AImageDecoderHeaderInfo_getHeight(info);
    size_t stride = AImageDecoder_getMinimumStride(d);
    std::vector<uint8_t> raw(stride * h);
    bool ok = AImageDecoder_decodeImage(d, raw.data(), stride, raw.size()) == ANDROID_IMAGE_DECODER_SUCCESS;
    AImageDecoder_delete(d);
    if (!ok) return false;
    px.resize((size_t) w * h * 4);
    for (int y = 0; y < h; y++) memcpy(&px[(size_t) y * w * 4], &raw[y * stride], (size_t) w * 4);
    return true;
}

Texture upload(const uint8_t* px, int w, int h, bool mipmaps) {
    Texture t; t.w = w; t.h = h;
    glGenTextures(1, &t.id);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    if (mipmaps) {
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    } else glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
    return t;
}

uint32_t nextCodepoint(const std::string& s, size_t& i) {
    unsigned char c = (unsigned char) s[i++];
    if (c < 0x80) return c;
    int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    uint32_t cp = c & (0x3F >> extra);
    for (int k = 0; k < extra && i < s.size(); k++) cp = (cp << 6) | ((unsigned char) s[i++] & 0x3F);
    return cp;
}

}  // namespace

Texture loadTexture(AAssetManager* am, const std::string& path, bool mipmaps) {
    std::vector<uint8_t> px; int w = 0, h = 0;
    if (!decode(readAsset(am, path), px, w, h)) return {};
    return upload(px.data(), w, h, mipmaps);
}

NinePatch loadNinePatch(AAssetManager* am, const std::string& path) {
    NinePatch n;
    std::vector<uint8_t> px; int w = 0, h = 0;
    if (!decode(readAsset(am, path), px, w, h) || w < 3 || h < 3) return n;
    auto black = [&](int x, int y) { const uint8_t* p = &px[((size_t) y * w + x) * 4]; return p[3] > 128 && p[0] < 64 && p[1] < 64 && p[2] < 64; };
    auto span = [&](bool horizontal, int fixed, int& a, int& b) {
        a = -1; b = -1;
        int len = horizontal ? w : h;
        for (int i = 1; i < len - 1; i++)
            if (horizontal ? black(i, fixed) : black(fixed, i)) { if (a < 0) a = i - 1; b = i; }
    };
    int iw = w - 2, ih = h - 2;
    int a, b;
    span(true, 0, a, b);      n.sx0 = a < 0 ? iw / 3 : a; n.sx1 = a < 0 ? iw - iw / 3 : b;
    span(false, 0, a, b);     n.sy0 = a < 0 ? ih / 3 : a; n.sy1 = a < 0 ? ih - ih / 3 : b;
    span(true, h - 1, a, b);  n.px0 = a < 0 ? n.sx0 : a; n.px1 = a < 0 ? iw - n.sx1 : iw - b;
    span(false, w - 1, a, b); n.py0 = a < 0 ? n.sy0 : a; n.py1 = a < 0 ? ih - n.sy1 : ih - b;
    std::vector<uint8_t> inner((size_t) iw * ih * 4);
    for (int y = 0; y < ih; y++) memcpy(&inner[(size_t) y * iw * 4], &px[((size_t) (y + 1) * w + 1) * 4], (size_t) iw * 4);
    n.tex = upload(inner.data(), iw, ih, false);
    return n;
}

// ------------------------------------------------------------------ font

bool Font::load(AAssetManager* am, const char* path) {
    static std::vector<uint8_t> ttf;   // stb_truetype reads it while packing only
    ttf = readAsset(am, path);
    if (ttf.empty()) { aout << "UI: no font " << path << std::endl; return false; }
    stbtt_fontinfo info;
    if (!stbtt_InitFont(&info, ttf.data(), stbtt_GetFontOffsetForIndex(ttf.data(), 0))) return false;
    int asc, desc, gap;
    stbtt_GetFontVMetrics(&info, &asc, &desc, &gap);
    ascent = asc * stbtt_ScaleForPixelHeight(&info, bakeSize);

    const int W = 1024, H = 1024;
    std::vector<uint8_t> alpha((size_t) W * H);
    stbtt_pack_context pc;
    stbtt_PackBegin(&pc, alpha.data(), W, H, 0, 2, nullptr);
    stbtt_PackSetOversampling(&pc, 2, 2);
    std::vector<int> cps;
    for (int c = 32; c < 127; c++) cps.push_back(c);
    for (int c = 160; c < 256; c++) cps.push_back(c);
    for (int c : {0x2018, 0x2019, 0x201C, 0x201D, 0x2013, 0x2014, 0x2026, 0x2022, 0x2192, 0x2190, 0x2191, 0x2193, 0x2605, 0x2606})
        cps.push_back(c);
    std::vector<stbtt_packedchar> packed(cps.size());
    stbtt_pack_range range{};
    range.font_size = bakeSize;
    range.array_of_unicode_codepoints = cps.data();
    range.num_chars = (int) cps.size();
    range.chardata_for_range = packed.data();
    stbtt_PackFontRanges(&pc, ttf.data(), 0, &range, 1);
    stbtt_PackEnd(&pc);
    for (size_t i = 0; i < cps.size(); i++) {
        float x = 0, y = 0;
        stbtt_aligned_quad q;
        stbtt_GetPackedQuad(packed.data(), W, H, (int) i, &x, &y, &q, 0);
        if (packed[i].x1 == packed[i].x0 && cps[i] != 32 && cps[i] != 160) continue;   // not in Cinzel
        glyphs_[(uint32_t) cps[i]] = {q.x0, q.y0, q.x1, q.y1, q.s0, q.t0, q.s1, q.t1, x};
    }
    // White, alpha = coverage, premultiplied.
    std::vector<uint8_t> rgba((size_t) W * H * 4);
    for (size_t i = 0; i < alpha.size(); i++) memset(&rgba[i * 4], alpha[i], 4);
    atlas = upload(rgba.data(), W, H, true);
    aout << "UI: font " << path << ", " << glyphs_.size() << " glyphs" << std::endl;
    return true;
}

const Font::Glyph* Font::glyph(uint32_t cp) const {
    auto it = glyphs_.find(cp);
    if (it != glyphs_.end()) return &it->second;
    // Curly quotes and dashes Cinzel lacks: their plain forms.
    uint32_t alt = cp == 0x2018 || cp == 0x2019 ? '\'' : cp == 0x201C || cp == 0x201D ? '"' : cp == 0x2013 || cp == 0x2014 ? '-' : '?';
    it = glyphs_.find(alt);
    return it != glyphs_.end() ? &it->second : nullptr;
}

float Font::width(const std::string& s, float size) const {
    const float z = size * scaleOf(size);
    if (usesSmall(size)) return small->width(s, z * smallScale);
    float k = z / bakeSize, w = 0;
    for (size_t i = 0; i < s.size();) { if (const Glyph* g = glyph(nextCodepoint(s, i))) w += g->advance * k; }
    return w;
}

std::vector<std::string> Font::wrap(const std::string& s, float size, float maxW) const {
    std::vector<std::string> out;
    std::string line, word;
    auto flush = [&] {
        if (word.empty()) return;
        std::string t = line.empty() ? word : line + " " + word;
        if (!line.empty() && width(t, size) > maxW) { out.push_back(line); line = word; } else line = t;
        word.clear();
    };
    for (char ch : s) {
        if (ch == '\n') { flush(); out.push_back(line); line.clear(); }
        else if (ch == ' ') flush();
        else word += ch;
    }
    flush();
    if (!line.empty()) out.push_back(line);
    return out;
}

// ------------------------------------------------------------------ canvas

void Canvas::init() {
    const char* vs = "#version 300 es\n"
                     "layout(location=0) in vec2 aPos; layout(location=1) in vec2 aUv; layout(location=2) in vec4 aCol;\n"
                     "uniform vec2 uScreen; out vec2 vUv; out vec4 vCol;\n"
                     "void main(){ vUv = aUv; vCol = vec4(aCol.rgb * aCol.a, aCol.a);\n"
                     "  gl_Position = vec4(aPos.x / uScreen.x * 2.0 - 1.0, 1.0 - aPos.y / uScreen.y * 2.0, 0.0, 1.0); }\n";
    const char* fs = "#version 300 es\nprecision mediump float;\n"
                     "uniform sampler2D uTex; in vec2 vUv; in vec4 vCol; out vec4 o;\n"
                     "void main(){ o = texture(uTex, vUv) * vCol; }\n";
    auto compile = [](GLenum type, const char* src) {
        GLuint sh = glCreateShader(type); glShaderSource(sh, 1, &src, nullptr); glCompileShader(sh);
        GLint ok = 0; glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
        if (!ok) { char log[1024]; glGetShaderInfoLog(sh, sizeof(log), nullptr, log); aout << "UI shader: " << log << std::endl; }
        return sh;
    };
    prog_ = glCreateProgram();
    glAttachShader(prog_, compile(GL_VERTEX_SHADER, vs));
    glAttachShader(prog_, compile(GL_FRAGMENT_SHADER, fs));
    glLinkProgram(prog_);
    uScreen_ = glGetUniformLocation(prog_, "uScreen");
    uTex_ = glGetUniformLocation(prog_, "uTex");
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(V), (void*) 0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(V), (void*) 8);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(V), (void*) 16);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    uint8_t white[4] = {255, 255, 255, 255};
    white_ = upload(white, 1, 1, false);
}

void Canvas::begin(int w, int h) {
    w_ = w; h_ = h;
    clips_.clear();
    glGetIntegerv(GL_CURRENT_PROGRAM, &sProg_); glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &sVao_);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &sBuf_); glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &sFbo_);
    glGetIntegerv(GL_VIEWPORT, sVp_); glGetIntegerv(GL_TEXTURE_BINDING_2D, &sTex_); glGetIntegerv(GL_ACTIVE_TEXTURE, &sActive_);
    glGetIntegerv(GL_BLEND_SRC_RGB, &sSrc_); glGetIntegerv(GL_BLEND_DST_RGB, &sDst_);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &sSrcA_); glGetIntegerv(GL_BLEND_DST_ALPHA, &sDstA_);
    sDepth_ = glIsEnabled(GL_DEPTH_TEST); sBlend_ = glIsEnabled(GL_BLEND); sCull_ = glIsEnabled(GL_CULL_FACE);
    sScissor_ = glIsEnabled(GL_SCISSOR_TEST); glGetBooleanv(GL_DEPTH_WRITEMASK, &sMask_);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST); glDepthMask(GL_FALSE);
    glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(prog_);
    glUniform2f(uScreen_, (float) w, (float) h);
    glUniform1i(uTex_, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    curTex_ = 0;
}

void Canvas::end() {
    flush();
    glUseProgram(sProg_); glBindVertexArray(sVao_); glBindBuffer(GL_ARRAY_BUFFER, sBuf_);
    glBindFramebuffer(GL_FRAMEBUFFER, sFbo_); glViewport(sVp_[0], sVp_[1], sVp_[2], sVp_[3]);
    glBindTexture(GL_TEXTURE_2D, sTex_); glActiveTexture(sActive_);
    glBlendFuncSeparate(sSrc_, sDst_, sSrcA_, sDstA_); glDepthMask(sMask_);
    if (sDepth_) glEnable(GL_DEPTH_TEST);
    if (!sBlend_) glDisable(GL_BLEND);
    if (sCull_) glEnable(GL_CULL_FACE);
    if (sScissor_) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
}

void Canvas::flush() {
    if (verts_.empty()) return;
    glBindTexture(GL_TEXTURE_2D, curTex_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr) (verts_.size() * sizeof(V)), verts_.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei) verts_.size());
    verts_.clear();
}

void Canvas::applyClip() {
    if (clips_.empty()) { glDisable(GL_SCISSOR_TEST); return; }
    Rect r = clips_.back();
    glEnable(GL_SCISSOR_TEST);
    glScissor((GLint) std::floor(r.x), (GLint) std::floor(h_ - r.y - r.h), (GLsizei) std::ceil(std::max(0.0f, r.w)), (GLsizei) std::ceil(std::max(0.0f, r.h)));
}

void Canvas::pushClip(Rect r) {
    flush();
    r.x += offX_;   // (kept in screen coordinates)
    if (!clips_.empty()) {   // inside the one already there
        Rect p = clips_.back();
        float x0 = std::max(r.x, p.x), y0 = std::max(r.y, p.y), x1 = std::min(r.right(), p.right()), y1 = std::min(r.bottom(), p.bottom());
        r = {x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)};
    }
    clips_.push_back(r);
    applyClip();
}

void Canvas::popClip() {
    flush();
    if (!clips_.empty()) clips_.pop_back();
    applyClip();
}

void Canvas::quad(const Texture& t, Rect r, float u0, float v0, float u1, float v1, Color c) {
    if (!t.ok() || r.w <= 0 || r.h <= 0 || c.a == 0) return;
    if (t.id != curTex_) { flush(); curTex_ = t.id; }
    V a{r.x, r.y, u0, v0, c.r, c.g, c.b, c.a}, b{r.right(), r.y, u1, v0, c.r, c.g, c.b, c.a};
    V d{r.right(), r.bottom(), u1, v1, c.r, c.g, c.b, c.a}, e{r.x, r.bottom(), u0, v1, c.r, c.g, c.b, c.a};
    emit(a, b, d, e);
}

void Canvas::quadTurned(const Texture& t, float cx, float cy, float w, float h, float deg, Color c) {
    if (!t.ok() || w <= 0 || h <= 0 || c.a == 0) return;
    if (t.id != curTex_) { flush(); curTex_ = t.id; }
    float a = deg * 3.14159265f / 180.0f, cs = std::cos(a), sn = std::sin(a);
    // y grows down the screen, so clockwise is (x, y) -> (x cos - y sin, x sin + y cos)
    auto at = [&](float dx, float dy, float u, float v) {
        return V{cx + dx * cs - dy * sn, cy + dx * sn + dy * cs, u, v, c.r, c.g, c.b, c.a};
    };
    float hw = w * 0.5f, hh = h * 0.5f;
    V p0 = at(-hw, -hh, 0, 0), p1 = at(hw, -hh, 1, 0), p2 = at(hw, hh, 1, 1), p3 = at(-hw, hh, 0, 1);
    emit(p0, p1, p2, p3);
}

// Every quad goes through here: turned about the set point when a turn is on (setTurn), then into the batch.
void Canvas::emit(V a, V b, V c, V d) {
    if (turnOn_) {
        for (V* v : {&a, &b, &c, &d}) {
            float dx = v->x - turnX_, dy = v->y - turnY_;
            v->x = turnX_ + dx * turnCos_ - dy * turnSin_;
            v->y = turnY_ + dx * turnSin_ + dy * turnCos_;
        }
    }
    if (offX_ != 0.0f) for (V* v : {&a, &b, &c, &d}) v->x += offX_;
    if (fade < 0.999f) {
        for (V* v : {&a, &b, &c, &d}) {
            v->a = (uint8_t) (v->a * fade);   // (colours are straight: the shader premultiplies)
        }
    }
    verts_.insert(verts_.end(), {a, b, c, a, c, d});
}

void Canvas::setTurn(float cx, float cy, float deg) {
    float r = deg * 3.14159265f / 180.0f;
    turnOn_ = deg != 0.0f; turnX_ = cx; turnY_ = cy; turnCos_ = std::cos(r); turnSin_ = std::sin(r);
}

void Canvas::pie(float cx, float cy, float r, float from, float to, Color c) {
    if (to <= from || r <= 0 || c.a == 0) return;
    if (white_.id != curTex_) { flush(); curTex_ = white_.id; }
    int n = std::max(1, (int) std::ceil((to - from) * 32.0f));   // pairs of slivers
    auto at = [&](float t) {
        float a = t * 6.2831853f;
        return V{cx + std::sin(a) * r, cy - std::cos(a) * r, 0.5f, 0.5f, c.r, c.g, c.b, c.a};
    };
    V mid{cx, cy, 0.5f, 0.5f, c.r, c.g, c.b, c.a};
    float step = (to - from) / n;
    for (int i = 0; i < n; i++) emit(mid, at(from + i * step), at(from + (i + 0.5f) * step), at(from + (i + 1) * step));
}

void Canvas::fill(Rect r, Color c) { quad(white_, r, 0, 0, 1, 1, c); }

void Canvas::gradient(Rect r, Color a, Color b, bool horizontal) {
    if (r.w <= 0 || r.h <= 0 || (a.a == 0 && b.a == 0)) return;
    if (white_.id != curTex_) { flush(); curTex_ = white_.id; }
    Color tl = a, tr = horizontal ? b : a, br = b, bl = horizontal ? a : b;
    V p0{r.x, r.y, 0.5f, 0.5f, tl.r, tl.g, tl.b, tl.a}, p1{r.right(), r.y, 0.5f, 0.5f, tr.r, tr.g, tr.b, tr.a};
    V p2{r.right(), r.bottom(), 0.5f, 0.5f, br.r, br.g, br.b, br.a}, p3{r.x, r.bottom(), 0.5f, 0.5f, bl.r, bl.g, bl.b, bl.a};
    emit(p0, p1, p2, p3);
}
void Canvas::image(const Texture& t, Rect r, Color c) { quad(t, r, 0, 0, 1, 1, c); }

void Canvas::imageFit(const Texture& t, Rect r, Color c) {
    if (!t.ok()) return;
    float k = std::min(r.w / t.w, r.h / t.h);
    image(t, Rect::centered(r.cx(), r.cy(), t.w * k, t.h * k), c);
}

void Canvas::nine(const NinePatch& n, Rect r, float scale, Color c) {
    if (!n.ok()) { fill(r, col::panel); return; }
    const float W = (float) n.tex.w, H = (float) n.tex.h;
    // Source cuts and their sizes on screen; the corners shrink if the rect is smaller than they are.
    float sx[4] = {0, (float) n.sx0, (float) n.sx1 + 1, W}, sy[4] = {0, (float) n.sy0, (float) n.sy1 + 1, H};
    float l = sx[1] * scale, rr = (W - sx[2]) * scale, t = sy[1] * scale, b = (H - sy[2]) * scale;
    float kx = std::min(1.0f, r.w / std::max(1.0f, l + rr)), ky = std::min(1.0f, r.h / std::max(1.0f, t + b));
    l *= kx; rr *= kx; t *= ky; b *= ky;
    float dx[4] = {r.x, r.x + l, r.right() - rr, r.right()}, dy[4] = {r.y, r.y + t, r.bottom() - b, r.bottom()};
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++)
            quad(n.tex, {dx[i], dy[j], dx[i + 1] - dx[i], dy[j + 1] - dy[j]}, sx[i] / W, sy[j] / H, sx[i + 1] / W, sy[j + 1] / H, c);
}

void Canvas::text(const Font& f, const std::string& s, float x, float y, float size, Color c, Align a) {
    if (!f.atlas.ok() || s.empty()) return;
    if (a != Align::LEFT) { float w = f.width(s, size); x -= a == Align::CENTER ? w * 0.5f : w; }
    const float z = size * f.scaleOf(size);
    float k = z / f.bakeSize, base = std::round(y + f.ascent * k);
    x = std::round(x);
    const Font& face = f.usesSmall(size) ? *f.small : f;
    if (&face != &f) k = z * f.smallScale / face.bakeSize;
    for (size_t i = 0; i < s.size();) {
        const Font::Glyph* g = face.glyph(nextCodepoint(s, i));
        if (!g) continue;
        if (g->x1 > g->x0) quad(face.atlas, {x + g->x0 * k, base + g->y0 * k, (g->x1 - g->x0) * k, (g->y1 - g->y0) * k}, g->u0, g->v0, g->u1, g->v1, c);
        x += g->advance * k;
    }
}

// ------------------------------------------------------------------ Ui

bool Ui::init(AAssetManager* am) {
    am_ = am;
    c.init();
    body.bakeSize = 32.0f;   // (twice that in the atlas: every glyph fits)
    if (body.load(am, "ui/fonts/firasans.ttf")) { font.small = &body; font.smallScale = 1.04f; }
    return font.load(am, "ui/fonts/cinzel.ttf");
}

void Ui::begin(int w, int h, const Input& input) {
    in = input;
    overWidget = false;
    font.unit = s;
    font.smallBelow = dp(12.6f);   // 12 dp and under reads in the plain face
    c.begin(w, h);
    if (in.pressed) { pressedIn_ = {in.mx, in.my, 0, 0}; pressedAny_ = true; }
    blocked_ = modal_.open;
    time_ += 1.0f / 60.0f;

    // Keyboard / controller focus: last frame's widgets are the ones to move among.
    navPrev_.swap(navNow_); navNow_.clear(); words_.clear();
    if (in.mx != navMx_ || in.my != navMy_ || in.pressed) navActive_ = false;   // the mouse is back
    navMx_ = in.mx; navMy_ = in.my;
    if (navHas_) {   // find the focused widget again (a list may have moved under it)
        const NavItem* best = nullptr; float bd = 1e9f;
        for (const auto& it : navPrev_) {
            if (std::fabs(it.r.w - navFocus_.w) > 1 || std::fabs(it.r.h - navFocus_.h) > 1) continue;
            float d = std::hypot(it.r.cx() - navFocus_.cx(), it.r.cy() - navFocus_.cy());
            if (d < bd) { bd = d; best = &it; }
        }
        if (best && bd < std::max(navFocus_.w, navFocus_.h) * 0.75f) { navFocus_ = best->r; navScroll_ = best->scroll; }
        else navHas_ = false;
    }
    int dx = (in.right ? 1 : 0) - (in.left ? 1 : 0), dy = (in.downKey ? 1 : 0) - (in.up ? 1 : 0);
    if (navSkipX) dx = 0;
    navSkipX = false;
    if ((dx || dy) && focus.empty() && !navPrev_.empty()) navStep(dx, dy);
    navPress_ = navActive_ && navHas_ && in.enter && focus.empty();
    if (navPress_) in.enter = false;   // it presses the focused widget, not a screen's Enter-means-OK
}

void Ui::navStep(int dx, int dy) {
    bool was = navActive_ && navHas_;
    navActive_ = true;
    if (!was) {   // the first press shows where focus is: the top-left widget (or the one it was on)
        if (navHas_) return;
        const NavItem* best = nullptr;
        for (const auto& it : navPrev_)
            if (!best || it.r.y + it.r.x * 0.25f < best->r.y + best->r.x * 0.25f) best = &it;
        navFocus_ = best->r; navScroll_ = best->scroll; navHas_ = true;
        return;
    }
    // The nearest widget that way: distance along the arrow, and twice the distance across it.
    const NavItem* best = nullptr; float bs = 1e9f;
    float fx = navFocus_.cx(), fy = navFocus_.cy();
    for (const auto& it : navPrev_) {
        float ox = it.r.cx() - fx, oy = it.r.cy() - fy;
        float along = ox * dx + oy * dy, across = std::fabs(dx ? oy : ox);
        // overlapping rows / columns count as straight ahead
        bool inLine = dx ? (it.r.y < navFocus_.bottom() && it.r.bottom() > navFocus_.y) : (it.r.x < navFocus_.right() && it.r.right() > navFocus_.x);
        if (along <= 1) continue;
        float score = along + (inLine ? 0 : 2 * across + dp(8));
        if (score < bs) { bs = score; best = &it; }
    }
    if (best) { navFocus_ = best->r; navScroll_ = best->scroll; if (onSound) onSound("blip"); }
}

const Texture& Ui::glow() {
    if (!glow_.ok()) {
        const int n = 64;
        std::vector<uint8_t> px((size_t) n * n * 4, 0);
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++) {
                float d = std::hypot(x + 0.5f - n / 2.0f, y + 0.5f - n / 2.0f) / (n / 2.0f);
                float v = std::clamp(1.0f - d, 0.0f, 1.0f); v = v * v;
                uint8_t* p = &px[((size_t) y * n + x) * 4];
                p[0] = p[1] = p[2] = (uint8_t) (255 * v);
            }
        glow_ = makeTexture(px, n, n);
    }
    return glow_;
}

// Where the focus is: a warm light over the widget and the kit's gold studs at its corners.
void Ui::drawNav() {
    if (!navShown()) return;
    bool here = false;
    for (const auto& it : navNow_) if (std::fabs(it.r.x - navFocus_.x) < 1 && std::fabs(it.r.y - navFocus_.y) < 1) { here = true; break; }
    if (!here) return;
    Rect r = navFocus_;
    float k = 0.8f + 0.2f * std::sin(time_ * 5.0f);
    c.image(glow(), Rect::centered(r.cx(), r.cy(), r.w * 1.25f, std::max(r.h * 1.6f, r.w * 0.4f)), Color{255, 205, 110, 255}.alpha(0.32f * k));
    float st = std::clamp(std::min(r.w, r.h) * 0.32f, dp(10), dp(16)), o = st * 0.3f;
    const Texture& stud = tex("ui_stud_gold");
    for (int i = 0; i < 4; i++) {
        float x = (i & 1) ? r.right() - st + o : r.x - o, y = (i & 2) ? r.bottom() - st + o : r.y - o;
        c.imageFit(stud, {x, y, st, st}, Color{255, 255, 255, 255}.alpha(k));
    }
}

void Ui::end() {
    if (in.released) { pressedAny_ = false; sliding_.clear(); }
    c.end();
}

const NinePatch& Ui::nine(const std::string& name) {
    auto it = nines_.find(name);
    if (it != nines_.end()) return it->second;
    NinePatch n = loadNinePatch(am_, "ui/kit/" + name + ".9.png");
    if (!n.ok()) aout << "UI: no nine-patch " << name << std::endl;
    return nines_[name] = n;
}

const Texture& Ui::tex(const std::string& name) {
    auto it = texs_.find(name);
    if (it != texs_.end()) return it->second;
    Texture t;
    if (name.find('/') != std::string::npos) t = loadTexture(am_, name);
    else {
        t = loadTexture(am_, "ui/kit/" + name + ".png");
        if (!t.ok()) t = loadTexture(am_, "ui/icons/" + name + ".png");
    }
    if (!t.ok()) aout << "UI: no image " << name << std::endl;
    return texs_[name] = t;
}

Texture Ui::makeTexture(const std::vector<uint8_t>& rgba, int w, int h) { return upload(rgba.data(), w, h, false); }

const Texture& Ui::texRound(const std::string& name) {
    std::string keyName = "round:" + name;
    auto it = texs_.find(keyName);
    if (it != texs_.end()) return it->second;
    std::string path = name.find('/') != std::string::npos ? name : "ui/icons/" + name + ".png";
    std::vector<uint8_t> px; int w = 0, h = 0;
    Texture t;
    if (decode(readAsset(am_, path), px, w, h) && w > 4 && h > 4) {
        // the art's middle 94% (the painted tiles' own borders fall outside), a 1.5 px soft rim, the outer
        // fifth shaded toward the socket's dark face so every icon sits in it the same way
        float cx = w * 0.5f, cy = h * 0.5f, R = std::min(w, h) * 0.47f;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                float d = std::hypot(x + 0.5f - cx, y + 0.5f - cy);
                float cover = std::clamp((R - d) / 1.5f, 0.0f, 1.0f);
                float t01 = std::clamp((d / R - 0.78f) / 0.22f, 0.0f, 1.0f);
                float shade = 1.0f - 0.45f * t01 * t01;
                uint8_t* p = &px[((size_t) y * w + x) * 4];   // premultiplied: every channel scales
                for (int c = 0; c < 3; c++) p[c] = (uint8_t) (p[c] * cover * shade);
                p[3] = (uint8_t) (p[3] * cover);
            }
        t = upload(px.data(), w, h, true);
    }
    if (!t.ok()) aout << "UI: no image " << path << std::endl;
    return texs_[keyName] = t;
}

bool Ui::clicked(Rect r) const {
    if (navGather && !blocked_ && r.w > 2 && r.h > 2 && r.w * r.h < 0.45f * width() * height()) {
        Rect s = r; s.x += c.frameX();   // (focus lives in screen coordinates: a frame comes and goes within a frame's drawing)
        bool dup = false;
        for (const auto& it : navNow_) if (std::fabs(it.r.x - s.x) < 0.5f && std::fabs(it.r.y - s.y) < 0.5f && std::fabs(it.r.w - s.w) < 0.5f) { dup = true; break; }
        if (!dup) navNow_.push_back({s, scrollStack_.empty() ? std::string() : scrollStack_.back().id});
        if (navPress_ && std::fabs(s.x - navFocus_.x) < 1 && std::fabs(s.y - navFocus_.y) < 1 && std::fabs(s.w - navFocus_.w) < 1) {
            navPress_ = false;
            return true;
        }
    }
    return !blocked_ && in.released && pressedAny_ && r.has(in.mx, in.my) && r.has(pressedIn_.x, pressedIn_.y);
}

void Ui::panel(Rect r, const char* n, Color col) { c.nine(nine(n), r, s * 0.5f, col); }

Rect Ui::content(Rect r, const char* n) {
    const NinePatch& np = nine(n);
    float k = s * 0.5f;
    return {r.x + np.px0 * k, r.y + np.py0 * k, r.w - (np.px0 + np.px1) * k, r.h - (np.py0 + np.py1) * k};
}

void Ui::setFrame(float x, int w) {
    c.setFrame(x, w);
    in.mx -= x; pressedIn_.x -= x;
}
void Ui::clearFrame() {
    float x = c.frameX();
    c.clearFrame();
    in.mx += x; pressedIn_.x += x;
}

void Ui::backdrop(float a) {
    // (the whole window, even inside a frame)
    float x0 = -c.frameX();
    float W = (float) c.fullWidth(), H = (float) height();
    auto R = [&](float x, float y, float w, float h) { return Rect{x0 + x, y, w, h}; };
    // #E61A1F2C at the top third, #F00D1018 round it, #FA05060A at the edges (a radial gradient, in bands).
    c.gradient(R(0, 0, W, H * 0.3f), Color{14, 17, 25, (uint8_t) (235 * a)}, Color{26, 31, 44, (uint8_t) (230 * a)});
    c.gradient(R(0, H * 0.3f, W, H * 0.7f), Color{26, 31, 44, (uint8_t) (230 * a)}, Color{5, 6, 10, (uint8_t) (250 * a)});
    c.gradient(R(0, 0, W * 0.25f, H), Color{0, 0, 0, (uint8_t) (110 * a)}, Color{0, 0, 0, 0}, true);
    c.gradient(R(W * 0.75f, 0, W * 0.25f, H), Color{0, 0, 0, 0}, Color{0, 0, 0, (uint8_t) (110 * a)}, true);
}

void Ui::plaque(Rect r, const std::string& title, const std::string& sub, float titleDp) {
    panel(r, "ui_title_plaque");
    float th = lineH(titleDp), sh = sub.empty() ? 0 : lineH(13);
    float y = r.cy() - (th + sh) * 0.5f;
    textShadow(title, r.cx(), y, titleDp, col::gold, Align::CENTER);
    if (!sub.empty()) text(sub, r.cx(), y + th, 13, col::textDim, Align::CENTER);
}

float Ui::textShadow(const std::string& str, float x, float y, float sizeDp, Color col, Align a) {
    float o = std::max(1.0f, dp(1.2f));
    c.text(font, str, x + o, y + o, dp(sizeDp), Color{0, 0, 0, (uint8_t) (col.a * 0.8f)}, a);
    c.text(font, str, x, y, dp(sizeDp), col, a);
    float w = font.width(str, dp(sizeDp));
    note(x, y, w, lineH(sizeDp), a);
    return w;
}

float Ui::keyChip(const std::string& key, float cx, float cy, float sizeDp, Color col) {
    float h = lineH(sizeDp), w = std::max(h, textWidth(key, sizeDp) + dp(8));
    Rect r = Rect::centered(std::round(cx), std::round(cy), w, h);
    c.fill(r, Color{8, 9, 14, 215});
    c.fill({r.x, r.bottom() - dp(1), r.w, dp(1)}, Color{227, 184, 92, 150});
    text(key, r.cx(), r.cy() - lineH(sizeDp) * 0.46f, sizeDp, col, Align::CENTER);
    return w;
}

bool Ui::backButton(Rect bar) {
    ButtonStyle st = goldButton(); st.text = col::text; st.textSize = 12;
    return button(backRect(bar), "BACK", st);
}

float Ui::text(const std::string& str, float x, float y, float sizeDp, Color col, Align a) {
    c.text(font, str, x, y, dp(sizeDp), col, a);
    float w = font.width(str, dp(sizeDp));
    note(x, y, w, lineH(sizeDp), a);
    return w;
}

float Ui::textBox(const std::string& str, Rect r, float sizeDp, Color col, Align a) {
    Prose plain(*this);   // sentences
    float size = dp(sizeDp), lh = font.lineHeight(size), y = r.y;
    for (const auto& line : font.wrap(str, size, r.w)) {
        float x = a == Align::LEFT ? r.x : a == Align::CENTER ? r.cx() : r.right();
        c.text(font, line, x, y, size, col, a);
        note(x, y, font.width(line, size), lh, a);
        y += lh;
    }
    return y - r.y;
}

bool Ui::button(Rect r, const std::string& label, const ButtonStyle& st, bool enabled) {
    bool held = enabled && !blocked_ && in.down && pressedAny_ && r.has(in.mx, in.my) && r.has(pressedIn_.x, pressedIn_.y);
    Color tint = !enabled ? Color{150, 150, 150, 200} : hovered(r) && !held ? Color{255, 248, 235, 255} : col::white;
    c.nine(nine(held ? st.pressed : st.normal), r, s * 0.5f, tint);
    float size = st.textSize;
    const float keep = font.smallBelow;
    if (font.textScale > 1.0f && !font.usesSmall(dp(size))) font.smallBelow = 0;   // larger text: a label that shrinks keeps its face
    while (size > 9 && textWidth(label, size) > r.w - dp(16)) size -= 1;   // a long label shrinks to fit
    textShadow(label, r.cx(), r.cy() - lineH(size) * 0.42f + (held ? dp(1) : 0), size, enabled ? st.text : col::locked, Align::CENTER);
    font.smallBelow = keep;
    return pressSound(enabled && clicked(r));
}

bool Ui::iconButton(Rect r, const std::string& icon, const char* nineName, bool enabled) {
    bool held = enabled && !blocked_ && in.down && r.has(in.mx, in.my);
    if (nineName) c.nine(nine(nineName), r, s * 0.5f, hovered(r) ? Color{255, 245, 225, 255} : col::white);
    c.imageFit(tex(icon), r.inset(r.w * (held ? 0.2f : 0.16f)), enabled ? col::white : Color{120, 120, 120, 200});
    return pressSound(enabled && clicked(r));
}

bool Ui::tab(Rect r, const std::string& label, bool active) { return button(r, label, tabStyle(active)); }

bool Ui::slot(Rect r, const std::string& icon, bool selected, const std::string& corner, bool enabled) {
    bool held = enabled && !blocked_ && in.down && r.has(in.mx, in.my);
    c.nine(nine(selected || held ? "ui_slot_frame_pressed" : "ui_slot_frame"), r, s * 0.5f, hovered(r) ? Color{255, 245, 225, 255} : col::white);
    if (!icon.empty()) c.imageFit(tex(icon), r.inset(r.w * 0.18f), enabled ? col::white : Color{110, 110, 110, 200});
    if (!corner.empty()) text(corner, r.right() - dp(5), r.bottom() - lineH(11) - dp(2), 11, col::goldLight, Align::RIGHT);
    return pressSound(enabled && clicked(r));
}

void Ui::bar(Rect r, float frac, Color fill, const std::string& label) {
    c.nine(nine("ui_bar_trough"), r, s * 0.5f);
    Rect in2 = r.inset(dp(3), dp(3));
    c.fill({in2.x, in2.y, in2.w * std::clamp(frac, 0.0f, 1.0f), in2.h}, fill);
    c.fill({in2.x, in2.y, in2.w * std::clamp(frac, 0.0f, 1.0f), in2.h * 0.4f}, Color{255, 255, 255, 40});
    if (!label.empty()) {
        float size = std::min(12.5f, r.h / s * 0.8f);
        textShadow(label, r.cx(), r.cy() - lineH(size) * 0.46f, size, col::white, Align::CENTER);
    }
}

bool Ui::checkbox(Rect r, const std::string& label, bool& value) {
    Rect box{r.x, r.cy() - dp(12), dp(24), dp(24)};
    c.nine(nine("ui_slot_small"), box, s * 0.5f);
    if (value) c.imageFit(tex("ui_check"), box.inset(dp(3)));
    text(label, box.right() + dp(10), r.cy() - lineH(14) * 0.42f, 14, col::text);
    if (pressSound(clicked(r))) { value = !value; return true; }
    return false;
}

bool Ui::slider(const std::string& id, Rect r, float& value, float lo, float hi) {
    Rect track{r.x, r.cy() - dp(5), r.w, dp(10)};
    c.nine(nine("ui_bar_trough"), track, s * 0.5f);
    float t = (value - lo) / (hi - lo);
    c.fill({track.x + dp(3), track.y + dp(3), (track.w - dp(6)) * std::clamp(t, 0.0f, 1.0f), track.h - dp(6)}, col::gold);
    Rect knob = Rect::centered(r.x + r.w * std::clamp(t, 0.0f, 1.0f), r.cy(), dp(22), dp(22));
    c.imageFit(tex("ui_stud_gold"), knob);
    if (!blocked_ && in.pressed && r.inset(-dp(6)).has(in.mx, in.my)) sliding_ = id;
    if (sliding_ == id && in.down) {
        float nv = lo + std::clamp((in.mx - r.x) / r.w, 0.0f, 1.0f) * (hi - lo);
        bool changed = nv != value;
        value = nv;
        return changed;
    }
    return false;
}

bool Ui::textField(const std::string& id, Rect r, std::string& value, size_t maxLen) {
    bool focused = focus == id;
    c.nine(nine(focused ? "ui_box_lit" : "ui_box"), r, s * 0.5f);
    if (clicked(r)) focus = id;
    bool changed = false;
    if (focused) {
        for (char ch : in.typed) if ((unsigned char) ch >= 32 && value.size() < maxLen) { value += ch; changed = true; }
        if (in.backspace && !value.empty()) {
            size_t i = value.size() - 1;
            while (i > 0 && ((unsigned char) value[i] & 0xC0) == 0x80) i--;   // a whole UTF-8 character
            value.erase(i); changed = true;
        }
    }
    float size = 15;
    float w = text(value, r.x + dp(10), r.cy() - lineH(size) * 0.42f, size, col::text);
    if (focused && std::fmod(time_, 1.0f) < 0.55f) c.fill({r.x + dp(11) + w, r.cy() - dp(9), dp(2), dp(18)}, col::gold);
    return changed;
}

bool Ui::row(Rect r, bool selected) {
    if (selected) c.nine(nine("ui_box_lit"), r, s * 0.5f);
    else if (hovered(r)) c.fill(r, Color{227, 184, 92, 28});
    return pressSound(clicked(r));
}

float Ui::beginScroll(const std::string& id, Rect r, float contentH) {
    float& off = scroll_[id];
    float maxOff = std::max(0.0f, contentH - r.h);
    if (hovered(r) && in.wheel != 0) off -= in.wheel * dp(48);
    // the keyboard's focus in here, off the edge: scroll it into view
    if (navShown() && navScroll_ == id) {
        float want = off;   // (only heights compared: the frame's shift doesn't matter)
        if (navFocus_.y < r.y) want = off - (r.y - navFocus_.y) - dp(6);
        else if (navFocus_.bottom() > r.bottom()) want = off + (navFocus_.bottom() - r.bottom()) + dp(6);
        want = std::clamp(want, 0.0f, maxOff);
        navFocus_.y -= want - off;
        off = want;
    }
    off = std::clamp(off, 0.0f, maxOff);
    scrollStack_.push_back({id, r, contentH});
    c.pushClip(r);
    return off;
}

void Ui::endScroll() {
    c.popClip();
    if (scrollStack_.empty()) return;
    ScrollState st = scrollStack_.back();
    scrollStack_.pop_back();
    float maxOff = std::max(0.0f, st.contentH - st.r.h);
    if (maxOff <= 0) return;
    float& off = scroll_[st.id];
    // A thin gold thumb on the right edge; dragging it scrolls.
    Rect track{st.r.right() - dp(5), st.r.y, dp(4), st.r.h};
    float th = std::max(dp(24), st.r.h * st.r.h / st.contentH);
    Rect thumb{track.x, st.r.y + (st.r.h - th) * off / maxOff, track.w, th};
    c.fill(track, Color{0, 0, 0, 90});
    c.fill(thumb, col::goldDim);
    if (!blocked_ && in.pressed && track.inset(-dp(8), 0).has(in.mx, in.my)) sliding_ = "scroll:" + st.id;
    if (sliding_ == "scroll:" + st.id && in.down) off = std::clamp((in.my - st.r.y - th * 0.5f) / (st.r.h - th) * maxOff, 0.0f, maxOff);
}

void Ui::confirm(const std::string& title, const std::string& body, std::function<void(bool)> answer,
                 const std::string& yes, const std::string& no) {
    modal_ = {true, title, body, yes, no, std::move(answer)};
}

void Ui::choice(const std::string& title, const std::string& body, std::vector<std::string> options, std::function<void(int)> chosen) {
    modal_ = {}; modal_.open = true; modal_.title = title; modal_.body = body; modal_.options = std::move(options); modal_.chosen = std::move(chosen);
}

void Ui::drawModal() {
    if (!modal_.open) return;
    blocked_ = false;
    dim(Color{0, 0, 0, 150});
    if (!modal_.options.empty()) {   // a list of answers, one under another
        float w = std::min((float) width() - dp(40), dp(520)), bh = dp(40), gap = dp(8);
        float bodyH = modal_.body.empty() ? 0.0f : font.wrap(modal_.body, dp(14), w - dp(60)).size() * lineH(14);
        float listH = modal_.options.size() * (bh + gap);
        Rect p = Rect::centered(width() * 0.5f, height() * 0.5f, w, dp(86) + bodyH + listH);
        panel(p);
        text(modal_.title, p.cx(), p.y + dp(24), 18, col::gold, Align::CENTER);
        if (bodyH > 0) textBox(modal_.body, {p.x + dp(30), p.y + dp(56), p.w - dp(60), bodyH}, 14, col::text, Align::CENTER);
        float y = p.y + dp(62) + bodyH;
        for (size_t i = 0; i < modal_.options.size(); ++i, y += bh + gap)
            if (button({p.x + dp(30), y, p.w - dp(60), bh}, modal_.options[i], i == 0 ? goldButton() : ButtonStyle{})) {
                auto c = modal_.chosen; modal_ = {}; if (c) c((int) i); return;
            }
        return;
    }
    float w = std::min((float) width() - dp(40), dp(460));
    float bodyH = font.wrap(modal_.body, dp(14), w - dp(60)).size() * lineH(14);
    Rect p = Rect::centered(width() * 0.5f, height() * 0.5f, w, dp(130) + bodyH);
    panel(p);
    text(modal_.title, p.cx(), p.y + dp(24), 18, col::gold, Align::CENTER);
    textBox(modal_.body, {p.x + dp(30), p.y + dp(58), p.w - dp(60), bodyH}, 14, col::text, Align::CENTER);
    float bw = dp(140), bh = dp(40), by = p.bottom() - bh - dp(22);
    bool two = !modal_.no.empty();
    Rect yesR = two ? Rect{p.cx() + dp(8), by, bw, bh} : Rect{p.cx() - bw * 0.5f, by, bw, bh};
    auto finish = [&](bool v) { auto a = modal_.answer; modal_ = {}; if (a) a(v); };
    if (button(yesR, modal_.yes, goldButton()) || in.enter) { finish(true); return; }
    if (two && (button({p.cx() - dp(8) - bw, by, bw, bh}, modal_.no) || in.escape)) { finish(false); return; }
}

void Ui::toast(const std::string& msg, float secs) { toast_ = msg; toastLeft_ = secs; toastAt_ = {}; }

void Ui::drawToast(float dt) {
    if (toastLeft_ <= 0) return;
    toastLeft_ -= dt;
    float a = std::clamp(toastLeft_ / 0.4f, 0.0f, 1.0f);
    Prose plain(*this);
    Rect area = toastArea;
    toastArea = {};   // (the HUD sets it again next frame)
    const float size = area.w > 0 || navNow_.empty() ? 14.0f : 12.0f, py = size > 13 ? 11.0f : 7.0f;   // (smaller over a menu)
    float w = std::min(area.w > 0 ? area.w : (float) width() - dp(40), textWidth(toast_, size) + dp(50));
    float h = lineH(size) * font.wrap(toast_, dp(size), w - dp(40)).size() + dp(2 * py);
    Rect r = Rect::centered(width() * 0.5f, height() * 0.8f, w, h);
    if (area.w > 0) {   // in its box: as near the middle as fits, on the box's bottom edge
        r.x = std::clamp(width() * 0.5f - w * 0.5f, area.x, area.right() - w);
        r.y = area.bottom() - h;
    }
    else if (!navNow_.empty()) {
        // Over a menu: the place nearest the usual one that covers nothing to press (what took clicks this frame).
        auto lap = [](Rect q, Rect o) {
            float w2 = std::min(q.right(), o.right()) - std::max(q.x, o.x), h2 = std::min(q.bottom(), o.bottom()) - std::max(q.y, o.y);
            return w2 > 0 && h2 > 0 ? w2 * h2 : 0.0f;
        };
        auto covered = [&](Rect q) { float sum = 0; for (const auto& it : navNow_) sum += lap(q, it.r); return sum; };
        auto hides = [&](Rect q) { float sum = 0; for (const auto& o : words_) sum += lap(q, o); return sum; };   // words: better not, but before a button
        if (toastAt_.w != r.w || toastAt_.h != r.h || covered(toastAt_) + hides(toastAt_) > 0) {
            float best = 1e18f; Rect home = r;
            for (int i = 0; i <= 24; i++)
                for (float fx : {0.5f, 0.0f, 1.0f, 0.25f, 0.75f}) {
                    Rect q{dp(8) + fx * (width() - dp(16) - r.w), dp(6) + i / 24.0f * (height() - dp(12) - r.h), r.w, r.h};
                    float cost = covered(q) * 1000.0f + hides(q) * 3.0f + std::fabs(q.x - home.x) * 0.6f + std::fabs(q.y - home.y);
                    if (cost < best) { best = cost; toastAt_ = q; }
                }
        }
        r = toastAt_;
    }
    c.nine(nine("ui_panel_small"), r, s * 0.5f, col::white.alpha(a));
    textBox(toast_, r.inset(dp(20), dp(py)), size, col::text.alpha(a), Align::CENTER);
}

}  // namespace ui
