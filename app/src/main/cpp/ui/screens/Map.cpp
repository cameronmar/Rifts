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

// A picture turned deg degrees clockwise about its centre, `size` px across. The canvas only draws upright
// quads, so the square is cut into small cells, each showing the bit of the picture that turns onto it.
void rotatedSprite(Ui& ui, const Texture& t, float cx, float cy, float size, float deg) {
    if (!t.ok()) return;
    int n = std::clamp((int) (size / 1.5f), 6, 28);
    float cell = size / n, a = deg * 3.14159265f / 180.0f, cs = std::cos(a), sn = std::sin(a), du = 1.0f / n;
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            // the cell's centre relative to the sprite's, turned back into the picture
            float dx = (i + 0.5f) * cell - size * 0.5f, dy = (j + 0.5f) * cell - size * 0.5f;
            float u = 0.5f + (dx * cs + dy * sn) / size, v = 0.5f + (-dx * sn + dy * cs) / size;
            if (u < 0 || v < 0 || u > 1 || v > 1) continue;
            ui.c.quad(t, {cx - size * 0.5f + i * cell, cy - size * 0.5f + j * cell, cell + 0.4f, cell + 0.4f},
                      u - du * 0.5f, v - du * 0.5f, u + du * 0.5f, v + du * 0.5f, col::white);
        }
}

class MapScreen : public Screen {
public:
    ~MapScreen() override {
        GLuint ids[2] = {base_.id, fog_.id};
        if (ids[0] || ids[1]) glDeleteTextures(2, ids);
    }
    const char* name() const override { return "map"; }

    void draw(Ui& ui, Shell& sh) override {
        poll(sh);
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
        Rect closeR{W - ui.dp(54), ui.dp(10), ui.dp(44), ui.dp(44)};
        Rect zoomIn{W - ui.dp(54), ui.dp(64), ui.dp(44), ui.dp(44)}, zoomOut{W - ui.dp(54), ui.dp(112), ui.dp(44), ui.dp(44)};
        Rect recentre{W - ui.dp(150), ui.dp(162), ui.dp(140), ui.dp(36)};
        bool onControl = closeR.has(ui.in.mx, ui.in.my) || zoomIn.has(ui.in.mx, ui.in.my) || zoomOut.has(ui.in.mx, ui.in.my) ||
                         recentre.has(ui.in.mx, ui.in.my);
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

        ui.c.fill(area, Color{10, 10, 14, 255});
        Rect worldR{sx(centreX_ - half_), sy(-half_), 2 * half_ * scale, 2 * half_ * scale};
        if (base_.ok()) ui.c.image(base_, worldR);
        if (fog_.ok()) ui.c.image(fog_, worldR);

        float tp = ui.dp(1) * std::min(1.8f, std::sqrt(zoom_));   // marks grow a little as you zoom in
        placed_.clear();
        // Places' names, under the markers.
        for (auto& m : markers_) if (m[0] == "L" && m.size() > 3) placeLabel(ui, m[3], sx(toF(m[1])), sy(toF(m[2])) - ui.dp(34), 13, col::goldLight);
        for (auto& m : markers_) if (m[0] == "C") mark(ui, "map_fire", sx(toF(m[1])), sy(toF(m[2])), 10 * tp);
        for (auto& m : markers_) if (m[0] == "B") mark(ui, "map_beacon", sx(toF(m[1])), sy(toF(m[2])), 11 * tp);
        for (auto& m : markers_) if (m[0] == "E") mark(ui, "map_enemy", sx(toF(m[1])), sy(toF(m[2])), 7.5f * tp);
        // People: ! has something for you, ? is waiting for you.
        for (auto& m : markers_) if (m[0] == "N" && m.size() > 4) {
            float x = sx(toF(m[1])), y = sy(toF(m[2]));
            if (m[4] == "1") mark(ui, "map_quest_new", x, y, 14 * tp);
            else if (m[4] == "2") mark(ui, "map_quest_done", x, y, 14 * tp);
            else mark(ui, "map_person", x, y, 6.5f * tp);
            placeLabel(ui, m[3], x, y + 16 * tp, 10, col::text);
        }
        // The tracked objective: a gold-set topaz, on the rim when it's off the screen.
        for (auto& m : markers_) if (m[0] == "Q") {
            float x = sx(toF(m[1])), y = sy(toF(m[2]));
            Rect edge = area.inset(ui.dp(7));
            bool off = !edge.has(x, y);
            if (off) {
                float dx = x - cx, dy = y - cy;
                float k = std::min(std::fabs((edge.w / 2) / std::max(std::fabs(dx), 0.01f)), std::fabs((edge.h / 2) / std::max(std::fabs(dy), 0.01f)));
                x = cx + dx * k; y = cy + dy * k;
            }
            mark(ui, "map_objective", x, y, (off ? 12.0f : 15.0f) * tp);
            if (m.size() > 3) ui.textShadow(m[3], x, y - 10 * tp - ui.lineH(11), 11, col::goldLight, Align::CENTER);
        }
        // You: a steel arrowhead the way you face. Yaw 0 faces +z (down the map); the picture points up.
        rotatedSprite(ui, ui.tex("map_player"), sx(playerX_), sy(playerZ_), 16 * tp, 180.0f - playerYaw_);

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
        static const char* keys[] = {"Objective", "Quest spot", "Quest (!)", "Return (?)", "Person", "Enemy", "Fire"};
        static const char* icons[] = {"map_objective", "map_beacon", "map_quest_new", "map_quest_done", "map_person", "map_enemy", "map_fire"};
        // a dark plate under the legend so it reads over bright ground
        Rect plate{left - ui.dp(8), y - 6 * ui.dp(17) - ui.dp(18), ui.dp(130), 6 * ui.dp(17) + ui.dp(32)};
        ui.panel(plate, "ui_panel_small", Color{255, 255, 255, 220});
        for (int i = 0; i < 7; i++) {
            float ky = y - (6 - i) * ui.dp(17), kx = left + ui.dp(6);
            mark(ui, icons[i], kx, ky - ui.dp(4), ui.dp(i == 4 || i == 5 ? 8.0f : 13.0f));
            ui.text(keys[i], kx + ui.dp(12), ky - ui.dp(4) - ui.lineH(11) * 0.45f, 11, col::text);
        }
        ui.textShadow("Drag to move  \xC2\xB7  wheel to zoom  \xC2\xB7  M or Esc to close", W - ui.dp(16), H - ui.dp(12) - ui.lineH(11), 11,
                      col::textDim, Align::RIGHT);

        // The controls.
        if (ui.iconButton(zoomIn, "ui_plus")) zoomAt(cx, cy, 1.4f, cx, cy, fit);
        if (ui.iconButton(zoomOut, "ui_minus")) zoomAt(cx, cy, 1 / 1.4f, cx, cy, fit);
        if (ui.button(recentre, "RECENTRE", smallGold())) { zoom_ = 1; panX_ = panZ_ = 0; }
        if (ui.button({W - ui.dp(150), ui.dp(204), ui.dp(140), ui.dp(36)}, "FIND ME", smallGold())) {
            zoom_ = std::max(zoom_, 2.5f); panX_ = playerX_ - centreX_; panZ_ = playerZ_;
        }
        bool held = ui.in.down && closeR.has(ui.in.mx, ui.in.my);
        ui.c.imageFit(ui.tex(held ? "ui_close_button_pressed" : "ui_close_button"), closeR);
        if (ui.clicked(closeR)) { sh.pop(); return; }
    }

private:
    void zoomAt(float px, float py, float k, float cx, float cy, float fit) {
        float nz = std::clamp(zoom_ * k, 0.6f, 12.0f);
        // the world point under (px, py) stays under it
        float s0 = fit * zoom_, s1 = fit * nz;
        float wx = centreX_ + panX_ + (px - cx) / s0, wz = panZ_ + (py - cy) / s0;
        panX_ = wx - (px - cx) / s1 - centreX_;
        panZ_ = wz - (py - cy) / s1;
        zoom_ = nz;
    }

    void poll(Shell& sh) {
        double now = sh.time;
        if (now < nextPoll_) return;
        nextPoll_ = now + 0.25;
        // A new world comes with a new version; otherwise a fresh copy now and then, for the pieces the story
        // takes away or brings (a cage, a wall).
        bool stale = now - lastImage_ > 8.0;
        if (stale || baseVersion_ == 0 || Terrain::mapVersion() != baseVersion_) {
            std::vector<int32_t> px;
            float half = 0, centreX = 0; int version = 0;
            if (sh.r.mapImage(px, half, centreX, version) && !px.empty()) {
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
                uploadTo(base_, rgba, n, n);
                baseVersion_ = version; half_ = half; centreX_ = centreX;
            }
            lastImage_ = now;
        }
        auto fog = sh.r.mapFog();
        if (fog.size() == (size_t) kGrid * kGrid) {
            std::vector<uint8_t> rgba((size_t) kGrid * kGrid * 4, 0);
            for (int x = 0; x < kGrid; x++)
                for (int z = 0; z < kGrid; z++) {
                    if (fog[x * kGrid + z]) continue;
                    uint8_t* p = &rgba[(z * kGrid + x) * 4];   // argb(235, 12, 12, 16), premultiplied
                    p[0] = 11; p[1] = 11; p[2] = 15; p[3] = 235;
                }
            uploadTo(fog_, rgba, kGrid, kGrid);
        }
        markers_.clear();
        for (auto& row : sh.r.mapMarkers()) {
            auto f = split(row, '|');
            if (f.size() < 3) continue;
            if (f[0] == "P") { playerX_ = toF(f[1]); playerZ_ = toF(f[2]); playerYaw_ = f.size() > 3 ? toF(f[3]) : 0.0f; }
            markers_.push_back(std::move(f));
        }
    }

    // A map mark: one of the steel-and-gold pictures, `size` px across.
    void mark(Ui& ui, const char* icon, float x, float y, float size) {
        ui.c.imageFit(ui.tex(icon), Rect::centered(x, y, size, size));
    }

    // Names: one that would overlap a name already drawn is left off (the den's people stand close together).
    void placeLabel(Ui& ui, const std::string& s, float x, float yBaseline, float sizeDp, Color c) {
        float w = ui.textWidth(s, sizeDp), h = ui.lineH(sizeDp);
        float top = yBaseline - h * 0.8f;
        Rect r{x - w / 2 - ui.dp(2), top, w + ui.dp(4), h};
        for (auto& p : placed_)
            if (r.x < p.right() && p.x < r.right() && r.y < p.bottom() && p.y < r.bottom()) return;
        placed_.push_back(r);
        ui.textShadow(s, x, top, sizeDp, c, Align::CENTER);
    }

    Texture base_, fog_;
    int baseVersion_ = 0;
    float half_ = 100, centreX_ = 0;
    double lastImage_ = -100, nextPoll_ = 0;
    std::vector<std::vector<std::string>> markers_;
    float playerX_ = 0, playerZ_ = 0, playerYaw_ = 0;
    std::vector<Rect> placed_;
    float zoom_ = 1, panX_ = 0, panZ_ = 0;
    bool dragging_ = false;
    float lastX_ = 0, lastY_ = 0;
};

}  // namespace

std::unique_ptr<Screen> makeMap() { return std::make_unique<MapScreen>(); }

}  // namespace ui
