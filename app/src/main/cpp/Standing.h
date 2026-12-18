#ifndef RIFTS_STANDING_H
#define RIFTS_STANDING_H

// Dialogue standing, Mercy and Iron, factions, gifts, favours and the last battle's loyalty
// (docs/story/DIALOGUE_AND_STANDING.md, v3). Pure rules and data: no drawing, no JNI, no locks.
// StoryDirector owns one Ledger per character (saved inside the story flags, QuestManager) and
// runs it from the dialogue; the unit tests (tools/tests/live_rules_test.cpp) run it on the PC.
//
// Section numbers below (§2, §3...) are the brief's.

#include <algorithm>
#include <cstdlib>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace Standing {

// --- §2 Traits, sizes and tastes -------------------------------------------------------------
enum class Trait { Kind, Honest, Brave, Funny, Practical, Ruthless, Dismissive, COUNT };
enum class Size { Small, Notable, Major };
enum class Taste { Hates, Dislikes, Neutral, Likes, Loves };
enum class Tone { Plain, Mercy, Iron };   // a response's text colour: white, blue, red
constexpr int kTraits = (int) Trait::COUNT;

inline const char* traitName(Trait t) {
    static const char* n[] = {"Kind", "Honest", "Brave", "Funny", "Practical", "Ruthless", "Dismissive"};
    return n[(int) t];
}

// How much one trait moves an NPC: the taste table (§2).
inline int tasteDelta(Taste taste, Size size) {
    static const int kTable[5][3] = {
        {-2, -5, -10},   // Hates
        {-1, -3, -5},    // Dislikes
        {0, 0, 0},       // Neutral
        {1, 3, 5},       // Likes
        {2, 5, 10},      // Loves
    };
    return kTable[(int) taste][(int) size];
}

// Mercy and Iron points a response earns (§5): small 1, notable 3, major 5. Kill, trial or collar: 5.
inline int meterPoints(Size size) { static const int p[] = {1, 3, 5}; return p[(int) size]; }
constexpr int kBossVerdictPoints = 5;
inline bool feedsMercy(Trait t) { return t == Trait::Kind || t == Trait::Honest; }
inline bool feedsIron(Trait t) { return t == Trait::Ruthless || t == Trait::Dismissive; }

// --- §3 Bands ----------------------------------------------------------------------------------
enum class Band { Hated, Displeased, Neutral, Friendly };   // Red, Amber, White, Green
inline Band bandOf(int score) {
    if (score >= 25) return Band::Friendly;
    if (score >= -14) return Band::Neutral;
    if (score >= -49) return Band::Displeased;
    return Band::Hated;
}
// One letter for the dialogue panel's colours: G(reen), W(hite), A(mber), R(ed).
inline char bandLetter(Band b) { static const char c[] = {'R', 'A', 'W', 'G'}; return c[(int) b]; }
inline const char* bandName(Band b) { static const char* n[] = {"Red", "Amber", "White", "Green"}; return n[(int) b]; }
constexpr int kMin = -100, kMax = 100;
constexpr int kAmendsScore = -40;    // finishing an amends task (an NPC) or a fine/pardon (a faction)
constexpr int kGiftCap = 50;         // gifts can't lift an NPC past this
constexpr int kFavourDelta = 2;
inline int clampScore(int s) { return std::clamp(s, kMin, kMax); }

// --- Gifts (§10) ------------------------------------------------------------------------------
// What can be handed over today: the forge's materials. Food, sweets, seeds and thread are in the
// tables for when such items exist (open item 6); nothing in the game drops them yet.
enum class Gift { Iron, Steel, Mana, Parts, Food, Sweet, Seeds, Thread, COUNT };
inline const char* giftName(Gift g) {
    static const char* n[] = {"iron", "steel", "a mana stone", "parts", "food", "something sweet", "Earth seeds", "blue thread"};
    return n[(int) g];
}
constexpr Gift kNoGift = Gift::COUNT;
inline bool giftObtainable(Gift g) { return g == Gift::Iron || g == Gift::Steel || g == Gift::Mana || g == Gift::Parts; }

// --- §9 Roles at the war table [PROPOSAL] -----------------------------------------------------
enum class Role { None, Gate, Beasts, Tunnels, Healers, Ironblood, Quays, Mages, COUNT };
inline const char* roleName(Role r) {
    static const char* n[] = {"none", "Hold the gate", "Lead the beasts", "The delvers' tunnels", "Guard the healers",
                              "Lead the freed Ironblood", "The quays and the ships", "The freed mages' line"};
    return n[(int) r];
}

// --- §4 Factions -------------------------------------------------------------------------------
struct FactionDef { const char* id; const char* name; int startScore; };
inline const std::vector<FactionDef>& factions() {
    static const std::vector<FactionDef> k = {
        {"council", "The Council", -20},
        {"free_cities", "The Free Cities", 0},
        {"ironblood", "The Ironblood", 0},
        {"horde", "The Horde", -30},
        {"deep", "The Deep", -30},
        {"lowmarch", "The Lowmarch", 0},
        // The Free Cities' own three (claude/placeholder-designs.md section 8) [placeholder]: the Guild (traders,
        // prices), the Watch (guards, law), the Underground (fences, smuggling). Boss verdicts move them
        // (Renderer::chooseFate); their prices and guards come with the Free Cities' towns.
        {"fc_guild", "The Guild", 0},
        {"fc_watch", "The Watch", 0},
        {"fc_underground", "The Underground", 0},
    };
    return k;
}
inline const FactionDef* faction(const std::string& id) {
    for (const auto& f : factions()) if (id == f.id) return &f;
    return nullptr;
}

// Who holds each story zone (StoryData::zones order): its faction's band sets market prices there
// (ShopSystem::price) and bars a Red player from buying. Nobody's yet: the prologue is Earth, and
// Act 1's market is the resistance camp's own quartermaster. Free Cities' towns (Havenmere...)
// get theirs as they're built.
inline const char* zoneFaction(int zone) {
    switch (zone) {
        default: return "";
    }
}
// §4 What a faction's band does to prices: Green better, Amber worse; Red: barred (0).
inline float priceFactor(Band b) {
    switch (b) {
        case Band::Friendly: return 0.9f;
        case Band::Neutral: return 1.0f;
        case Band::Displeased: return 1.15f;
        default: return 0.0f;
    }
}
// Land can be bought (a village founded) at White or Green (§4).
inline bool landOpen(Band b) { return b >= Band::Neutral; }

// --- §2/§3 Named NPCs --------------------------------------------------------------------------
// id = the name the story uses for them (StoryBeat::speaker, StoryZone::npcs).
struct NpcDef {
    const char* id;
    const char* factionId;       // "" = no faction (the Broker, Skarn: enemies of everyone)
    Taste tastes[kTraits];
    int startScore = 0;
    bool mainStory = false;      // Red still plays their story scenes (a cold variant)
    bool enemy = false;          // shows approves/disapproves, never refuses to talk
    bool bookProtected = false;  // never dies in the last battle
    bool companion = false;      // goes to the last battle; at Red leaves the party for the den
    Gift loved[2] = {kNoGift, kNoGift};
    Gift liked[2] = {kNoGift, kNoGift};
    Role suits[2] = {Role::None, Role::None};
    const char* whyRed = "";     // "Why don't you like me?" - their reason (DRAFT)
    Gift amends = kNoGift;       // the amends task: bring them this (DRAFT, open item 7); only what the
                                 // game drops (giftObtainable), so a Red NPC can always be won back
    int amendsCount = 0;
};

namespace detail {
// Tastes in trait order (Kind, Honest, Brave, Funny, Practical, Ruthless, Dismissive), one letter each:
// L loves, l likes, . neutral, d dislikes, H hates.
inline void tastes(Taste out[kTraits], const char* s) {
    for (int i = 0; i < kTraits; i++) {
        switch (s[i]) {
            case 'L': out[i] = Taste::Loves; break;
            case 'l': out[i] = Taste::Likes; break;
            case 'd': out[i] = Taste::Dislikes; break;
            case 'H': out[i] = Taste::Hates; break;
            default: out[i] = Taste::Neutral; break;
        }
    }
}
inline NpcDef npc(const char* id, const char* faction, const char* taste, int start) {
    NpcDef d; d.id = id; d.factionId = faction; tastes(d.tastes, taste); d.startScore = start; return d;
}
}  // namespace detail

inline const std::vector<NpcDef>& npcs() {
    static const std::vector<NpcDef> k = [] {
        using namespace detail;
        using G = Gift;
        using R = Role;
        //                              K  H  B  F  P  R  D
        std::vector<NpcDef> v;
        NpcDef d;
        // Rewi and Hale are Earth's levy: the Free Cities take them in (Hale goes to the Ironblood's camps later).
        d = npc("Sgt. Rewi", "free_cities", "..ldL.H", 30); d.mainStory = true; d.companion = true;
        d.loved[0] = G::Steel; d.suits[0] = R::Gate;
        d.whyRed = "You've stopped pulling your weight, Farmer. A soldier who won't do the job gets people killed.";   // DRAFT
        d.amends = G::Iron; d.amendsCount = 3; v.push_back(d);
        d = npc("Pvt. Hale", "ironblood", "l.lLd.H", 30); d.mainStory = true; d.companion = true;
        d.loved[0] = G::Sweet; d.suits[0] = R::Ironblood;
        d.whyRed = "You used to be the one who looked out for people. I don't know who you are now.";   // DRAFT
        d.amends = G::Parts; d.amendsCount = 2; v.push_back(d);
        d = npc("Sister Mary", "", "Ll...H.", 0); d.mainStory = true; d.bookProtected = true;
        d.loved[0] = G::Seeds; d.loved[1] = G::Thread;
        d.whyRed = "I keep a wall of names. I won't keep yours beside the people who put them there.";   // DRAFT
        d.amends = G::Mana; d.amendsCount = 1; v.push_back(d);
        d = npc("Haska", "council", "L.lL.Hd", 0); d.mainStory = true; d.companion = true; d.suits[0] = R::Beasts;
        d.loved[0] = G::Food;
        d.whyRed = "You hurt things that can't hurt you back. Wolves smell that.";   // DRAFT
        d.amends = G::Iron; d.amendsCount = 3; v.push_back(d);
        d = npc("Ardan", "council", ".Lld...", -20); d.mainStory = true; d.companion = true; d.suits[0] = R::Gate;
        d.whyRed = "You lie, and you lie well. That's worse.";   // DRAFT
        d.amends = G::Mana; d.amendsCount = 1; v.push_back(d);
        d = npc("Mother Vell", "council", "Ll...Hd", 0); d.mainStory = true;
        d.whyRed = "The den took you in. You've given it nothing but cruelty since.";   // DRAFT
        d.amends = G::Mana; d.amendsCount = 1; v.push_back(d);
        d = npc("Tarrow", "council", "..Lld.H", 0); d.companion = true; d.suits[0] = R::Beasts;
        d.whyRed = "Every time it matters, you shrug. I'm done waiting for you to care.";   // DRAFT
        d.amends = G::Iron; d.amendsCount = 2; v.push_back(d);
        d = npc("Ennis Marlow", "free_cities", "Ll...d.", 0); d.mainStory = true; d.companion = true; d.suits[0] = R::Mages;
        d.loved[0] = G::Mana;
        d.whyRed = "I was collared once. I know what a collar-maker sounds like.";   // DRAFT
        d.amends = G::Mana; d.amendsCount = 2; v.push_back(d);
        d = npc("Harrow", "ironblood", ".l..LH.", 0); d.companion = true; d.suits[0] = R::Tunnels; d.suits[1] = R::Ironblood;
        d.loved[0] = G::Steel; d.liked[0] = G::Iron;
        d.whyRed = "My people wore chains for men like you. Prove you're not one.";   // DRAFT
        d.amends = G::Steel; d.amendsCount = 3; v.push_back(d);
        d = npc("Tamsin", "free_cities", "L...ld.", 0); d.companion = true; d.suits[0] = R::Healers;
        d.liked[0] = G::Parts;
        d.whyRed = "You frighten the people I'm trying to get home.";   // DRAFT
        d.amends = G::Parts; d.amendsCount = 2; v.push_back(d);
        d = npc("Marra Quell", "free_cities", "...lL.d", 0); d.companion = true; d.suits[0] = R::Healers;
        d.liked[0] = G::Parts;
        d.whyRed = "You treat people like they're beneath you. I've had enough of that from nobles.";   // DRAFT
        d.amends = G::Parts; d.amendsCount = 2; v.push_back(d);
        d = npc("Grell", "", "LL.l.H.", 0); d.companion = true; d.suits[0] = R::Gate; d.suits[1] = R::Tunnels;
        d.loved[0] = G::Food;
        d.whyRed = "Grell was a thing that hurt people. Grell chose not to be. You are choosing to be.";   // DRAFT
        d.amends = G::Iron; d.amendsCount = 2; v.push_back(d);
        d = npc("Skarn Grey-Hide", "horde", "H.Ld.L.", 0); d.enemy = true; v.push_back(d);   // his approval: enjoying the hunt
        d = npc("The Broker", "", ".ld.Ll.", 0); d.enemy = true; v.push_back(d);             // his score: how much he rates you
        // Ship captains for the quays (§9), not yet in the story.
        d = npc("Isolde Varr", "free_cities", ".......", 0); d.companion = true; d.suits[0] = R::Quays; v.push_back(d);
        d = npc("Hob Tarrant", "free_cities", ".......", 0); d.companion = true; d.suits[0] = R::Quays; v.push_back(d);
        // Book characters (Bastion): never die in the game (§9).
        for (const char* b : {"Rook", "Gabriel"}) { d = npc(b, "", ".......", 0); d.bookProtected = true; d.mainStory = true; v.push_back(d); }
        return v;
    }();
    return k;
}

// Minor NPCs (Petersen, Dougie, shopkeepers) take a taste template by type (§2).
enum class Template { Farmer, Merchant, Guard, FreedCaptive };
inline NpcDef templateNpc(const char* id, Template t, const char* factionId = "") {
    static const char* kTastes[] = {
        "l.l.l.d",   // farmer: kindness, nerve, common sense; no time for shrugs
        ".l..L.d",   // merchant: straight dealing, getting on with it
        ".lL.l.d",   // guard: honest and brave
        "Ll...H.",   // freed captive: kindness; cruelty is what they escaped
    };
    return detail::npc(id, factionId, kTastes[(int) t], 0);
}

inline const NpcDef* npc(const std::string& id) {
    for (const auto& n : npcs()) if (id == n.id) return &n;
    // The template folk the story already has.
    static const std::vector<NpcDef> kMinor = {
        templateNpc("Back Block Father", Template::Farmer),
        templateNpc("The Father", Template::Farmer),
        templateNpc("The Mother", Template::Farmer),
        templateNpc("Old Petersen", Template::Farmer),
        templateNpc("Dougie", Template::Farmer),
        templateNpc("The Collar-Smith", Template::FreedCaptive, "ironblood"),
    };
    for (const auto& n : kMinor) if (id == n.id) return &n;
    return nullptr;
}

// --- A response's effect on standing (§1) -----------------------------------------------------
struct Reaction {
    std::vector<Trait> traits;                          // one or two
    Size size = Size::Small;
    std::vector<std::pair<std::string, int>> overrides; // writer-set change for one NPC (replaces the tastes)
    std::vector<std::pair<std::string, int>> factions;  // quests and actions moving a faction directly
    bool empty() const { return traits.empty() && overrides.empty() && factions.empty(); }
};

// One "X approves" line (§3): shown in the NPC's band colour after the change.
struct Notice {
    std::string who;
    bool approves = true;
    Band band = Band::Neutral;
    bool faction = false;
    char meter = 0;            // 'M' or 'I': not a person but your Mercy or Iron going up; `who` is the line
    std::string text() const { if (meter) return who; return who + (approves ? " approves" : " disapproves"); }
};

// The endings' reputation (§5).
enum class Reputation { None, Just, Feared, LikeHim };
constexpr int kReputationMargin = 20;   // "a clear margin" [PROPOSAL: tune]
constexpr int kLikeHimCollars = 5;      // open item 2 [PROPOSAL]

// --- §9 The last battle ------------------------------------------------------------------------
enum class BattleFate { Absent, Survives, HeroMoment, Falls };
inline const char* fateName(BattleFate f) { static const char* n[] = {"absent", "survives", "hero moment", "falls"}; return n[(int) f]; }
constexpr int kMusterStrong = 6;   // open item 3 [PROPOSAL]: forces (Green 2, White 1 each) + territory share x4

// --- The ledger: one character's standing ----------------------------------------------------
class Ledger {
public:
    // --- Scores ---
    int npcScore(const std::string& id) const {
        auto it = npc_.find(id);
        if (it != npc_.end()) return it->second;
        const NpcDef* d = npc(id);
        return d ? d->startScore : 0;
    }
    int factionScore(const std::string& id) const {
        auto it = faction_.find(id);
        if (it != faction_.end()) return it->second;
        const FactionDef* f = faction(id);
        return f ? f->startScore : 0;
    }
    Band npcBand(const std::string& id) const { return bandOf(npcScore(id)); }
    Band factionBand(const std::string& id) const { return bandOf(factionScore(id)); }
    void setNpc(const std::string& id, int s) { npc_[id] = clampScore(s); }
    void setFaction(const std::string& id, int s) { faction_[id] = clampScore(s); }
    int mercy() const { return mercy_; }
    int iron() const { return iron_; }
    int collars() const { return collars_; }
    const std::map<std::string, int>& people() const { return npc_; }       // everyone who's made something of you
    const std::map<std::string, int>& factionsMoved() const { return faction_; }

    // --- §1/§2 A response picked at a choice point ---
    // `choiceId` fires once per character: a repeat changes nothing (no farming). `speaker` is who
    // was spoken to (full change), `witnesses` the NPCs present (half, towards zero). Returns the
    // approval lines, speaker first.
    std::vector<Notice> respond(const std::string& choiceId, const Reaction& r, const std::string& speaker,
                                const std::vector<std::string>& witnesses = {}) {
        if (!choiceId.empty() && !made_.insert(choiceId).second) return {};
        std::vector<Notice> out;
        // Mercy and Iron (§5): once per response, by its biggest feeding trait.
        bool m = false, i = false;
        for (Trait t : r.traits) { m |= feedsMercy(t); i |= feedsIron(t); }
        if (m) mercy_ += meterPoints(r.size);
        if (i) iron_ += meterPoints(r.size);
        std::set<std::string> overridden;
        for (const auto& [who, d] : r.overrides) {
            overridden.insert(who);
            moveNpc(who, d, true, out);
        }
        if (!speaker.empty() && !overridden.count(speaker)) moveNpc(speaker, deltaFor(speaker, r), true, out);
        for (const auto& w : witnesses) {
            if (w == speaker || overridden.count(w)) continue;
            moveNpc(w, deltaFor(w, r) / 2, false, out);   // C++ division truncates: towards zero
        }
        for (const auto& [f, d] : r.factions) moveFaction(f, d, out);
        return out;
    }
    // What `who` would make of the response (their tastes), before witnesses' halving.
    static int deltaFor(const std::string& who, const Reaction& r) {
        const NpcDef* d = npc(who);
        if (!d) return 0;
        int sum = 0;
        for (Trait t : r.traits) sum += tasteDelta(d->tastes[(int) t], r.size);
        return sum;
    }
    bool made(const std::string& choiceId) const { return made_.count(choiceId) > 0; }

    // --- §5 Boss verdicts: kill, trial, collar ---
    enum class Verdict { Kill, Trial, Collar };
    void verdict(Verdict v) {
        if (v == Verdict::Trial) mercy_ += kBossVerdictPoints;
        else iron_ += kBossVerdictPoints;
        if (v == Verdict::Collar) collars_++;
    }
    // A faction moved by something other than talk (a boss verdict: Renderer::chooseFate).
    void shiftFaction(const std::string& id, int delta) { std::vector<Notice> out; moveFaction(id, delta, out); }
    // Interrupts and other moments that feed the meters without a choice point.
    void addMeters(int mercy, int iron) { mercy_ += std::max(0, mercy); iron_ += std::max(0, iron); }

    Reputation reputation() const {
        if (collars_ >= kLikeHimCollars) return Reputation::LikeHim;
        if (mercy_ - iron_ >= kReputationMargin) return Reputation::Just;
        if (iron_ - mercy_ >= kReputationMargin) return Reputation::Feared;
        return Reputation::None;
    }

    // --- §3 Red: amends ---
    void finishAmends(const std::string& id) { if (npcBand(id) == Band::Hated) setNpc(id, kAmendsScore); }
    void payFine(const std::string& factionId) { if (factionBand(factionId) == Band::Hated) setFaction(factionId, kAmendsScore); }
    // Who still talks at Red: enemies always; main-story NPCs only for their story scenes.
    bool refuses(const std::string& id) const {
        const NpcDef* d = npc(id);
        return npcBand(id) == Band::Hated && !(d && d->enemy);
    }

    // --- §10 Gifts and favours (one each per NPC per day) ---
    enum class GiftResult { Loved, Liked, Nothing, AlreadyToday, Refused };
    static int giftValue(const NpcDef& d, Gift g) {
        for (Gift x : d.loved) if (x == g && g != kNoGift) return 2;
        for (Gift x : d.liked) if (x == g && g != kNoGift) return 1;
        return 0;
    }
    bool giftedToday(const std::string& id, long long day) const { auto it = giftDay_.find(id); return it != giftDay_.end() && it->second == day; }
    GiftResult give(const std::string& id, Gift g, long long day, std::vector<Notice>* notices = nullptr) {
        const NpcDef* d = npc(id);
        if (!d || npcBand(id) == Band::Hated) return GiftResult::Refused;
        if (giftedToday(id, day)) return GiftResult::AlreadyToday;
        giftDay_[id] = day;
        int v = giftValue(*d, g);
        int s = npcScore(id);
        if (v > 0 && s < kGiftCap) {
            int to = std::min(s + v, kGiftCap);
            std::vector<Notice> tmp;
            moveNpc(id, to - s, true, notices ? *notices : tmp);
        }
        return v >= 2 ? GiftResult::Loved : v == 1 ? GiftResult::Liked : GiftResult::Nothing;
    }
    bool favourOpen(const std::string& id, long long day) const {
        if (npcBand(id) < Band::Neutral) return false;
        auto it = favourDay_.find(id);
        return it == favourDay_.end() || it->second != day;
    }
    void markFavourTaken(const std::string& id, long long day) { favourDay_[id] = day; }
    void favourDone(const std::string& id, std::vector<Notice>* notices = nullptr) {
        std::vector<Notice> tmp;
        moveNpc(id, kFavourDelta, true, notices ? *notices : tmp);
    }

    // --- §9 Loyalty and the last battle ---
    void setRole(const std::string& id, Role r) { if (r == Role::None) roles_.erase(id); else roles_[id] = r; }
    Role role(const std::string& id) const { auto it = roles_.find(id); return it == roles_.end() ? Role::None : it->second; }
    static bool suits(const NpcDef& d, Role r) { return r != Role::None && (d.suits[0] == r || d.suits[1] == r); }
    // The Muster (§9): each faction's forces (Green full = 2, White token = 1) plus the share of the
    // territory map held (0..1, x4).
    int musterStrength(float territoryShare) const {
        int s = 0;
        for (const char* f : {"council", "free_cities", "ironblood"}) {
            Band b = factionBand(f);
            s += b == Band::Friendly ? 2 : b == Band::Neutral ? 1 : 0;
        }
        return s + (int) (std::clamp(territoryShare, 0.0f, 1.0f) * 4.0f + 0.5f);
    }
    // A companion's fate at A7.6. `loyaltyDone`: their companion quest line is finished.
    BattleFate lastBattleFate(const std::string& id, bool loyaltyDone, bool musterStrong) const {
        const NpcDef* d = npc(id);
        if (!d) return BattleFate::Absent;
        Band b = npcBand(id);
        if (b <= Band::Displeased) return BattleFate::Absent;
        bool fits = suits(*d, role(id));
        BattleFate f;
        if (b == Band::Friendly && loyaltyDone) f = BattleFate::HeroMoment;
        else if (b == Band::Friendly) f = fits ? BattleFate::Survives : BattleFate::Falls;
        else f = fits && musterStrong ? BattleFate::Survives : BattleFate::Falls;
        if (f == BattleFate::Falls && d->bookProtected) f = BattleFate::Survives;   // book characters never die
        return f;
    }
    void fall(const std::string& id) { fallen_.insert(id); }
    bool fallen(const std::string& id) const { return fallen_.count(id) > 0; }

    // --- Save: one story-flag entry, "~st/key:value/..." (no commas: flags are comma-separated; no
    // bars: the character save is bar-separated; no semicolons: the quests are) ---
    static constexpr const char* kPrefix = "~st/";
    std::string serialize() const {
        std::ostringstream s;
        s << kPrefix << "m=" << mercy_ << "/i=" << iron_ << "/c=" << collars_;
        for (const auto& [k, v] : npc_) s << "/n:" << k << "=" << v;
        for (const auto& [k, v] : faction_) s << "/f:" << k << "=" << v;
        for (const auto& k : made_) s << "/p:" << k;
        for (const auto& [k, v] : giftDay_) s << "/g:" << k << "=" << v;
        for (const auto& [k, v] : favourDay_) s << "/v:" << k << "=" << v;
        for (const auto& [k, v] : roles_) s << "/r:" << k << "=" << (int) v;
        for (const auto& k : fallen_) s << "/x:" << k;
        return s.str();
    }
    bool deserialize(const std::string& data) {
        if (data.rfind(kPrefix, 0) != 0) return false;
        *this = Ledger();
        std::stringstream all(data.substr(4));
        std::string e;
        while (std::getline(all, e, '/')) {
            if (e.size() < 2) continue;
            auto eq = e.rfind('=');
            std::string val = eq == std::string::npos ? "" : e.substr(eq + 1);
            long long n = std::atoll(val.c_str());
            if (e.rfind("m=", 0) == 0) mercy_ = (int) n;
            else if (e.rfind("i=", 0) == 0) iron_ = (int) n;
            else if (e.rfind("c=", 0) == 0) collars_ = (int) n;
            else if (e[1] == ':') {
                std::string key = e.substr(2, eq == std::string::npos ? std::string::npos : eq - 2);
                switch (e[0]) {
                    case 'n': npc_[key] = clampScore((int) n); break;
                    case 'f': faction_[key] = clampScore((int) n); break;
                    case 'p': made_.insert(e.substr(2)); break;
                    case 'g': giftDay_[key] = n; break;
                    case 'v': favourDay_[key] = n; break;
                    case 'r': roles_[key] = (Role) std::clamp((int) n, 0, (int) Role::COUNT - 1); break;
                    case 'x': fallen_.insert(e.substr(2)); break;
                }
            }
        }
        return true;
    }
    // A short line for device tests' DEBUG dump.
    std::string debugLine() const {
        std::ostringstream s;
        s << "mercy " << mercy_ << " iron " << iron_ << " collars " << collars_ << " |";
        for (const auto& [k, v] : npc_) s << " " << k << "=" << v << bandLetter(bandOf(v));
        s << " |";
        for (const auto& f : factions()) s << " " << f.id << "=" << factionScore(f.id);
        s << " | choices " << made_.size();
        return s.str();
    }

private:
    void moveNpc(const std::string& id, int delta, bool feedsFaction, std::vector<Notice>& out) {
        if (delta == 0) return;
        int before = npcScore(id);
        int after = clampScore(before + delta);
        npc_[id] = after;
        if (after != before) out.push_back({id, delta > 0, bandOf(after), false});
        // §4: their faction moves by a quarter of the change, towards zero; witnesses don't feed it.
        const NpcDef* d = npc(id);
        if (feedsFaction && d && d->factionId[0]) {
            int q = (after - before) / 4;
            if (q) { int fb = factionScore(d->factionId); faction_[d->factionId] = clampScore(fb + q); }
        }
    }
    void moveFaction(const std::string& id, int delta, std::vector<Notice>& out) {
        if (delta == 0 || !faction(id)) return;
        int before = factionScore(id), after = clampScore(before + delta);
        faction_[id] = after;
        if (after != before) out.push_back({faction(id)->name, delta > 0, bandOf(after), true});
    }

    std::map<std::string, int> npc_, faction_;
    int mercy_ = 0, iron_ = 0, collars_ = 0;
    std::set<std::string> made_;
    std::map<std::string, long long> giftDay_, favourDay_;
    std::map<std::string, Role> roles_;
    std::set<std::string> fallen_;
};

// --- §5 Writers' threshold guide for blue and red responses ----------------------------------
inline int actThreshold(int act) {   // act 0 = the prologue (none)
    static const int t[] = {0, 10, 25, 45, 65, 85, 105, 125};
    return t[std::clamp(act, 0, 7)];
}

// A choice point's id when the writer gave none: the speaker and the line, hashed (stable across
// builds as long as the line's text is).
inline std::string autoChoiceId(const std::string& speaker, const std::string& line) {
    unsigned long long h = 1469598103934665603ULL;   // FNV-1a
    for (char c : speaker + "\x1f" + line) { h ^= (unsigned char) c; h *= 1099511628211ULL; }
    static const char* hex = "0123456789abcdef";
    std::string s = "cp";
    for (int i = 0; i < 12; i++) { s += hex[h & 15]; h >>= 4; }
    return s;
}

}  // namespace Standing

#endif  // RIFTS_STANDING_H
