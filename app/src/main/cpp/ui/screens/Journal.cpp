// The quest journal (QuestJournalScreen.kt): the quests you have open and the ones you've finished. Pick one
// to read what was said when you took it, its objectives and what it pays; TRACK makes it the one the HUD
// line, the compass and the map follow.
//
// Rows: Renderer::questJournal() (StoryDirector::journal) - fields split by \x1f: id, title, type, status
// (1 in progress, 2 ready to hand in, 3 done, 4 failed), giver, zone, tracked, rewards, objectives
// ("label\x1dprogress\x1drequired" split by \x1e), the words when you took it, the words when it ended.
#include "../Screens.h"

#include "Renderer.h"

#include <algorithm>
#include <cmath>

namespace ui {

namespace {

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

int toInt(const std::string& s, int def) {
    if (s.empty()) return def;
    char* end = nullptr;
    long v = strtol(s.c_str(), &end, 10);
    return end && *end == 0 ? (int) v : def;
}

// The text cut to fit w px, with "..." when it doesn't.
std::string ellipsize(const Ui& ui, const std::string& s, float sizeDp, float w) {
    if (ui.textWidth(s, sizeDp) <= w) return s;
    std::string t = s;
    while (!t.empty() && ui.textWidth(t + "...", sizeDp) > w) {
        t.pop_back();
        while (!t.empty() && ((unsigned char) t.back() & 0xC0) == 0x80) t.pop_back();   // whole UTF-8 characters
        if (!t.empty() && ((unsigned char) t.back() & 0xC0) == 0xC0) t.pop_back();
    }
    return t + "...";
}

struct Objective { std::string label; int progress = 0, required = 1; };
struct Entry {
    std::string id, title, type;
    int status = 0;
    std::string giver, zone;
    bool tracked = false;
    std::string rewards;
    std::vector<Objective> objectives;
    std::string offer, ending;
    bool open() const { return status == 1 || status == 2; }
};

// Someone here with a ! or a ? (the map's own marks): work not taken yet, which the HUD's line and the compass may
// already be sending you to.
struct Caller { std::string name; int mark = 0; float x = 0, z = 0; int metres = 0; bool next = false; };

std::string progressLine(const Objective& o) {
    return o.required > 1 ? o.label + "  " + std::to_string(o.progress) + "/" + std::to_string(o.required) : o.label;
}

class Journal : public Screen {
public:
    const char* name() const override { return "journal"; }

    void draw(Ui& ui, Shell& sh) override {
        if ((refreshIn_ -= sh.dt) <= 0) { refresh(sh); refreshIn_ = 0.5f; }
        ui.backdrop(1.0f);
        float W = (float) ui.width(), H = (float) ui.height();
        float padX = ui.dp(40);
        Rect page{padX, ui.dp(12), W - 2 * padX, H - ui.dp(22)};

        // The bar along the top: the title, OPEN / COMPLETED, CLOSE.
        Rect top = page.top(ui.dp(48));
        ui.panel(top, "ui_panel_small");
        ui.textShadow("QUEST JOURNAL", top.x + ui.dp(20), top.cy() - ui.lineH(16) * 0.42f, 16, col::gold);
        Rect closeR = ui.backRect(top);
        if (ui.backButton(top)) { sh.pop(); return; }
        Rect doneR{closeR.x - ui.dp(14) - ui.dp(160), closeR.y, ui.dp(160), ui.dp(38)};
        Rect openR{doneR.x - ui.dp(4) - ui.dp(130), closeR.y, ui.dp(130), ui.dp(38)};
        int nOpen = 0, nDone = 0;
        for (auto& e : entries_) (e.open() ? nOpen : nDone)++;
        if (ui.tab(openR, "OPEN (" + std::to_string(nOpen) + ")", !showDone_)) { showDone_ = false; selected_.clear(); }
        if (ui.tab(doneR, "COMPLETED (" + std::to_string(nDone) + ")", showDone_)) { showDone_ = true; selected_.clear(); }

        // What's shown: open ones tracked first, then the story, then the rest; finished ones latest first.
        std::vector<const Entry*> shown;
        if (!showDone_) {
            for (auto& e : entries_) if (e.open()) shown.push_back(&e);
            std::stable_sort(shown.begin(), shown.end(), [](const Entry* a, const Entry* b) {
                if (a->tracked != b->tracked) return a->tracked;
                return (a->type == "Main") > (b->type == "Main");
            });
        } else {
            for (auto it = entries_.rbegin(); it != entries_.rend(); ++it) if (!it->open()) shown.push_back(&*it);
        }
        bool known = std::any_of(shown.begin(), shown.end(), [&](const Entry* e) { return e->id == selected_; });
        if (!showDone_) for (auto& c : callers_) known = known || "@" + c.name == selected_;
        if (!known) selected_ = !shown.empty() ? shown[0]->id : !showDone_ && !callers_.empty() ? "@" + callers_[0].name : "";

        Rect body{page.x, top.bottom() + ui.dp(8), page.w, page.bottom() - top.bottom() - ui.dp(8)};
        float leftW = (body.w - ui.dp(10)) / 2.35f;
        Rect left = body.left(leftW), right{left.right() + ui.dp(10), body.y, body.w - leftW - ui.dp(10), body.h};
        ui.panel(left);
        ui.panel(right);
        drawList(ui, ui.content(left), shown);
        const Entry* sel = nullptr;
        for (auto* e : shown) if (e->id == selected_) sel = e;
        const Caller* who = nullptr;
        if (!showDone_) for (auto& c : callers_) if ("@" + c.name == selected_) who = &c;
        if (who) drawCaller(ui, sh, ui.content(right), *who);
        else drawDetail(ui, sh, ui.content(right), sel);
    }

private:
    void refresh(Shell& sh) {
        entries_.clear();
        for (const auto& r : sh.r.questJournal()) {
            auto f = split(r, '\x1f');
            if (f.size() < 11) continue;
            Entry e;
            e.id = f[0]; e.title = f[1]; e.type = f[2]; e.status = toInt(f[3], 0); e.giver = f[4]; e.zone = f[5];
            e.tracked = f[6] == "1"; e.rewards = f[7];
            for (auto& o : split(f[8], '\x1e')) {
                if (o.empty()) continue;
                auto p = split(o, '\x1d');
                e.objectives.push_back({p[0], p.size() > 1 ? toInt(p[1], 0) : 0, p.size() > 2 ? toInt(p[2], 1) : 1});
            }
            e.offer = f[9]; e.ending = f[10];
            entries_.push_back(std::move(e));
        }
        // Who here has something for you, the one the HUD names first, then the nearest.
        callers_.clear();
        float px = 0, pz = 0, qx = 1e9f, qz = 1e9f;
        auto num = [](const std::string& s) { return (float) atof(s.c_str()); };
        for (const auto& row : sh.r.mapMarkers()) {
            auto m = split(row, '|');
            if (m.size() < 3) continue;
            if (m[0] == "P") { px = num(m[1]); pz = num(m[2]); }
            else if (m[0] == "Q") { qx = num(m[1]); qz = num(m[2]); }
            else if (m[0] == "N" && m.size() > 4 && (m[4] == "1" || m[4] == "2")) callers_.push_back({m[3], toInt(m[4], 1), num(m[1]), num(m[2])});
        }
        for (auto& c : callers_) {
            c.metres = (int) std::lround(std::hypot(c.x - px, c.z - pz));
            c.next = std::hypot(c.x - qx, c.z - qz) < 0.5f;
        }
        std::stable_sort(callers_.begin(), callers_.end(), [](const Caller& a, const Caller& b) { return a.next != b.next ? a.next : a.metres < b.metres; });
    }

    static std::string away(const Caller& c) { return c.metres < 4 ? "Right here" : std::to_string(c.metres) + " m away"; }

    void drawCaller(Ui& ui, Shell& sh, Rect area, const Caller& c) {
        float x = area.x + ui.dp(14), w = area.w - ui.dp(28), y = area.y + ui.dp(10);
        y += ui.textBox((c.mark == 2 ? "Return to " : "Talk to ") + c.name, {x, y, w, 0}, 17, col::goldLight);
        y += ui.textBox("Not in your journal yet  \xC2\xB7  " + away(c), {x, y, w, 0}, 11, col::textDim);
        y += ui.dp(8);
        y += ui.textBox(c.mark == 2 ? c.name + " is waiting to hear from you." : c.name + " has something for you. Talk to them to add it to your journal.", {x, y, w, 0}, 12, col::text);
        if (c.next) y += ui.dp(4) + ui.textBox("Your compass points there now. AUTO, under the quest line, walks you over.", {x, y + ui.dp(4), w, 0}, 12, col::text);
        y += ui.dp(14);
        if (ui.button({x, y, w, ui.dp(40)}, "SHOW ON THE MAP", ButtonStyle{"ui_button_gold_small", "ui_button_gold_small_pressed", col::text, 12})) sh.push(makeMapAt(c.x, c.z));
    }

    std::string summary(const Entry& e) const {
        switch (e.status) {
            case 2: return e.giver.empty() ? "Done" : "Return to " + e.giver;
            case 3: return "Completed" + (e.zone.empty() ? std::string() : "  \xC2\xB7  " + e.zone);
            case 4: return "Failed";
            default:
                for (auto& o : e.objectives) if (o.progress < o.required) return progressLine(o);
                return "In progress";
        }
    }

    void drawList(Ui& ui, Rect area, const std::vector<const Entry*>& shown) {
        float off = ui.beginScroll("journal_list", area, listH_);
        float y = area.y - off, x = area.x + ui.dp(6), w = area.w - ui.dp(12);
        if (shown.empty() && (showDone_ || callers_.empty())) {
            y += ui.dp(14);
            y += ui.textBox(showDone_ ? "Nothing finished yet." : "No open quests, and no one here has work for you. Look for a ! over someone's head.",
                            {area.x + ui.dp(14), y, area.w - ui.dp(28), 0}, 12, col::textDim);
        }
        std::string lastGroup;
        for (auto* e : shown) {
            std::string group = !showDone_ && e->tracked ? "TRACKED" : e->type == "Main" ? "STORY" : "SIDE QUESTS";
            if (group != lastGroup) {
                y += ui.dp(8);
                ui.text(group, area.x + ui.dp(12), y, 10, col::goldDim);
                y += ui.lineH(10) + ui.dp(2);
                lastGroup = group;
            }
            y += ui.dp(3);
            float h = ui.dp(14) + ui.lineH(13) + ui.lineH(11);
            Rect card{x, y, w, h};
            bool sel = e->id == selected_;
            ui.panel(card, sel ? "ui_box_lit" : "ui_box");
            if (ui.hovered(card) && !sel) ui.c.fill(card.inset(ui.dp(3)), Color{227, 184, 92, 22});
            if (ui.clicked(card)) selected_ = e->id;
            float tx = card.x + ui.dp(12), ty = card.y + ui.dp(7);
            // Ready to hand in: the gold ?; tracked: the gold-set topaz the map and compass use.
            const char* mark = e->status == 2 ? "map_quest_done" : e->tracked && !showDone_ ? "map_objective" : nullptr;
            if (mark) {
                ui.c.imageFit(ui.tex(mark), {tx, ty + ui.lineH(13) * 0.5f - ui.dp(8), ui.dp(16), ui.dp(16)});
                tx += ui.dp(21);
            }
            ui.text(ellipsize(ui, e->title, 13, card.right() - ui.dp(12) - tx), tx, ty, 13, sel ? col::goldLight : col::gold);
            ui.text(ellipsize(ui, summary(*e), 11, card.w - ui.dp(24)), card.x + ui.dp(12), ty + ui.lineH(13), 11, col::textDim);
            y += h;
        }
        if (!showDone_ && !callers_.empty()) {   // not taken yet: who to talk to
            y += ui.dp(10);
            ui.text("WAITING TO TALK TO YOU", area.x + ui.dp(12), y, 10, col::goldDim);
            y += ui.lineH(10) + ui.dp(2);
            for (auto& c : callers_) {
                y += ui.dp(3);
                float h = ui.dp(14) + ui.lineH(13) + ui.lineH(11);
                Rect card{x, y, w, h};
                bool sel = selected_ == "@" + c.name;
                ui.panel(card, sel ? "ui_box_lit" : "ui_box");
                if (ui.hovered(card) && !sel) ui.c.fill(card.inset(ui.dp(3)), Color{227, 184, 92, 22});
                if (ui.clicked(card)) selected_ = "@" + c.name;
                float tx = card.x + ui.dp(12), ty = card.y + ui.dp(7);
                ui.c.imageFit(ui.tex(c.mark == 2 ? "map_quest_done" : "map_quest_new"), {tx, ty + ui.lineH(13) * 0.5f - ui.dp(8), ui.dp(16), ui.dp(16)});
                ui.text(ellipsize(ui, (c.mark == 2 ? "Return to " : "Talk to ") + c.name, 13, card.right() - ui.dp(33) - tx), tx + ui.dp(21), ty, 13, sel ? col::goldLight : col::gold);
                ui.text(away(c) + (c.next ? "  \xC2\xB7  on your compass" : ""), card.x + ui.dp(12), ty + ui.lineH(13), 11, col::textDim);
                y += h;
            }
        }
        y += ui.dp(10);
        ui.endScroll();
        listH_ = y + off - area.y;
    }

    float heading(Ui& ui, const std::string& s, float x, float y) {
        y += ui.dp(12);
        ui.text(s, x, y, 11, col::gold);
        return y + ui.lineH(11) + ui.dp(3);
    }

    void drawDetail(Ui& ui, Shell& sh, Rect area, const Entry* e) {
        if (!e) return;
        float off = ui.beginScroll("journal_detail", area, detailH_);
        float x = area.x + ui.dp(14), w = area.w - ui.dp(28), y = area.y - off + ui.dp(10);
        y += ui.textBox(e->title, {x, y, w, 0}, 17, col::goldLight);
        std::string meta = e->type == "Main" ? "Story" : e->type;
        if (!e->zone.empty()) meta += "  \xC2\xB7  " + e->zone;
        if (!e->giver.empty()) meta += "  \xC2\xB7  from " + e->giver;
        y += ui.textBox(meta, {x, y, w, 0}, 11, col::textDim);
        std::string status = e->status == 2 ? "Ready to hand in" + (e->giver.empty() ? std::string() : ": return to " + e->giver)
                           : e->status == 3 ? "Completed" : e->status == 4 ? "Failed" : "In progress";
        y += ui.dp(4);
        y += ui.textBox(status, {x, y, w, 0}, 12, e->status == 2 ? col::gold : col::text);

        if (e->open()) {
            y += ui.dp(8);
            Rect b{x, y, w, ui.dp(40)};
            if (e->tracked) ui.button(b, "TRACKED ON THE COMPASS", ButtonStyle{"ui_tab_gold", "ui_tab_gold", col::goldLight, 12}, true);
            else if (ui.button(b, "TRACK THIS QUEST", ButtonStyle{"ui_button_gold_small", "ui_button_gold_small_pressed", col::text, 12})) {
                sh.r.trackQuest(e->id);
                std::string id = e->id;
                refresh(sh);
                selected_ = id;
                ui.endScroll();
                return;
            }
            y += ui.dp(40);
        }

        if (!e->objectives.empty()) {
            y = heading(ui, "OBJECTIVES", x, y);
            bool reached = false;
            for (auto& o : e->objectives) {
                bool done = o.progress >= o.required;
                // Objectives after the first unfinished one haven't come up yet.
                bool upcoming = reached && !done;
                if (!done) reached = true;
                if (upcoming && e->open()) continue;
                // Done: a gold tick; still to do: an empty socket.
                ui.c.imageFit(ui.tex(done ? "ui_check" : "ui_socket_ring"), {x, y + ui.lineH(12) * 0.5f - ui.dp(7), ui.dp(14), ui.dp(14)});
                y += ui.textBox(progressLine(o), {x + ui.dp(20), y, w - ui.dp(20), 0}, 12, done ? col::textDim : col::text) + ui.dp(2);
            }
        }
        if (!e->rewards.empty()) {
            y = heading(ui, "REWARDS", x, y);
            y += ui.textBox(e->rewards, {x, y, w, 0}, 12, col::goldLight);
        }
        if (!e->offer.empty()) {
            y = heading(ui, "THE STORY", x, y);
            y += textPara(ui, e->offer, x, y, w);
        }
        if (!e->ending.empty()) {
            y = heading(ui, "HOW IT ENDED", x, y);
            y += textPara(ui, e->ending, x, y, w);
        }
        y += ui.dp(12);
        ui.endScroll();
        detailH_ = y + off - area.y;
    }

    // A paragraph (or several, split at newlines), a little extra between the lines.
    float textPara(Ui& ui, const std::string& s, float x, float y, float w) {
        float y0 = y;
        for (auto& para : split(s, '\n')) {
            if (para.empty()) { y += ui.lineH(12) * 0.6f; continue; }
            for (auto& line : ui.font.wrap(para, ui.dp(12), w)) {
                ui.text(line, x, y, 12, col::text);
                y += ui.lineH(12) + ui.dp(2);
            }
        }
        return y - y0;
    }

    std::vector<Entry> entries_;
    std::vector<Caller> callers_;
    bool showDone_ = false;
    std::string selected_;
    float refreshIn_ = 0, listH_ = 0, detailH_ = 0;
};

}  // namespace

std::unique_ptr<Screen> makeJournal() { return std::make_unique<Journal>(); }

}  // namespace ui
