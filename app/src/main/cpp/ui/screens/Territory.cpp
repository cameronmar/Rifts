// The territory map (TerritoryMapScreen.kt; TerritorySystem.h; docs/TERRITORY_BRIEF.md sections 3-4): the 22
// territories of season one with their state and owner, the roads between them, and the two world strength
// counters (yours and the Broker's). Click a territory for what's known of it and what can be done there; the
// Broker's open leads sit at the top of the panel. Shows rows and sends requests; the rules are native.
// Native side: Renderer::getTerritoryRows() / territoryAction().
#include "../Screens.h"

#include "Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>

namespace ui {

namespace {

std::vector<std::string> split(const std::string& s, char d) {
    std::vector<std::string> out;
    size_t a = 0;
    for (;;) {
        size_t b = s.find(d, a);
        out.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos) break;
        a = b + 1;
    }
    return out;
}
long long toLL(const std::string& s, long long def = 0) {
    if (s.empty()) return def;
    char* e = nullptr; long long v = strtoll(s.c_str(), &e, 10);
    return e && *e == 0 ? v : def;
}
int toInt(const std::string& s, int def = 0) { return (int) toLL(s, def); }
std::string at(const std::vector<std::string>& f, size_t i) { return i < f.size() ? f[i] : std::string(); }
std::string upper(std::string s) { for (auto& c : s) c = (char) toupper((unsigned char) c); return s; }
std::string replaceAll(std::string s, const std::string& a, const std::string& b) {
    for (size_t p = 0; (p = s.find(a, p)) != std::string::npos; p += b.size()) s.replace(p, a.size(), b);
    return s;
}
std::string noThe(const std::string& s) { return s.rfind("The ", 0) == 0 ? s.substr(4) : s; }
std::string hm(long long s) { return std::to_string(s / 3600) + " h " + std::to_string((s % 3600) / 60) + " min"; }
const char* MID = "  \xC2\xB7  ";

// A column of wrapped lines, rows of buttons and cards, measured then drawn (the Kotlin LinearLayouts).
// Clicks are kept and run once drawing is done, so the data isn't changed under the loop.
struct Flow {
    struct Btn { std::string label; std::function<void()> run; };
    enum Kind { TEXT, ROW, CARD, CARD_END };
    struct Item {
        Kind kind; std::string text; float size = 11; Color color = col::text; float padTop = 0, padBottom = 0;
        std::string icon;               // a sprite after the line (the star, the skull)
        std::vector<Btn> btns; float rowH = 38;
        std::function<void()> onClick;  // a card's
        float h = 0;                    // measured (a card: its whole height)
    };
    std::vector<Item> items;
    void text(const std::string& s, float size, Color c, float padTop = 0, const std::string& icon = "") {
        Item i{TEXT, s, size, c, padTop}; i.icon = icon; items.push_back(std::move(i));
    }
    void row(std::vector<Btn> b, float h = 38) { Item i{ROW}; i.btns = std::move(b); i.rowH = h; items.push_back(std::move(i)); }
    void card(std::function<void()> click) { Item i{CARD}; i.onClick = std::move(click); items.push_back(std::move(i)); }
    void cardEnd() { items.push_back(Item{CARD_END}); }

    float measure(Ui& ui, float w) {
        float y = 0;
        std::vector<std::pair<size_t, float>> cards;
        float inset = 0;
        for (size_t k = 0; k < items.size(); k++) {
            Item& it = items[k];
            float ww = w - inset;
            if (it.kind == TEXT) {
                float iw = it.icon.empty() ? 0 : ui.dp(it.size + 4);
                it.h = it.padTop + ui.font.wrap(it.text, ui.dp(it.size), ww - iw).size() * ui.lineH(it.size) + it.padBottom;
            } else if (it.kind == ROW) it.h = ui.dp(it.rowH == 34 ? 4 : 6) + ui.dp(it.rowH);
            else if (it.kind == CARD) { cards.push_back({k, y}); y += ui.dp(5); inset += ui.dp(16); continue; }
            else if (it.kind == CARD_END && !cards.empty()) {
                y += ui.dp(6);
                items[cards.back().first].h = y - cards.back().second;
                cards.pop_back(); inset -= ui.dp(16);
                y += ui.dp(6);   // the card's bottom margin
                continue;
            }
            y += it.h;
        }
        return y;
    }

    std::function<void()> pending;
    void draw(Ui& ui, float x0, float y, float w) {
        float x = x0;
        std::vector<Rect> cards;
        for (auto& it : items) {
            float ww = w - (x - x0) * 2;
            if (it.kind == CARD) {
                Rect r{x, y, ww, it.h};
                ui.panel(r, "ui_box");
                if (it.onClick && ui.clicked(r) && !pending) pending = it.onClick;
                if (ui.hovered(r)) ui.c.fill(r.inset(ui.dp(3)), Color{227, 184, 92, 14});
                cards.push_back(r);
                x += ui.dp(8); y += ui.dp(5);
                continue;
            }
            if (it.kind == CARD_END) {
                if (!cards.empty()) { y = cards.back().bottom() + ui.dp(6); cards.pop_back(); }
                x -= ui.dp(8);
                continue;
            }
            if (it.kind == TEXT) {
                float iw = it.icon.empty() ? 0 : ui.dp(it.size + 4);
                auto lines = ui.font.wrap(it.text, ui.dp(it.size), ww - iw);
                float ly = y + it.padTop;
                for (size_t i = 0; i < lines.size(); i++) {
                    float tw = ui.text(lines[i], x, ly, it.size, it.color);
                    if (i + 1 == lines.size() && !it.icon.empty())
                        ui.c.imageFit(ui.tex(it.icon), {x + tw + ui.dp(3), ly + ui.lineH(it.size) * 0.5f - ui.dp(it.size) * 0.5f, ui.dp(it.size), ui.dp(it.size)});
                    ly += ui.lineH(it.size);
                }
            } else if (it.kind == ROW) {
                float top = y + ui.dp(it.rowH == 34 ? 4 : 6), gap = ui.dp(4);
                float bw = (ww - gap * it.btns.size()) / std::max<size_t>(1, it.btns.size());
                for (size_t i = 0; i < it.btns.size(); i++) {
                    ButtonStyle st = goldButton(); st.text = col::text; st.textSize = 10;
                    if (ui.button({x + i * (bw + gap), top, bw, ui.dp(it.rowH)}, it.btns[i].label, st)) pending = it.btns[i].run;
                }
            }
            y += it.h;
        }
    }
};

struct Terr {
    std::vector<std::string> f;
    int index = 0; std::string id, name, region, state; bool contested = false; float x = 0, y = 0; long long timer = 0;
    int reports = 0, questsDone = 0, quests = 0, pS = 0, pM = 0, bS = 0, bM = 0, localEff = 0, brokerEff = 0, threshold = 0;
    int garrison = 0, reported = 0; std::string sub; bool handWritten = false, final_ = false; int fortify = 0; bool reachable = false;
    bool held() const { return state == "HELD" || state == "UNDER_COUNTER"; }
    explicit Terr(std::vector<std::string> v) : f(std::move(v)) {
        index = toInt(f[1]); id = f[2]; name = f[3]; region = f[4]; state = f[5]; contested = f[6] == "1";
        x = (float) atof(f[7].c_str()); y = (float) atof(f[8].c_str()); timer = toLL(f[9]);
        reports = toInt(f[10]); questsDone = toInt(f[11]); quests = toInt(f[12]);
        pS = toInt(f[13]); pM = toInt(f[14]); bS = toInt(f[15]); bM = toInt(f[16]);
        localEff = toInt(f[17]); brokerEff = toInt(f[18]); threshold = toInt(f[19]);
        garrison = toInt(f[20]); reported = toInt(f[21]); sub = f[22];
        handWritten = f[23] == "1"; final_ = f[24] == "1"; fortify = toInt(f[25]); reachable = f[26] == "1";
    }
};

class Territory : public Screen {
public:
    const char* name() const override { return "territory"; }

    void draw(Ui& ui, Shell& sh) override {
        if (sh.time >= nextRefresh_ || sh.time - lastDraw_ > 0.25) refresh(sh);   // once a second, and on open
        lastDraw_ = sh.time;
        ui.backdrop();
        float W = (float) ui.width(), H = (float) ui.height();
        Rect top{ui.dp(24), ui.dp(4), W - ui.dp(48), ui.dp(58)};
        if (drawTop(ui, sh, top)) return;
        Rect body{ui.dp(24), ui.dp(68), W - ui.dp(48), H - ui.dp(68) - ui.dp(8)};
        float mapW = (body.w - ui.dp(8)) * 1.55f / 2.55f;
        drawMap(ui, {body.x, body.y, mapW, body.h});
        drawDetail(ui, sh, {body.x + mapW + ui.dp(8), body.y, body.w - mapW - ui.dp(8), body.h});
    }

private:
    void refresh(Shell& sh) {
        nextRefresh_ = sh.time + 1.0;
        auto all = sh.r.getTerritoryRows();
        std::vector<std::string> w;
        terr_.clear(); roads_.clear(); news_.clear(); leads_.clear(); regionNames_.clear(); regionLeads_.clear();
        villain_.clear(); fates_.clear(); costs_.clear();
        for (auto& r : all) {
            if (r.size() < 2 || r[1] != '|') continue;
            auto f = split(r, '|');
            switch (r[0]) {
                case 'W': w = f; break;
                case 'K': for (size_t i = 1; i < f.size(); i++) costs_.push_back(toInt(f[i])); break;
                case 'R': if (f.size() >= 4) { regionNames_.push_back({f[1], f[2]}); regionLeads_[f[1]] = f[3]; } break;
                case 'T': if (f.size() >= 27) terr_.emplace_back(f); break;
                case 'E': if (f.size() >= 3) roads_.push_back({toInt(f[1]), toInt(f[2])}); break;
                case 'N': news_.push_back(r.substr(2)); break;
                case 'V': villain_ = f; break;
                case 'L': if (f.size() >= 12) leads_.push_back(f); break;
                case 'F': fates_ = f; break;
            }
        }
        if (w.size() < 12) return;
        world_ = w;
        int pE = toInt(w[3]), bE = toInt(w[6]);
        char share[16]; snprintf(share, sizeof share, "%.0f", atof(w[8].c_str()) * 100);
        counters_ = "You: " + w[1] + " soldiers, " + mages(w[2]) + " = " + w[3] + " strength" + MID + "The Broker: " + w[4] + " soldiers, " + mages(w[5]) + " = " + w[6] + "\n" +
                    "Held " + w[7] + " of " + std::to_string(terr_.size()) + " (" + share + "%)" + MID + "free: " + w[9] + " soldiers, " + mages(w[10]) + MID + w[11] + " gold";
        if (!at(villain_, 4).empty()) counters_ += MID + replaceAll(villain_[4], ";", ", ");
        tug_ = pE + bE > 0 ? (float) pE / (pE + bE) : 0;
        if (selected_ < 0) {
            selected_ = 0;
            for (auto& t : terr_) if (t.region == "steppe") { selected_ = t.index; break; }
        }
    }

    static std::string mages(const std::string& n) { return n == "1" ? "1 mage" : n + " mages"; }
    const Terr* terr(int i) const { for (auto& t : terr_) if (t.index == i) return &t; return nullptr; }
    std::string nameOf(int i) const { return i >= 0 && i < (int) terr_.size() ? terr_[i].name : "?"; }
    int freeTroops() const { return toInt(at(world_, 9)) + 3 * toInt(at(world_, 10)); }

    bool drawTop(Ui& ui, Shell& sh, Rect r) {
        ui.panel(r, "ui_tab_gold");
        float x = r.x + ui.dp(18);
        float tw = ui.textShadow("TERRITORIES", x, r.cy() - ui.lineH(15) * 0.45f, 15, col::gold);
        Rect back{r.right() - ui.dp(8) - ui.dp(86), r.cy() - ui.dp(18), ui.dp(86), ui.dp(36)};
        Rect mid{x + tw + ui.dp(14), r.y + ui.dp(9), back.x - ui.dp(10) - (x + tw + ui.dp(14)), r.h - ui.dp(19)};
        auto lines = ui.font.wrap(counters_, ui.dp(11), 1e9f);
        float ly = mid.y;
        for (size_t i = 0; i < lines.size() && i < 2; i++) {
            std::string l = lines[i];
            while (l.size() > 4 && ui.textWidth(l, 11) > mid.w) l.erase(l.size() - 4), l += "...";
            ui.text(l, mid.x, ly, 11, Color{236, 222, 190, 255});
            ly += ui.lineH(11);
        }
        // Your effective strength's share of both sides' (gold) against the Broker's (red).
        Rect bar{mid.x, mid.bottom() - ui.dp(7), mid.w, ui.dp(7)};
        ui.panel(bar, "ui_bar_trough");
        Rect in = bar.inset(ui.dp(1.5f));
        ui.c.fill(in, Color{150, 40, 34, 255});
        ui.c.fill({in.x, in.y, std::max(in.h, in.w * tug_), in.h}, Color{230, 190, 90, 255});
        ui.c.fill({in.x, in.y, in.w, in.h * 0.4f}, Color{255, 255, 255, 40});
        ButtonStyle st = goldButton(); st.text = col::text; st.textSize = 12;
        if (ui.button(back, "BACK", st)) { sh.pop(); return true; }
        return false;
    }

    // The map: roads, then each territory as a gem coloured by state.
    void drawMap(Ui& ui, Rect r) {
        ui.panel(r, "ui_box");
        float m = ui.dp(26);
        auto px = [&](float x) { return r.x + m + x * (r.w - 2 * m); };
        auto py = [&](float y) { return r.y + m + y * (r.h - 2 * m); };
        // Region names, faint, each at its own clear spot.
        struct A { const char* id; float x, y; } anchors[] = {{"coast", 0.10f, 1.04f}, {"heartland", 0.22f, -0.02f}, {"borderlands", 0.60f, -0.02f},
                                                             {"steppe", 0.87f, -0.02f}, {"deep", 0.86f, 1.04f}};
        for (auto& rn : regionNames_)
            for (auto& a : anchors)
                if (rn.first == a.id) ui.text(upper(rn.second), px(a.x), py(a.y) - ui.dp(11) * 0.85f, 11, Color{222, 180, 92, 110}, Align::CENTER);
        // A road: bronze wire (dark edge, the metal, a light line along it).
        for (auto& rd : roads_) {
            const Terr* a = terr(rd.first); const Terr* b = terr(rd.second);
            if (!a || !b) continue;
            wire(ui, px(a->x), py(a->y), px(b->x), py(b->y), ui.dp(2.6f));
        }
        float rad = ui.dp(9);
        int hover = -1; float best = 1e18f;
        if (r.has(ui.in.mx, ui.in.my))
            for (auto& t : terr_) {
                float dx = px(t.x) - ui.in.mx, dy = py(t.y) - ui.in.my;
                if (dx * dx + dy * dy < best) { best = dx * dx + dy * dy; hover = t.index; }
            }
        for (auto& t : terr_) {
            float x = px(t.x), y = py(t.y), rr = t.final_ ? rad * 1.4f : rad;
            bool lead = false;
            for (auto& l : leads_) if (toInt(l[3], -1) == t.index) lead = true;
            // Contested: a red light under it. Chosen: set in the lit gold socket.
            if (t.contested) ui.c.imageFit(ui.tex("ui_badge_lit"), Rect::centered(x, y, rr * 4.4f, rr * 4.4f), Color{240, 90, 60, 150});
            if (t.index == selected_) ui.c.imageFit(ui.tex("ui_badge_lit"), Rect::centered(x, y, rr * 3, rr * 3));
            else if (t.index == hover) ui.c.imageFit(ui.tex("ui_badge_lit"), Rect::centered(x, y, rr * 3, rr * 3), Color{255, 255, 255, 90});
            Color tint = col::white;
            ui.c.imageFit(ui.tex(gem(t.state, tint)), Rect::centered(x, y, rr * 2.3f, rr * 2.3f), tint);
            // A lead on it, or a fight for it: a broken steel (or bronze) ring round it.
            if ((lead || t.contested) && t.index != selected_) {
                float R = rr + ui.dp(3.5f), circ = 2 * 3.14159f * R;
                int dashes = std::max(6, (int) (circ / ui.dp(7)));
                Color c = lead ? Color{190, 198, 210, 255} : Color{220, 180, 120, 255};
                for (int i = 0; i < dashes; i++)
                    for (int j = 0; j < 3; j++) {
                        float a = (i + j * 0.18f) * 2 * 3.14159f / dashes;
                        float s = ui.dp(2);
                        ui.c.fill({x + cosf(a) * R - s / 2, y + sinf(a) * R - s / 2, s, s}, c);
                    }
            }
            std::string label = noThe(t.name);
            if (label.size() > 18) label = label.substr(0, 17) + "...";
            ui.text(label, x + ui.dp(1), y + rad + ui.dp(11) - ui.dp(9) * 0.85f + ui.dp(1), 9, Color{0, 0, 0, 200}, Align::CENTER);
            ui.text(label, x, y + rad + ui.dp(11) - ui.dp(9) * 0.85f, 9, Color{236, 222, 190, 255}, Align::CENTER);
        }
        if (hover >= 0) ui.hovered(r);
        if (hover >= 0 && ui.clicked(r)) { selected_ = hover; scrollTop_ = true; }
    }

    void wire(Ui& ui, float x0, float y0, float x1, float y1, float w) {
        float dx = x1 - x0, dy = y1 - y0, len = std::sqrt(dx * dx + dy * dy);
        int n = std::max(1, (int) (len / std::max(1.0f, w * 0.5f)));
        for (int pass = 0; pass < 3; pass++) {
            float ww = pass == 0 ? w + ui.dp(1.4f) : pass == 1 ? w : w * 0.35f;
            Color c = pass == 0 ? Color{48, 30, 12, 200} : pass == 1 ? Color{140, 100, 52, 200} : Color{220, 180, 120, 170};
            float oy = pass == 2 ? -w * 0.2f : 0;
            for (int i = 0; i <= n; i++) {
                float t = (float) i / n;
                ui.c.fill({x0 + dx * t - ww / 2, y0 + dy * t - ww / 2 + oy, ww, ww}, c);
            }
        }
    }

    // Each state's gem: grey unscouted, sapphire for intel, gold once scouted, the beacon when ready to fight,
    // emerald held, ruby under attack, a darkened ruby for the enemy's own.
    static const char* gem(const std::string& s, Color& tint) {
        if (s == "INTEL") return "ui_gem_blue";
        if (s == "SCOUTED") return "ui_stud_gold";
        if (s == "UNSEATING") { tint = Color{255, 196, 120, 255}; return "ui_gem_red"; }
        if (s == "BATTLE_READY") return "map_beacon";
        if (s == "HELD") return "ui_gem_green";
        if (s == "UNDER_COUNTER") return "ui_gem_red";
        if (s == "ENEMY") { tint = Color{140, 110, 110, 255}; return "ui_gem_red"; }
        return "ui_gem_grey";
    }

    static std::string stateLine(const Terr& t) {
        if (t.state == "UNSCOUTED") return "Unscouted: the Broker's. Nothing known.";
        if (t.state == "INTEL") return "Intel: traders send reports.";
        if (t.state == "SCOUTED") return "Scouted: your trade post sees the fort.";
        if (t.state == "UNSEATING") return "Unseating " + t.sub + ".";
        if (t.state == "BATTLE_READY") return "Ready: the sub-lieutenant is exposed.";
        if (t.state == "HELD") return "Yours.";
        if (t.state == "UNDER_COUNTER") return "Under counterattack!";
        if (t.state == "ENEMY") return "Lost: the Broker holds it outright.";
        return t.state;
    }
    static std::string timerLine(const Terr& t) {
        long long s = t.timer;
        std::string left = s >= 3600 ? hm(s) : std::to_string(s / 60) + " min " + std::to_string(s % 60) + " s";
        if (t.state == "INTEL") return "Next report in " + left;
        if (t.state == "HELD") return "Shoring up: safe from counterattack for " + left;
        if (t.state == "UNDER_COUNTER") return s == 0 ? "They're here. Defend it, or it's decided by strength." : "The attack lands in " + left;
        return left;
    }

    // Sends a request; says what came of it; a takeover or defence goes off to the battle.
    void send(Shell& sh, int i, const std::string& action, int a, int b, bool battle) {
        std::string r = sh.r.territoryAction(i, action, a, b);
        bool ok = r.rfind("1|", 0) == 0;
        size_t bar = r.find('|');
        std::string msg = bar == std::string::npos ? r : r.substr(bar + 1);
        if (!msg.empty()) sh.toast(msg);
        refresh(sh);
        if (ok && battle) sh.closeAll();
    }

    void build(Flow& fl, Shell& sh) {
        const Terr* tp = terr(selected_);
        if (!tp) return;
        const Terr& t = *tp;
        Shell* S = &sh;
        auto act = [this, S](int i, std::string action, int a = 0, int b = 0, bool battle = false) {
            return [this, S, i, action, a, b, battle] { send(*S, i, action, a, b, battle); };
        };
        int ti = t.index;
        // The Broker's open leads, each a card with its scouting report. True and false leads look the same;
        // a skull when your free strength is under the usual garrison.
        // L|id|move|target|other|via|usual|reported|seconds left|inside|skull|striking
        if (!leads_.empty()) {
            fl.text("LEADS", 10, col::gold);
            for (auto& l : leads_) {
                int id = toInt(l[1]), target = toInt(l[3]), other = toInt(l[4]), via = toInt(l[5]);
                const std::string& move = l[2];
                fl.card([this, target] { selected_ = target; scrollTop_ = true; });
                std::string head = move == "bandits" ? "Bandits on the road to " + nameOf(target)
                                 : move == "sacrifice" ? "Solid intel: " + nameOf(target) + "'s sub-lieutenant can be removed"
                                 : move == "fork" ? "A contingent left " + nameOf(target) + " for " + nameOf(via) + ", next to your " + noThe(nameOf(other))
                                 : "A lead: " + nameOf(target) + " is lightly held";
                fl.text((l[9] == "1" ? "From our man inside. " : "") + head, 11, col::goldLight);
                if (move == "bandits") fl.text("No reports from there until the road is cleared (a quest in your journal).", 10, col::text);
                else {
                    long long left = toLL(l[8]);
                    fl.text("Usual garrison " + l[6] + MID + "reported " + l[7] + MID + "window " + hm(left), 10, col::text, 0, l[10] == "1" ? "ui_skull" : "");
                    int need = target >= 0 && target < (int) terr_.size() ? terr_[target].threshold : 0;
                    if (move != "fork" && freeTroops() < need)
                        fl.text("Your free troops (" + std::to_string(freeTroops()) + ") couldn't hold it (needs " + std::to_string(need) + ").", 10, col::gold);
                    if (l[11] == "1") fl.text("The strike is on.", 10, col::gold);
                    else if (move == "fork")
                        fl.row({{"ATTACK " + upper(noThe(nameOf(target))), act(target, "lead", id, 0, true)}, {"REINFORCE", act(target, "lead", id, 1)},
                                {"SPLIT", act(target, "lead", id, 2, true)}}, 34);
                    else fl.row({{"STRIKE", act(target, "lead", id, 0, true)}}, 34);
                }
                fl.cardEnd();
            }
        }
        fl.text(t.name, 15, col::gold);
        auto rl = regionLeads_.find(t.region);
        std::string rname = t.region;
        for (auto& rn : regionNames_) if (rn.first == t.region) rname = rn.second;
        fl.text(rname + MID + "lieutenant: " + (rl != regionLeads_.end() ? rl->second : "?"), 10, col::text);
        fl.text(stateLine(t), 12, col::goldLight, ui_dp4_);
        if (t.timer >= 0) fl.text(timerLine(t), 11, col::text);
        if (t.garrison >= 0) {
            fl.text("Sub-lieutenant: " + t.sub, 11, col::text, 0, t.handWritten ? "ui_star" : "");
            fl.text("Usual garrison " + std::to_string(t.garrison) + MID + "his strength here " + std::to_string(t.brokerEff), 11, col::text);
        } else if (t.reports > 0)
            fl.text("Trader reports: " + std::to_string(t.reports) + MID + "latest: about " + std::to_string(t.reported) + " men", 11, col::text);
        if (t.held() || t.pS + t.pM > 0)
            fl.text("Your garrison: " + std::to_string(t.pS) + " soldiers, " + std::to_string(t.pM) + " mages" +
                    (t.fortify > 0 ? ", walls " + std::to_string(t.fortify) : "") + " = " + std::to_string(t.localEff) + "  (hold at " + std::to_string(t.threshold) + ")",
                    11, t.localEff < t.threshold ? col::gold : col::text);
        if (t.contested) fl.text("Contested: both sides are here. Fall under " + std::to_string(t.threshold) + " and it's lost.", 10, col::gold);

        auto c = [this](int i) { return i < (int) costs_.size() ? costs_[i] : 0; };
        auto g = [](int v) { return std::to_string(v) + "g"; };
        if (t.state == "UNSCOUTED") {
            if (t.reachable) fl.row({{"OPEN TRADE ROUTE (" + g(c(0)) + ")", act(ti, "route")}});
            else fl.text("Too far: trade or hold somewhere next to it first.", 10, col::text);
        } else if (t.state == "INTEL")
            fl.row({{t.reports >= c(5) ? "BUILD TRADE POST (" + g(c(1)) + ")" : "TRADE POST: " + std::to_string(t.reports) + "/" + std::to_string(c(5)) + " REPORTS", act(ti, "post")}});
        else if (t.state == "SCOUTED") fl.row({{"START UNSEATING", act(ti, "unseat")}});
        else if (t.state == "UNSEATING")
            fl.text("Unseating quests: " + std::to_string(t.questsDone) + "/" + std::to_string(t.quests) + " done (in your journal).", 11, col::text);
        else if (t.state == "BATTLE_READY") {
            // Winning garrisons it from your free troops: say so if that can't reach its threshold.
            if (freeTroops() < t.threshold)
                fl.text("Your free troops (" + std::to_string(freeTroops()) + ") can't hold it (needs " + std::to_string(t.threshold) +
                        "): hire more first, or it falls to the first counterattack.", 10, col::gold);
            fl.row({{"TAKE IT", act(ti, "take", 0, 0, true)}});
        } else if (t.state == "UNDER_COUNTER") {
            if (t.timer == 0) fl.row({{"DEFEND IT", act(ti, "defend", 0, 0, true)}});
        } else if (t.state == "ENEMY") fl.row({{"GO BACK IN", act(ti, "reenter")}});
        if (t.held()) {
            fl.row({{"+5 SOLDIERS", act(ti, "station", 5, 0)}, {"-5", act(ti, "station", -5, 0)}, {"+1 MAGE", act(ti, "station", 0, 1)}, {"-1", act(ti, "station", 0, -1)}});
            fl.row({{"FORTIFY (" + g(c(2)) + ")", act(ti, "fortify")}});
        }
        fl.row({{"HIRE 5 SOLDIERS (" + g(5 * c(3)) + ")", act(ti, "hire", 5, 0)}, {"HIRE A MAGE (" + g(c(4)) + ")", act(ti, "hire", 0, 1)}});
        if (sh.savesOff) {   // the phone's debug build has these; the PC shows them in test runs
            fl.text("DEBUG", 10, col::gold, ui_dp8_);
            fl.row({{"SKIP TIMER", act(ti, "skip")}, {"COUNTER", act(ti, "counter")}, {"WIN", act(ti, "win")}, {"LOSE", act(ti, "lose")}});
            // The Broker's six moves, fired now (0 false lead .. 5 charge), and the flags they wait on.
            fl.row({{"FALSE LEAD", act(ti, "fire", 0)}, {"TRUE LEAD", act(ti, "fire", 1)}, {"BANDITS", act(ti, "fire", 2)}});
            fl.row({{"SACRIFICE", act(ti, "fire", 3)}, {"FORK", act(ti, "fire", 4)}, {"CHARGE", act(ti, "fire", 5)}});
            fl.row({{"QUICK HOLD", act(ti, "quickhold")}, {"MOVE NOW", act(ti, "movenow")},
                    {at(villain_, 2) == "1" ? "TOBIN: ON" : "TOBIN: OFF", act(ti, "tobin")}, {at(villain_, 3) == "1" ? "HEART: ON" : "HEART: OFF", act(ti, "heart")}});
            fl.row({{"FATE (A VERDICT FOR THIS ONE)", act(ti, "fate")}});
        }
        if (villain_.size() > 1 && !villain_[1].empty() && toLL(villain_[1], -1) >= 0)
            fl.text("The Broker moves again in " + hm(toLL(villain_[1])), 10, col::text, ui_dp8_);
        // Verdicts (FateSystem.h): F|feared|just|likeHim|collars|trust|wall|trials
        if (fates_.size() >= 8) {
            fl.text("VERDICTS", 10, col::gold, ui_dp10_);
            fl.text("Feared " + fates_[1] + MID + "Just " + fates_[2] + MID + "Liked " + fates_[3] + MID + "Collars " + fates_[4] + MID + "Free Cities trust " + fates_[5], 10, col::text);
            if (!fates_[6].empty()) fl.text("Collar wall: " + replaceAll(fates_[6], ";", ", "), 10, col::text);
            for (auto& tr : split(fates_[7], ';')) {
                size_t atp = tr.find('@');
                if (atp == std::string::npos) continue;
                fl.text("On trial: " + tr.substr(0, atp) + " (" + std::to_string(toLL(tr.substr(atp + 1)) / 3600) + " h " +
                        std::to_string((toLL(tr.substr(atp + 1)) % 3600) / 60) + " min left)", 10, col::text);
            }
        }
        if (!news_.empty()) {
            fl.text("NEWS", 10, col::gold, ui_dp10_);
            for (auto it = news_.rbegin(); it != news_.rend(); ++it) fl.text("\xC2\xB7 " + *it, 10, col::text);
        }
    }

    void drawDetail(Ui& ui, Shell& sh, Rect r) {
        ui.panel(r, "ui_box");
        ui_dp4_ = ui.dp(4); ui_dp8_ = ui.dp(8); ui_dp10_ = ui.dp(10);
        Flow fl;
        build(fl, sh);
        Rect in{r.x + ui.dp(12), r.y + ui.dp(8), r.w - ui.dp(24), r.h - ui.dp(18)};
        float h = fl.measure(ui, in.w - ui.dp(6));
        std::string id = "terr_detail_" + std::to_string(selected_);
        if (scrollTop_) { scrollTop_ = false; ui.beginScroll(id, in, 0); ui.endScroll(); }   // (a new pick starts at the top)
        float off = ui.beginScroll(id, in, h);
        fl.draw(ui, in.x, in.y - off, in.w - ui.dp(6));
        ui.endScroll();
        if (fl.pending) fl.pending();
    }

    std::vector<Terr> terr_;
    std::vector<std::pair<int, int>> roads_;
    std::vector<std::pair<std::string, std::string>> regionNames_;
    std::map<std::string, std::string> regionLeads_;
    std::vector<int> costs_;
    std::vector<std::string> world_, news_, villain_, fates_;
    std::vector<std::vector<std::string>> leads_;
    std::string counters_;
    float tug_ = 0;
    int selected_ = -1;
    bool scrollTop_ = false;
    float ui_dp4_ = 4, ui_dp8_ = 8, ui_dp10_ = 10;
    double lastDraw_ = -10, nextRefresh_ = 0;
};

}  // namespace

std::unique_ptr<Screen> makeTerritory() { return std::make_unique<Territory>(); }

}  // namespace ui
