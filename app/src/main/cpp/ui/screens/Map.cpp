// The full-screen map (MiniMapView.kt full = true, MainActivity.toggleFullscreenMap / startMapUpdates): the
// whole zone to scale from the ground's own colour map (Terrain.cpp bakes it; Renderer::mapImage stamps the
// settlements on), north (-z) up, what you haven't walked near under fog, the places' names, the markers
// (you, monsters, people with their ! and ?, quest beacons, the tracked objective), the scale and a legend.
// On the PC the mouse moves it: drag to pan, the wheel zooms round the pointer, RECENTRE puts it back.
//
// Markers: Renderer::mapMarkers() (refreshNav), "TYPE|x|z|...".
#include "../Screens.h"

#include "Renderer.h"
#include "Terrain.h"

#include <algorithm>
#include <cmath>

namespace ui {

namespace {

constexpr int kGrid = 64;   // MapSystem::GRID_SIZE

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    size_t a = 0;
    for (;;) {
        size_t b = s.find(sep, a);
        out.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos) break;
        a = b + 1;
    }
    return out;
}

float toF(const std::string& s) { return s.empty() ? 0.0f : (float) atof(s.c_str()); }

void uploadTo(Texture& t, const std::vector<uint8_t>& rgba, int w, int h) {
    if (!t.id) glGenTextures(1, &t.id);
    t.w = w; t.h = h;
    glBindTexture(GL_TEXTURE_2D, t.id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
}

}  // namespace

// A picture turned deg degrees clockwise about its centre, `size` px across.
void rotatedSprite(Ui& ui, const Texture& t, float cx, float cy, float size, float deg, Color tint) {
    if (!t.ok()) return;
    float k = size / std::max(t.w, t.h);
    ui.c.quadTurned(t, cx, cy, t.w * k, t.h * k, deg, tint);
}

namespace {

// What both maps show: the ground's picture, the fog, the markers. The full map and the HUD's docked one
// each keep one (the HUD's lives as long as the game, so its textures are never freed: the GL context goes first).
struct MapFeed {
    Texture base, fog;
    int baseVersion = 0;
    float half = 100, centreX = 0;
    double lastImage = -100, nextPoll = 0;
    std::vector<std::vector<std::string>> markers;
    float playerX = 0, playerZ = 0, playerYaw = 0;

    void release() {
        GLuint ids[2] = {base.id, fog.id};
        if (ids[0] || ids[1]) glDeleteTextures(2, ids);
        base.id = fog.id = 0;
    }

    // refreshStale: a fresh picture every 8 s even when the version stands (6-15 ms on the PC each time: the
    // full map only; the docked one takes a new picture with a new world).
    void poll(Shell& sh, double every, bool refreshStale = true) {
        double now = sh.time;
        if (now < nextPoll) return;
        nextPoll = now + every;
        // A new world comes with a new version; otherwise a fresh copy now and then, for the pieces the story
        // takes away or brings (a cage, a wall).
        bool stale = refreshStale && now - lastImage > 8.0;
        if (stale || baseVersion == 0 || Terrain::mapVersion() != baseVersion) {
            std::vector<int32_t> px;
            float h = 0, cx = 0; int version = 0;
            if (sh.r.mapImage(px, h, cx, version) && !px.empty()) {
                int n = (int) std::lround(std::sqrt((double) px.size()));
                std::vector<uint8_t> rgba((size_t) n * n * 4);
                for (size_t i = 0; i < (size_t) n * n; i++) {
                    uint32_t c = (uint32_t) px[i];
                    uint32_t a = c >> 24;
                    rgba[i * 4 + 0] = (uint8_t) (((c >> 16) & 255) * a / 255);
                    rgba[i * 4 + 1] = (uint8_t) (((c >> 8) & 255) * a / 255);
                    rgba[i * 4 + 2] = (uint8_t) ((c & 255) * a / 255);
                    rgba[i * 4 + 3] = (uint8_t) a;
                }
                uploadTo(base, rgba, n, n);
                baseVersion = version; half = h; centreX = cx;
            }
            lastImage = now;
        }
        auto f = sh.r.mapFog();
        if (f.size() == (size_t) kGrid * kGrid) {
            std::vector<uint8_t> rgba((size_t) kGrid * kGrid * 4, 0);
            for (int x = 0; x < kGrid; x++)
                for (int z = 0; z < kGrid; z++) {
                    if (f[x * kGrid + z]) continue;
                    uint8_t* p = &rgba[(z * kGrid + x) * 4];   // argb(238, 58, 63, 76), premultiplied: slate, so the map's shape
                    p[0] = 54; p[1] = 59; p[2] = 71; p[3] = 238;                // shows and the names on it read (near black before)
                }
            uploadTo(fog, rgba, kGrid, kGrid);
        }
        markers.clear();
        for (auto& row : sh.r.mapMarkers()) {
            auto m = split(row, '|');
            if (m.size() < 3) continue;
            if (m[0] == "P") { playerX = toF(m[1]); playerZ = toF(m[2]); playerYaw = m.size() > 3 ? toF(m[3]) : 0.0f; }
            markers.push_back(std::move(m));
        }
    }
};

class MapScreen : public Screen {
public:
    MapScreen() = default;
    MapScreen(float x, float z) : goTo_(true), goX_(x), goZ_(z) {}
    ~MapScreen() override { feed_.release(); }
    const char* name() const override { return "map"; }

    void draw(Ui& ui, Shell& sh) override {
        feed_.poll(sh, 0.25);
        auto& base_ = feed_.base; auto& fog_ = feed_.fog; auto& markers_ = feed_.markers;
        const float half_ = feed_.half, centreX_ = feed_.centreX;
        const float playerX_ = feed_.playerX, playerZ_ = feed_.playerZ, playerYaw_ = feed_.playerYaw;
        if (goTo_ && half_ > 0 && feed_.base.ok()) { goTo_ = false; zoom_ = 5.0f; panX_ = goX_ - centreX_; panZ_ = goZ_; }
        float W = (float) ui.width(), H = (float) ui.height();
        Rect area{0, 0, W, H};

        // World -> screen: the zone fitted (the edge past the play area's hills mostly cropped), times the zoom.
        float side = std::min(area.w, area.h - ui.dp(30));
        float fit = side / (2.0f * std::max(1.0f, half_ - 14.0f));
        float scale = fit * zoom_;
        float cx = area.cx(), cy = area.cy() + ui.dp(10);
        float ox = centreX_ + panX_, oz = panZ_;
        auto sx = [&](float x) { return cx + (x - ox) * scale; };
        auto sy = [&](float z) { return cy + (z - oz) * scale; };

        // The mouse: drag pans, the wheel zooms round the pointer.
        const Rect bar0{0, ui.dp(8), W - ui.dp(2), ui.dp(44)};
        Rect closeR = ui.backRect(bar0);
        Rect zoomIn{W - ui.dp(54), ui.dp(64), ui.dp(44), ui.dp(44)}, zoomOut{W - ui.dp(54), ui.dp(112), ui.dp(44), ui.dp(44)};
        Rect recentre{W - ui.dp(150), ui.dp(162), ui.dp(140), ui.dp(36)};
        bool onControl = closeR.has(ui.in.mx, ui.in.my) || zoomIn.has(ui.in.mx, ui.in.my) || zoomOut.has(ui.in.mx, ui.in.my) ||
                         recentre.has(ui.in.mx, ui.in.my) || Rect{W - ui.dp(150), ui.dp(204), ui.dp(140), ui.dp(36)}.has(ui.in.mx, ui.in.my);
        if (ui.in.pressed) { dragged_ = false; downX_ = ui.in.mx; downY_ = ui.in.my; }
        if (ui.in.down && std::hypot(ui.in.mx - downX_, ui.in.my - downY_) > ui.dp(5)) dragged_ = true;
        if (!ui.modalOpen()) {
            if (ui.in.pressed && !onControl) { dragging_ = true; lastX_ = ui.in.mx; lastY_ = ui.in.my; }
            if (dragging_ && ui.in.down) {
                panX_ -= (ui.in.mx - lastX_) / scale; panZ_ -= (ui.in.my - lastY_) / scale;
                lastX_ = ui.in.mx; lastY_ = ui.in.my;
            }
            if (!ui.in.down) dragging_ = false;
            if (ui.in.wheel != 0 && !onControl) zoomAt(ui.in.mx, ui.in.my, std::pow(1.2f, ui.in.wheel), cx, cy, fit);
        }
        // the pan follows the new zoom
        scale = fit * zoom_; ox = centreX_ + panX_; oz = panZ_;

        ui.c.fill(area, Color{26, 29, 37, 255});
        Rect worldR{sx(centreX_ - half_), sy(-half_), 2 * half_ * scale, 2 * half_ * scale};
        if (base_.ok()) ui.c.image(base_, worldR);
        if (fog_.ok()) ui.c.image(fog_, worldR);
        // A faint grid, 50 m a square (the scale bar's length at first sight), and the zone's edge: distances read
        // even where nothing's been walked yet.
        for (float g = std::ceil((centreX_ - half_) / 50.0f) * 50.0f; g < centreX_ + half_; g += 50.0f) ui.c.fill({std::round(sx(g)), worldR.y, 1, worldR.h}, Color{255, 255, 255, 14});
        for (float g = std::ceil(-half_ / 50.0f) * 50.0f; g < half_; g += 50.0f) ui.c.fill({worldR.x, std::round(sy(g)), worldR.w, 1}, Color{255, 255, 255, 14});
        {
            const Color rim = col::goldDim.alpha(0.8f); const float t = std::max(1.0f, ui.dp(1));
            ui.c.fill({worldR.x, worldR.y, worldR.w, t}, rim); ui.c.fill({worldR.x, worldR.bottom() - t, worldR.w, t}, rim);
            ui.c.fill({worldR.x, worldR.y, t, worldR.h}, rim); ui.c.fill({worldR.right() - t, worldR.y, t, worldR.h}, rim);
        }

        float tp = ui.dp(1) * std::min(1.8f, std::sqrt(zoom_));   // marks grow a little as you zoom in
        placed_.clear();
        // The map's own controls, legend and hint: names keep clear of them.
        placed_.push_back({W - ui.dp(170), 0, ui.dp(170), ui.dp(250)});
        placed_.push_back({0, H - ui.dp(184), ui.dp(142), ui.dp(184)});
        placed_.push_back({W - ui.dp(300), H - ui.dp(34), ui.dp(300), ui.dp(34)});
        placed_.push_back(Rect::centered(area.cx(), ui.dp(16), ui.dp(24), ui.dp(24)));
        for (auto& m : markers_) if (m[0] == "C") mark(ui, "map_fire", sx(toF(m[1])), sy(toF(m[2])), 10 * tp);
        for (auto& m : markers_) if (m[0] == "B") { float x = sx(toF(m[1])), y = sy(toF(m[2])); mark(ui, "map_beacon", x, y, 11 * tp); keep(x, y, 11 * tp); }
        for (auto& m : markers_) if (m[0] == "E") mark(ui, "map_enemy", sx(toF(m[1])), sy(toF(m[2])), 7.5f * tp);
        keep(sx(playerX_), sy(playerZ_), 14 * tp);

        // The tracked objective: a gold-set topaz, on the rim when it's off the screen. Its words come first.
        struct Goal { float x, y, size; std::string label; };
        std::vector<Goal> goals;
        for (auto& m : markers_) if (m[0] == "Q") {
            float x = sx(toF(m[1])), y = sy(toF(m[2]));
            Rect edge = area.inset(ui.dp(7));
            bool off = !edge.has(x, y);
            if (off) {
                float dx = x - cx, dy = y - cy;
                float k = std::min(std::fabs((edge.w / 2) / std::max(std::fabs(dx), 0.01f)), std::fabs((edge.h / 2) / std::max(std::fabs(dy), 0.01f)));
                x = cx + dx * k; y = cy + dy * k;
            }
            goals.push_back({x, y, (off ? 14.0f : 18.0f) * tp, m.size() > 3 ? m[3] : ""});
            keep(x, y, goals.back().size);
        }

        // People: ! has something for you, ? is waiting for you. Those too close together to tell apart share one
        // mark with how many they are: point at it for their names, click it to go in closer.
        struct Crowd { float x, y; int rank = 0; std::vector<std::pair<std::string, int>> who; };
        std::vector<Crowd> crowds;
        {
            std::vector<const std::vector<std::string>*> people;
            for (auto& m : markers_) if (m[0] == "N" && m.size() > 4) people.push_back(&m);
            auto rankOf = [](const std::vector<std::string>& m) { return m[4] == "2" ? 2 : m[4] == "1" ? 1 : 0; };
            std::stable_sort(people.begin(), people.end(), [&](auto* p, auto* q) { return rankOf(*p) > rankOf(*q); });
            const float near = ui.dp(26);
            for (auto* m : people) {
                float x = sx(toF((*m)[1])), y = sy(toF((*m)[2]));
                Crowd* in = nullptr;
                for (auto& c : crowds) if (std::hypot(c.x - x, c.y - y) < near) { in = &c; break; }
                if (!in) { crowds.push_back({x, y, rankOf(*m), {}}); in = &crowds.back(); }
                in->who.push_back({(*m)[3], rankOf(*m)});
            }
        }
        const Crowd* pointed = nullptr;
        for (auto& c : crowds) {
            bool many = c.who.size() > 1;
            float size = c.rank ? 16 * tp : many ? 11 * tp : 7.5f * tp;
            // Clear of you and of the objective, which would hide it: a step to the side.
            auto clear = [&](float ox2, float oy2, float r) {
                float dx = c.x - ox2, dy = c.y - oy2, d = std::hypot(dx, dy);
                if (d >= r) return;
                if (d < 1) { dx = 1; dy = 0; d = 1; }
                c.x = ox2 + dx / d * r; c.y = oy2 + dy / d * r;
            };
            for (auto& g : goals) clear(g.x, g.y, (g.size + size) * 0.5f + ui.dp(3));
            clear(sx(playerX_), sy(playerZ_), 8 * tp + size * 0.5f + ui.dp(3));
            mark(ui, c.rank == 2 ? "map_quest_done" : c.rank == 1 ? "map_quest_new" : "map_person", c.x, c.y, size);
            if (many) ui.keyChip(std::to_string(c.who.size()), c.x + size * 0.5f + ui.dp(3), c.y - size * 0.35f, 9);
            keep(c.x, c.y, size + (many ? ui.dp(12) : 0));
            Rect hit = Rect::centered(c.x, c.y, std::max(size, ui.dp(24)) + ui.dp(6), std::max(size, ui.dp(24)));
            if (hit.has(ui.in.mx, ui.in.my) && !onControl && !dragged_) pointed = &c;
            if (many && !onControl && !dragged_ && ui.clicked(hit)) zoomAt(c.x, c.y, 2.2f, cx, cy, fit);
        }
        for (auto& g : goals) mark(ui, "map_objective", g.x, g.y, g.size);

        // The words, the most useful first; each looks for a free place by its mark, and one that finds none waits
        // until you zoom in.
        for (auto& g : goals) if (!g.label.empty()) label(ui, g.label, g.x, g.y, g.size, 12, col::goldLight);
        for (auto& m : markers_) if (m[0] == "L" && m.size() > 3) label(ui, m[3], sx(toF(m[1])), sy(toF(m[2])), ui.dp(34), 14, col::gold);
        for (auto& c : crowds) if (c.who.size() == 1) label(ui, c.who[0].first, c.x, c.y, c.rank ? 16 * tp : 7.5f * tp, 11, col::text);
        // You: a steel arrowhead the way you face. Yaw 0 faces +z (down the map); the picture points up.
        rotatedSprite(ui, ui.tex("map_player"), sx(playerX_), sy(playerZ_), 16 * tp, 180.0f - playerYaw_, col::white);

        // North, the scale, the legend.
        ui.textShadow("N", area.cx(), area.y + ui.dp(8), 13, col::goldLight, Align::CENTER);
        float left = ui.dp(16), y = H - ui.dp(16);
        float bar = std::min(50.0f * scale, ui.dp(260));
        float metres = bar / scale;
        // Scale bar: a gold rod with a stud at each end.
        ui.c.gradient({left, y - ui.dp(1.6f), bar, ui.dp(3.2f)}, col::goldLight, col::goldDim);
        mark(ui, "ui_stud_gold", left, y, ui.dp(7));
        mark(ui, "ui_stud_gold", left + bar, y, ui.dp(7));
        char mtxt[32]; snprintf(mtxt, sizeof mtxt, "%d m", (int) std::lround(metres));
        ui.textShadow(mtxt, left + bar + ui.dp(8), y - ui.lineH(11) * 0.5f, 11, col::text);
        y -= ui.dp(22);
        static const char* keys[] = {"Objective", "Quest spot", "Quest (!)", "Return (?)", "Person", "Enemy", "Fire", "Not explored"};
        static const char* icons[] = {"map_objective", "map_beacon", "map_quest_new", "map_quest_done", "map_person", "map_enemy", "map_fire"};
        // a dark plate under the legend so it reads over bright ground
        Rect plate{left - ui.dp(8), y - 7 * ui.dp(17) - ui.dp(18), ui.dp(130), 7 * ui.dp(17) + ui.dp(32)};
        ui.panel(plate, "ui_panel_small", Color{255, 255, 255, 220});
        for (int i = 0; i < 8; i++) {
            float ky = y - (7 - i) * ui.dp(17), kx = left + ui.dp(6);
            if (i == 7) {
                Rect sw = Rect::centered(kx, ky - ui.dp(4), ui.dp(11), ui.dp(11));
                ui.c.fill(sw, col::goldDim); ui.c.fill(sw.inset(1), Color{58, 63, 76, 255});
            } else mark(ui, icons[i], kx, ky - ui.dp(4), ui.dp(i == 4 || i == 5 ? 8.0f : 13.0f));
            ui.text(keys[i], kx + ui.dp(12), ky - ui.dp(4) - ui.lineH(11) * 0.45f, 11, col::text);
        }
        ui.textShadow("Drag to move  \xC2\xB7  wheel to zoom  \xC2\xB7  point at a number for names", W - ui.dp(16), H - ui.dp(12) - ui.lineH(11), 11,
                      col::text, Align::RIGHT);

        // The controls.
        if (ui.iconButton(zoomIn, "ui_plus")) zoomAt(cx, cy, 1.4f, cx, cy, fit);
        if (ui.iconButton(zoomOut, "ui_minus")) zoomAt(cx, cy, 1 / 1.4f, cx, cy, fit);
        if (ui.button(recentre, "RECENTRE", smallGold())) { zoom_ = 1; panX_ = panZ_ = 0; }
        if (ui.button({W - ui.dp(150), ui.dp(204), ui.dp(140), ui.dp(36)}, "FIND ME", smallGold())) {
            zoom_ = std::max(zoom_, 2.5f); panX_ = playerX_ - centreX_; panZ_ = playerZ_;
        }
        if (pointed) {   // who's there, on a small panel by the pointer
            float tw = 0;
            for (auto& [who, rank] : pointed->who) tw = std::max(tw, ui.textWidth(who, 12));
            float rh = ui.lineH(12) + ui.dp(2), pw = tw + ui.dp(44), ph = pointed->who.size() * rh + ui.dp(18);
            Rect p{std::min(ui.in.mx + ui.dp(16), W - pw - ui.dp(6)), std::clamp(ui.in.my - ph * 0.5f, ui.dp(6), std::max(ui.dp(6), H - ph - ui.dp(6))), pw, ph};
            ui.panel(p, "ui_panel_small");
            float ry = p.y + ui.dp(9);
            for (auto& [who, rank] : pointed->who) {
                mark(ui, rank == 2 ? "map_quest_done" : rank == 1 ? "map_quest_new" : "map_person", p.x + ui.dp(18), ry + rh * 0.5f, ui.dp(rank ? 13.0f : 8.0f));
                ui.text(who, p.x + ui.dp(30), ry, 12, rank ? col::goldLight : col::text);
                ry += rh;
            }
        }
        if (ui.backButton(bar0)) { sh.pop(); return; }
    }

private:
    void zoomAt(float px, float py, float k, float cx, float cy, float fit) {
        float nz = std::clamp(zoom_ * k, 0.6f, 12.0f);
        // the world point under (px, py) stays under it
        float s0 = fit * zoom_, s1 = fit * nz;
        const float centreX_ = feed_.centreX;
        float wx = centreX_ + panX_ + (px - cx) / s0, wz = panZ_ + (py - cy) / s0;
        panX_ = wx - (px - cx) / s1 - centreX_;
        panZ_ = wz - (py - cy) / s1;
        zoom_ = nz;
    }

    // A map mark: one of the steel-and-gold pictures, `size` px across.
    void mark(Ui& ui, const char* icon, float x, float y, float size) {
        ui.c.imageFit(ui.tex(icon), Rect::centered(x, y, size, size));
    }

    // Where a mark sits: words keep off it.
    void keep(float x, float y, float size) { placed_.push_back(Rect::centered(x, y, size, size)); }

    // A name by its mark: under it, over it, to the right or the left, whichever is free first; with no room it's left off.
    bool label(Ui& ui, const std::string& s, float x, float y, float size, float sizeDp, Color c) {
        float w = ui.textWidth(s, sizeDp) + ui.dp(6), h = ui.lineH(sizeDp), g = size * 0.5f + ui.dp(2);
        const Rect spots[] = {{x - w / 2, y + g, w, h}, {x - w / 2, y - g - h, w, h}, {x + g, y - h / 2, w, h}, {x - g - w, y - h / 2, w, h},
                              {x - w / 2, y + g + h, w, h}, {x - w / 2, y - g - 2 * h, w, h}};
        for (const Rect& r : spots) {
            bool free = true;
            for (auto& p : placed_) if (r.x < p.right() && p.x < r.right() && r.y < p.bottom() && p.y < r.bottom()) { free = false; break; }
            if (!free) continue;
            placed_.push_back(r);
            ui.textShadow(s, r.cx(), r.y, sizeDp, c, Align::CENTER);
            return true;
        }
        return false;
    }

    MapFeed feed_;
    std::vector<Rect> placed_;
    float zoom_ = 1, panX_ = 0, panZ_ = 0;
    bool dragging_ = false;
    float lastX_ = 0, lastY_ = 0;
    bool dragged_ = false; float downX_ = 0, downY_ = 0;   // the press became a drag: not a click on a mark
    bool goTo_ = false; float goX_ = 0, goZ_ = 0;
};

}  // namespace

std::unique_ptr<Screen> makeMap() { return std::make_unique<MapScreen>(); }
std::unique_ptr<Screen> makeMapAt(float x, float z) { return std::make_unique<MapScreen>(x, z); }

// The HUD's docked map (MiniMapView.kt, full = false): kDockedRadius metres round you, north up, inside the
// steel frame; the objective sits on its rim when it's off the edge.
void drawMiniMap(Ui& ui, Shell& sh, Rect frame) {
    static MapFeed feed;
    constexpr float kDockedRadius = 40.0f;
    feed.poll(sh, 0.2, false);
    Rect area = frame.inset(ui.dp(7) * frame.w / ui.dp(90));   // the frame's border, as the phone's 7 dp of 90
    ui.c.fill(area, Color{26, 29, 37, 255});
    float scale = area.w / (2.0f * kDockedRadius);
    float px = feed.playerX, pz = feed.playerZ;
    auto sx = [&](float x) { return area.cx() + (x - px) * scale; };
    auto sy = [&](float z) { return area.cy() + (z - pz) * scale; };

    // The ground and the fog: the window of the zone's picture round you, cut by UV (the canvas can't clip).
    if (feed.base.ok() && feed.half > 0) {
        float x0 = std::max(px - kDockedRadius, feed.centreX - feed.half), x1 = std::min(px + kDockedRadius, feed.centreX + feed.half);
        float z0 = std::max(pz - kDockedRadius, -feed.half), z1 = std::min(pz + kDockedRadius, feed.half);
        if (x1 > x0 && z1 > z0) {
            float side = 2.0f * feed.half, wx = feed.centreX - feed.half, wz = -feed.half;
            Rect r{sx(x0), sy(z0), (x1 - x0) * scale, (z1 - z0) * scale};
            float u0 = (x0 - wx) / side, u1 = (x1 - wx) / side, v0 = (z0 - wz) / side, v1 = (z1 - wz) / side;
            ui.c.quad(feed.base, r, u0, v0, u1, v1, col::white);
            if (feed.fog.ok()) ui.c.quad(feed.fog, r, u0, v0, u1, v1, col::white);
        }
    }

    auto mark = [&](const char* icon, float x, float y, float size) {
        if (!area.has(x, y)) return;
        ui.c.imageFit(ui.tex(icon), Rect::centered(x, y, size, size));
    };
    float tp = ui.dp(1) * frame.w / ui.dp(90);
    for (auto& m : feed.markers) if (m[0] == "C") mark("map_fire", sx(toF(m[1])), sy(toF(m[2])), 9 * tp);
    for (auto& m : feed.markers) if (m[0] == "B") mark("map_beacon", sx(toF(m[1])), sy(toF(m[2])), 10 * tp);
    for (auto& m : feed.markers) if (m[0] == "E") mark("map_enemy", sx(toF(m[1])), sy(toF(m[2])), 6.5f * tp);
    for (auto& m : feed.markers) if (m[0] == "N" && m.size() > 4) {
        float x = sx(toF(m[1])), y = sy(toF(m[2]));
        if (m[4] == "1") mark("map_quest_new", x, y, 12 * tp);
        else if (m[4] == "2") mark("map_quest_done", x, y, 12 * tp);
        else mark("map_person", x, y, 5.5f * tp);
    }
    for (auto& m : feed.markers) if (m[0] == "Q") {
        float x = sx(toF(m[1])), y = sy(toF(m[2]));
        Rect edge = area.inset(ui.dp(6));
        bool off = !edge.has(x, y);
        if (off) {
            float dx = x - area.cx(), dy = y - area.cy();
            float k = std::min(std::fabs((edge.w / 2) / std::max(std::fabs(dx), 0.01f)), std::fabs((edge.h / 2) / std::max(std::fabs(dy), 0.01f)));
            x = area.cx() + dx * k; y = area.cy() + dy * k;
        }
        mark("map_objective", x, y, (off ? 10.0f : 13.0f) * tp);
    }
    rotatedSprite(ui, ui.tex("map_player"), area.cx(), area.cy(), 13 * tp, 180.0f - feed.playerYaw, col::white);
    ui.panel(frame, "ui_minimap_frame");
    ui.textShadow("N", area.cx(), area.y + ui.dp(1), 10, col::goldLight, Align::CENTER);
}

}  // namespace ui
