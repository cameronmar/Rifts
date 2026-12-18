#pragma once
// The in-engine UI (BUILD_ORDER step 15): the steel-and-gold kit the Kotlin menus use (assets/ui/kit, the
// same nine-patch art) and Cinzel, drawn with OpenGL ES 3 over the world. Immediate mode: a screen calls
// button()/panel()/text() every frame and acts on what they return; nothing is kept between frames but the
// textures, the font, the scroll offsets and which widget the pointer is holding.
//
// Units: "dp", as the Android layouts use. Ui::s is pixels per dp (the PC sets it from the window's
// height: 720 px tall = 1.6 dp per px... see Ui::begin). Every Rect a screen passes is in pixels; dp(x)
// converts.
//
// Platform-neutral: textures and the font come through AAssetManager (Android's, or the PC's stand-in).
#include <GLES3/gl3.h>
#include <android/asset_manager.h>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>

namespace ui {

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool has(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    Rect inset(float d) const { return {x + d, y + d, w - 2 * d, h - 2 * d}; }
    Rect inset(float dx, float dy) const { return {x + dx, y + dy, w - 2 * dx, h - 2 * dy}; }
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    float cx() const { return x + w * 0.5f; }
    float cy() const { return y + h * 0.5f; }
    // Slices: the top h of it (and the rest), the left w of it.
    Rect top(float hh) const { return {x, y, w, hh}; }
    Rect bottomPart(float hh) const { return {x, y + h - hh, w, hh}; }
    Rect left(float ww) const { return {x, y, ww, h}; }
    Rect rightPart(float ww) const { return {x + w - ww, y, ww, h}; }
    Rect cutTop(float hh) const { return {x, y + hh, w, h - hh}; }
    Rect cutLeft(float ww) const { return {x + ww, y, w - ww, h}; }
    static Rect centered(float cx, float cy, float w, float h) { return {cx - w * 0.5f, cy - h * 0.5f, w, h}; }
};

struct Color {
    uint8_t r = 255, g = 255, b = 255, a = 255;
    static Color hex(uint32_t argb) { return {(uint8_t) (argb >> 16), (uint8_t) (argb >> 8), (uint8_t) argb, (uint8_t) (argb >> 24)}; }
    Color alpha(float k) const { return {r, g, b, (uint8_t) (a * k)}; }
};

// res/values/colors.xml
namespace col {
inline const Color gold = Color::hex(0xFFE3B85C), goldLight = Color::hex(0xFFF4DDA0), goldDim = Color::hex(0xFF8C6A2C);
inline const Color text = Color::hex(0xFFEDE6D6), textDim = Color::hex(0xFFB0AAA0), white = Color::hex(0xFFFFFFFF);
inline const Color backdrop = Color::hex(0xE60A0A0E), panel = Color::hex(0xF01B1B24), panelLight = Color::hex(0xF0262632);
inline const Color hqCyan = Color::hex(0xFF4DD8FF), hqCyanDim = Color::hex(0xFF1A6E85), hqText = Color::hex(0xFFDFF6FF), hqTextDim = Color::hex(0xFF7FA8B8);
// Colours that carry a meaning: these change with Settings > Colours (setColourBlind), so use them rather than a
// red or green of a screen's own. up / down: a number better or worse (and a price you can't pay).
inline Color green = Color::hex(0xFF7FD67A), amber = Color::hex(0xFFF0A93C), red = Color::hex(0xFFE5534B);
inline Color up{120, 210, 110, 255}, down{235, 115, 100, 255}, hurt{255, 90, 70, 255}, danger{190, 16, 10, 255};
inline Color hp = Color::hex(0xFFC8483A), mp = Color::hex(0xFF4A78D8), sp = Color::hex(0xFF5FB25A);
// Red against green becomes orange against blue, which every common kind of colour blindness can tell apart.
inline void setColourBlind(bool on) {
    green = Color::hex(on ? 0xFF6CC3F5 : 0xFF7FD67A); amber = Color::hex(on ? 0xFFF0E04A : 0xFFF0A93C); red = Color::hex(on ? 0xFFFF8A3D : 0xFFE5534B);
    up = on ? Color{108, 195, 245, 255} : Color{120, 210, 110, 255};
    down = on ? Color{255, 150, 70, 255} : Color{235, 115, 100, 255};
    hurt = on ? Color{255, 130, 40, 255} : Color{255, 90, 70, 255};
    danger = on ? Color{205, 100, 0, 255} : Color{190, 16, 10, 255};
    hp = Color::hex(on ? 0xFFD9661F : 0xFFC8483A); mp = Color::hex(on ? 0xFF3F6BE0 : 0xFF4A78D8); sp = Color::hex(on ? 0xFF5FA89A : 0xFF5FB25A);
}
inline const Color mercy = Color::hex(0xFF6FB8FF), iron = Color::hex(0xFFFF8C82), locked = Color::hex(0xFF6E6A64), tagGold = Color::hex(0xFFB89A5E);
inline const Color black = Color::hex(0xFF000000), shade = Color::hex(0xB0000000);
}

struct Texture {
    GLuint id = 0;
    int w = 0, h = 0;
    bool ok() const { return id != 0; }
};

// A .9.png: the picture inside its 1 px border, where it stretches and where its content sits.
struct NinePatch {
    Texture tex;
    int sx0 = 0, sx1 = 0, sy0 = 0, sy1 = 0;   // the stretching band (source px, inside the border)
    int px0 = 0, px1 = 0, py0 = 0, py1 = 0;   // content padding: left, right, top, bottom
    bool ok() const { return tex.ok(); }
};

enum class Align { LEFT, CENTER, RIGHT };

class Font {
public:
    bool load(AAssetManager* am, const char* path);
    // The width of a line at a size in px (no wrapping).
    float width(const std::string& s, float size) const;
    float lineHeight(float size) const { return size * scaleOf(size) * 1.25f; }
    // From a line's top to its baseline.
    float rise(float size) const { return ascent * size * scaleOf(size) / bakeSize; }
    // The player's text size (Settings): all of it on text of 13 dp and under, easing off to none at 26 dp -
    // titles are big enough, and have no room. unit: px per dp.
    float textScale = 1.0f, unit = 1.0f;
    float scaleOf(float size) const {
        if (textScale == 1.0f) return 1.0f;
        float k = (26.0f - size / unit) / 13.0f;
        return 1.0f + (textScale - 1.0f) * (k < 0 ? 0.0f : k > 1 ? 1.0f : k);
    }
    // Breaks text into lines no wider than maxW.
    std::vector<std::string> wrap(const std::string& s, float size, float maxW) const;
    struct Glyph { float x0, y0, x1, y1, u0, v0, u1, v1, advance; };
    const Glyph* glyph(uint32_t cp) const;
    Texture atlas;
    float bakeSize = 48.0f, ascent = 0;
    // The plain face for reading (Fira Sans): text under smallBelow px is measured and drawn in it, on this
    // font's baseline, so a caller asks for a size and gets the face that's readable at it.
    const Font* small = nullptr;
    float smallBelow = 0, smallScale = 1.0f;
    bool usesSmall(float size) const { return small && size < smallBelow; }
private:
    std::unordered_map<uint32_t, Glyph> glyphs_;
};

// Batches textured quads (premultiplied alpha), flushed when the texture or the clip changes.
class Canvas {
public:
    void init();
    void begin(int w, int h);
    void end();   // flushes, leaves the GL state as it found it
    void quad(const Texture& t, Rect r, float u0, float v0, float u1, float v1, Color c);
    void fill(Rect r, Color c);
    // The whole picture on a w x h quad centred on (cx, cy), turned deg degrees clockwise.
    void quadTurned(const Texture& t, float cx, float cy, float w, float h, float deg, Color c);
    // A flat colour blended from top to bottom (or left to right).
    void gradient(Rect r, Color a, Color b, bool horizontal = false);
    void image(const Texture& t, Rect r, Color c = col::white);
    // A picture fitted inside r, keeping its shape.
    void imageFit(const Texture& t, Rect r, Color c = col::white);
    // A nine-patch drawn at a scale (px per source px) so its frame stays the same thickness.
    void nine(const NinePatch& n, Rect r, float scale, Color c = col::white);
    void text(const Font& f, const std::string& s, float x, float y, float size, Color c, Align a = Align::LEFT);
    void pushClip(Rect r);
    void popClip();
    // A filled slice of a disc, clockwise from the top: from..to in turns (0..1). A cooldown's sweep.
    void pie(float cx, float cy, float r, float from, float to, Color c);
    // Everything drawn until setTurn(.., 0) is turned deg degrees clockwise about (cx, cy): a tilted banner.
    void setTurn(float cx, float cy, float deg);
    // Everything drawn is this opaque (its alpha scaled): the HUD giving way to a cutscene.
    float fade = 1.0f;
    int width() const { return frameW_ > 0 ? frameW_ : w_; }
    int height() const { return h_; }
    // A frame: everything drawn until clearFrame() is laid out in a w-wide canvas whose left edge is x on the
    // screen (a menu kept to sensible proportions on a wide window). Clips are given in frame coordinates too.
    void setFrame(float x, int w) { flush(); offX_ = x; frameW_ = w; }
    void clearFrame() { flush(); offX_ = 0; frameW_ = 0; }
    float frameX() const { return offX_; }
    int fullWidth() const { return w_; }
private:
    float offX_ = 0; int frameW_ = 0;
    struct V { float x, y, u, v; uint8_t r, g, b, a; };
    void emit(V a, V b, V c, V d);   // one quad (a b c d clockwise), turned if a turn is on
    bool turnOn_ = false; float turnX_ = 0, turnY_ = 0, turnCos_ = 1, turnSin_ = 0;
    void flush();
    void applyClip();
    GLuint prog_ = 0, vao_ = 0, vbo_ = 0; GLint uScreen_ = -1, uTex_ = -1;
    Texture white_;
    GLuint curTex_ = 0;
    std::vector<V> verts_;
    std::vector<Rect> clips_;
    int w_ = 0, h_ = 0;
    // the state put back at end()
    GLint sProg_, sVao_, sBuf_, sFbo_, sVp_[4], sTex_, sActive_, sSrc_, sDst_, sSrcA_, sDstA_;
    GLboolean sDepth_, sBlend_, sCull_, sScissor_, sMask_;
};

// What the pointer and keyboard did this frame (filled by the platform: SDL on the PC).
struct Input {
    float mx = -1, my = -1;
    bool down = false, pressed = false, released = false;   // the left button / a finger
    bool rightPressed = false;
    float wheel = 0;                    // + up
    std::string typed;                  // text typed this frame (UTF-8)
    bool backspace = false, enter = false, escape = false, tab = false;
    bool up = false, downKey = false, left = false, right = false;
};

struct ButtonStyle {
    const char* normal = "ui_button_steel";
    const char* pressed = "ui_button_steel_pressed";
    Color text = col::text;
    float textSize = 15;   // dp
};
inline ButtonStyle goldButton() { return {"ui_button_gold", "ui_button_gold_pressed", col::goldLight, 15}; }
inline ButtonStyle steelButton() { return {}; }
inline ButtonStyle smallGold() { return {"ui_button_gold_small", "ui_button_gold_small_pressed", col::goldLight, 13}; }
inline ButtonStyle tabStyle(bool on) { return {on ? "ui_tab_gold" : "ui_tab", "ui_tab_pressed", on ? col::goldLight : col::text, 14}; }

class Ui {
public:
    bool init(AAssetManager* am);   // once, with a GL context current
    void begin(int w, int h, const Input& in);
    void end();

    float s = 1.6f;                   // px per dp
    float dp(float v) const { return v * s; }
    Canvas c;
    Font font;       // Cinzel: titles, names, buttons
    Font body;       // Fira Sans: everything small, and sentences (Font::small)
    // While one of these lives, all text is in the plain face: for sentences at any size.
    struct Prose {
        Ui& ui; float keep;
        explicit Prose(Ui& u) : ui(u), keep(u.font.smallBelow) { u.font.smallBelow = 1e9f; }
        ~Prose() { ui.font.smallBelow = keep; }
    };
    Input in;
    int width() const { return c.width(); }
    int height() const { return c.height(); }

    // Art from assets/ui/kit (by name, without .png / .9.png), assets/ui/icons, or any asset path.
    const NinePatch& nine(const std::string& name);
    const Texture& tex(const std::string& nameOrPath);
    // The picture cut to a circle with a soft, slightly shaded edge (the phone's isCircular spell icons): what a
    // round socket shows, whatever square the art was painted on. Made once a picture, at load.
    const Texture& texRound(const std::string& nameOrPath);
    // A texture from pixels (RGBA, premultiplied; alpha 0 with colour adds light).
    Texture makeTexture(const std::vector<uint8_t>& rgba, int w, int h);

    // --- widgets (Rects in px) ---
    void panel(Rect r, const char* nine = "ui_panel_frame", Color c = col::white);
    // Where content sits inside a nine-patch drawn at r (its padding, from the .9 border).
    Rect content(Rect r, const char* nine = "ui_panel_frame");
    void dim(Color col = col::shade) { c_fill(Rect{-c.frameX(), 0, (float) c.fullWidth(), (float) height()}, col); }   // (the whole window)
    // screen_backdrop_ornate: the menus' night-blue vignette, the world faint behind it.
    void backdrop(float alpha = 1.0f);
    // header_banner (ui_title_plaque): a title and a line under it, centred in r.
    void plaque(Rect r, const std::string& title, const std::string& sub = "", float titleDp = 30);
    // Text with a dark drop shadow, for over the world.
    float textShadow(const std::string& s, float x, float y, float sizeDp, Color c = col::text, Align a = Align::LEFT);
    // A key's name on a small dark plate, centred on (cx, cy): readable over any ground. Returns its width.
    float keyChip(const std::string& key, float cx, float cy, float sizeDp = 11, Color c = col::goldLight);
    // The way out of every screen: BACK, gold, at the right end of its top bar (one step back, as Esc). True when clicked.
    static constexpr float kBackW = 92;
    Rect backRect(Rect bar) const { float h = std::min(dp(38), bar.h - dp(4)); return {bar.right() - dp(8) - dp(kBackW), bar.cy() - h * 0.5f, dp(kBackW), h}; }
    bool backButton(Rect bar);
    // A dp-sized label; returns its width in px.
    float text(const std::string& s, float x, float y, float sizeDp, Color c = col::text, Align a = Align::LEFT);
    // Wrapped text in a box; returns the height it took (px).
    float textBox(const std::string& s, Rect r, float sizeDp, Color c = col::text, Align a = Align::LEFT);
    float textWidth(const std::string& s, float sizeDp) const { return font.width(s, dp(sizeDp)); }
    float lineH(float sizeDp) const { return font.lineHeight(dp(sizeDp)); }
    bool button(Rect r, const std::string& label, const ButtonStyle& st = ButtonStyle(), bool enabled = true);
    bool iconButton(Rect r, const std::string& icon, const char* nineName = "ui_slot_small", bool enabled = true);
    bool tab(Rect r, const std::string& label, bool active);
    // A slot frame with an icon, a count/label in its corner; true when clicked.
    bool slot(Rect r, const std::string& icon, bool selected, const std::string& corner = "", bool enabled = true);
    void bar(Rect r, float frac, Color fill, const std::string& label = "");
    bool checkbox(Rect r, const std::string& label, bool& value);
    bool slider(const std::string& id, Rect r, float& value, float lo, float hi);
    bool textField(const std::string& id, Rect r, std::string& value, size_t maxLen = 24);
    // A row in a list: highlights when hovered or selected; true when clicked.
    bool row(Rect r, bool selected);
    bool hovered(Rect r) const { bool h = r.has(in.mx, in.my) && !blocked_; if (h) overWidget = true; return h; }
    // The pointer was over a widget this frame (the world doesn't take that click).
    mutable bool overWidget = false;
    // The pointer went down and up inside r this frame (a click), with nothing modal above.
    bool clicked(Rect r) const;
    bool pressSound(bool pressed) { if (pressed && onSound) onSound("blip"); return pressed; }

    // A scrolling area: draw its content between begin/end, offset by the returned scroll (px).
    float beginScroll(const std::string& id, Rect r, float contentH);
    void endScroll();

    // A modal question: Yes/No (or one OK). The answer comes back once, through the callback.
    void confirm(const std::string& title, const std::string& body, std::function<void(bool)> answer,
                 const std::string& yes = "Yes", const std::string& no = "No");
    // A modal with a list of answers, one button each; the chosen one's index comes back once (a boss's verdict).
    void choice(const std::string& title, const std::string& body, std::vector<std::string> options, std::function<void(int)> chosen);
    bool modalOpen() const { return modal_.open; }
    void drawModal();

    // A short message near the top for a few seconds.
    void toast(const std::string& msg, float secs = 3.0f);
    // Where toasts go this frame: the HUD gives them their own box (Hud.cpp); empty, low in the middle.
    Rect toastArea;
    // A press's sound (the Shell plays it: "blip"); buttons, icons, slots, rows and checkboxes call it.
    std::function<void(const char*)> onSound;
    void drawToast(float dt);

    // Which text field has the keyboard ("" none).
    std::string focus;
    // A menu laid out in a centred frame (Canvas::setFrame); the pointer moves into it too. Backdrops and
    // dimming still cover the whole window.
    void setFrame(float x, int w);
    void clearFrame();
    // Keyboard / controller focus: the arrows (the D-pad) move it among the widgets that take clicks, Enter (A)
    // presses the one it's on, a scroll area follows it. The Shell turns gathering on only while it draws a
    // screen or a modal, so the HUD under a menu isn't in the way. The mouse moving hands control back.
    bool navGather = false;
    // A screen that turns left/right itself (the skills carousel) sets this each frame it wants the arrows:
    // the next frame's left/right then don't move the focus.
    bool navSkipX = false;
    bool navShown() const { return navActive_ && navHas_; }
    void drawNav();
    // A soft round light (colour with alpha 0: it adds), made once.
    const Texture& glow();
    bool blocked_ = false;   // a modal is up: widgets under it don't take the pointer
private:
    void c_fill(Rect r, Color col) { c.fill(r, col); }
    AAssetManager* am_ = nullptr;
    std::map<std::string, NinePatch> nines_;
    std::map<std::string, Texture> texs_;
    std::map<std::string, float> scroll_;
    struct ScrollState { std::string id; Rect r; float contentH; };
    std::vector<ScrollState> scrollStack_;
    Rect pressedIn_{-1, -1, 0, 0};
    bool pressedAny_ = false;
    std::string sliding_;
    struct Modal { bool open = false; std::string title, body, yes, no; std::function<void(bool)> answer; std::vector<std::string> options; std::function<void(int)> chosen; } modal_;
    std::string toast_; float toastLeft_ = 0;
    Rect toastAt_{0, 0, 0, 0};   // over a menu: where it found room (it stays there while nothing is under it)
    float time_ = 0;
    struct NavItem { Rect r; std::string scroll; };
    mutable std::vector<NavItem> navNow_, navPrev_;
    std::vector<Rect> words_;   // where this frame's menu has text (a toast keeps off it too, if it can)
    void note(float x, float y, float w, float h, Align a) {
        if (navGather) words_.push_back({c.frameX() + x - (a == Align::LEFT ? 0 : a == Align::CENTER ? w * 0.5f : w), y, w, h});
    }
    Rect navFocus_{0, 0, 0, 0};
    std::string navScroll_;
    bool navHas_ = false, navActive_ = false;
    mutable bool navPress_ = false;
    float navMx_ = -1, navMy_ = -1;
    Texture glow_;
    void navStep(int dx, int dy);
};

Texture loadTexture(AAssetManager* am, const std::string& path, bool mipmaps = true);
NinePatch loadNinePatch(AAssetManager* am, const std::string& path);

}  // namespace ui
