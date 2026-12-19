// The skill screen (skill_web_ui.xml, MainActivity.setupSkillCategories / refreshSkillWeb / showSkillCard /
// treeNodes / setTitleMode / refreshTitleTree / buildTitleSide / chooseTitleFamily / trainTitle /
// unlearnTitle, askPoints; SkillWebView.kt; TitleTreeView.kt; skill_tree_ui.xml for LIST).
//
// Three views on one screen:
//  - TITLES (the default): the title tree (TitleTree.h). Title circles, each with the three placeholders
//    that keep its title; a placeholder grows a new circle further out. The side panel trains, grows,
//    wears and unlearns.
//  - ALL SKILLS: every skill tree a heading on a turning ring, about five in sight (magic, weapons, utility).
//    Click the front one and it opens close up: its lines bottom to top, and a panel for the chosen skill:
//    invest, take back, free XP, equip a spell to a button, quick attack, what it gives, what comes next.
//  - LIST: the old flat list of the skills outside the trees, a point into each.
// Points spent are a draft until COMMIT; leaving with a draft asks to keep or undo it.
//
// The canvas draws only upright quads, so wires, rings and glows are made here from small generated
// textures (a soft bar and a soft radial light), and pictures are clipped to discs row by row.
#include "../Screens.h"

#include "Renderer.h"

#include <algorithm>
#include <cmath>

namespace ui {

namespace {

constexpr float kPi = 3.14159265f;

std::vector<std::string> split(const std::string& s, char sep, int limit = 0) {
    std::vector<std::string> out;
    size_t a = 0;
    for (;;) {
        size_t b = limit > 0 && (int) out.size() == limit - 1 ? std::string::npos : s.find(sep, a);
        out.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos) break;
        a = b + 1;
    }
    return out;
}
int toI(const std::string& s, int def = 0) {
    if (s.empty()) return def;
    char* e = nullptr;
    long v = strtol(s.c_str(), &e, 10);
    return e && *e == 0 ? (int) v : def;
}
float toF(const std::string& s) { return s.empty() ? 0.0f : (float) atof(s.c_str()); }
std::string at(const std::vector<std::string>& v, size_t i) { return i < v.size() ? v[i] : std::string(); }

// SkillWebView.slug: lower case, runs of anything else to one _, trimmed.
std::string slug(const std::string& name) {
    std::string out;
    bool us = false;
    for (unsigned char ch : name) {
        char c = (char) std::tolower(ch);
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) { if (us && !out.empty()) out += '_'; us = false; out += c; }
        else us = true;
    }
    return out;
}

Color rgb(int r, int g, int b, int a = 255) { return Color{(uint8_t) r, (uint8_t) g, (uint8_t) b, (uint8_t) a}; }
Color withA(Color c, int a) { c.a = (uint8_t) std::clamp(a, 0, 255); return c; }
Color lighter(Color c, int d) { return rgb(std::min(255, c.r + d), std::min(255, c.g + d), std::min(255, c.b + d), c.a); }

std::string slotLabel(int slot) { return slot >= 4 ? "ultimate button " + std::to_string(slot - 3) : "slot " + std::to_string(slot + 1); }

// ------------------------------------------------------------------ drawing helpers

struct Gfx {
    Texture barH, barV, glow;
    void make() {
        if (glow.ok()) return;
        auto up = [](Texture& t, const std::vector<uint8_t>& px, int w, int h) {
            glGenTextures(1, &t.id);
            t.w = w; t.h = h;
            glBindTexture(GL_TEXTURE_2D, t.id);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glBindTexture(GL_TEXTURE_2D, 0);
        };
        // A bar soft at its two long edges (white, premultiplied): across v (barH) or across u (barV).
        const int N = 16;
        std::vector<uint8_t> h(4 * N * 4), v(N * 4 * 4);
        for (int i = 0; i < N; i++) {
            float t = (i + 0.5f) / N;
            uint8_t a = (uint8_t) (255 * std::clamp((0.5f - std::fabs(t - 0.5f)) * 5.0f, 0.0f, 1.0f));
            for (int k = 0; k < 4; k++) {
                std::fill_n(&h[(i * 4 + k) * 4], 4, a);
                std::fill_n(&v[(k * N + i) * 4], 4, a);
            }
        }
        up(barH, h, 4, N);
        up(barV, v, N, 4);
        // A round light: full at the middle, a third at 0.6, nothing at the edge (TitleTreeView.glow).
        const int G = 64;
        std::vector<uint8_t> g(G * G * 4);
        for (int y = 0; y < G; y++)
            for (int x = 0; x < G; x++) {
                float d = std::hypot((x + 0.5f) / G * 2 - 1, (y + 0.5f) / G * 2 - 1);
                float a = d < 0.6f ? 1.0f - (d / 0.6f) * (2.0f / 3.0f) : d < 1.0f ? (1.0f / 3.0f) * (1.0f - (d - 0.6f) / 0.4f) : 0.0f;
                std::fill_n(&g[(y * G + x) * 4], 4, (uint8_t) (255 * a));
            }
        up(glow, g, G, G);
    }
    void free() {
        GLuint ids[3] = {barH.id, barV.id, glow.id};
        if (ids[2]) glDeleteTextures(3, ids);
        barH = barV = glow = Texture();
    }

    // A straight stroke w px thick, square-ended: upright pieces stepped along it.
    void seg(Ui& ui, float x0, float y0, float x1, float y1, float w, Color c, bool caps = true) {
        w = std::max(w, 1.0f);
        float dx = x1 - x0, dy = y1 - y0, adx = std::fabs(dx), ady = std::fabs(dy);
        if (adx + ady < 0.01f) return;
        bool horiz = adx >= ady;
        if (horiz ? x1 < x0 : y1 < y0) { std::swap(x0, x1); std::swap(y0, y1); dx = -dx; dy = -dy; }
        float major = horiz ? adx : ady, m = horiz ? dy / dx : dx / dy;
        float t = w * std::sqrt(1 + m * m);
        float step = std::fabs(m) > 0.001f ? std::min(major, std::max(1.0f, 0.35f * w / std::fabs(m))) : major;
        int n = std::max(1, (int) std::ceil(major / step));
        for (int i = 0; i < n; i++) {
            float a = (float) i / n, b = (float) (i + 1) / n, mid = (i + 0.5f) / n;
            float e0 = caps && i == 0 ? w * 0.5f : 0.0f, e1 = caps && i == n - 1 ? w * 0.5f : 0.0f;
            if (horiz) {
                float xa = x0 + dx * a, xb = x0 + dx * b, ym = y0 + dy * mid;
                ui.c.quad(barH, {xa - e0, ym - t * 0.5f, xb - xa + e0 + e1 + 0.5f, t}, 0, 0, 1, 1, c);
            } else {
                float ya = y0 + dy * a, yb = y0 + dy * b, xm = x0 + dx * mid;
                ui.c.quad(barV, {xm - t * 0.5f, ya - e0, t, yb - ya + e0 + e1 + 0.5f}, 0, 0, 1, 1, c);
            }
        }
    }

    enum class Metal { GOLD, STEEL };
    // UiKit.metalPath: a wire of metal, dark under it, a light along its top. Dash: on/off lengths in px (0: solid).
    void wire(Ui& ui, const std::vector<std::pair<float, float>>& pts, float w, Metal metal, int alpha, float dash = 0) {
        if (pts.size() < 2) return;
        Color dark = metal == Metal::GOLD ? rgb(52, 36, 12) : rgb(18, 20, 26);
        Color body = metal == Metal::GOLD ? rgb(214, 170, 82) : rgb(146, 152, 164);
        Color hi = metal == Metal::GOLD ? rgb(255, 238, 186) : rgb(222, 228, 238);
        struct Pass { Color c; float k, off; };
        Pass passes[3] = {{withA(dark, alpha * 230 / 255), 1.0f, 0}, {withA(body, alpha), 0.66f, 0}, {withA(hi, alpha * 200 / 255), 0.26f, -0.16f}};
        for (auto& p : passes) {
            float ww = std::max(p.k * w, p.k < 0.5f ? 0.8f : 1.0f), oy = p.off * w;
            if (dash <= 0) {
                for (size_t i = 1; i < pts.size(); i++)
                    seg(ui, pts[i - 1].first, pts[i - 1].second + oy, pts[i].first, pts[i].second + oy, ww, p.c, pts.size() == 2);
            } else {
                for (size_t i = 1; i < pts.size(); i++) {
                    float ax = pts[i - 1].first, ay = pts[i - 1].second, bx = pts[i].first, by = pts[i].second;
                    float len = std::hypot(bx - ax, by - ay);
                    for (float s = 0; s < len; s += 2 * dash) {
                        float e = std::min(len, s + dash);
                        seg(ui, ax + (bx - ax) * s / len, ay + (by - ay) * s / len + oy, ax + (bx - ax) * e / len, ay + (by - ay) * e / len + oy, ww, p.c, false);
                    }
                }
            }
        }
    }
    void line(Ui& ui, float x0, float y0, float x1, float y1, float w, Metal m, int alpha, float dash = 0) { wire(ui, {{x0, y0}, {x1, y1}}, w, m, alpha, dash); }
    // UiKit.enamel: colour laid into a gold channel, lighter along its top.
    void enamel(Ui& ui, const std::vector<std::pair<float, float>>& pts, Color c, float w, int alpha = 230) {
        for (size_t i = 1; i < pts.size(); i++) seg(ui, pts[i - 1].first, pts[i - 1].second, pts[i].first, pts[i].second, w, withA(c, alpha), pts.size() == 2);
        Color l = withA(lighter(c, 80), alpha * 2 / 3);
        for (size_t i = 1; i < pts.size(); i++)
            seg(ui, pts[i - 1].first, pts[i - 1].second - w * 0.15f, pts[i].first, pts[i].second - w * 0.15f, std::max(1.0f, w * 0.35f), l, pts.size() == 2);
    }
    static std::vector<std::pair<float, float>> arc(float cx, float cy, float r, float a0, float a1) {
        int n = std::clamp((int) (std::fabs(a1 - a0) * r / 6.0f), 8, 200);
        std::vector<std::pair<float, float>> p;
        for (int i = 0; i <= n; i++) { float a = a0 + (a1 - a0) * i / n; p.push_back({cx + std::cos(a) * r, cy + std::sin(a) * r}); }
        return p;
    }
    void glowAt(Ui& ui, float x, float y, float r, Color c, int a) {
        if (r < 1) return;
        ui.c.image(glow, Rect::centered(x, y, 2 * r, 2 * r), withA(c, a));
    }
};

// A picture as a disc of radius r (SkillWebView.drawIconDisc): row strips cut to the circle.
void iconDiscC(Ui& ui, const Texture& t, float cx, float cy, float r, Color c) {
    if (!t.ok() || r < 1) return;
    int rows = std::clamp((int) r, 6, 48);
    float h = 2 * r / rows;
    for (int i = 0; i < rows; i++) {
        float y0 = cy - r + i * h, ym = y0 + h * 0.5f;
        float hc = std::sqrt(std::max(0.0f, r * r - (ym - cy) * (ym - cy)));
        if (hc < 0.3f) continue;
        float u0 = (cx - hc - (cx - r)) / (2 * r), u1 = (cx + hc - (cx - r)) / (2 * r);
        ui.c.quad(t, {cx - hc, y0, 2 * hc, h + 0.35f}, u0, (float) i / rows, u1, (float) (i + 1) / rows, c);
    }
}
void iconDisc(Ui& ui, const Texture& t, float cx, float cy, float r, int alpha = 255) { iconDiscC(ui, t, cx, cy, r, withA(col::white, alpha)); }

void sprite(Ui& ui, const std::string& name, float x, float y, float size, int alpha = 255) {
    ui.c.image(ui.tex(name), Rect::centered(x, y, size, size), withA(col::white, alpha));
}

// Text by its baseline, at a size in px (the Android views' drawText).
void textAt(Ui& ui, const std::string& s, float x, float baseline, float sizePx, Color c, Align a = Align::CENTER) {
    if (sizePx < 4.5f || s.empty()) return;
    float top = baseline - ui.font.rise(sizePx);
    ui.c.text(ui.font, s, x, top, sizePx, c, a);
}

// The pointer over a pannable view: drag pans, a click without moving taps, the wheel zooms.
struct Pointer {
    bool down = false, moved = false;
    float px = 0, py = 0, lx = 0, ly = 0;
    double lastTap = -10; float tapX = 0, tapY = 0;
    // What happened this frame.
    float panX = 0, panY = 0, wheel = 0;
    bool tap = false, doubleTap = false;
    void update(Ui& ui, double now, const std::vector<Rect>& blocked) {
        panX = panY = wheel = 0; tap = doubleTap = false;
        auto isBlocked = [&](float x, float y) {
            if (ui.modalOpen() || ui.blocked_) return true;
            for (auto& r : blocked) if (r.has(x, y)) return true;
            return false;
        };
        if (ui.in.pressed && !isBlocked(ui.in.mx, ui.in.my)) { down = true; moved = false; px = lx = ui.in.mx; py = ly = ui.in.my; }
        if (down && ui.in.down) {
            if (std::hypot(ui.in.mx - px, ui.in.my - py) > ui.dp(5)) moved = true;
            if (moved) { panX = ui.in.mx - lx; panY = ui.in.my - ly; }
            lx = ui.in.mx; ly = ui.in.my;
        }
        if (down && ui.in.released) {
            if (!moved) {
                if (now - lastTap < 0.35 && std::hypot(ui.in.mx - tapX, ui.in.my - tapY) < ui.dp(12)) { doubleTap = true; lastTap = -10; }
                else { tap = true; lastTap = now; tapX = ui.in.mx; tapY = ui.in.my; }
            }
            down = false;
        }
        if (!ui.in.down && !ui.in.released) down = false;
        if (ui.in.wheel != 0 && !isBlocked(ui.in.mx, ui.in.my)) wheel = ui.in.wheel;
    }
};

// ------------------------------------------------------------------ all skills: the ring of trees

struct Node {
    std::string tree, category, name;
    int level = 0, cap = 0, branch = 0, tier = 0, xp = 0;
    bool unlocked = false;
    std::string tierName, why;        // why it's locked
    int treeMastery = 0, needs = 0;   // the tree's mastery, and what this skill asks of it (percent)
    bool isSpell = false;
    int slot = -1;
    bool mastered() const { return level >= cap; }
};
// One heading on the ring: a skill tree (an element's three lines, a weapon's or a craft's one).
struct Tree {
    std::string id, group;
    Color color;
    bool element = false;
    std::vector<std::vector<Node>> chains;
    int levels = 0, caps = 0, mastered = 0, nodes = 0, maxTier = 0;
    std::string next;   // the first skill that can take a point: lowest rank, first line ("" none)
};

const std::pair<const char*, uint32_t> kElements[] = {{"Fire", 0xFFE8572A}, {"Water", 0xFF3A8EE6}, {"Wind", 0xFF7FD1B9}, {"Earth", 0xFFB08A5A}};
const char* kWeapons[] = {"One-Handed", "Two-Handed", "Ranged", "Shield"};
const char* kUtility[] = {"Smithing", "Mining", "Herbalism", "Lock picking", "Sneak", "Cartographer", "Appraisal", "Athleticism", "Transfiguration",
                          "Support", "Summoning", "Enchanting", "Alteration"};
const char* kBranchNames[] = {"Offensive", "Defensive", "Passive"};
const char* kGroups[] = {"Magic", "Weapons", "Utility"};

std::string upper(std::string s) { std::transform(s.begin(), s.end(), s.begin(), ::toupper); return s; }
std::string lower(std::string s) { std::transform(s.begin(), s.end(), s.begin(), ::tolower); return s; }
Color shade(Color c, float k) { return rgb((int) (c.r * k), (int) (c.g * k), (int) (c.b * k), c.a); }
// A text size (px) shrunk until s fits maxW.
float fitPx(Ui& ui, const std::string& s, float px, float maxW) {
    float w = ui.font.width(s, px);
    return w > maxW && w > 0 ? px * maxW / w : px;
}
constexpr float kNodeR = 30;   // a skill's socket radius the stud sizes were drawn for

void spriteC(Ui& ui, const std::string& name, float x, float y, float size, Color c) { ui.c.image(ui.tex(name), Rect::centered(x, y, size, size), c); }
// ------------------------------------------------------------------ the title tree (TitleTreeView)

struct TSlot { int index; std::string trackId, label; int have, need; std::string next; int cat; bool branched; };
struct TCircle {
    int index; std::string fam; int parent, pslot; float x, y, ang; std::string name, rankName; int cat, rank; bool hasChild;
    std::vector<TSlot> slots;
    std::string title() const { return rankName + " " + name; }
};
struct TFamily { std::string id, name; int cat, at; };

constexpr float CR = 36, SR = 62, PR = 19, PAD = SR + 40;
const float kCatAngle[3] = {-90, 30, 150};
const Color kCatColor[3] = {rgb(127, 119, 221), rgb(216, 90, 48), rgb(29, 158, 117)};
const char* kCatName[3] = {"Magic", "Weapons", "Utility"};

float rad(float deg) { return deg * kPi / 180.0f; }

// ------------------------------------------------------------------ the screen

class Skills : public Screen {
public:
    Skills(int view, std::string tree) : openOnStart_(std::move(tree)) {
        mode_ = view == 1 ? Mode::WEB : view == 2 ? Mode::LIST : Mode::TITLES;
    }
    ~Skills() override { g_.free(); }
    const char* name() const override { return "skills"; }

    bool onBack(Shell& sh) override {
        if (asking_) { asking_ = false; return false; }   // STAY
        if (mode_ == Mode::LIST) { mode_ = Mode::WEB; refresh(sh); return false; }
        if (mode_ == Mode::WEB && open_ >= 0) { closeTree(); return false; }
        if (titleSide_ && mode_ == Mode::TITLES) { closeSide(); return false; }
        if (sh.r.draftPoints() > 0) { asking_ = true; return false; }
        return true;
    }

    void draw(Ui& ui, Shell& sh) override {
        g_.make();
        if (!loaded_ || (refreshIn_ -= sh.dt) <= 0) { refresh(sh); loaded_ = true; refreshIn_ = 1.0f; }
        W_ = (float) ui.width(); H_ = (float) ui.height();
        if (!openOnStart_.empty()) {   // a test mode's tree, opened at once (the ring turned to it underneath)
            for (int i = 0; i < (int) trees_.size(); i++)
                if (trees_[i].id == openOnStart_) { rot_ = (float) i; target_ = i; openTree(sh, i); zoom_ = 1; }
            openOnStart_.clear();
        }
        now_ = sh.time;
        ui.c.fill({0, 0, W_, H_}, Color::hex(0xFF0B0C11));
        ui.backdrop(1.0f);

        bool wasBlocked = ui.blocked_;
        if (asking_) ui.blocked_ = true;
        blocked_.clear();
        if (mode_ == Mode::LIST) drawList(ui, sh);
        else {
            if (mode_ == Mode::TITLES) drawTitleTree(ui); else drawAllSkills(ui, sh);
            drawHeader(ui, sh);
            if (closed_) return;
            if (mode_ == Mode::TITLES) drawTitleOverlay(ui, sh);
            // The pointer over the view (after the panels, so they take their own clicks).
            ptr_.update(ui, now_, blocked_);
            if (mode_ == Mode::TITLES) titleInput(ui); else ringInput(ui, sh);
        }
        ui.blocked_ = wasBlocked;
        if (asking_) drawAsk(ui, sh);
    }

private:
    enum class Mode { TITLES, WEB, LIST } mode_ = Mode::TITLES;
    std::string openOnStart_;
    Gfx g_;
    bool loaded_ = false, closed_ = false, asking_ = false;
    float refreshIn_ = 0, W_ = 0, H_ = 0;
    double now_ = 0;
    std::vector<Rect> blocked_;
    Pointer ptr_;
    std::string header_;
    int pending_ = 0;

    // --- all skills state
    std::vector<Tree> trees_;
    std::string selected_;
    float rot_ = 0;        // the ring's turn, in headings (runs past the ends: wrapped when drawn)
    int target_ = 0;       // where it's easing to
    int open_ = -1;        // the tree opened close up (-1: the ring)
    int shown_ = -1;       // the tree the close view draws (stays while it fades out)
    float zoom_ = 0;       // 0 the ring .. 1 the close view
    struct Card {
        std::string kind, status, sub, perks, cineSlot;
        bool ult = false, canQuick = false, onQuick = false, slots = false;
        int draft = 0, freeXp = 0;
    } card_;

    // --- title state
    std::vector<TCircle> circles_;
    std::vector<TFamily> families_;
    std::vector<std::string> earned_;
    std::map<int, std::string> nextRank_;
    std::map<int, int> rankBoost_;
    int points_ = 0, worn_ = -1, active_ = -1;
    bool hasPick_ = false; int pickC_ = 0, pickS_ = 0;   // the placeholder being chosen for; circle -1 = the first three
    bool titleSide_ = false;
    std::string titleMsg_;
    float tScale_ = 1, tPanX_ = 0, tPanY_ = 0;   // tScale_: px per tree unit
    bool userMoved_ = false;
    int bloomAt_ = -1; double bloomStart_ = -10;

    // --- list state
    std::vector<std::vector<std::string>> listRows_;

    // ================================================================ data

    void refresh(Shell& sh) {
        Renderer& r = sh.r;
        pending_ = r.draftPoints();
        header_ = r.getSkillTreeHeaderText();
        // the web
        auto equipped = r.getEquippedSpells();
        auto treeNodes = [&](const std::string& treeId, const std::string& category, bool element) {
            std::vector<Node> out;
            for (auto& line : r.getTreeInfo(treeId)) {
                auto p = split(line, '|');
                if (p.size() < 9) continue;
                Node n;
                n.tree = treeId; n.category = category; n.name = p[0];
                n.level = toI(p[1]); n.cap = toI(p[2]); n.branch = toI(p[3]); n.tier = toI(p[4]);
                n.xp = toI(p[6]); n.unlocked = p[7] == "1"; n.tierName = p[8];
                if (p.size() > 11) { n.why = p[9]; n.treeMastery = toI(p[10]); n.needs = toI(p[11]); }
                n.isSpell = element && (n.branch == 0 || (n.branch == 1 && n.tier == 0));
                auto it = std::find(equipped.begin(), equipped.end(), n.name);
                n.slot = it == equipped.end() ? -1 : (int) (it - equipped.begin());
                out.push_back(std::move(n));
            }
            return out;
        };
        trees_.clear();
        auto add = [&](const std::string& id, const std::string& group, Color color, bool element, std::vector<std::vector<Node>> chains) {
            Tree t{id, group, color, element, {}};
            for (auto& ch : chains) {
                if (ch.empty()) continue;
                std::sort(ch.begin(), ch.end(), [](const Node& x, const Node& y) { return x.tier < y.tier; });
                t.chains.push_back(std::move(ch));
            }
            for (auto& ch : t.chains)
                for (auto& n : ch) {
                    t.levels += std::min(n.level, n.cap); t.caps += n.cap; t.nodes++;
                    if (n.mastered()) t.mastered++;
                    t.maxTier = std::max(t.maxTier, n.tier);
                }
            // what's next: the lowest open skill not yet mastered, first line first
            int best = 1 << 30;
            for (auto& ch : t.chains)
                for (auto& n : ch)
                    if (n.unlocked && !n.mastered() && n.tier < best) { best = n.tier; t.next = n.name; }
            if (!t.chains.empty()) trees_.push_back(std::move(t));
        };
        for (auto& [tree, colour] : kElements) {
            std::map<int, std::vector<Node>> byBranch;
            for (auto& n : treeNodes(tree, tree, true)) byBranch[n.branch].push_back(n);
            std::vector<std::vector<Node>> chains;
            for (auto& [b, v] : byBranch) chains.push_back(v);
            add(tree, "Magic", Color::hex(colour), true, std::move(chains));
        }
        for (auto* t : kWeapons) add(t, "Weapons", Color::hex(0xFFC8CCD4), false, {treeNodes(t, "Weapons", false)});
        for (auto* t : kUtility) add(t, "Utility", Color::hex(0xFFE3B85C), false, {treeNodes(t, "Utility", false)});
        if (open_ >= (int) trees_.size()) open_ = -1;
        if (shown_ >= (int) trees_.size()) shown_ = -1;
        if (!findNode(selected_)) selected_.clear();
        makeCard(sh);
        refreshTitles(sh);
        // the list
        listRows_.clear();
        for (auto& row : r.getSkillsInfo()) listRows_.push_back(split(row, '|'));
    }

    const Node* findNode(const std::string& name) const {
        if (name.empty()) return nullptr;
        for (auto& t : trees_) for (auto& ch : t.chains) for (auto& n : ch) if (n.name == name) return &n;
        return nullptr;
    }

    void makeCard(Shell& sh) {
        const Node* n = findNode(selected_);
        card_ = Card();
        if (!n) return;
        Renderer& r = sh.r;
        bool element = false;
        for (auto& e : kElements) if (n->category == e.first) element = true;
        card_.kind = element ? n->tree + " \xC2\xB7 " + kBranchNames[std::clamp(n->branch, 0, 2)] : n->tree;
        card_.status = !n->unlocked ? (n->why.empty() ? std::string("Locked") : n->why)
                     : n->mastered() ? "Mastered" : "Level " + std::to_string(n->level) + " / " + std::to_string(n->cap);
        std::string spell = n->isSpell ? (n->slot >= 0 ? "  \xC2\xB7  Spell, in " + slotLabel(n->slot) : "  \xC2\xB7  Spell") : "";
        card_.sub = card_.kind + " \xC2\xB7 " + n->tierName + "  \xC2\xB7  " + card_.status + spell;
        // A utility rank (UtilityPerks.h): the techniques and perks it gives, and the level each comes at.
        std::string perks;
        if (n->category == "Utility" || n->tree == "Smithing" || n->tree == "Mining") {
            for (auto& row : r.getSmithPerks()) {
                auto p = split(row, '|');
                if (p.size() < 5 || p[0] != n->name) continue;
                std::string text = p[3];
                if (text.rfind("Technique. ", 0) == 0) text = text.substr(11);
                if (!perks.empty()) perks += "\n";
                perks += (p[4] == "1" ? "* " : "") + (p[1] == "1" ? std::string("On reaching") : "Lv " + p[1]) + "  " + p[2] + ": " + text;
            }
        }
        // A weapon rank: the cinematic skill its 5th level opens (CinematicSkills.h).
        std::string cineLine;
        if (n->category == "Weapons") {
            auto c = split(r.cinematicFor(n->name), '|');
            if (c.size() >= 5) {
                if (c[1] == "0" && c[3] == "1") card_.cineSlot = c[0];
                std::string how = c[1] == "1" ? "strikes from the attack button" : "goes on a skill button";
                if (c[2] != "1") cineLine = "Cinematic skill at level 5: " + c[0] + " (still to come)";
                else if (c[3] == "1") cineLine = "* Cinematic skill: " + c[0] + ", " + how + ". " + c[4] +
                                                 (card_.cineSlot.empty() ? "" : "\nPick a slot below to put it on a skill button.");
                else cineLine = "At level 5: " + c[0] + ", a cinematic skill that " + how + ". " + c[4];
            }
        }
        card_.perks = perks.empty() ? cineLine : cineLine.empty() ? perks : perks + "\n" + cineLine;
        card_.slots = (n->isSpell && n->unlocked) || !card_.cineSlot.empty();
        card_.ult = r.isUltimate(card_.cineSlot.empty() ? n->name : card_.cineSlot);
        // First-level attack spells only (Character::setQuickSpell): branch 0, tier 0 of an element's tree.
        card_.canQuick = n->isSpell && n->unlocked && n->branch == 0 && n->tier == 0;
        card_.onQuick = card_.canQuick && r.getQuickChoice() == n->name;
        card_.draft = r.draftCount(n->name);
        card_.freeXp = r.freeXp();
    }

    void refreshTitles(Shell& sh) {
        circles_.clear(); families_.clear(); earned_.clear(); nextRank_.clear(); rankBoost_.clear();
        points_ = 0; worn_ = -1;
        for (auto& row : sh.r.getTitleTree()) {
            auto r = split(row, '|');
            if (r.empty()) continue;
            if (r[0] == "S") { points_ = toI(at(r, 1)); worn_ = toI(at(r, 2), -1); }
            else if (r[0] == "C" && r.size() >= 13) {
                int i = toI(r[1]);
                circles_.push_back({i, r[2], toI(r[3]), toI(r[4]), toF(r[5]), toF(r[6]), toF(r[7]), r[8], r[9], toI(r[10]), toI(r[11]), r[12] == "1", {}});
                nextRank_[i] = at(r, 13);
                rankBoost_[i] = toI(at(r, 14));
            } else if (r[0] == "T" && r.size() >= 10) {
                int c = toI(r[1]);
                if (c >= 0 && c < (int) circles_.size())
                    circles_[c].slots.push_back({toI(r[2]), r[3], r[4], toI(r[5]), toI(r[6]), r[7], std::clamp(toI(r[8]), 0, 2), r[9] == "1"});
            } else if (r[0] == "F" && r.size() >= 5) families_.push_back({r[1], r[2], std::clamp(toI(r[3]), 0, 2), toI(r[4])});
            else if (r[0] == "E") earned_.push_back(at(r, 1));
        }
        if (active_ >= (int) circles_.size()) active_ = (int) circles_.size() - 1;
        if (active_ < 0 && !circles_.empty()) active_ = (int) circles_.size() - 1;
    }

    // ================================================================ the header bar

    void drawHeader(Ui& ui, Shell& sh) {
        Rect bar{ui.dp(10), ui.dp(10), W_ - ui.dp(20), ui.dp(58)};
        blocked_.push_back(bar);
        ui.panel(bar, "ui_title_plaque");
        bool titles = mode_ == Mode::TITLES;
        float tx = bar.x + ui.dp(44);   // clear of the plaque's scrollwork
        bool close = !titles && open_ >= 0 && open_ < (int) trees_.size();
        std::string heading = titles ? "TITLES" : close ? upper(trees_[open_].id) : "ALL SKILLS";
        float tw = ui.textShadow(heading, tx, bar.cy() - ui.lineH(20) * 0.45f, 20, col::gold);
        float bh = ui.dp(40), by = bar.cy() - bh * 0.5f, x = bar.right() - ui.dp(16);
        auto place = [&](float w) { x -= w; Rect r{x, by, w, bh}; x -= ui.dp(8); return r; };
        place(ui.dp(Ui::kBackW));
        Rect listR = place(ui.dp(76)), toggleR = place(ui.dp(124));
        Rect commitR = pending_ > 0 ? place(ui.dp(110)) : Rect{};
        // the points: "Level · XP · points" (the web) or "n skill points" (the titles), and the draft
        std::string pts = titles ? std::to_string(points_) + " skill point" + (points_ == 1 ? "" : "s") : header_;
        if (pending_ > 0) pts += "  \xC2\xB7  " + std::to_string(pending_) + " not committed";
        float px = tx + tw + ui.dp(16), pw = x - px;
        auto lines = ui.font.wrap(pts, ui.dp(11), pw);
        if (lines.size() > 2) lines.resize(2);
        float ly = bar.cy() - lines.size() * ui.lineH(11) * 0.5f;
        for (auto& l : lines) { ui.text(l, px, ly, 11, col::text); ly += ui.lineH(11); }

        if (pending_ > 0 && ui.button(commitR, "COMMIT", ButtonStyle{"ui_button_gold_small", "ui_button_gold_small_pressed", col::text, 14})) {
            sh.r.commitPoints(); refresh(sh);
        }
        if (ui.button(toggleR, titles ? "ALL SKILLS" : "TITLES")) {
            mode_ = titles ? Mode::WEB : Mode::TITLES;
            if (mode_ == Mode::WEB) titleSide_ = false;
            refresh(sh);
        }
        if (ui.button(listR, "LIST")) { mode_ = Mode::LIST; refresh(sh); }
        if (ui.backButton({bar.x, bar.y, bar.w - ui.dp(8), bar.h})) { if (close) closeTree(); else leave(sh); }   // one step: a tree to the ring, the ring out
    }

    void leave(Shell& sh) {
        if (sh.r.draftPoints() > 0) { asking_ = true; return; }
        closed_ = true;
        sh.pop();
    }

    // askPoints: leaving the menus with points spent but not committed - keep or undo.
    void drawAsk(Ui& ui, Shell& sh) {
        ui.dim(Color{0, 0, 0, 150});
        int n = sh.r.draftPoints();
        std::string body = "You spent " + std::to_string(n) + " point" + (n == 1 ? "" : "s") + " without committing.";
        float w = std::min(W_ - ui.dp(40), ui.dp(480));
        Rect p = Rect::centered(W_ * 0.5f, H_ * 0.5f, w, ui.dp(170));
        ui.panel(p);
        ui.text("Keep your points?", p.cx(), p.y + ui.dp(24), 18, col::gold, Align::CENTER);
        ui.textBox(body, {p.x + ui.dp(30), p.y + ui.dp(60), p.w - ui.dp(60), 0}, 14, col::text, Align::CENTER);
        float bw = ui.dp(124), bh = ui.dp(40), by = p.bottom() - bh - ui.dp(22), gap = ui.dp(10);
        float x0 = p.cx() - (3 * bw + 2 * gap) * 0.5f;
        if (ui.button({x0, by, bw, bh}, "STAY")) { asking_ = false; return; }
        if (ui.button({x0 + bw + gap, by, bw, bh}, "UNDO")) { sh.r.revertPoints(); asking_ = false; closed_ = true; sh.pop(); return; }
        if (ui.button({x0 + 2 * (bw + gap), by, bw, bh}, "COMMIT", goldButton()) || ui.in.enter) {
            sh.r.commitPoints(); asking_ = false; closed_ = true; sh.pop(); return;
        }
    }

    // ================================================================ all skills: the ring
    //
    // Every tree is a heading on a slowly turning ring, about five in sight: the one in front large and lit, the
    // others smaller and darker towards the sides. Turn it with the arrows, the wheel, a drag or the side
    // headings; click the front one (or Enter) and it opens up close: that tree's lines bottom to top, and a
    // panel for the chosen skill with what it gives and what comes after it.

    int wrapIdx(int i) const { int n = std::max(1, (int) trees_.size()); return ((i % n) + n) % n; }
    int frontIdx() const { return wrapIdx((int) std::lround(rot_)); }
    float ringStep() const { return rad(31); }
    float ringR() const { return W_ * 0.47f; }
    static float smooth(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3 - 2 * t); }

    // Turn the ring so tree i comes to the front the short way round.
    void turnTo(int i) {
        int n = (int) trees_.size();
        if (!n) return;
        int d = wrapIdx(i - target_);
        if (d > n / 2) d -= n;
        target_ += d;
    }

    void openTree(Shell& sh, int i) {
        if (i < 0 || i >= (int) trees_.size()) return;
        open_ = shown_ = i;
        turnTo(i);
        const Tree& t = trees_[i];
        selected_ = !t.next.empty() ? t.next : !t.chains.empty() && !t.chains[0].empty() ? t.chains[0][0].name : "";
        makeCard(sh);
    }
    void closeTree() { open_ = -1; selected_.clear(); }

    void drawAllSkills(Ui& ui, Shell& sh) {
        if (trees_.empty()) return;
        // The ring eases to where it's turned (not while it's being dragged); the close view zooms in and out.
        bool dragging = ptr_.down && ptr_.moved && open_ < 0;
        if (!dragging) rot_ += (target_ - rot_) * std::min(1.0f, sh.dt * 11.0f);
        zoom_ = std::clamp(zoom_ + (open_ >= 0 ? 1 : -1) * sh.dt / 0.32f, 0.0f, 1.0f);
        float e = smooth(zoom_), base = ui.c.fade;
        if (e < 0.999f) { ui.c.fade = base * (1 - e); drawRing(ui, sh, e); }
        if (e > 0.001f && shown_ >= 0 && shown_ < (int) trees_.size()) { ui.c.fade = base * e; drawTree(ui, sh, e); }
        ui.c.fade = base;
    }

    struct RingHit { Rect r; int i; float d; };
    std::vector<RingHit> ringHits_;

    void drawRing(Ui& ui, Shell& sh, float e) {
        int n = (int) trees_.size();
        bool live = open_ < 0;
        float top = ui.dp(76), bottom = H_ - ui.dp(62);
        float cx = W_ * 0.5f, cy = (top + bottom) * 0.5f;
        float cardH = std::min({bottom - top - ui.dp(14), ui.dp(440), W_ * 0.25f / 0.64f});
        float cardW = cardH * 0.64f;
        float R = ringR() * (1 + e * 0.9f), step = ringStep();
        // A faint floor ellipse the headings stand on.
        auto floor = Gfx::arc(0, 0, 100, 0, 2 * kPi);
        for (auto& p : floor) { p.first = cx + p.first * 0.01f * R * 1.02f; p.second = cy + cardH * 0.5f + p.second * 0.01f * ui.dp(16); }
        g_.wire(ui, floor, std::max(1.5f, ui.dp(1.2f)), Gfx::Metal::GOLD, 70);
        // Back to front.
        struct Item { int i; float d, z; };
        std::vector<Item> items;
        for (int i = 0; i < n; i++) {
            float d = std::fmod((float) i - rot_, (float) n);
            if (d < -n * 0.5f) d += n;
            if (d >= n * 0.5f) d -= n;
            if (std::fabs(d) > 2.8f) continue;
            items.push_back({i, d, std::cos(d * step)});
        }
        std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.z < b.z; });
        ringHits_.clear();
        float base = ui.c.fade;
        for (auto& it : items) {
            float a = it.d * step, ad = std::fabs(it.d);
            float k = 0.52f + 0.48f * it.z;
            bool front = ad < 0.5f;
            if (front) k *= 1 + e * 0.35f;
            float alpha = std::clamp((2.8f - ad) / 0.8f, 0.0f, 1.0f);
            float light = std::clamp(1.0f - ad * 0.28f, 0.35f, 1.0f);
            Rect r = Rect::centered(cx + std::sin(a) * R, cy - (1 - it.z) * ui.dp(22) + (1 - k) * cardH * 0.18f, cardW * k, cardH * k);
            ui.c.fade = base * alpha;
            drawHeading(ui, trees_[it.i], r, light, front);
            if (alpha > 0.4f) ringHits_.push_back({r, it.i, it.d});
        }
        ui.c.fade = base;

        // The groups along the bottom: the front heading's lit; click one to turn to its first tree.
        int fg = 0;
        for (int g = 0; g < 3; g++) if (trees_[frontIdx()].group == kGroups[g]) fg = g;
        float tw = ui.dp(118), th = ui.dp(32), gap = ui.dp(8), tx = cx - (3 * tw + 2 * gap) * 0.5f, ty = H_ - ui.dp(58);
        for (int g = 0; g < 3; g++) {
            Rect tr{tx + g * (tw + gap), ty, tw, th};
            blocked_.push_back(tr);
            if (ui.tab(tr, upper(kGroups[g]), g == fg) && live)
                for (int i = 0; i < n; i++) if (trees_[i].group == kGroups[g]) { turnTo(i); break; }
        }
        // Turn one either way, beside the groups.
        float aw = ui.dp(58);
        Rect leftA{tx - gap * 2 - aw, ty, aw, th}, rightA{tx + 3 * tw + 4 * gap, ty, aw, th};
        blocked_.push_back(leftA); blocked_.push_back(rightA);
        if (ui.button(leftA, "<", ButtonStyle{"ui_tab", "ui_tab_pressed", col::goldLight, 18}) && live) target_--;
        if (ui.button(rightA, ">", ButtonStyle{"ui_tab", "ui_tab_pressed", col::goldLight, 18}) && live) target_++;
        ui.textShadow("Arrow keys, the wheel or a drag turn it  \xC2\xB7  click the front tree to open it", cx, H_ - ui.dp(20), 10,
                      col::textDim, Align::CENTER);
        (void) sh;
    }

    // A heading: the tree's emblem, its name, a little constellation of its skills, how far along it is and what's next.
    void drawHeading(Ui& ui, const Tree& t, Rect r, float light, bool front) {
        float u = r.h / 440.0f;   // the card is designed 440 high
        Color tint = shade(col::white, light);
        if (front) g_.glowAt(ui, r.cx(), r.cy(), r.w * 0.85f, t.color, 70);
        ui.c.nine(ui.nine(front ? "ui_box_lit" : "ui_panel_frame"), r, std::min(ui.s * 0.5f, r.h / 300.0f), tint);
        float cx = r.cx(), y = r.y + 34 * u;
        // the group, in the tree's colour
        textAt(ui, upper(t.group), cx, y + 12 * u, 13 * u, shade(lighter(t.color, 30), light));
        y += 22 * u;
        // the emblem in its socket, the tree's light behind it
        float er = r.w * 0.21f, ey = y + er;
        bool done = t.caps > 0 && t.levels >= t.caps;
        g_.glowAt(ui, cx, ey, er * 1.55f, t.color, (int) ((front ? 190 : 120) * light));
        spriteC(ui, done ? "ui_badge_lit" : "ui_socket_ring", cx, ey, er * 2.1f, tint);
        const Texture* icon = &treeIcon(ui, t);
        if (icon->ok()) iconDiscC(ui, *icon, cx, ey, er * 0.78f, tint);
        y = ey + er + 18 * u;
        // the name
        std::string name = upper(t.id);
        float np = fitPx(ui, name, 30 * u, r.w - 44 * u);
        textAt(ui, name, cx, y + np * 0.75f, np, shade(col::goldLight, light));
        y += 38 * u;
        // the constellation: a column per line, a star per skill, bottom to top
        float boxH = 84 * u, boxW = r.w - 70 * u;
        int nc = (int) t.chains.size();
        float rows = (float) std::max(1, t.maxTier);
        for (int c = 0; c < nc; c++) {
            float x = r.x + 35 * u + boxW * (c + 0.5f) / nc;
            auto pos = [&](const Node& nd) { return y + boxH - boxH * nd.tier / rows; };
            for (size_t i = 1; i < t.chains[c].size(); i++)
                g_.seg(ui, x, pos(t.chains[c][i - 1]), x, pos(t.chains[c][i]), std::max(1.0f, 2.2f * u),
                       withA(t.chains[c][i].level > 0 ? shade(t.color, light) : shade(rgb(120, 124, 136), light), 200), false);
            for (auto& nd : t.chains[c]) {
                // a star for each skill begun; it shines once it's at 5 (the next one open) or mastered
                bool lit = nd.level > 0, shines = nd.level >= 5 || nd.mastered();
                if (shines) g_.glowAt(ui, x, pos(nd), (nd.mastered() ? 15 : 11) * u, t.color, (int) (220 * light));
                spriteC(ui, lit ? "ui_star" : "ui_star_empty", x, pos(nd), (shines ? 18 : lit ? 13 : 12) * u, withA(tint, shines ? 255 : lit ? 150 : 140));
            }
        }
        y += boxH + 20 * u;
        // how far along
        float frac = t.caps > 0 ? (float) t.levels / t.caps : 0;
        Rect bar{r.x + 34 * u, y, r.w - 68 * u, 9 * u};
        ui.c.fill(bar, rgb(10, 10, 14, 200));
        ui.c.fill({bar.x, bar.y, bar.w * frac, bar.h}, shade(t.color, light));
        ui.c.fill({bar.x, bar.y, bar.w * frac, bar.h * 0.35f}, withA(lighter(t.color, 70), 120));
        y += 26 * u;
        std::string prog = std::to_string(t.levels) + " / " + std::to_string(t.caps) + " points  \xC2\xB7  " + std::to_string(t.mastered) + " of " +
                           std::to_string(t.nodes) + " mastered";
        float pp = fitPx(ui, prog, 15 * u, r.w - 50 * u);
        textAt(ui, prog, cx, y + pp * 0.4f, pp, shade(col::text, light));
        y += 26 * u;
        std::string next = done ? "Mastered" : !t.next.empty() ? "Next: " + t.next : "Locked";
        float xp = fitPx(ui, next, 16 * u, r.w - 50 * u);
        textAt(ui, next, cx, y + xp * 0.4f, xp, shade(done ? col::gold : col::goldLight, light));
        if (front) {
            float p = 0.6f + 0.4f * pulse();
            textAt(ui, "CLICK TO OPEN", cx, r.bottom() - 22 * u, 13 * u, withA(col::gold, (int) (255 * p)));
        }
    }

    const Texture& treeIcon(Ui& ui, const Tree& t) {
        if (t.element) return ui.tex("icons/skills/element_" + lower(t.id) + ".png");
        if (!t.chains.empty() && !t.chains[0].empty()) {
            const Texture& f = skillIcon(ui, t.chains[0][0].name);
            if (f.ok()) return f;
        }
        return ui.tex(t.group == "Weapons" ? "icon_sword" : "ui_anvil");
    }

    void ringInput(Ui& ui, Shell& sh) {
        if (asking_ || open_ >= 0 || zoom_ > 0.5f || trees_.empty()) return;
        ui.navSkipX = true;   // the arrows turn the ring
        if (ui.in.left) target_--;
        if (ui.in.right) target_++;
        if (ptr_.wheel != 0) target_ += ptr_.wheel > 0 ? -1 : 1;
        if (ptr_.panX != 0) {
            rot_ -= ptr_.panX / (ringR() * std::sin(ringStep()));
            target_ = (int) std::lround(rot_);
        }
        if (ui.in.enter && !ui.navShown()) { openTree(sh, frontIdx()); return; }
        if (ptr_.tap)
            for (auto it = ringHits_.rbegin(); it != ringHits_.rend(); ++it)   // the nearest heading under the pointer
                if (it->r.has(ui.in.mx, ui.in.my)) {
                    if (std::fabs(it->d) < 0.5f) openTree(sh, it->i);
                    else turnTo(it->i);
                    break;
                }
    }

    // ================================================================ all skills: one tree, close up

    void drawTree(Ui& ui, Shell& sh, float e) {
        const Tree& t = trees_[shown_];
        bool live = open_ >= 0;
        float top = ui.dp(76), pad = ui.dp(10), slide = (1 - e) * ui.dp(30);
        Rect left{pad, top + slide, W_ * 0.57f - pad * 1.5f, H_ - top - pad};
        Rect right{left.right() + pad, top + slide, W_ - left.right() - 2 * pad, left.h};
        blocked_.push_back(left); blocked_.push_back(right);
        ui.panel(left, "ui_panel_frame");
        Rect in = ui.content(left);

        // The tree's title: its emblem, name, group and progress.
        float er = ui.dp(20), ex = in.x + er + ui.dp(2), ey = in.y + er;
        g_.glowAt(ui, ex, ey, er * 1.6f, t.color, 170);
        sprite(ui, "ui_socket_ring", ex, ey, er * 2.1f);
        const Texture& icon = treeIcon(ui, t);
        if (icon.ok()) iconDisc(ui, icon, ex, ey, er * 0.78f);
        float nx = ex + er + ui.dp(10);
        ui.text(upper(t.id), nx, in.y + ui.dp(1), 17, col::goldLight);
        ui.text(t.group + "  \xC2\xB7  " + std::to_string(t.levels) + " / " + std::to_string(t.caps) + " points  \xC2\xB7  " +
                    std::to_string(t.mastered) + " of " + std::to_string(t.nodes) + " mastered" +
                    (t.group == "Utility" || t.chains.empty() || t.chains[0].empty() ? "" : "  \xC2\xB7  tree mastery " + std::to_string(t.chains[0][0].treeMastery) + "%"),
                nx, in.y + ui.dp(1) + ui.lineH(17), 10, col::textDim);

        // The lines: a column each, rank 1 at the bottom, rising.
        float gy0 = in.y + er * 2 + ui.dp(10), gy1 = in.bottom() - ui.dp(2);
        int nc = std::max(1, (int) t.chains.size());
        float colW = in.w / nc;
        if (t.chains.size() > 1) {
            for (int c = 0; c < nc; c++) {
                int b = t.chains[c].empty() ? c : std::clamp(t.chains[c][0].branch, 0, 2);
                ui.text(upper(kBranchNames[b]), in.x + colW * (c + 0.5f), gy0, 10, withA(lighter(t.color, 40), 255), Align::CENTER);
            }
            gy0 += ui.lineH(10) + ui.dp(4);
        }
        int rows = t.maxTier + 1;
        float rowH = (gy1 - gy0) / rows;
        float r = std::min({ui.dp(22), rowH * 0.38f, colW * 0.17f});
        auto nodeXY = [&](int c, const Node& n) {
            float colX = in.x + colW * c;
            float x = t.chains.size() > 1 ? colX + std::max(r + ui.dp(8), colW * 0.2f) : colX + colW * 0.36f;
            float y = gy1 - rowH * (n.tier + 0.5f);
            return std::make_pair(x, y);
        };
        // the wires first, under the sockets
        for (int c = 0; c < (int) t.chains.size(); c++) {
            auto& ch = t.chains[c];
            for (size_t i = 1; i < ch.size(); i++) {
                auto [x0, y0] = nodeXY(c, ch[i - 1]);
                auto [x1, y1] = nodeXY(c, ch[i]);
                spoke(ui, x0, y0 - r, x1, y1 + r, t.color, ch[i].unlocked, r / 30.0f);
            }
        }
        std::string pick;
        float pl = pulse();
        for (int c = 0; c < (int) t.chains.size(); c++)
            for (auto& n : t.chains[c]) {
                auto [x, y] = nodeXY(c, n);
                // the skill that can take a point next breathes in the tree's colour
                if (n.name == t.next && n.name != selected_) g_.glowAt(ui, x, y, r * (1.5f + 0.25f * pl), t.color, (int) (90 + 110 * pl));
                drawNode(ui, n, t.color, x, y, r, lower(t.id));
                // its name and level beside it
                float tx = x + r + ui.dp(7), tw = in.x + colW * (c + 1) - ui.dp(4) - tx;
                if (t.chains.size() == 1) tw = std::min(tw, ui.dp(220));
                Color nameC = n.name == selected_ ? col::gold : n.unlocked ? col::goldLight : Color::hex(0xFF8F8A80);
                auto lines = ui.font.wrap(n.name, ui.dp(10.5f), tw);
                if (lines.size() > 2) lines.resize(2);
                float lh = ui.lineH(10.5f), ty = y - (lines.size() * lh + ui.lineH(9)) * 0.5f;
                for (auto& l : lines) { ui.text(l, tx, ty, 10.5f, nameC); ty += lh; }
                std::string lv = n.mastered() ? "Mastered" : !n.unlocked ? (n.needs > n.treeMastery ? "Needs " + std::to_string(n.needs) + "%" : std::string("Locked")) : "Lv " + std::to_string(n.level) + " / " + std::to_string(n.cap);
                std::string full = lv + "  \xC2\xB7  " + n.tierName;
                ui.text(ui.textWidth(full, 9) <= tw ? full : lv, tx, ty, 9, n.mastered() ? col::gold : col::textDim);
                Rect hit{x - r, y - std::max(r, rowH * 0.45f), (tx + tw) - (x - r), 2 * std::max(r, rowH * 0.45f)};
                if (live && ui.clicked(hit)) pick = n.name;
            }
        if (!pick.empty() && pick != selected_) { selected_ = pick; selectPending_ = true; }

        drawDetail(ui, sh, right, live);
    }

    // A line between two skills: gold wire with the tree's colour inlaid once the upper one is open; locked, steel.
    void spoke(Ui& ui, float x0, float y0, float x1, float y1, Color c, bool unlocked, float s) {
        float w = std::max(2.5f, (unlocked ? 4.5f : 3.0f) * s);
        g_.line(ui, x0, y0, x1, y1, w, unlocked ? Gfx::Metal::GOLD : Gfx::Metal::STEEL, unlocked ? 255 : 200);
        if (unlocked) g_.enamel(ui, {{x0, y0}, {x1, y1}}, c, w * 0.38f, 230);
    }

    const Texture& skillIcon(Ui& ui, const std::string& name) {
        const Texture& t = ui.tex("icons/skills/" + slug(name) + ".png");
        if (t.ok() || name.rfind("Legendary ", 0) != 0) return t;
        // The Legendary ranks have no pictures of their own yet: the Grand Master's stands in.
        return ui.tex("icons/skills/" + slug("Grand Master " + name.substr(10)) + ".png");
    }

    void drawNode(Ui& ui, const Node& n, Color color, float x, float y, float r, const std::string& element) {
        float s = r / kNodeR;
        // The chosen node: a light in its tree's colour behind it.
        if (n.name == selected_) g_.glowAt(ui, x, y, r * 1.7f, color, 240);
        // A mastered node sits in the lit gold socket.
        sprite(ui, n.mastered() ? "ui_badge_lit" : "ui_socket_ring", x, y, 2 * r, n.unlocked ? 255 : 120);
        // No picture of its own: its element's (or the dim engraved star), never letters.
        const Texture* icon = &skillIcon(ui, n.name);
        if (!icon->ok()) icon = &ui.tex("icons/skills/element_" + element + ".png");
        if (icon->ok()) iconDisc(ui, *icon, x, y, r * 0.74f, n.unlocked ? 255 : 90);
        else sprite(ui, "hud_slot_empty", x, y, r * 1.48f, n.unlocked ? 255 : 90);
        if (n.slot >= 0) {
            // Which button it's on, struck into a gold stud (a spell slot 1-4; U1, U2 on a steel stud).
            float bx = x + r * 0.72f, by = y - r * 0.72f;
            bool ult = n.slot >= 4;
            sprite(ui, ult ? "ui_stud_steel" : "ui_stud_gold", bx, by, (ult ? 29.0f : 25.0f) * s);
            std::string label = ult ? "U" + std::to_string(n.slot - 3) : std::to_string(n.slot + 1);
            float ts = (ult ? 9.5f : 12.0f) * s, base = by + ts * 0.36f;
            textAt(ui, label, bx, base + 0.9f * s, ts, ult ? rgb(230, 236, 245, 170) : rgb(255, 240, 190, 170));
            textAt(ui, label, bx, base, ts, Color::hex(0xFF1B1B24));
        }
    }

    bool selectPending_ = false;

    // The chosen skill (skill_web_card, stood on end): invest, take back, free XP, equip, quick attack; what it
    // gives; and what comes after it in its line.
    void drawDetail(Ui& ui, Shell& sh, Rect panel, bool live) {
        if (selectPending_ && live) { selectPending_ = false; makeCard(sh); }
        ui.panel(panel, "ui_panel_frame");
        Rect in = ui.content(panel);
        const Node* n = findNode(selected_);
        if (!n) { ui.textBox("Click a skill to see it here.", in, 12, col::textDim, Align::CENTER); return; }
        bool wasBlocked = ui.blocked_;
        if (!live) ui.blocked_ = true;   // fading out: drawn, not pressed

        // The picture, the name and what it is.
        Rect iconR{in.x, in.y, ui.dp(52), ui.dp(52)};
        sprite(ui, n->mastered() ? "ui_badge_lit" : "ui_socket_ring", iconR.cx(), iconR.cy(), iconR.w);
        const Texture& icon = skillIcon(ui, n->name);
        if (icon.ok()) iconDisc(ui, icon, iconR.cx(), iconR.cy(), iconR.w * 0.36f);
        float textX = iconR.right() + ui.dp(10), textW = in.right() - textX;
        float ty = in.y;
        for (auto& l : ui.font.wrap(n->name, ui.dp(15), textW)) { ui.text(l, textX, ty, 15, col::goldLight); ty += ui.lineH(15); }
        auto subLines = ui.font.wrap(card_.sub, ui.dp(10), textW);
        if (subLines.size() > 3) subLines.resize(3);
        for (auto& l : subLines) { ui.text(l, textX, ty, 10, col::textDim); ty += ui.lineH(10); }
        float y = std::max(iconR.bottom(), ty) + ui.dp(6);
        ui.bar({in.x, y, in.w, ui.dp(7)}, n->xp / 100.0f, Color::hex(0xFF2F6FD8));
        y += ui.dp(14);

        // INVEST, take a point back, free XP.
        float bh = ui.dp(38);
        Rect investR{in.right() - ui.dp(100), y, ui.dp(100), bh};
        Rect refundR{investR.x - ui.dp(8) - bh, y, bh, bh};
        Rect freeR{refundR.x - ui.dp(8) - ui.dp(86), y, ui.dp(86), bh};
        if (card_.freeXp > 0) {
            bool ok = n->unlocked && !n->mastered();
            if (ui.button(freeR, "FREE XP", ButtonStyle{"ui_button_steel", "ui_button_steel_pressed", col::goldLight, 12}, ok)) {
                if (!sh.r.spendFreeXp(n->name)) sh.toast("No free XP to pour in, or this skill can't take it yet");
                ui.blocked_ = wasBlocked; refresh(sh); return;
            }
        }
        {   // take a point back: the steel button with the gold minus
            bool ok = card_.draft > 0;
            bool held = ok && ui.in.down && refundR.has(ui.in.mx, ui.in.my);
            ui.panel(refundR, held ? "ui_button_steel_pressed" : "ui_button_steel", ok ? col::white : Color{255, 255, 255, 90});
            ui.c.imageFit(ui.tex("ui_minus"), Rect::centered(refundR.cx(), refundR.cy(), ui.dp(16), ui.dp(16)), ok ? col::white : Color{255, 255, 255, 90});
            if (ui.clicked(refundR)) {
                if (!sh.r.refundSkillPoint(n->name))
                    sh.toast(std::string("Only points spent since your last commit can be taken back") +
                             (card_.draft > 0 ? " - and not while a later skill stands on this one" : ""));
                ui.blocked_ = wasBlocked; refresh(sh); return;
            }
        }
        if (ui.button(investR, "INVEST", ButtonStyle{"ui_button_gold_small", "ui_button_gold_small_pressed", col::text, 14}, n->unlocked && !n->mastered())) {
            sh.r.investSkillPoint(n->name);
            ui.blocked_ = wasBlocked; refresh(sh); return;
        }
        y += bh + ui.dp(8);

        // Equip to a button (spells, and a weapon rank's cinematic skill); the quick attack on its own row.
        if (card_.slots) {
            ui.text("EQUIP TO", in.x, y + ui.dp(17) - ui.lineH(10) * 0.45f, 10, col::textDim);
            float sx = in.x + ui.textWidth("EQUIP TO", 10) + ui.dp(6), sz = ui.dp(34);
            for (int i = card_.ult ? 4 : 0; i < (card_.ult ? 6 : 4); i++) {
                Rect b{sx, y, sz, sz};
                bool held = ui.in.down && b.has(ui.in.mx, ui.in.my);
                bool here = n->slot == i;   // it's on this button now: lit, gold, a stud at its foot
                if (here) ui.c.image(ui.glow(), Rect::centered(b.cx(), b.cy(), sz * 1.7f, sz * 1.7f), Color{255, 200, 100, 255}.alpha(0.75f));
                ui.c.imageFit(ui.tex(card_.ult || here ? (held ? "ui_action_button_pressed" : "ui_action_button") : (held ? "ui_socket_ring_pressed" : "ui_socket_ring")), b,
                              ui.hovered(b) ? Color{255, 245, 225, 255} : col::white);
                std::string lab = i >= 4 ? "U" + std::to_string(i - 3) : std::to_string(i + 1);
                ui.textShadow(lab, b.cx(), b.cy() - ui.lineH(11) * 0.45f, 11, here ? col::white : col::goldLight, Align::CENTER);
                if (here) ui.c.imageFit(ui.tex("ui_check"), Rect::centered(b.right() - ui.dp(4), b.y + ui.dp(5), ui.dp(13), ui.dp(13)));
                if (ui.clicked(b)) { ui.blocked_ = wasBlocked; equip(sh, *n, i); return; }
                sx += sz + ui.dp(5);
            }
            y += sz + ui.dp(6);
            if (card_.canQuick) {
                Rect q{in.x, y, sz, sz};
                bool held = ui.in.down && q.has(ui.in.mx, ui.in.my);
                ui.c.imageFit(ui.tex(card_.onQuick ? (held ? "ui_action_button_pressed" : "ui_action_button") : (held ? "ui_socket_ring_pressed" : "ui_socket_ring")), q,
                              ui.hovered(q) ? Color{255, 245, 225, 255} : col::white);
                ui.c.imageFit(ui.tex("act_attack"), q.inset(ui.dp(6)));
                std::string lab = card_.onQuick ? "ON QUICK ATTACK (click to remove)" : "QUICK ATTACK";
                ui.text(lab, q.right() + ui.dp(6), q.cy() - ui.lineH(10) * 0.45f, 10, col::textDim);
                if (ui.clicked(q)) { ui.blocked_ = wasBlocked; quick(sh, *n); return; }
                y += sz + ui.dp(6);
            }
        }

        // What it gives, then what comes after it in its line: scrolled if it runs long.
        const Tree* t = nullptr;
        for (auto& tr : trees_) if (tr.id == n->tree) t = &tr;
        std::vector<const Node*> after;
        if (t)
            for (auto& ch : t->chains)
                for (auto& m : ch)
                    if (m.branch == n->branch && m.tier > n->tier && m.category == n->category) after.push_back(&m);
        std::sort(after.begin(), after.end(), [](const Node* a, const Node* b) { return a->tier < b->tier; });
        float w = in.w - ui.dp(6);
        auto perkLines = card_.perks.empty() ? std::vector<std::string>() : ui.font.wrap(card_.perks, ui.dp(10), w);
        float rowH = ui.dp(34);
        float contentH = (perkLines.empty() ? 0 : ui.lineH(10) + ui.dp(4) + perkLines.size() * (ui.lineH(10) + ui.dp(1)) + ui.dp(8)) +
                         ui.lineH(10) + ui.dp(4) + std::max<size_t>(after.size(), 1) * rowH;
        Rect area{in.x, y, in.w, in.bottom() - y};
        if (area.h < ui.dp(20)) { ui.blocked_ = wasBlocked; return; }
        float off = ui.beginScroll("skill_detail", area, contentH);
        float cy = area.y - off;
        if (!perkLines.empty()) {
            ui.text("WHAT IT GIVES", area.x, cy, 10, col::gold); cy += ui.lineH(10) + ui.dp(4);
            for (auto& l : perkLines) { ui.text(l, area.x + ui.dp(2), cy, 10, col::text); cy += ui.lineH(10) + ui.dp(1); }
            cy += ui.dp(8);
        }
        ui.text("COMING UP IN THIS LINE", area.x, cy, 10, col::gold); cy += ui.lineH(10) + ui.dp(4);
        if (after.empty()) ui.text("Nothing more: this is the line's last skill.", area.x + ui.dp(2), cy + ui.dp(4), 10, col::textDim);
        std::string pick;
        for (auto* m : after) {
            Rect row{area.x, cy, area.w, rowH - ui.dp(3)};
            if (ui.row(row, false) && area.has(ui.in.mx, ui.in.my)) pick = m->name;
            float rr = ui.dp(12);
            sprite(ui, m->mastered() ? "ui_badge_lit" : "ui_socket_ring", row.x + rr + ui.dp(4), row.cy(), 2 * rr, m->unlocked ? 255 : 140);
            const Texture& mi = skillIcon(ui, m->name);
            if (mi.ok()) iconDisc(ui, mi, row.x + rr + ui.dp(4), row.cy(), rr * 0.74f, m->unlocked ? 255 : 110);
            float lx = row.x + 2 * rr + ui.dp(12);
            ui.text(m->name, lx, row.y + ui.dp(2), 11, m->unlocked ? col::goldLight : col::text);
            std::string st = m->mastered() ? "Mastered" : m->unlocked ? "Lv " + std::to_string(m->level) + " / " + std::to_string(m->cap) : "Locked";
            ui.text(m->tierName + "  \xC2\xB7  " + st, lx, row.y + ui.dp(2) + ui.lineH(11), 9, col::textDim);
            cy += rowH;
        }
        ui.endScroll();
        ui.blocked_ = wasBlocked;
        if (!pick.empty() && live) { selected_ = pick; selectPending_ = true; }
    }
    void equip(Shell& sh, const Node& n, int i) {
        std::string name = card_.cineSlot.empty() ? n.name : card_.cineSlot;   // a weapon rank's cinematic skill, or the spell itself
        if (sh.r.setSpellSlot(i, name)) {
            // Equipped - but before the collar breaks the bar shows no magic (Renderer::getEquippedSpells).
            auto eq = sh.r.getEquippedSpells();
            bool shows = i < (int) eq.size() && eq[i] == name;
            std::string note = sh.r.magicNote();
            sh.toast(shows || note.empty() ? name + " equipped to " + slotLabel(i) : name + " set in " + slotLabel(i) + " - " + note);
        } else {
            sh.toast(sh.r.draftCount(n.name) > 0 ? "Commit your points first, then slot " + name
                                                 : name + " isn't learned yet - put a point in it (and what comes before it)");
        }
        refresh(sh);
    }

    // A first-level spell on the attack button's tap; again, the weapon is back.
    void quick(Shell& sh, const Node& n) {
        bool off = sh.r.getQuickChoice() == n.name;
        if (sh.r.setQuickSpell(off ? "" : n.name)) {
            std::string note = sh.r.magicNote();
            if (off) sh.toast("Quick attack: your weapon. Equip one from your pack");
            else if (sh.r.getQuickSpell() != n.name && !note.empty()) sh.toast(n.name + " set as your quick attack - " + note);
            else sh.toast("Click: " + n.name + ". Empty hands or a mage's staff only");
        } else sh.toast(sh.r.draftCount(n.name) > 0 ? "Commit your points first" : n.name + " isn't learned yet");
        refresh(sh);
    }

    // ================================================================ the title tree

    float tsx(float x) const { return W_ * 0.5f + tPanX_ + x * tScale_; }
    float tsy(float y) const { return H_ * 0.5f + tPanY_ + y * tScale_; }
    float tsr(float r) const { return r * tScale_; }

    std::vector<float> slotAngles(const TCircle& c) const {
        if (c.parent < 0) return {c.ang, c.ang + 120, c.ang + 240};
        return {c.ang - 60, c.ang, c.ang + 60};
    }
    std::pair<float, float> slotPos(const TCircle& c, int i) const {
        float a = rad(slotAngles(c)[std::clamp(i, 0, 2)]);
        return {c.x + std::cos(a) * SR, c.y + std::sin(a) * SR};
    }
    static float segDist(float px, float py, float ax, float ay, float bx, float by) {
        float dx = bx - ax, dy = by - ay, l = dx * dx + dy * dy;
        float t = l > 0 ? ((px - ax) * dx + (py - ay) * dy) / l : 0;
        t = std::clamp(t, 0.0f, 1.0f);
        return std::hypot(px - ax - t * dx, py - ay - t * dy);
    }
    static bool crosses(float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy) {
        auto o = [](float px, float py, float qx, float qy, float rx, float ry) {
            float v = (qx - px) * (ry - py) - (qy - py) * (rx - px);
            return v > 0 ? 1 : v < 0 ? -1 : 0;
        };
        return o(ax, ay, bx, by, cx, cy) != o(ax, ay, bx, by, dx, dy) && o(cx, cy, dx, dy, ax, ay) != o(cx, cy, dx, dy, bx, by);
    }
    bool fits(float x, float y, float fx, float fy, int skip) const {
        for (auto& c : circles_) {
            if (std::hypot(c.x - x, c.y - y) < 2 * PAD) return false;
            if (c.index != skip && segDist(c.x, c.y, fx, fy, x, y) < PAD) return false;
        }
        for (auto& c : circles_) {
            if (c.parent < 0 || c.parent >= (int) circles_.size()) continue;
            auto [sx, sy] = slotPos(circles_[c.parent], c.pslot);
            if (segDist(x, y, sx, sy, c.x, c.y) < PAD) return false;
            if (crosses(fx, fy, x, y, sx, sy, c.x, c.y)) return false;
        }
        return true;
    }
    // Where a circle grown from (parent, slot) goes: straight out from the placeholder, swung up to 90 degrees
    // either way and then further out until nothing overlaps. false when there's no room.
    bool place(int parent, int slot, float& ox, float& oy, float& oang) const {
        if (parent < 0) { ox = 0; oy = 0; oang = kCatAngle[std::clamp(slot, 0, 2)]; return true; }
        if (parent >= (int) circles_.size()) return false;
        const TCircle& p = circles_[parent];
        auto [sx, sy] = slotPos(p, slot);
        float base = slotAngles(p)[std::clamp(slot, 0, 2)];
        for (float d : {2 * PAD + 10, 2 * PAD + 70, 2 * PAD + 140, 2 * PAD + 220})
            for (int k = 0; k < 13; k++) {
                float a = base + (k % 2 == 1 ? 1 : -1) * std::ceil(k / 2.0f) * 15.0f;
                float x = sx + std::cos(rad(a)) * (d - SR), y = sy + std::sin(rad(a)) * (d - SR);
                if (fits(x, y, sx, sy, parent)) {
                    ox = x; oy = y; oang = std::atan2(y - p.y, x - p.x) * 180.0f / kPi;
                    return true;
                }
            }
        return false;
    }

    void fitTitles(Ui& ui) {
        float x0 = -170, x1 = 170, y0 = -150, y1 = 150;
        for (auto& c : circles_) {
            x0 = std::min(x0, c.x - SR - 90); x1 = std::max(x1, c.x + SR + 90);
            y0 = std::min(y0, c.y - SR - 40); y1 = std::max(y1, c.y + SR + 40);
        }
        float top = ui.dp(96);   // under the header and the title line
        tScale_ = std::clamp(std::min(W_ / (x1 - x0), (H_ - top) / (y1 - y0)), 0.35f * ui.s, 1.6f * ui.s);
        tPanX_ = -(x0 + x1) / 2 * tScale_;
        tPanY_ = top / 2 - (y0 + y1) / 2 * tScale_;
    }
    void refit() { userMoved_ = false; }

    float pulse() const { return 0.5f - 0.5f * std::cos((float) now_ * kPi / 1.4f); }   // 0..1..0, 1.4 s each way
    float bloom() const {
        double t = (now_ - bloomStart_) / 1.1;
        if (t >= 1) return 1;
        float x = (float) t - 1, T = 1.6f;   // OvershootInterpolator(1.6)
        return x * x * ((T + 1) * x + T) + 1;
    }

    void drawTitleTree(Ui& ui) {
        if (!userMoved_) fitTitles(ui);
        float pl = pulse();
        if (circles_.empty()) { drawStart(ui, pl); return; }
        // Branches: from the placeholder each grew from: gold wire with the category's colour inlaid.
        for (auto& c : circles_) {
            if (c.parent < 0 || c.parent >= (int) circles_.size()) continue;
            auto [px, py] = slotPos(circles_[c.parent], c.pslot);
            g_.line(ui, tsx(px), tsy(py), tsx(c.x), tsy(c.y), tsr(4.5f), Gfx::Metal::GOLD, 255);
            g_.enamel(ui, {{tsx(px), tsy(py)}, {tsx(c.x), tsy(c.y)}}, kCatColor[c.cat], tsr(1.8f));
        }
        // Placeholders: all of the chosen circle's; elsewhere the trained or branched ones.
        for (auto& c : circles_) {
            auto angs = slotAngles(c);
            for (auto& s : c.slots) {
                bool isActive = c.index == active_;
                if (!isActive && s.have == 0 && !s.branched) continue;
                auto [x, y] = slotPos(c, s.index);
                Color col = kCatColor[s.cat];
                // Its stem: steel wire, broken until a point is in it.
                g_.line(ui, tsx(c.x), tsy(c.y), tsx(x), tsy(y), tsr(isActive ? 2.2f : 1.6f), Gfx::Metal::STEEL, isActive ? 230 : 170,
                        s.have > 0 ? 0 : tsr(6));
                bool met = s.need < 0 || s.have >= s.need;
                bool pickedHere = hasPick_ && pickC_ == c.index && pickS_ == s.index;
                float r = PR * (pickedHere ? 1.15f + 0.08f * pl : 1.0f);
                // A socket in the category's light: lit gold once its need is met, dim while empty.
                g_.glowAt(ui, tsx(x), tsy(y), tsr(r * 1.5f), col, s.have > 0 ? 150 : 70);
                sprite(ui, met && s.have > 0 ? "ui_badge_lit" : "ui_socket_ring", tsx(x), tsy(y), tsr(r * 2.1f), s.have > 0 ? 255 : 170);
                if (s.have == 0) sprite(ui, "ui_plus", tsx(x), tsy(y), tsr(r * 0.95f), 170);
                else textAt(ui, s.need >= 0 ? std::to_string(s.have) + "/" + std::to_string(s.need) : std::to_string(s.have), tsx(x), tsy(y) + tsr(4),
                            tsr(11), col::text);
                if (isActive) {
                    float a = rad(angs[std::clamp(s.index, 0, 2)]);
                    float lx = x + std::cos(a) * (PR + 8), ly = y + std::sin(a) * (PR + 8) + (std::sin(a) > 0.5f ? 9.0f : std::sin(a) < -0.5f ? -2.0f : 4.0f);
                    Align al = std::cos(a) > 0.3f ? Align::LEFT : std::cos(a) < -0.3f ? Align::RIGHT : Align::CENTER;
                    textAt(ui, s.label, tsx(lx), tsy(ly), tsr(11), col::textDim, al);
                }
            }
        }
        // Title circles, the chosen one larger; the newest blooms.
        float bl = bloom();
        for (auto& c : circles_) {
            Color col = kCatColor[c.cat];
            float grow = c.index == bloomAt_ ? bl : 1.0f;
            if (c.index == bloomAt_ && bl < 1) {
                auto ring = Gfx::arc(tsx(c.x), tsy(c.y), tsr((CR - 4) * (0.6f + 1.7f * bl)), 0, 2 * kPi);
                for (size_t i = 1; i < ring.size(); i++)
                    g_.seg(ui, ring[i - 1].first, ring[i - 1].second, ring[i].first, ring[i].second, tsr(3), rgb(239, 159, 39, (int) std::clamp((1 - bl) * 255, 0.0f, 255.0f)), false);
            }
            float r = (c.index == active_ ? CR : CR - 6) * grow;
            // The title's socket in its category's light; the chosen one's gold is lit.
            g_.glowAt(ui, tsx(c.x), tsy(c.y), tsr(r * 1.45f), col, c.index == active_ ? 190 : 110);
            sprite(ui, c.index == active_ ? "ui_badge_lit" : "ui_socket_ring", tsx(c.x), tsy(c.y), tsr(r * 2.15f));
            if (grow < 0.4f) continue;
            auto words = split(c.name, ' ');
            size_t half = (words.size() + 1) / 2;
            float ts = tsr(10.5f) * std::min(1.0f, grow);
            if (words.size() > 1) {
                std::string a, b;
                for (size_t i = 0; i < words.size(); i++) (i < half ? a : b) += (i == 0 || i == half ? "" : " ") + words[i];
                textAt(ui, a, tsx(c.x), tsy(c.y) - tsr(3), ts, col::goldLight);
                textAt(ui, b, tsx(c.x), tsy(c.y) + tsr(10), ts, col::goldLight);
            } else textAt(ui, c.name, tsx(c.x), tsy(c.y) + tsr(4), ts, col::goldLight);
            textAt(ui, c.rankName, tsx(c.x), tsy(c.y) + tsr(r + 12), tsr(9), withA(col, 255));
        }
    }

    void drawStart(Ui& ui, float pl) {
        for (int k = 0; k < 3; k++) {
            float a = rad(kCatAngle[k]);
            float x = std::cos(a) * SR * 1.3f, y = std::sin(a) * SR * 1.3f;
            g_.line(ui, tsx(0), tsy(0), tsx(x), tsy(y), tsr(1.8f), Gfx::Metal::STEEL, 190, tsr(6));
            bool pickedHere = hasPick_ && pickC_ == -1 && pickS_ == k;
            float r = PR * (pickedHere ? 1.15f + 0.08f * pl : 1.0f + 0.06f * pl);
            g_.glowAt(ui, tsx(x), tsy(y), tsr(r * 1.5f), kCatColor[k], 120);
            sprite(ui, "ui_socket_ring", tsx(x), tsy(y), tsr(r * 2.1f));
            sprite(ui, "ui_plus", tsx(x), tsy(y), tsr(r * 0.95f));
            textAt(ui, kCatName[k], tsx(x), tsy(y) + tsr(y > 0 ? PR + 14 : -PR - 6), tsr(11), col::textDim);
        }
        sprite(ui, "ui_badge_lit", tsx(0), tsy(0), tsr(CR * 2.15f));
        textAt(ui, "Begin", tsx(0), tsy(0) + tsr(4), tsr(12), col::goldLight);
    }

    void titleInput(Ui& ui) {
        if (ptr_.panX != 0 || ptr_.panY != 0) { tPanX_ += ptr_.panX; tPanY_ += ptr_.panY; userMoved_ = true; }
        if (ptr_.wheel != 0) {
            float ns = std::clamp(tScale_ * std::pow(1.2f, ptr_.wheel), 0.3f * ui.s, 2.5f * ui.s), k = ns / tScale_;
            // Zoom about the pointer.
            tPanX_ = (tPanX_ + W_ / 2 - ui.in.mx) * k - W_ / 2 + ui.in.mx;
            tPanY_ = (tPanY_ + H_ / 2 - ui.in.my) * k - H_ / 2 + ui.in.my;
            tScale_ = ns; userMoved_ = true;
        }
        if (ptr_.doubleTap) userMoved_ = false;   // fit
        else if (ptr_.tap) tap(ui, ui.in.mx, ui.in.my);
    }

    bool hit(Ui& ui, float px, float py, float x, float y, float r) const { return std::hypot(px - tsx(x), py - tsy(y)) <= tsr(r) + ui.dp(10); }

    void tap(Ui& ui, float px, float py) {
        if (circles_.empty()) {
            for (int k = 0; k < 3; k++) {
                float a = rad(kCatAngle[k]);
                if (hit(ui, px, py, std::cos(a) * SR * 1.3f, std::sin(a) * SR * 1.3f, PR)) { onPlaceholder(-1, k); return; }
            }
            return;
        }
        // Placeholders first (they sit close to their circle), the chosen circle's before others'.
        std::vector<const TCircle*> order;
        for (auto& c : circles_) if (c.index == active_) order.push_back(&c);
        for (auto& c : circles_) if (c.index != active_) order.push_back(&c);
        for (auto* c : order)
            for (auto& s : c->slots) {
                if (c->index != active_ && s.have == 0 && !s.branched) continue;
                auto [x, y] = slotPos(*c, s.index);
                if (hit(ui, px, py, x, y, PR)) { active_ = c->index; onPlaceholder(c->index, s.index); return; }
            }
        for (auto& c : circles_)
            if (hit(ui, px, py, c.x, c.y, CR)) { active_ = c.index; hasPick_ = false; titleSide_ = true; titleMsg_.clear(); return; }
    }

    void onPlaceholder(int circle, int slot) { hasPick_ = true; pickC_ = circle; pickS_ = slot; titleSide_ = true; titleMsg_.clear(); }
    void closeSide() { titleSide_ = false; hasPick_ = false; titleMsg_.clear(); }

    // The texts over the tree (title_tree_panel, title_tree_earned) and the side panel (title_tree_side).
    void drawTitleOverlay(Ui& ui, Shell& sh) {
        const TCircle* active = active_ >= 0 && active_ < (int) circles_.size() ? &circles_[active_] : nullptr;
        float x = ui.dp(18), y = ui.dp(78), maxW = ui.dp(380);
        std::string title = active ? active->title() : "Choose your first skill";
        if (active && !title.empty()) title[0] = (char) std::toupper((unsigned char) title[0]);
        if (active && active->index == worn_) title += "  (worn)";
        float bl = bloom(), k = bloomAt_ >= 0 && bl < 1 ? 1 + 0.12f * std::sin(std::clamp(bl, 0.0f, 1.0f) * kPi) : 1.0f;
        ui.textShadow(title, x, y, 18 * k, col::goldLight);
        y += ui.lineH(18 * k);
        int boost = active && rankBoost_.count(active->index) ? rankBoost_[active->index] : 0;
        std::string need;
        if (active && boost > 0) need = (active->index == worn_ ? "Worn: its three skills +" : "Wear it for its three skills +") + std::to_string(boost) + "%\n";
        if (!active) need += "Magic, weapons or utility: click one to choose your first skill";
        else if (nextRank_[active->index].empty()) need += "The highest rank";
        else {
            need += "To reach " + nextRank_[active->index] + ": ";
            bool first = true;
            for (auto& s : active->slots)
                if (s.need >= 0 && s.have < s.need) { need += (first ? "" : ", ") + s.label + " " + std::to_string(s.have) + "/" + std::to_string(s.need); first = false; }
        }
        y += ui.textBox(need, {x, y, maxW, 0}, 11, col::textDim);
        if (!titleMsg_.empty()) ui.textBox(titleMsg_, {x, y + ui.dp(2), maxW, 0}, 11, col::text);
        if (!earned_.empty()) {
            std::string e = "Titles earned: ";
            for (size_t i = 0; i < earned_.size(); i++) e += (i ? " \xC2\xB7 " : "") + earned_[i];
            auto lines = ui.font.wrap(e, ui.dp(10), ui.dp(360));
            if (lines.size() > 3) lines.resize(3);
            float ey = H_ - ui.dp(12) - lines.size() * ui.lineH(10);
            for (auto& l : lines) { ui.textShadow(l, x, ey, 10, col::textDim); ey += ui.lineH(10); }
        }
        if (titleSide_) drawSide(ui, sh, active);
    }

    // buildTitleSide: what can be done from the chosen placeholder or circle, as rows of buttons.
    void drawSide(Ui& ui, Shell& sh, const TCircle* active) {
        struct Item { bool label; std::string text; std::function<void()> act; };
        std::vector<Item> items;
        auto label = [&](const std::string& s) { items.push_back({true, s, nullptr}); };
        auto button = [&](const std::string& s, std::function<void()> f) { items.push_back({false, s, std::move(f)}); };
        Shell* shp = &sh;
        if (hasPick_ && pickC_ < 0) {
            std::string cat = kCatName[std::clamp(pickS_, 0, 2)];
            std::transform(cat.begin(), cat.end(), cat.begin(), ::tolower);
            label("Choose your first " + cat + " skill");
            for (auto& f : families_) if (f.cat == pickS_) { TFamily ff = f; button(f.name, [this, shp, ff] { chooseFamily(*shp, ff); }); }
        } else if (hasPick_) {
            const TCircle* c = pickC_ >= 0 && pickC_ < (int) circles_.size() ? &circles_[pickC_] : nullptr;
            const TSlot* s = nullptr;
            if (c) for (auto& sl : c->slots) if (sl.index == pickS_) s = &sl;
            if (c && s) {
                label("Keep your title: " + c->title());
                std::string what = s->next.empty() ? s->label + " (full, or waits on the skill before)" : (s->have > 0 ? "Train " : "Learn ") + s->label;
                int ci = c->index, si = s->index;
                button(what, [this, shp, ci, si] { trainTitle(*shp, ci, si); });
                items.push_back({true, "", nullptr});   // a row break
                if (s->branched) label("A branch already grows from this placeholder.");
                else
                    for (int k = 0; k < 3; k++) {
                        std::vector<TFamily> fs;
                        for (auto& f : families_) if (f.cat == k && f.id != c->fam) fs.push_back(f);
                        if (fs.empty()) continue;
                        std::string cat = kCatName[k];
                        std::transform(cat.begin(), cat.end(), cat.begin(), ::tolower);
                        label("Grow a new branch: " + cat);
                        for (auto& f : fs) button(f.name + (f.at >= 0 ? " (on tree)" : ""), [this, shp, f] { chooseFamily(*shp, f); });
                    }
            }
        }
        if (active) {
            label(active->hasChild ? "Titles grow from " + active->name + ": unlearn those first" : "Unlearn " + active->name + ": its points back, less one");
            int ai = active->index;
            button(ai == worn_ ? "Take off" : "Wear this title", [this, shp, ai] {
                auto r = split(shp->r.titleWear(ai), '|', 2);
                titleMsg_ = at(r, 1);
                refreshTitles(*shp);
            });
            button("Unlearn this title", [this, shp, ai] { unlearnTitle(*shp, ai); });
            button("Back", [this] { closeSide(); });
        }

        // Lay it out: labels full width, buttons three to a row.
        float pw = ui.dp(360), pad = ui.dp(10), innerW = pw - 2 * pad - ui.dp(8);
        float bw = (innerW - ui.dp(8)) / 3, bh = ui.dp(38);
        auto measure = [&]() {
            float h = 0; int col = 0;
            for (auto& it : items) {
                if (it.label) {
                    if (col) { h += bh + ui.dp(4); col = 0; }
                    if (!it.text.empty()) h += ui.dp(6) + ui.font.wrap(it.text, ui.dp(11), innerW).size() * ui.lineH(11) + ui.dp(2);
                } else if (++col == 3) { h += bh + ui.dp(4); col = 0; }
            }
            if (col) h += bh + ui.dp(4);
            return h;
        };
        float contentH = measure();
        float maxH = H_ - ui.dp(78) - ui.dp(10);
        float ph = std::min(maxH, contentH + 2 * pad + ui.dp(8));
        Rect panel{W_ - ui.dp(10) - pw, H_ - ui.dp(10) - ph, pw, ph};
        blocked_.push_back(panel);
        ui.panel(panel, "ui_panel_small");
        Rect area = panel.inset(pad + ui.dp(4), pad + ui.dp(4));
        float off = ui.beginScroll("title_side", area, contentH);
        float y = area.y - off;
        int col = 0;
        std::function<void()> fire;
        for (auto& it : items) {
            if (it.label) {
                if (col) { y += bh + ui.dp(4); col = 0; }
                if (!it.text.empty()) y += ui.dp(6) + ui.textBox(it.text, {area.x, y + ui.dp(6), innerW, 0}, 11, col::textDim) + ui.dp(2);
                continue;
            }
            Rect b{area.x + col * (bw + ui.dp(4)), y, bw, bh};
            if (ui.button(b, it.text, ButtonStyle{"ui_button_steel", "ui_button_steel_pressed", col::text, 12}) && area.has(ui.in.mx, ui.in.my)) fire = it.act;
            if (++col == 3) { y += bh + ui.dp(4); col = 0; }
        }
        ui.endScroll();
        if (fire) fire();
    }

    void chooseFamily(Shell& sh, const TFamily& f) {
        if (!hasPick_) return;
        if (f.at >= 0) {   // already on the tree: there, not twice
            active_ = f.at; hasPick_ = false;
            titleMsg_ = f.name + " is already on your tree, on this branch.";
            refreshTitles(sh); manifest(f.at);
            return;
        }
        int parent = pickC_;
        float x, y, ang;
        if (!place(parent, pickS_, x, y, ang)) { titleMsg_ = "No room to grow from this placeholder. Try another one."; refreshTitles(sh); return; }
        auto res = split(sh.r.titleAdd(f.id, parent, parent < 0 ? 0 : pickS_, x, y, ang), '|', 3);
        titleMsg_ = at(res, 2);
        if (res[0] == "ok" || res[0] == "jump") {
            int i = toI(at(res, 1), -1);
            active_ = i; hasPick_ = false;
            refreshTitles(sh); manifest(i);
        } else refreshTitles(sh);
        pending_ = sh.r.draftPoints();
    }

    void trainTitle(Shell& sh, int circle, int slot) {
        auto res = split(sh.r.titleTrain(circle, slot), '|', 3);
        titleMsg_ = at(res, 2);
        refreshTitles(sh);
        if (res[0] == "ok" && at(res, 1) == "1") manifest(circle);
        pending_ = sh.r.draftPoints();
    }

    void unlearnTitle(Shell& sh, int circle) {
        auto res = split(sh.r.titleUnlearn(circle), '|', 3);
        titleMsg_ = at(res, 2);
        if (res[0] == "ok") {
            active_ = toI(at(res, 1), -1);
            hasPick_ = false; titleSide_ = active_ >= 0;
            refreshTitles(sh); refit();
        } else refreshTitles(sh);
        pending_ = sh.r.draftPoints();
    }

    // The burst and scale-in for a new title circle, or one that ranked up; the tree framed again.
    void manifest(int index) { refit(); bloomAt_ = index; bloomStart_ = now_; }

    // ================================================================ the list (skill_tree_ui.xml)

    void drawList(Ui& ui, Shell& sh) {
        float padX = ui.dp(40);
        Rect page{padX, ui.dp(12), W_ - 2 * padX, H_ - ui.dp(22)};
        Rect top = page.top(ui.dp(58));
        ui.panel(top, "ui_title_plaque");
        float tw = ui.textShadow("SKILL TREE", top.x + ui.dp(44), top.cy() - ui.lineH(20) * 0.45f, 20, col::gold);
        ui.text(header_, top.x + ui.dp(44) + tw + ui.dp(16), top.cy() - ui.lineH(11) * 0.45f, 11, col::text);
        if (ui.backButton({top.x, top.y, top.w - ui.dp(8), top.h})) { mode_ = Mode::WEB; refresh(sh); return; }   // to all skills

        Rect body{page.x, top.bottom() + ui.dp(8), page.w, page.bottom() - top.bottom() - ui.dp(8)};
        float tabsW = ui.dp(150);
        Rect listR{body.x, body.y, body.w - tabsW - ui.dp(10), body.h};
        ui.panel(listR);
        Rect area = ui.content(listR);
        float rowH = ui.dp(48);
        float off = ui.beginScroll("skill_list", area, listRows_.size() * rowH + ui.dp(10));
        float y = area.y - off + ui.dp(5);
        if (listRows_.empty()) ui.text("No other skills yet.", area.x + ui.dp(14), y + ui.dp(10), 12, col::textDim);
        std::string invest;
        for (auto& r : listRows_) {
            std::string name = at(r, 0), points = at(r, 1).empty() ? "0" : at(r, 1), limit = at(r, 2).empty() ? "0" : at(r, 2);
            bool mastered = points == limit && limit != "0";
            Rect row{area.x + ui.dp(6), y, area.w - ui.dp(12), rowH - ui.dp(4)};
            ui.panel(row, "ui_box");
            Rect badge{row.x + ui.dp(6), row.cy() - ui.dp(17), ui.dp(34), ui.dp(34)};
            ui.c.imageFit(ui.tex(mastered ? "ui_badge_lit" : "ui_socket_ring"), badge);
            ui.text(points, badge.cx(), badge.cy() - ui.lineH(12) * 0.45f, 12, col::goldLight, Align::CENTER);
            ui.text(name, badge.right() + ui.dp(12), row.cy() - ui.lineH(14) * 0.45f, 14, col::text);
            Rect plus{row.right() - ui.dp(6) - ui.dp(36), row.cy() - ui.dp(18), ui.dp(36), ui.dp(36)};
            ui.text(points + "/" + limit, plus.x - ui.dp(12), row.cy() - ui.lineH(12) * 0.45f, 12, col::textDim, Align::RIGHT);
            if (ui.iconButton(plus, "ui_plus", "ui_slot_small") && area.has(ui.in.mx, ui.in.my)) invest = name;
            y += rowH;
        }
        ui.endScroll();
        if (!invest.empty()) { sh.r.investSkillPoint(invest); refresh(sh); }

        float tx = listR.right() + ui.dp(10), ty = body.y;
        ui.tab({tx, ty, tabsW, ui.dp(44)}, "SKILLS", true);
        if (ui.tab({tx, ty + ui.dp(52), tabsW, ui.dp(44)}, "STATS", false)) { sh.replace(makeCharacter()); return; }
        if (ui.tab({tx, ty + ui.dp(104), tabsW, ui.dp(44)}, "INVENTORY", false)) { sh.replace(makeInventory()); return; }
    }
};

}  // namespace

std::unique_ptr<Screen> makeSkills(int view, const std::string& tree) { return std::make_unique<Skills>(view, tree); }

}  // namespace ui
