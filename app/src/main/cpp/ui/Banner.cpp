// The reward banner (QuestRewards.kt's RewardBanner): a medallion in a turning crown of light, a ribbon naming
// what was done, sparks, and the rewards coming up one by one. Each kind has its colours:
//   0 a daily task  gold            1 the day's chest   gold, more light, a bigger burst
//   2 a weekly task violet and gold 3 the week's chest  violet and white, the biggest
//   4 a camp freed  gold            5 a legendary found gold
//   6 the first boss, beaten gold
// Banners queue and show one at a time, 4 s (a chest 5.2 s); clicks pass through. The light is additive:
// textures made here with colour and no alpha (the canvas blends premultiplied, so they add).
#include "Shell.h"
#include "Screens.h"

#include <algorithm>
#include <cmath>
#include <random>

#include "Renderer.h"

namespace ui {

namespace {

std::vector<std::string> splitOn(const std::string& s, char sep) {
    std::vector<std::string> out; std::string cur;
    for (char c : s) { if (c == sep) { out.push_back(cur); cur.clear(); } else cur += c; }
    out.push_back(cur);
    return out;
}

// OvershootInterpolator(tension)
float overshoot(float t, float tension) {
    t = std::clamp(t, 0.0f, 1.0f) - 1.0f;
    return t * t * ((tension + 1) * t + tension) + 1.0f;
}
float decelerate(float t) { t = std::clamp(t, 0.0f, 1.0f); return 1.0f - (1.0f - t) * (1.0f - t); }

std::string lower(std::string s) { for (auto& c : s) c = (char) std::tolower((unsigned char) c); return s; }

}  // namespace

void Shell::addBanner(const std::string& row) {
    auto f = splitOn(row, '|');
    if (f.size() < 3) return;
    Banner b;
    b.kind = atoi(f[0].c_str());
    b.title = f[1];
    for (auto& p : splitOn(f[2], ';')) if (!p.empty() && p.find_first_not_of(' ') != std::string::npos) b.pays.push_back(p);
    banners_.push_back(std::move(b));
    if (banners_.size() == 1) bannerAt_ = time;   // nothing showing: this one starts now
}

// A soft round glow (colour with alpha 0, so it adds): the banner's light, the pending-points glow.
const Texture& Shell::glowTexture() {
    if (!glowTex_.ok()) {
        const int n = 64;
        std::vector<uint8_t> px((size_t) n * n * 4, 0);
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++) {
                float d = std::hypot(x + 0.5f - n / 2.0f, y + 0.5f - n / 2.0f) / (n / 2.0f);
                float v = std::clamp(1.0f - d, 0.0f, 1.0f); v = v * v;
                uint8_t* p = &px[((size_t) y * n + x) * 4];
                p[0] = p[1] = p[2] = (uint8_t) (255 * v);
            }
        glowTex_ = ui.makeTexture(px, n, n);
    }
    return glowTex_;
}

void Shell::drawBanner(float W, float H) {
    if (banners_.empty()) return;
    static double heldTill = 0;   // the first boss's waits for what's said over him
    // (And none comes down over a story's fight: "Daily task complete" hid the first boss mid-swing.)
    if (banners_.front().kind == 6 && talking()) heldTill = time + 0.5;
    if (!r.storyFight().empty()) heldTill = time + 0.5;
    if (time < heldTill) { bannerAt_ = time; return; }
    glowTexture();
    // The ray: a thin wedge from its apex, fading outward.
    if (!rayTex_.ok()) {
        const int L = 128, Wd = 16;
        std::vector<uint8_t> rp((size_t) L * Wd * 4, 0);
        for (int y = 0; y < Wd; y++)
            for (int x = 0; x < L; x++) {
                float along = (x + 0.5f) / L, across = std::fabs((y + 0.5f) / Wd - 0.5f) * 2.0f;
                float edge = std::clamp((along - across) * 6.0f, 0.0f, 1.0f);   // inside the wedge, soft-sided
                float v = edge * (1.0f - along);
                uint8_t* p = &rp[((size_t) y * L + x) * 4];
                p[0] = p[1] = p[2] = (uint8_t) (255 * v);
            }
        rayTex_ = ui.makeTexture(rp, L, Wd);
    }

    Banner& b = banners_.front();
    float t = (float) (time - bannerAt_);
    bool weekly = b.kind == 2 || b.kind == 3, chest = b.kind == 1 || b.kind == 3;
    float hold = chest ? 5.2f : 4.0f;
    if (t > hold + 0.26f) {   // gone: the next one
        banners_.erase(banners_.begin());
        sparks_.clear();
        if (!banners_.empty()) bannerAt_ = time;
        return;
    }
    static double lastSound = -100;
    if (lastSound < bannerAt_) {   // its first frame: the sound and the burst
        lastSound = time;
        sfx("quest");
        float k = b.kind == 3 ? 2.2f : chest || weekly ? 1.6f : 1.1f;
        static std::mt19937 g(1234);
        std::uniform_real_distribution<float> u(0.0f, 1.0f);
        sparks_.clear();
        int count = (int) (30 * k);
        for (int i = 0; i < count; i++) {
            float a = u(g) * 6.2832f, sp = ui.dp(90 + 230 * u(g)) * std::sqrt(k);
            sparks_.push_back({W * 0.5f, ui.dp(104), std::cos(a) * sp, std::sin(a) * sp - ui.dp(60), 0.6f + 0.6f * u(g), ui.dp(5 + 7 * u(g))});
        }
    }
    float alpha = t < 0.18f ? t / 0.18f : t > hold ? 1.0f - (t - hold) / 0.26f : 1.0f;
    alpha = std::clamp(alpha, 0.0f, 1.0f);
    bannerSpin_ += dt * 14.0f;
    float grow = overshoot(t / 0.62f, 2.2f);

    Color main = weekly ? Color{170, 120, 255, 255} : Color{255, 196, 80, 255};
    Color hot = b.kind == 3 ? Color{255, 255, 255, 255} : weekly ? Color{230, 200, 255, 255} : Color{255, 240, 190, 255};
    float cx = W * 0.5f, cy = ui.dp(104);
    // The screen dims a little so it reads over the fight.
    ui.c.fill({0, 0, W, H}, Color{0, 0, 0, (uint8_t) (70 * alpha)});
    // Glow: the hot middle in the main colour's wider light.
    float gr = ui.dp(150 + (chest ? 90 : 40)) * grow;
    if (gr > 1) {
        ui.c.image(glowTex_, Rect::centered(cx, cy, gr * 2, gr * 2), main.alpha(0.55f * alpha));
        ui.c.image(glowTex_, Rect::centered(cx, cy, gr * 0.9f, gr * 0.9f), hot.alpha(0.8f * alpha));
    }
    // Rays: two sets turning opposite ways.
    int n = chest ? 20 : 14;
    float len = ui.dp(chest ? 260 : 190) * grow;
    if (len > 2)
        for (int set = 0; set < 2; set++) {
            float dir = set == 0 ? 1.0f : -0.6f, half = set == 0 ? 4.5f : 2.5f;
            int rays = set == 0 ? n : n / 2;
            float wide = 2.0f * len * std::tan(half * 3.14159265f / 180.0f);
            for (int i = 0; i < rays; i++) {
                float deg = bannerSpin_ * dir + i * 360.0f / rays, a = deg * 3.14159265f / 180.0f;
                ui.c.quadTurned(rayTex_, cx + std::cos(a) * len * 0.5f, cy + std::sin(a) * len * 0.5f, len, wide, deg,
                                main.alpha((set == 0 ? 0.59f : 0.43f) * alpha));
            }
        }
    // The medallion: struck gold with its star (amethyst for the week), turning slowly.
    float r = ui.dp(54) * grow;
    if (r > 1) rotatedSprite(ui, ui.tex(weekly ? "ui_medallion_violet" : "ui_medallion"), cx, cy, 2.1f * r, bannerSpin_ * 0.4f, col::white.alpha(alpha));
    // Sparks.
    for (auto& s : sparks_) {
        s.life -= dt;
        if (s.life <= 0) continue;
        s.vy += ui.dp(260) * dt; s.x += s.vx * dt; s.y += s.vy * dt;
        ui.c.image(glowTex_, Rect::centered(s.x, s.y, s.size, s.size), hot.alpha(std::min(1.0f, s.life * 1.6f) * alpha));
    }
    // The ribbon across the medallion's foot: in from a sliver, overshooting.
    static const char* const kRibbon[] = {"DAILY TASK COMPLETE", "DAILY CHEST OPENED", "WEEKLY TASK COMPLETE", "WEEKLY CHEST OPENED",
                                          "CAMP FREED", "LEGENDARY FOUND", "BOSS BEATEN"};
    const char* label = b.kind >= 0 && b.kind <= 6 ? kRibbon[b.kind] : "WEEKLY CHEST OPENED";
    float rt = (t - 0.22f) / 0.34f;
    if (rt > 0) {
        float sx = 0.2f + 0.8f * overshoot(rt, 1.6f), ra = std::clamp(rt, 0.0f, 1.0f) * alpha;
        Rect rib = Rect::centered(cx, ui.dp(168) + ui.dp(33), ui.dp(460) * sx, ui.dp(66));
        ui.panel(rib, weekly ? "ui_ribbon_violet" : "ui_ribbon", col::white.alpha(ra));
        float size = 19;
        while (size > 10 && ui.textWidth(label, size) > rib.w - ui.dp(70)) size -= 1;
        if (sx > 0.6f) ui.textShadow(label, cx, rib.y + rib.h * 0.37f - ui.lineH(size) * 0.42f, size, Color{255, 240, 200, 255}.alpha(ra), Align::CENTER);
    }
    // What was done.
    float tt = std::clamp((t - 0.38f) / 0.3f, 0.0f, 1.0f) * alpha;
    if (tt > 0) {
        Rect tr{cx - ui.dp(280), ui.dp(238), ui.dp(560), ui.lineH(15) * 2};
        ui.textShadow(b.title, cx, tr.y, 15, Color{250, 238, 206, 255}.alpha(tt), Align::CENTER);
    }
    // The rewards, rising one by one: each its picture (gold, a stone, a bar; a star for the rest) and amount.
    float chipH = ui.dp(40), gapC = ui.dp(10), total = 0;
    std::vector<float> widths;
    for (auto& p : b.pays) { float w = ui.dp(8) + ui.dp(30) + ui.dp(6) + ui.textWidth(p, 13) + ui.dp(12); widths.push_back(w); total += w; }
    total += gapC * std::max(0, (int) b.pays.size() - 1);
    float x = cx - total / 2;
    for (size_t i = 0; i < b.pays.size(); i++) {
        float ct = (t - 0.52f - 0.17f * i) / 0.28f;
        if (ct > 0) {
            float e = decelerate(ct), ca = std::clamp(ct, 0.0f, 1.0f) * alpha;
            Rect chip{x, ui.dp(272) + ui.dp(18) * (1 - e), widths[i], chipH};
            ui.panel(chip, weekly ? "ui_box_violet" : "ui_box_lit", col::white.alpha(ca));
            std::string l = lower(b.pays[i]), icon;
            if (l.find("gold") != std::string::npos) icon = "gold";
            else if (l.find("mana stone") != std::string::npos) {
                for (const char* gname : {"legendary", "rare", "uncommon", "common"}) if (l.find(gname) != std::string::npos) { icon = std::string("stone_") + gname; break; }
            } else if (l.find("steel bar") != std::string::npos) icon = "bar_steel";
            else if (l.find("iron bar") != std::string::npos) icon = "bar_iron";
            if (icon.empty() || !ui.tex(icon).ok()) icon = weekly ? "ui_star_violet" : "ui_star";
            Rect ir{chip.x + ui.dp(8), chip.cy() - ui.dp(15), ui.dp(30), ui.dp(30)};
            ui.c.imageFit(ui.tex(icon), ir, col::white.alpha(ca));
            ui.text(b.pays[i], ir.right() + ui.dp(6), chip.cy() - ui.lineH(13) * 0.45f, 13, Color{250, 238, 206, 255}.alpha(ca));
        }
        x += widths[i] + gapC;
    }
}

}  // namespace ui
