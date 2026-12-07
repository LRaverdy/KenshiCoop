#include "debug.h"
#include "admin.h"
#include "bug_report.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "hooks.h"
#include "map.h"
#include "player_stats_ui.h"
#include "ranged.h"
#include "steam_link.h"
#include "kenshi.h"
#include "host_console.h"

namespace kcp {

namespace {
// what the building's upgrade slots (vtable 0x268 / 0x270) answer: the GameData it would become
void* UpgradeTargetSeh(void* building, uintptr_t slot) {
    __try {
        void* vt = *reinterpret_cast<void**>(building);
        void* fn = *reinterpret_cast<void**>(reinterpret_cast<uint8_t*>(vt) + slot);
        return reinterpret_cast<void* (*)(void*)>(fn)(building);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// the UPGRADE click as the game's button makes it: the delegate thunk called with the building
bool UpgradeClickSeh(void* thunk, void* building) {
    __try {
        reinterpret_cast<void (*)(void*, void*)>(thunk)(building, nullptr);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}


double g_nextPoll = 0;
kc::Handle lastSpawned_;
// An optional character key ("type:container:serial:index:serial") next on the line, else the last
// spawned NPC: several players' fights at once (faraway with 3 clients) each name their own NPC.
kc::Handle SpawnedOr(std::istringstream& in) {
    std::string k;
    kc::Handle h = lastSpawned_;
    if (in >> k) {
        kc::Handle t;
        if (sscanf(k.c_str(), "%u:%u:%u:%u:%u", &t.type, &t.container, &t.containerSerial, &t.index, &t.serial) == 5) h = t;
    }
    return h;
}
// motionrec: characters sampled at a fixed rate on the game's thread (tests: moonwalk, jumps)
struct MotionRec {
    bool on = false;
    double until = 0, next = 0, step = 0.1, t0 = 0;
    std::string file;
    std::vector<kc::Handle> who;
    std::ostringstream out;
};
MotionRec g_motion;

// (host) the NPC of the last conversation shown on a client's screen, alive and standing
kenshi::Character* DialogNpc(KenshiWorld& w) {
    const kc::Handle h = w.LastDialogNpc();
    if (!h.valid()) return nullptr;
    kenshi::Character* c = w.Find(h);
    if (!c) c = kenshi::Resolve(h);
    return c && !kenshi::IsDead(c) && !kenshi::IsDown(c) ? c : nullptr;
}

std::string Key(const kc::Handle& h) {
    char b[96];
    snprintf(b, sizeof(b), "%u:%u:%u:%u:%u", h.type, h.container, h.containerSerial, h.index, h.serial);
    return b;
}

std::vector<kc::Handle> SortedSquad(KenshiWorld& w) {
    std::vector<kc::Handle> hs;
    w.PlayerCharacters(hs);
    std::sort(hs.begin(), hs.end(), [](const kc::Handle& a, const kc::Handle& b) {
        return std::tie(a.index, a.serial) < std::tie(b.index, b.serial);
    });
    return hs;
}

const char* StateStr(kc::SessionState s) {
    switch (s) {
    case kc::SessionState::Idle: return "idle";
    case kc::SessionState::Hosting: return "hosting";
    case kc::SessionState::Connecting: return "connecting";
    case kc::SessionState::Handshake: return "handshake";
    case kc::SessionState::Downloading: return "downloading";
    case kc::SessionState::Loading: return "loading";
    case kc::SessionState::Connected: return "connected";
    case kc::SessionState::Failed: return "failed";
    }
    return "?";
}

const kc::Session* g_dumpSession = nullptr;

void DumpCharacter(std::ostream& o, const char* tag, KenshiWorld& w, const kc::Handle& h) {
    kc::EntityState st;
    kc::EntityVitals v;
    const bool ok = w.Read(h, st);
    const bool vok = w.ReadVitals(h, v);
    const kc::Handle hostHandle = w.HostHandleOf(h);   // stand-ins are reported under the host's handle
    o << tag << ' ' << Key(hostHandle) << " read=" << ok << " standin=" << (hostHandle != h);
    if (kenshi::Character* ch = w.Find(h)) o << " class=" << std::hex << kenshi::ClassRvas(ch) << std::dec;
    if (kenshi::Character* ch = w.Find(h)) o << " inview=" << int(kenshi::InView(ch));
    if (int in = 0; kenshi::Character* ch = w.Find(h)) o << " in=" << (kenshi::ReadInSomething(ch, in) ? in : -1);   // 0 nothing, 1 bed, 2 cage
    if (int32_t fg = 0; kenshi::Character* ch = w.Find(h)) o << " floor=" << (kenshi::ReadFloorGroup(ch, fg) ? fg : -1);   // CharMovement floor group (9+: a building floor)
    if (std::string nm; kenshi::Character* ch = w.Find(h)) {   // the character's name ('_' for spaces): who is who with 3+ players
        if (kenshi::CharacterName(ch, nm) && !nm.empty()) {
            for (char& ch2 : nm) if (ch2 == 32 || ch2 == 61 || (unsigned char)ch2 < 32) ch2 = 95;   // spaces, =, control chars -> _
            o << " name=" << nm;
        }
    }
    if (ok) {
        o << " pos=" << st.pos.x << ',' << st.pos.y << ',' << st.pos.z << " dest=" << st.dest.x << ',' << st.dest.y << ',' << st.dest.z
          << " flags=" << unsigned(st.flags) << " gait=" << unsigned(st.gait) << " pace=" << st.pace;
        kc::Vec3 d;
        bool mv = false;
        float sp = 0;
        if (kenshi::Character* ch = w.Find(h); ch && kenshi::GetMovement(ch, d, mv, sp)) o << " speed=" << sp;
        kenshi::AnimModes am;
        if (kenshi::Character* ch = w.Find(h); ch && kenshi::ReadAnimModes(ch, am))
            o << " action=" << (am.action.empty() ? "-" : am.action) << " cmode=" << am.combat << " guard=" << am.guardLegs << am.guardUpper << " tech=" << kenshi::CurrentTechniqueName(ch) << " drawn=" << kenshi::DrawnFrom(ch);
        kc::Vec3 fd;
        kc::Quat q;
        if (kenshi::Character* ch = w.Find(h); ch && kenshi::GetFacing(ch, fd) && kenshi::GetRotation(ch, q))
            o << " face=" << fd.x << ',' << fd.y << ',' << fd.z << " rot=" << q.w << ',' << q.x << ',' << q.y << ',' << q.z;
    }
    kc::Handle ct;
    if (kenshi::Character* ch = w.Find(h); ch && kenshi::ReadCombat(ch, ct)) o << " combat=" << Key(w.HostHandleOf(ct));
    kc::EntityState latest, rendered;
    if (g_dumpSession && !g_dumpSession->isHost() && g_dumpSession->TargetOf(hostHandle, latest, rendered))
        o << " latest=" << latest.pos.x << ',' << latest.pos.y << ',' << latest.pos.z << " lflags=" << unsigned(latest.flags)
          << " rendered=" << rendered.pos.x << ',' << rendered.pos.y << ',' << rendered.pos.z;
    if (kenshi::Character* ch = w.Find(h)) {
        std::vector<kc::ItemState> items;
        if (kenshi::ReadInventory(ch, items)) {
            o << " items=" << items.size() << " inv=";
            for (size_t i = 0; i < items.size(); ++i)
                o << (i ? ";" : "") << items[i].templateSid << 'x' << items[i].quantity << '@' << items[i].section << ':' << items[i].x << ','
                  << items[i].y << (items[i].equipped ? "E" : "");
        }
    }
    if (vok) {
        o << " blood=" << v.blood << " ko=" << v.koTimer << " vflags=" << unsigned(v.flags) << " parts=";
        for (size_t i = 0; i < v.parts.size(); ++i) o << (i ? ";" : "") << v.parts[i].flesh << '/' << v.parts[i].stun;
    }
    o << '\n';
}

// A test order this machine's game runs itself (a client's goes to the host, which checks it there):
// the same subject check as a client's order (kc::TaskTargetAllowed), so a test command never hands
// the game a subject of the wrong kind (a BUILD on an NPC crashes it: kenshi_x64+0x883B78). Empty:
// allowed; otherwise the command's answer.
std::string LocalTaskRefused(kc::Session& s, KenshiWorld& w, kenshi::Character* actor, kc::TaskVia via, int task, void* subject) {
    if (s.isClient()) return "";
    if (!actor) return "err no actor";
    const uint32_t flags = w.TargetFlagsOf(actor, subject, subject != nullptr);
    std::string why;
    if (kc::TaskTargetAllowed(via, task, flags, &why)) return "";
    Log("debug: task %d (via %d) not given here: %s (subject flags %#x)", task, int(via), why.c_str(), unsigned(flags));
    return "err refused: " + why;
}

// What the body itself shows (orders): mask=<AnimationClass ragdoll parts> node=<units between the body's scene
// node and the character's position> hk=<CharMovement has its Havok character> anims=<playing, weight >= 0.3>.
// A body left lying while the character stands reads ragdoll=0 with node far (and hk=0: 0.3.15).
std::string BodyFacts(kenshi::Character* c) {
    uint32_t mask = 0;
    const bool m = kenshi::AnimRagdollMask(c, mask);
    kc::Vec3 node, pos;
    float off = -1.0f;
    if (kenshi::BodyNodePosition(c, node) && kenshi::GetPosition(c, pos))
        off = std::sqrt((node.x - pos.x) * (node.x - pos.x) + (node.y - pos.y) * (node.y - pos.y) + (node.z - pos.z) * (node.z - pos.z));
    std::vector<kenshi::PlayingAnim> playing;
    kenshi::ReadPlayingAnims(c, playing);
    std::string names;
    for (const auto& a : playing)
        if (!a.fadingOut && a.weight >= 0.3f) {
            std::string n = a.anim;
            std::replace(n.begin(), n.end(), ' ', '_');
            names += (names.empty() ? "" : ",") + n;
        }
    kenshi::AnimModes am;
    const bool modes = kenshi::ReadAnimModes(c, am);
    // CharMovement +0x320: its Havok character (its update, which moves the body node, is skipped while null)
    void* mv = kenshi::MovementOf(c);
    void* hk = nullptr;
    if (mv) kenshi::ReadRaw(mv, kenshi::off::CM_havok, &hk, sizeof(hk));
    char buf[96];
    snprintf(buf, sizeof(buf), " mask=%d node=%.1f hk=%d", m ? int(mask) : -1, off, mv ? (hk ? 1 : 0) : -1);
    return buf + std::string(" action=") + (modes && !am.action.empty() ? am.action : "-") + " anims=" + (names.empty() ? "-" : names);
}

std::string Execute(kc::Session& s, KenshiWorld& w, bool live, std::istringstream& in, const std::string& cmd) {
    std::string err;
    if (cmd == "echo") return "ok";
    {   // workshop: research, crafting benches, machines, power (plugin/workshop.cpp)
        bool handled = false;
        std::string r = WorkshopCommand(s, w, in, cmd, handled);
        if (handled) return r;
    }
    // ---- map markers, minimap, heads, squad bar, pings (exp_map)
    if (cmd == "mapscene") {   // mapscene <carte|minicarte|tetes|barre|pings>: what this machine draws
        std::string what;
        in >> what;
        return DescribeMapScene(what);
    }
    if (cmd == "mapfeed") {   // mapfeed: the map feed as this machine has it (host: built, client: received)
        const kc::MapMarkersMsg& m = s.mapMarkers();
        std::ostringstream o;
        o.setf(std::ios::fixed);
        o.precision(1);
        o << "ok age=" << std::min(999.0, s.mapMarkersAge()) << " players=" << m.players.size() << " chars=" << m.chars.size() << " threats=" << m.threats.size() << " ;";
        for (const auto& c : m.chars) {
            std::string n = c.name;
            for (char& ch : n) if (ch == ' ' || ch == '=' || ch == ';' || (unsigned char)ch < 32) ch = '_';
            o << ' ' << (n.empty() ? "-" : n) << ":owner=" << int(c.owner) << ":av=" << ((c.flags & kc::kMapAvatar) ? 1 : 0) << ":x=" << c.pos.x << ":z=" << c.pos.z;
        }
        o << " ;";
        for (const auto& t : m.threats) o << " threat:kind=" << int(t.kind) << ":n=" << int(t.count) << ":x=" << t.pos.x << ":z=" << t.pos.z;
        return o.str();
    }
    // ---- player statistics (0.3.5, exp_playerstats)
    if (cmd == "pstats") {   // pstats: every player's statistics as this machine has them (host: counted; client: received)
        std::ostringstream o;
        o.setf(std::ios::fixed);
        o.precision(1);
        const auto all = s.playerStats();
        o << "ok n=" << all.size() << " version=" << s.playerStatsVersion() << " world=\"" << w.StatsWorldName() << "\" ;";
        for (const auto& p : all) {
            std::string n = p.name;
            for (char& ch : n) if (ch == ' ' || ch == '=' || ch == ';' || ch == ':' || (unsigned char)ch < 32) ch = '_';
            std::string key = p.key;   // "steam:<id>" -> "steam-<id>" (':' separates the fields here)
            for (char& ch : key) if (ch == ':' || ch == ' ' || ch == ';') ch = '-';
            o << ' ' << (n.empty() ? "-" : n) << ":key=" << key << ":host=" << p.host << ":online=" << p.online << ":id=" << int(p.playerId)
              << ":play=" << p.playSeconds << ":sessions=" << p.sessions << ":dist=" << p.distance << ":ko=" << p.knockouts << ":deaths=" << p.deaths
              << ":chars=" << p.characters << ":recruits=" << p.recruits << ":earned=" << p.cashEarned << ":spent=" << p.cashSpent
              << ":looted=" << p.itemsLooted << ":builds=" << p.buildings << ":research=" << p.research << ":best=" << p.bestSkill;
        }
        return o.str();
    }
    if (cmd == "pstatssave") {   // pstatssave: host: write this world's statistics file now; its path
        if (!s.SavePlayerStatsNow("debug command")) return "err not hosting, or not written";
        const std::wstring path = w.PlayerStatsPath();
        char b[1024];
        WideCharToMultiByte(CP_UTF8, 0, path.c_str(), -1, b, sizeof(b), nullptr, nullptr);
        return std::string("ok ") + b;
    }
    if (cmd == "pstatsui") {   // pstatsui [state|select|text]: the JOUEURS tab of the management window
        std::string what;
        in >> what;
        return PlayerStatsUi(what);
    }
    if (cmd == "mapconv") return DescribeMapConversion();   // mapconv: MyGUI view -> back buffer -> display, frames read now and drawn
    if (cmd == "mapui") {   // mapui open|close|maptab|state: the game's map screen, through its MAP button
        std::string what;
        in >> what;
        return MapUi(what.empty() ? "state" : what);
    }
    if (cmd == "mapproj") {   // mapproj <x> <z>: the game's MapScreen::worldToMapCoords against ours
        float x = 0, z = 0;
        if (!(in >> x >> z)) return "err usage: mapproj <x> <z>";
        return CheckMapProjection(x, z);
    }
    if (cmd == "ping") {   // ping <x> <z> [type 0-3]: this player pings that spot (as a middle click would)
        float x = 0, z = 0;
        int type = 0;
        if (!(in >> x >> z)) return "err usage: ping <x> <z> [type]";
        in >> type;
        if (type < 0 || type >= int(kc::kPingKinds)) return "err type 0-3";
        return s.PlaceMapPing({x, 0, z}, kc::PingKind(type)) ? "ok" : "err refused (too soon, or no session)";
    }
    if (cmd == "pings") {   // pings: the live pings here
        std::ostringstream o;
        o.setf(std::ios::fixed);
        o.precision(1);
        o << "ok n=" << s.pings().size();
        for (const auto& p : s.pings())
            o << " id=" << p.ping.id << ":owner=" << int(p.ping.owner) << ":kind=" << int(p.ping.kind) << ":x=" << p.ping.pos.x << ":z=" << p.ping.pos.z
              << ":age=" << s.pingAge(p);
        return o.str();
    }
    if (cmd == "status") {
        std::ostringstream o;
        o << "ok state=" << StateStr(s.state()) << " live=" << live << " ready=" << w.Ready() << " id=" << int(s.localId())
          << " entities=" << s.entityCount() << " npcs=" << s.npcCount() << " missingNpcs=" << s.missingNpcs() << " missingSquad=" << s.missingSquad()
          << " joining=" << s.joiningPlayers();
        // join queue (names without spaces): client "queue=2/3 queueWait=<name> queuePhase=saving|loading|editor",
        // host "queue=<name>:<phase>,<name>:wait,..."
        auto word = [](std::string t) { for (char& c : t) if (c == ' ' || c == '"') c = '_'; return t.empty() ? std::string("-") : t; };
        auto phase = [](kc::JoinPhase p) { return p == kc::JoinPhase::Saving ? "saving" : p == kc::JoinPhase::Loading ? "loading" : "editor"; };
        if (const kc::JoinQueueMsg* q = s.queueStatus())
            o << " queue=" << int(q->position) << '/' << int(q->total) << " queueWait=" << word(q->current) << " queuePhase=" << phase(q->phase);
        else if (s.isHost()) {
            std::string list;
            for (const auto& e : s.joinQueue()) list += (list.empty() ? "" : ",") + word(e.name) + ':' + (e.waiting ? "wait" : phase(e.phase));
            o << " queue=" << (list.empty() ? "-" : list);
        } else o << " queue=-";
        o << " busy=" << kenshi::SaveManagerBusy() << " error=\"" << s.lastError() << "\"";
        return o.str();
    }
    if (cmd == "load") {
        std::string slot;
        in >> slot;
        return kenshi::RequestLoad(slot) ? "ok" : "err the game refused to load " + slot;
    }
    if (cmd == "host") return s.Host(&err) ? "ok" : "err " + err;
    if (cmd == "join") {
        std::string addr = "127.0.0.1";
        int port = kc::kDefaultPort;
        in >> addr >> port;
        return steam::JoinAddress(s, addr, uint16_t(port), &err) ? "ok" : "err " + err;
    }
    if (cmd == "leave") { s.Leave(); return "ok"; }
    if (cmd == "roster") {   // night-join (host): every player's recorded characters, "key:kind:handle:name;..." (names without spaces)
        std::ostringstream o;
        o << "ok players=" << s.roster().players().size();
        for (const auto& [key, p] : s.roster().players()) {
            o << " " << key << "=";
            bool first = true;
            for (const auto& c : p.chars) {
                std::string n = c.name;
                for (char& ch : n) if (ch == ' ' || ch == ';' || ch == '=') ch = '_';
                o << (first ? "" : ";") << (c.kind == kc::RosterKind::Own ? "own" : c.kind == kc::RosterKind::Editor ? "editor" : "squad") << ':'
                  << kc::RosterHandleText(c.handle) << ':' << (n.empty() ? "-" : n);
                first = false;
            }
        }
        return o.str();
    }
    if (cmd == "editorstate") {   // night-join (client): the character editor, its scene, the pause around it
        std::ostringstream o;
        o << "ok open=" << kenshi::CharacterEditorOpen() << " staged=" << w.editorStaged << " stage=" << kenshi::EditorStageReady()
          << " paused=" << kenshi::GetPaused() << " queued=" << (s.queueStatus() ? 1 : 0);
        return o.str();
    }

    // everything below touches the world
    if (!live || !w.Ready()) return "err no live world";
    if (cmd == "give") {   // give <playerId> <index|all>
        int pid = 0;
        std::string which;
        in >> pid >> which;
        auto squad = SortedSquad(w);
        int n = 0;
        for (size_t i = 0; i < squad.size(); ++i)
            if (which == "all" || which == std::to_string(i)) { s.Assign(squad[i], uint8_t(pid)); ++n; }
        return n ? "ok " + std::to_string(n) : "err no such squad member";
    }
    if (cmd == "savegame") {   // night-join: savegame <slot>: the game saves the world under that name (as Escape > Save does)
        std::string slot, folder;
        in >> slot;
        if (slot.empty()) return "err usage: savegame <slot>";
        return kenshi::RequestSave(slot, &folder) ? "ok " + folder : "err the game refused to save now";
    }
    if (cmd == "hostgive") {   // night-join: hostgive <playerId> <index>: the host's own give (Ctrl+Shift+G): refused for a reserved character
        int pid = 0;
        size_t idx = 0;
        in >> pid >> idx;
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err no such squad member";
        std::string why;
        return s.HostGive(squad[idx], uint8_t(pid), &why) ? "ok given" : "ok refused " + why;
    }
    if (cmd == "move" || cmd == "moverel") {   // move <index> <x> <z> | moverel <index> <dx> <dz>
        size_t idx = 0;
        float x = 0, z = 0;
        in >> idx >> x >> z;
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err no such squad member";
        kenshi::Character* c = w.FindSquad(squad[idx]);
        kc::Vec3 p;
        if (!c || !kenshi::GetPosition(c, p)) return "err cannot read position";
        kc::Command m;
        m.kind = kc::CommandKind::MoveTo;
        m.pos = cmd == "move" ? kc::Vec3{x, p.y, z} : kc::Vec3{p.x + x, p.y, p.z + z};
        if (s.isHost()) { HostCallScope scope; return CallPlayerMoveOrder(c, m.pos) ? "ok" : "err order failed"; }
        w.QueueLocalOrder(squad[idx], m);   // exactly what a right click does on a client
        return "ok queued";
    }
    if (cmd == "teleport") {   // teleport <index> <x> <y> <z>   (host only: moves a character instantly)
        size_t idx = 0;
        float x = 0, y = 0, z = 0;
        in >> idx >> x >> y >> z;
        auto squad = SortedSquad(w);
        if (!s.isHost() && s.state() != kc::SessionState::Idle) return "err host only";
        if (idx >= squad.size()) return "err no such squad member";
        kenshi::Character* c = w.FindSquad(squad[idx]);
        // a body lying on the ground (knocked out in a fight): the admin TP's way, else it stays put
        // (the 0.3.1 research run: the client's knocked-out character left in town, every machine
        // request then refused as too far)
        if (c && s.isHost() && kenshi::IsRagdoll(c)) return w.TeleportCharacters({squad[idx]}, {x, y, z}, false) ? "ok body" : "err teleport failed";
        kc::Quat q;
        kenshi::GetRotation(c, q);
        HostCallScope scope;
        return kenshi::Teleport(c, {x, y, z}, q) ? "ok" : "err teleport failed";
    }
    if (cmd == "probe") {   // probe <index> <dx> <dz> <simple|teleport>: try a position method, report what sticks
        size_t idx = 0;
        float dx = 0, dz = 0;
        std::string mode;
        in >> idx >> dx >> dz >> mode;
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err no such squad member";
        kenshi::Character* c = w.FindSquad(squad[idx]);
        kc::Vec3 p;
        kc::Quat q;
        if (!c || !kenshi::GetPosition(c, p) || !kenshi::GetRotation(c, q)) return "err read";
        const kc::Vec3 to{p.x + dx, p.y, p.z + dz};
        HostCallScope scope;
        const bool ok = mode == "teleport" ? kenshi::Teleport(c, to, q) : kenshi::SetPositionSimple(c, to);
        kc::Vec3 after;
        kenshi::GetPosition(c, after);
        std::ostringstream o;
        o << "ok call=" << ok << " before=" << p.x << ',' << p.z << " target=" << to.x << ',' << to.z << " after=" << after.x << ',' << after.z;
        return o.str();
    }
    if (cmd == "pos") {   // pos <index>
        size_t idx = 0;
        in >> idx;
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err no such squad member";
        kc::Vec3 p;
        if (!kenshi::GetPosition(w.FindSquad(squad[idx]), p)) return "err read";
        std::ostringstream o;
        o << "ok " << p.x << ',' << p.y << ',' << p.z;
        return o.str();
    }
    if (cmd == "spawnnpc") {   // spawnnpc <dx> <dz> [squadIndex]: host creates an NPC (copy of a nearby one) next to squad[0] (or that one)
        float dx = 0, dz = 0;
        size_t near0 = 0;
        in >> dx >> dz;
        if (!(in >> near0)) near0 = 0;
        auto squad = SortedSquad(w);
        kc::Vec3 base;
        if (near0 >= squad.size() || !kenshi::GetPosition(w.FindSquad(squad[near0]), base)) return "err no squad";
        std::vector<kenshi::Character*> all;
        kenshi::ActiveCharacters(all);
        kc::SpawnInfo info;
        std::string e = "no NPC to copy";
        HostCallScope scope;
        // a person, never an animal (the 0.3.1 dialogue run copied a garru, which says nothing: the
        // test's conversations had nobody to talk with); animals only when there is nobody else
        // The person nearest the spot, not the first in the game's list: far from the host's squad the
        // first one was a bandit from the host's home, and its copy walked back to its squad there,
        // 35000 units away, instead of fighting (faraway test, 11 October: the NPC was never hurt).
        const kc::Vec3 at{base.x + dx, base.y, base.z + dz};
        auto d2 = [&](kenshi::Character* c) {
            kc::Vec3 p;
            return kenshi::GetPosition(c, p) ? (p.x - at.x) * (p.x - at.x) + (p.z - at.z) * (p.z - at.z) : 1e30f;
        };
        std::stable_sort(all.begin(), all.end(), [&](kenshi::Character* a, kenshi::Character* b) {
            const bool aa = kenshi::IsAnimal(a), ba = kenshi::IsAnimal(b);
            if (aa != ba) return !aa;
            return d2(a) < d2(b);
        });
        for (kenshi::Character* src : all) {
            kc::Handle h;
            if (!kenshi::GetHandle(src, h) || w.FindSquad(h) || kenshi::IsDead(src) || !kenshi::ReadSpawnSource(src, info)) continue;
            kenshi::Character* c = kenshi::CreateCharacter(info, at, &e);
            if (!c || !kenshi::GetHandle(c, h)) { Log("spawnnpc: %s: %s", info.templateSid.c_str(), e.c_str()); continue; }
            kenshi::Halt(c);   // no walk inherited from the one it copies
            lastSpawned_ = h;
            return "ok " + Key(h) + " " + info.templateSid;
        }
        return "err " + e;
    }
    if (cmd == "spawncreature") {
        // spawncreature <templateSid> <dx> <dz> [squadIndex] [age]: host creates a character of that
        // template (an animal: "3967-gamedata.base" leviathan, "3993-..." goat...) next to that squad
        // member, in the faction of a nearby NPC. It becomes the target of ko / kill / wake / npcstate.
        std::string sid;
        float dx = 0, dz = 0, age = 1.0f;
        size_t near0 = 0;
        in >> sid >> dx >> dz;
        if (!(in >> near0)) near0 = 0;
        if (!(in >> age)) age = 1.0f;
        auto squad = SortedSquad(w);
        kc::Vec3 base;
        if (sid.empty() || near0 >= squad.size() || !kenshi::GetPosition(w.FindSquad(squad[near0]), base)) return "err usage or no squad";
        std::vector<kenshi::Character*> all;
        kenshi::ActiveCharacters(all);
        kc::SpawnInfo info;
        for (kenshi::Character* src : all) {
            kc::Handle h;
            if (kenshi::GetHandle(src, h) && !w.FindSquad(h) && kenshi::ReadSpawnSource(src, info)) break;
            info.factionSid.clear();
        }
        if (info.factionSid.empty()) return "err no NPC around to take a faction from";
        info.templateSid = sid;
        info.name.clear();
        info.age = age;
        std::string e;
        HostCallScope scope;
        kenshi::Character* c = kenshi::CreateCharacter(info, {base.x + dx, base.y, base.z + dz}, &e);
        kc::Handle h;
        if (!c || !kenshi::GetHandle(c, h)) return "err " + e;
        lastSpawned_ = h;
        bool unique = false;   // 0.3.2: made although its template is unique (kenshi::CreateCharacter)
        kenshi::GameDataBoolField(kenshi::GameDataBySid(sid), "unique", unique);
        return "ok " + Key(h) + " " + sid + (kenshi::IsAnimal(c) ? " animal" : " human") + " unique=" + (unique ? "1" : "0");
    }
    if (cmd == "bodysize") {   // bodysize <target|spawned>: a character's race, scale, body radius and loot reach (kc::loot)
        std::string k;
        in >> k;
        kc::Handle h = lastSpawned_;
        if (k != "spawned" && !k.empty()) sscanf(k.c_str(), "%u:%u:%u:%u:%u", &h.type, &h.container, &h.containerSerial, &h.index, &h.serial);
        kenshi::Character* c = w.Find(h);
        if (!c) return "err no such character";
        kc::loot::BodySize b;
        std::string race;
        kenshi::ReadBodySize(c, b, &race);
        kc::SpawnInfo info;
        kenshi::ReadSpawnSource(c, info);
        std::ostringstream o;
        o << "ok race=" << race << " animal=" << kenshi::IsAnimal(c) << " handleType=" << h.type << " scale=" << b.scale << " age=" << info.age
          << " footprint=" << b.footprint << " hull=" << b.hullX << ',' << b.hullY << ',' << b.hullZ << " radius=" << kc::loot::BodyRadius(b)
          << " reach=" << kc::loot::Reach(b) << " dead=" << kenshi::IsDead(c) << " down=" << kenshi::IsDown(c) << " ragdoll=" << kenshi::IsRagdoll(c);
        return o.str();
    }
    if (cmd == "fight") {   // fight <index> [key]: squad member and the NPC created by the last spawnnpc (or that one) fight each other
        size_t idx = 0;
        in >> idx;
        const kc::Handle npcH = SpawnedOr(in);
        auto squad = SortedSquad(w);
        kenshi::Character* t = w.Find(npcH);
        if (idx >= squad.size() || !t) return "err need a squad member and a spawned NPC";
        HostCallScope scope;
        // both ways: the NPC engages back (a one-sided order let it walk off and the squad member's
        // combat mode dropped by itself, faraway test)
        kc::Handle me;
        kenshi::Character* mc = w.FindSquad(squad[idx]);
        const bool a = kenshi::StartCombat(mc, npcH);
        const bool b = mc && kenshi::GetHandle(mc, me) && kenshi::StartCombat(t, me);
        return a ? (b ? "ok" : "ok (the NPC did not engage)") : "err initCombatMode failed";
    }
    if (cmd == "wake") {   // wake: the NPC created by the last spawnnpc gets up immediately
        kenshi::Character* c = w.Find(lastSpawned_);
        if (!c) return "err no spawned NPC";
        HostCallScope scope;
        return kenshi::StandUp(c) ? "ok" : "err";
    }
    if (cmd == "npcstate") {   // npcstate [key]: posture/vitals of the last spawned NPC (or that one), as this machine sees it
        kenshi::Character* c = w.Find(SpawnedOr(in));
        if (!c) return "err no spawned NPC";
        std::ostringstream o;
        o << "ok down=" << kenshi::IsDown(c) << " unconscious=" << kenshi::IsUnconscious(c) << " dead=" << kenshi::IsDead(c);
        return o.str();
    }
    if (cmd == "ko" || cmd == "kill") {   // ko|kill [key]: knock out / kill the NPC created by the last spawnnpc (or that one)
        const kc::Handle th = SpawnedOr(in);
        kenshi::Character* c = w.Find(th);
        if (!c) return "err no spawned NPC";
        HostCallScope scope;
        const bool ok = cmd == "ko" ? kenshi::ForceKnockout(c, 60.0f) : kenshi::CallDeclareDead(c);
        return ok ? "ok " + Key(th) : "err call failed";
    }
    if (cmd == "rollweather") return "ok " + std::to_string(w.ExpireAllWeather());
    if (cmd == "anims") {   // anims <file>: every squad member's playing animations
        std::string file;
        in >> file;
        std::ofstream o(file, std::ios::trunc);
        if (!o) return "err cannot write " + file;
        o << "hook " << AnimHookStats() << " targets=" << w.AnimTargetCount() << '\n';
        for (const auto& h : SortedSquad(w)) {
            std::vector<kenshi::PlayingAnim> v;
            kenshi::ReadPlayingAnims(w.FindSquad(h), v);
            float mt = 0, ms = 0;
            kenshi::ReadAnimMaster(w.FindSquad(h), mt, ms);
            o << "char " << Key(h) << " n=" << v.size() << " master=" << mt << " mspeed=" << ms << '\n';
            for (const auto& a : v)
                o << "  L" << int(a.layer) << (a.fadingOut ? " out " : " in  ") << a.anim << " | " << a.data << " t=" << a.time << " t01=" << a.time01
                  << " w=" << a.weight << " dw=" << a.desired << " sp=" << a.speed << " loop=" << a.looped << " synch=" << a.synched << '\n';
        }
        return "ok";
    }
    if (cmd == "drop") {   // drop <squadIndex>: that squad member drops an unequipped item; answers its handle
        size_t idx = 0;
        in >> idx;
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err no such squad member";
        kenshi::Character* c = w.FindSquad(squad[idx]);
        void* item = kenshi::FirstLooseItem(c);
        if (!item) return "err nothing to drop";
        if (!kenshi::CallDropItem(c, item)) return "err drop failed";
        kc::Handle ih;
        kc::ItemState st;
        kc::Vec3 p;
        if (!kenshi::DescribeGroundItem(item, ih, st, p)) return "err dropped but unreadable";
        char b[200];
        snprintf(b, sizeof(b), "ok %s %s %.1f,%.1f,%.1f", Key(ih).c_str(), st.templateSid.c_str(), p.x, p.y, p.z);
        return b;
    }
    if (cmd == "pickup") {   // pickup <squadIndex> <itemKey>: that squad member takes the item from the ground
        size_t idx = 0;
        std::string k;
        in >> idx >> k;
        kc::Handle ih;
        sscanf(k.c_str(), "%u:%u:%u:%u:%u", &ih.type, &ih.container, &ih.containerSerial, &ih.index, &ih.serial);
        auto squad = SortedSquad(w);
        void* item = kenshi::ResolveItem(ih);
        if (idx >= squad.size() || !item) return "err no such squad member or item";
        return kenshi::CallGiveItem(w.FindSquad(squad[idx]), item) ? "ok" : "err giveItem refused";
    }
    if (cmd == "pickupreq") {   // pickupreq <squadIndex> <itemSid> <x,y,z>: what a client's "pick up" click sends
        size_t idx = 0;
        std::string sid, at;
        in >> idx >> sid >> at;
        auto squad = SortedSquad(w);
        kc::Command c;
        c.kind = kc::CommandKind::PickUp;
        c.itemSid = sid;
        if (idx >= squad.size() || sscanf(at.c_str(), "%f,%f,%f", &c.pos.x, &c.pos.y, &c.pos.z) != 3) return "err usage";
        w.QueueLocalOrder(squad[idx], c);
        return "ok";
    }
    if (cmd == "groundnear") {   // groundnear <radius> [loose|ground] [squadIndex]: items lying around that squad member (default 0)
        float radius = 500;
        std::string mode;
        size_t sel = 0;
        in >> radius >> mode >> sel;
        auto squad = SortedSquad(w);
        kc::Vec3 base;
        if (sel >= squad.size() || !kenshi::GetPosition(w.FindSquad(squad[sel]), base)) return "err no squad";
        std::vector<void*> items;
        if (mode == "loose") kenshi::LooseItemsNear(base, radius, items);
        else kenshi::GroundItemsNear(base, radius, items);
        std::string out = "ok " + std::to_string(items.size());
        for (void* it : items) {
            kc::Handle ih;
            kc::ItemState st;
            kc::Vec3 p;
            if (!kenshi::DescribeGroundItem(it, ih, st, p)) continue;
            char b[160];
            snprintf(b, sizeof(b), " %s|%s|%.1f,%.1f,%.1f", Key(ih).c_str(), st.templateSid.c_str(), p.x, p.y, p.z);
            out += b;
            if (out.size() > 3000) break;
        }
        return out;
    }
    if (cmd == "ground") {   // ground <hostItemKey>: is (our copy of) that item lying on the ground here?
        std::string k;
        in >> k;
        kc::Handle ih;
        sscanf(k.c_str(), "%u:%u:%u:%u:%u", &ih.type, &ih.container, &ih.containerSerial, &ih.index, &ih.serial);
        void* item = kenshi::ResolveItem(w.GroundCopyOf(ih));
        if (!item) return "ok absent";
        kc::Handle h2;
        kc::ItemState st;
        kc::Vec3 p;
        if (!kenshi::ItemOnGround(item) || !kenshi::DescribeGroundItem(item, h2, st, p)) return "ok not-on-ground";
        char b[200];
        snprintf(b, sizeof(b), "ok on-ground %s %.1f,%.1f,%.1f", st.templateSid.c_str(), p.x, p.y, p.z);
        return b;
    }
    if (cmd == "uidrop") {   // uidrop <squadIndex|bag:squadIndex> <weapon|armour|item|sid|name_part>: drop it as the inventory window does (Inventory::dropItem)
        std::string who, kind;
        in >> who >> kind;
        const bool fromBag = who.rfind("bag:", 0) == 0;
        if (fromBag) who = who.substr(4);
        if (who.rfind("squad", 0) == 0) who = who.substr(5);
        const size_t idx = std::strtoul(who.c_str(), nullptr, 10);
        auto squad = SortedSquad(w);
        if (idx >= squad.size() || kind.empty()) return "err usage: uidrop <squadIndex|bag:squadIndex> <weapon|armour|item|sid>";
        kenshi::Character* c = w.FindSquad(squad[idx]);
        void* holder = fromBag ? kenshi::WornBackpack(c) : c;   // a backpack: its own window's inventory
        if (!holder) return "err no worn backpack";
        void* item = kenshi::FindItemOfKind(holder, kind);
        if (!item) return "err no " + kind + " carried";
        kc::ItemState st;
        kenshi::DescribeInventoryItem(item, st);
        // no HostCallScope: the hooks see it as the player's own drop (a client asks the host). Out of a
        // backpack on the host, the item first leaves it as when the mouse takes it: Inventory::dropItem on
        // an item still in the backpack's section is the very path that left it listed (11 October).
        if (fromBag && s.isHost()) kenshi::InventoryRemove(kenshi::InventoryOfHolder(holder), item);
        if (!kenshi::InventoryDrop(kenshi::InventoryOfHolder(holder), item)) return "err drop failed";
        if (!s.isHost()) return "ok asked " + st.templateSid + " x" + std::to_string(st.quantity);
        kc::Handle ih;
        kc::Vec3 p;
        if (!kenshi::ItemInWorld(item) || !kenshi::DescribeGroundItem(item, ih, st, p)) return "err not in the world after the drop";
        char b[220];
        snprintf(b, sizeof(b), "ok %s %s %d %.1f,%.1f,%.1f", Key(ih).c_str(), st.templateSid.c_str(), st.quantity, p.x, p.y, p.z);
        return b;
    }
    if (cmd == "fetchitem") {   // fetchitem <squadIndex> <weapon|armour|sid>: (host) one from another squad member (worn or not) into its bag
        size_t idx = 0;
        std::string kind;
        in >> idx >> kind;
        if (!s.isHost()) return "err host only";
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err no such squad member";
        kenshi::Character* to = w.FindSquad(squad[idx]);
        if (void* mine = kenshi::FindItemOfKind(to, kind)) {
            kc::ItemState st;
            kenshi::DescribeInventoryItem(mine, st);
            if (st.section == "main") return "ok " + st.templateSid + " (already carried)";
        }
        HostCallScope scope;
        for (size_t j = 0; j < squad.size(); ++j) {
            if (j == idx) continue;
            kenshi::Character* from = w.FindSquad(squad[j]);
            void* it = kenshi::FindItemOfKind(from, kind);
            kc::InvOp op;
            if (!it || !kenshi::DescribeInventoryItem(it, op.item)) continue;
            op.toSection = "main";
            op.toX = op.toY = -1;
            std::string e;
            if (kenshi::MoveInventoryItem(from, to, op, &e)) return "ok " + op.item.templateSid + " from squad" + std::to_string(j);
        }
        return "err no " + kind + " to fetch";
    }
    if (cmd == "groundall") {   // groundall <radius> [squadIndex]: items lying in the world around it, "key|sid|qty|x,y,z"
        float radius = 500;
        size_t sel = 0;
        in >> radius >> sel;
        auto squad = SortedSquad(w);
        kc::Vec3 base;
        if (sel >= squad.size() || !kenshi::GetPosition(w.FindSquad(squad[sel]), base)) return "err no squad";
        std::vector<void*> items;
        kenshi::WorldItemsNear(base, radius, items);
        std::string out = "ok " + std::to_string(items.size());
        for (void* it : items) {
            kc::Handle ih;
            kc::ItemState st;
            kc::Vec3 p;
            if (!kenshi::DescribeGroundItem(it, ih, st, p)) continue;
            char b[200];
            snprintf(b, sizeof(b), " %s|%s|%d|%.1f,%.1f,%.1f", Key(ih).c_str(), st.templateSid.c_str(), st.quantity, p.x, p.y, p.z);
            out += b;
            if (out.size() > 6000) break;
        }
        return out;
    }
    if (cmd == "groundcopy") {   // groundcopy <hostItemKey>: (client) our copy of that host item: "key|sid|qty|x,y,z" or "none"
        std::string k;
        in >> k;
        kc::Handle ih;
        sscanf(k.c_str(), "%u:%u:%u:%u:%u", &ih.type, &ih.container, &ih.containerSerial, &ih.index, &ih.serial);
        void* item = kenshi::ResolveItem(w.GroundCopyOf(ih));
        kc::Handle h2;
        kc::ItemState st;
        kc::Vec3 p;
        if (!item || !kenshi::ItemInWorld(item) || !kenshi::DescribeGroundItem(item, h2, st, p)) return "ok none";
        char b[200];
        snprintf(b, sizeof(b), "ok %s|%s|%d|%.1f,%.1f,%.1f", Key(h2).c_str(), st.templateSid.c_str(), st.quantity, p.x, p.y, p.z);
        return b;
    }
    if (cmd == "groundmake") {   // groundmake <itemSid> [squadIndex] [dx] [dz]: (tests, 0.3.12) one item of that template made on the ground next to that squad member; the host announces it
        std::string sid;
        size_t sel = 0;
        float dx = 4.0f, dz = 0.0f;
        in >> sid;
        if (!(in >> sel)) sel = 0;
        if (!(in >> dx)) dx = 4.0f;
        if (!(in >> dz)) dz = 0.0f;
        auto squad = SortedSquad(w);
        kc::Vec3 base;
        if (sid.empty() || sel >= squad.size() || !kenshi::GetPosition(w.FindSquad(squad[sel]), base))
            return "err usage: groundmake <itemSid> [squadIndex] [dx] [dz]";
        kc::ItemState st;
        st.templateSid = sid;
        st.quantity = 1;
        const kc::Vec3 p{base.x + dx, base.y + 1.0f, base.z + dz};
        kc::Handle h;
        std::string why;
        void* item = nullptr;
        {
            HostCallScope scope;
            item = kenshi::CreateGroundItem(st, p, h, &why);
        }
        if (!item) return "err " + why;
        if (s.isHost()) w.NoteItemDropped(item);
        return "ok " + Key(h);
    }
    if (cmd == "itemdestroy") {   // itemdestroy <itemKey>: (tests, 0.3.12) that loose item destroyed the way the ground sync removes a copy (kenshi::DestroyItem)
        std::string k;
        in >> k;
        kc::Handle ih;
        if (sscanf(k.c_str(), "%u:%u:%u:%u:%u", &ih.type, &ih.container, &ih.containerSerial, &ih.index, &ih.serial) != 5) return "err usage: itemdestroy <itemKey>";
        void* item = kenshi::ResolveItem(ih);
        if (!item) return "err no such item";
        if (!kenshi::ItemLoose(item)) return "err not lying loose";
        HostCallScope scope;
        return kenshi::DestroyItem(item) ? "ok" : "err destroy failed";
    }
    if (cmd == "groundstats") {   // groundstats: drop / pickup bookkeeping counters (plugin/ground.cpp)
        const auto g = w.GroundCounters();
        char b[360];
        snprintf(b, sizeof(b),
                 "ok hookDrops=%llu scanDrops=%llu scanGone=%llu scanChanged=%llu repeatsSkipped=%llu created=%llu matched=%llu repeats=%llu merged=%llu removed=%llu "
                 "scanMoved=%llu scanRolling=%llu",
                 (unsigned long long)g.hookDrops, (unsigned long long)g.scanDrops, (unsigned long long)g.scanGone, (unsigned long long)g.scanChanged,
                 (unsigned long long)g.repeatsSkipped, (unsigned long long)g.created, (unsigned long long)g.matched, (unsigned long long)g.repeats,
                 (unsigned long long)g.merged, (unsigned long long)g.removed, (unsigned long long)g.scanMoved, (unsigned long long)g.scanRolling);
        return b;
    }
    if (cmd == "stats") {   // stats <squadIndex>: its skill levels, comma separated
        size_t idx = 0;
        in >> idx;
        auto squad = SortedSquad(w);
        std::vector<float> st;
        if (idx >= squad.size() || !kenshi::ReadStats(w.FindSquad(squad[idx]), st)) return "err no stats";
        std::ostringstream o;
        o << "ok ";
        for (size_t i = 0; i < st.size(); ++i) o << (i ? "," : "") << st[i];
        kc::EntityVitals v;
        if (kenshi::ReadVitals(w.FindSquad(squad[idx]), v)) o << " hunger=" << v.hunger;
        return o.str();
    }
    if (cmd == "xp") {   // xp <squadIndex> <statIndex> <amount>: an experience gain, as the game gives one (refused on clients)
        size_t idx = 0, stat = 0;
        float amount = 0;
        in >> idx >> stat >> amount;
        auto squad = SortedSquad(w);
        std::vector<float> before, after;
        kenshi::Character* c = idx < squad.size() ? w.FindSquad(squad[idx]) : nullptr;
        if (!c || !kenshi::ReadStats(c, before) || stat >= before.size()) return "err no such character or stat";
        if (!kenshi::GainExperience(c, stat, amount)) return "err call failed";
        kenshi::ReadStats(c, after);
        char b[96];
        snprintf(b, sizeof(b), "ok %.4f -> %.4f", before[stat], after[stat]);
        return b;
    }
    // ---- lot B: factions
    if (cmd == "factions" || cmd == "relation" || cmd == "setrelation") {
        // factions: how many factions the player faction has relations with, and a fingerprint of them all
        // relation <name part>: the player faction toward that faction and back ("ours" / "theirs")
        // setrelation <name part> <value>: (host) both ways set to that value, as a faction event would
        std::string part;
        float value = 0;
        in >> part >> value;
        std::replace(part.begin(), part.end(), '_', ' ');
        kc::FactionsMsg m;
        if (!w.ReadFactions(m)) return "err no player faction";
        if (cmd == "factions") {
            kc::Writer wr;
            kc::Encode(wr, m);
            uint64_t h = 1469598103934665603ull;
            for (size_t i = 0; i < wr.size(); ++i) { h ^= wr.data()[i]; h *= 1099511628211ull; }
            char b[96];
            snprintf(b, sizeof(b), "ok n=%zu rank=%d hash=%016llx", m.factions.size(), m.playerRank, (unsigned long long)h);
            return b;
        }
        for (auto& e : m.factions) {
            std::string name;
            kenshi::TemplateDisplayName(e.factionSid, name);
            if (e.factionSid.find(part) == std::string::npos && name.find(part) == std::string::npos) continue;
            if (cmd == "setrelation") {
                e.ours.relation = value;
                e.theirs.relation = value;
                e.hasOurs = e.hasTheirs = true;
                kc::FactionsMsg one = m;
                one.factions = {e};
                const size_t n = w.ApplyFactions(one);
                return "ok " + name + " set (" + std::to_string(n) + " values)";
            }
            char b[200];
            snprintf(b, sizeof(b), "ok %s ours=%.1f%s%s theirs=%.1f%s%s", name.c_str(), e.hasOurs ? double(e.ours.relation) : -999.0,
                     e.ours.alliance ? ",ally" : "", e.ours.war ? ",war" : "", e.hasTheirs ? double(e.theirs.relation) : -999.0,
                     e.theirs.alliance ? ",ally" : "", e.theirs.war ? ",war" : "");
            return b;
        }
        return "err no such faction";
    }
    if (cmd == "bounty" || cmd == "givebounty") {
        // bounty <squadIndex>: that member's bounties ("faction:amount"), crime being committed, prison hours
        // givebounty <squadIndex> <faction name part> <amount>: (host) put that bounty on it
        size_t idx = 0;
        std::string part;
        int amount = 0;
        in >> idx >> part >> amount;
        std::replace(part.begin(), part.end(), '_', ' ');
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err no such squad member";
        kc::CharBounties b;
        if (!w.ReadBounties(squad[idx], b)) return "err cannot read";
        if (cmd == "givebounty") {
            kc::FactionsMsg m;
            w.ReadFactions(m);
            std::string sid;
            for (const auto& e : m.factions) {
                std::string name;
                kenshi::TemplateDisplayName(e.factionSid, name);
                if (e.factionSid.find(part) != std::string::npos || name.find(part) != std::string::npos) { sid = e.factionSid; break; }
            }
            if (sid.empty()) return "err no such faction";
            auto it = std::find_if(b.bounties.begin(), b.bounties.end(), [&](const kc::BountyEntry& e) { return e.factionSid == sid; });
            if (it == b.bounties.end()) { b.bounties.push_back({}); it = b.bounties.end() - 1; it->factionSid = sid; }
            it->amount = amount;
            it->crimes |= 1u << 3;   // THEFT
            return "ok " + std::to_string(w.ApplyBounties(squad[idx], b)) + " values";
        }
        std::string out = "ok";
        int total = 0;
        for (const auto& e : b.bounties) {
            std::string name;
            kenshi::TemplateDisplayName(e.factionSid, name);
            out += " " + (name.empty() ? e.factionSid : name) + ":" + std::to_string(e.amount);
            total += e.amount;
        }
        char tail[120];
        snprintf(tail, sizeof(tail), " total=%d crime=%d prison=%.1f", total, b.crime, double(b.prisonSentence));
        return out + tail;
    }
    if (cmd == "factionsync") {   // factionsync: relation/bounty messages received, values corrected (client), sent (host)
        const auto v = s.factionsView();
        return "ok received=" + std::to_string(v.received) + " bounties=" + std::to_string(v.bountiesReceived) + " corrected=" +
               std::to_string(v.corrected) + " sent=" + std::to_string(v.sent);
    }
    // ---- diplomacy: relations between factions, unique characters, towns
    if (cmd == "diplo" || cmd == "diplopair" || cmd == "setdiplopair" || cmd == "unique" || cmd == "setunique" || cmd == "town" ||
        cmd == "settownowner" || cmd == "diplosync") {
        // diplo: wars/alliances between factions, unique characters, towns: counts and fingerprints
        // diplopair <A> <B>: A toward B and back; setdiplopair <A> <B> <value> [war|ally|peace|none]: both ways
        // unique <name part>: state (0 dead, 1 alive, 2 imprisoned) and by-player flag; setunique <part> <state> [player]
        // town <name part>: owner and override; settownowner <town part> <faction part>
        // diplosync: Diplomacy parts received, values corrected (client), sent (host)
        if (cmd == "diplosync") {
            const auto v = s.diplomacyView();
            return "ok received=" + std::to_string(v.received) + " corrected=" + std::to_string(v.corrected) + " sent=" + std::to_string(v.sent) +
                   " pairs=" + std::to_string(v.pairs) + " uniques=" + std::to_string(v.uniques) + " towns=" + std::to_string(v.towns);
        }
        kc::DiplomacyState d;
        if (!w.ReadDiplomacy(d)) return "err no world";
        auto fnv = [](uint64_t h, const std::string& t) {
            for (unsigned char c : t) { h ^= c; h *= 1099511628211ull; }
            h ^= 0xFF;
            return h * 1099511628211ull;
        };
        auto nameOf = [](const std::string& sid) {
            std::string n;
            kenshi::TemplateDisplayName(sid, n);
            return n.empty() ? sid : n;
        };
        auto matches = [&](const std::string& sid, const std::string& part) {
            return sid.find(part) != std::string::npos || nameOf(sid).find(part) != std::string::npos;
        };
        if (cmd == "diplo") {
            uint64_t ph = 1469598103934665603ull, uh = ph, th = ph;
            size_t flagged = 0, wars = 0, dead = 0, jailed = 0, overridden = 0;
            for (const auto& p : d.pairs) {
                if (!p.rel.war && !p.rel.alliance && !p.rel.peace) continue;
                ++flagged;
                wars += p.rel.war;
                ph = fnv(ph, p.from + ">" + p.to + (p.rel.war ? "w" : "") + (p.rel.alliance ? "a" : "") + (p.rel.peace ? "p" : ""));
            }
            for (const auto& u : d.uniques) {
                if (u.state == kc::kUniqueAlive && !u.byPlayer) continue;   // what a missing entry means too
                dead += u.state == kc::kUniqueDead;
                jailed += u.state == kc::kUniqueImprisoned;
                uh = fnv(uh, u.sid + char('0' + u.state) + (u.byPlayer ? "p" : ""));
            }
            for (const auto& t : d.towns) {
                overridden += !t.overrideSid.empty();
                th = fnv(th, t.sid + "|" + t.ownerSid + "|" + t.overrideSid);
            }
            char b[300];
            snprintf(b, sizeof(b), "ok pairs=%zu flagged=%zu wars=%zu ph=%016llx uniques=%zu dead=%zu jailed=%zu uh=%016llx towns=%zu overridden=%zu th=%016llx",
                     d.pairs.size(), flagged, wars, (unsigned long long)ph, d.uniques.size(), dead, jailed, (unsigned long long)uh, d.towns.size(),
                     overridden, (unsigned long long)th);
            return b;
        }
        std::string a, b2, extra;
        in >> a;
        std::replace(a.begin(), a.end(), '_', ' ');
        if (cmd == "diplopair" || cmd == "setdiplopair") {
            float value = 0;
            in >> b2 >> value >> extra;
            std::replace(b2.begin(), b2.end(), '_', ' ');
            // factions by name part, from every faction the game knows (the pairs list them all)
            std::string sa, sb;
            for (const auto& p : d.pairs) {
                if (sa.empty() && matches(p.from, a)) sa = p.from;
                if (sb.empty() && matches(p.from, b2)) sb = p.from;
            }
            if (sa.empty() || sb.empty() || sa == sb) return "err no such factions";
            if (cmd == "setdiplopair") {
                kc::RelationState r;
                for (const auto& p : d.pairs) if (p.from == sa && p.to == sb) r = p.rel;
                r.relation = value;
                r.war = extra == "war";
                r.alliance = extra == "ally";
                r.peace = extra == "peace";
                return w.SetFactionPair(sa, sb, r) ? "ok " + nameOf(sa) + " / " + nameOf(sb) + " set" : "err not set";
            }
            std::string out = "ok " + nameOf(sa) + " / " + nameOf(sb);
            for (const auto& p : d.pairs) {
                if (!((p.from == sa && p.to == sb) || (p.from == sb && p.to == sa))) continue;
                char t[96];
                snprintf(t, sizeof(t), " %s=%.0f%s%s%s", p.from == sa ? "ab" : "ba", double(p.rel.relation), p.rel.war ? ",war" : "",
                         p.rel.alliance ? ",ally" : "", p.rel.peace ? ",peace" : "");
                out += t;
            }
            return out;
        }
        if (cmd == "unique" || cmd == "setunique") {
            int state = -1;
            in >> state >> extra;
            for (const auto& u : d.uniques) {
                if (!matches(u.sid, a)) continue;
                if (cmd == "setunique") {
                    if (state < 0 || state > 2) return "err state 0..2";
                    return w.SetUniqueState(u.sid, uint8_t(state), extra == "player") ? "ok " + nameOf(u.sid) + " set" : "err not set";
                }
                return "ok " + nameOf(u.sid) + " sid=" + u.sid + " state=" + std::to_string(u.state) + " player=" + (u.byPlayer ? "1" : "0");
            }
            return "err no such unique character";
        }
        // towns
        in >> b2;
        std::replace(b2.begin(), b2.end(), '_', ' ');
        for (const auto& t : d.towns) {
            if (!matches(t.sid, a)) continue;
            if (cmd == "settownowner") {
                std::string fs;
                for (const auto& p : d.pairs) if (fs.empty() && matches(p.from, b2)) fs = p.from;
                if (fs.empty()) return "err no such faction";
                return w.SetTownOwner(t.sid, fs) ? "ok " + nameOf(t.sid) + " now " + nameOf(fs) : "err not set";
            }
            return "ok " + nameOf(t.sid) + " sid=" + t.sid + " owner=" + (t.ownerSid.empty() ? "-" : nameOf(t.ownerSid)) +
                   " override=" + (t.overrideSid.empty() ? "-" : t.overrideSid);
        }
        return "err no such town";
    }
    if (cmd == "money") {   // money [set]: the player faction's cats (host: set them)
        int32_t m = 0;
        std::string set;
        if (in >> set) { if (!kenshi::WritePlayerMoney(std::stoi(set))) return "err"; }
        return kenshi::ReadPlayerMoney(m) ? "ok " + std::to_string(m) : "err no money";
    }
    if (cmd == "say") {   // say <squadIndex> <text...>: that character says it aloud (through the game's Dialogue::say)
        size_t idx = 0;
        in >> idx;
        std::string text;
        std::getline(in, text);
        while (!text.empty() && text.front() == ' ') text.erase(text.begin());
        auto squad = SortedSquad(w);
        if (idx >= squad.size() || text.empty()) return "err need a character and a text";
        return kenshi::CallSay(w.FindSquad(squad[idx]), text) ? "ok" : "err say failed";
    }
    if (cmd == "says") return "ok " + std::to_string(w.saysApplied) + " " + w.lastSay;   // client: bubbles replayed, last one
    if (cmd == "taskreq") {   // taskreq <selectIndex> <task> <subjectIndex>: select that squad member alone, give the order (as the UI does)
        size_t sel = 0, subj = 0;
        int task = 0;
        in >> sel >> task >> subj;
        auto squad = SortedSquad(w);
        if (sel >= squad.size() || subj >= squad.size()) return "err no such squad member";
        if (auto r = LocalTaskRefused(s, w, w.FindSquad(squad[sel]), kc::TaskVia::TaskNearest, task, w.FindSquad(squad[subj])); !r.empty()) return r;
        bool ok = false;
        kenshi::WithSelection(w.FindSquad(squad[sel]), [&] { ok = kenshi::CallAddTaskNearest(task, w.FindSquad(squad[subj])); });
        return ok ? "ok" : "err call failed";
    }
    if (cmd == "talkreq") {   // talkreq <selectIndex>: select that squad member alone, order it to talk to the nearest NPC
        size_t sel = 0;
        in >> sel;
        auto squad = SortedSquad(w);
        if (sel >= squad.size()) return "err no such squad member";
        kenshi::Character* me = w.FindSquad(squad[sel]);
        kc::Vec3 mp, p;
        if (!kenshi::GetPosition(me, mp)) return "err";
        std::vector<kenshi::Character*> all;
        kenshi::ActiveCharacters(all);
        kenshi::Character* best = nullptr;
        float bestD = 1e30f;
        for (kenshi::Character* c : all) {
            kc::Handle h;
            if (!kenshi::GetHandle(c, h) || w.FindSquad(h) || kenshi::IsDead(c) || kenshi::IsDown(c) || !kenshi::GetPosition(c, p)) continue;
            const float d = (p.x - mp.x) * (p.x - mp.x) + (p.z - mp.z) * (p.z - mp.z);
            if (d < bestD) { bestD = d; best = c; }
        }
        if (!best) return "err no NPC around";
        if (auto r = LocalTaskRefused(s, w, me, kc::TaskVia::TaskNearest, 12, best); !r.empty()) return r;
        std::string name;
        kenshi::CharacterName(best, name);
        bool ok = false;
        kenshi::WithSelection(me, [&] { ok = kenshi::CallAddTaskNearest(12, best); });   // PLAYER_TALK_TO
        return ok ? "ok " + name + " at " + std::to_string(int(std::sqrt(bestD))) : "err call failed";
    }
    if (cmd == "where") {   // where <key|npc|squadIndex>: position of a character (the host's handle) as this machine has it
        std::string k;
        in >> k;
        kc::Handle h;
        if (k == "npc") h = lastSpawned_;
        else if (k.find(':') == std::string::npos) { auto squad = SortedSquad(w); size_t i = std::stoul(k); if (i >= squad.size()) return "err"; h = squad[i]; }
        else sscanf(k.c_str(), "%u:%u:%u:%u:%u", &h.type, &h.container, &h.containerSerial, &h.index, &h.serial);
        kenshi::Character* c = w.Find(h);
        kc::Vec3 p;
        if (!c || !kenshi::GetPosition(c, p)) return "err not here";
        // carried=1: its animation is the "being carried" one (on a shoulder). The game's position of a
        // carried body is its carrier's (the body is drawn on the shoulder bone), so x,y,z alone cannot tell.
        kenshi::AnimModes am;
        const int carried = kenshi::ReadAnimModes(c, am) ? int(am.carried) : -1;
        char b[140];
        snprintf(b, sizeof(b), "ok %.3f,%.3f,%.3f %s carried=%d", p.x, p.y, p.z, Key(h).c_str(), carried);
        return b;
    }
    if (cmd == "look") {   // look <name>: appearance summary of that squad member ('_' for spaces)
        std::string who;
        in >> who;
        std::replace(who.begin(), who.end(), '_', ' ');
        std::vector<kenshi::Character*> all;
        kenshi::PlayerCharacters(all);
        for (kenshi::Character* c : all) {
            std::string n;
            if (!kenshi::CharacterName(c, n) || n != who) continue;
            kc::AppearanceMsg m;
            if (!kenshi::ReadAppearance(c, m)) return "err no appearance";
            std::ostringstream o;
            o << "ok fields=" << m.fields.size();
            for (const auto& f : m.fields) {
                if (f.key == "Age" || f.key == "sex female" || f.key == "head" || f.key == "race" || f.key == "hair style" || f.key == "Hair Colour") {
                    o << " " << f.key << "=";
                    if (f.type == kc::AppearanceType::Float) o << f.f[0];
                    else if (f.type == kc::AppearanceType::Bool) o << f.b;
                    else if (f.type == kc::AppearanceType::String) o << f.s;
                    else for (const auto& r : f.refs) o << r;
                }
            }
            return o.str();
        }
        return "err no " + who;
    }
    if (cmd == "lookset") {   // lookset <name> <floatKey> <value>: change one slider of that squad member's looks (tests)
        std::string who, key;
        float v = 0;
        in >> who >> key >> v;
        for (auto* str : {&who, &key}) std::replace(str->begin(), str->end(), '_', ' ');
        std::vector<kenshi::Character*> all;
        kenshi::PlayerCharacters(all);
        for (kenshi::Character* c : all) {
            std::string n;
            if (!kenshi::CharacterName(c, n) || n != who) continue;
            kc::AppearanceMsg m;
            m.name = n;
            kc::AppearanceField f;
            f.type = kc::AppearanceType::Float;
            f.key = key;
            f.f[0] = v;
            m.fields.push_back(f);
            HostCallScope scope;
            return kenshi::WriteAppearance(c, m) ? "ok" : "err";
        }
        return "err no " + who;
    }
    if (cmd == "editchar") return s.EditOwnCharacter() ? "ok" : "err";   // client: the character editor on our own character
    if (cmd == "editdone") {   // editdone: what the editor's confirm button does at the end
        reinterpret_cast<void (*)(void*)>(kenshi::FnAddr(kenshi::FnCloseCharacterEditor))(reinterpret_cast<void*>(kenshi::Addr(0x21337B0)));
        return "ok";
    }
    if (cmd == "objnear") {   // objnear <squadIndex> <radius>: objects around that squad member: template x count
        size_t idx = 0;
        float r = 100;
        in >> idx >> r;
        auto squad = SortedSquad(w);
        kc::Vec3 p;
        if (idx >= squad.size() || !kenshi::GetPosition(w.FindSquad(squad[idx]), p)) return "err";
        std::vector<void*> objs;
        kenshi::ObjectsNear(p, r, objs);
        std::map<std::string, int> kinds;
        for (void* o : objs) {
            std::string sid, name;
            kenshi::ObjectTemplate(o, sid);
            if (!sid.empty()) kenshi::TemplateDisplayName(sid, name);
            ++kinds[(sid.empty() ? "?" : sid) + "(" + name + ")"];
        }
        std::ostringstream o;
        o << "ok " << objs.size();
        for (auto& [k, n] : kinds) o << " " << k << "x" << n;
        return o.str();
    }
    if (cmd == "buildingsnear") {   // buildingsnear <squadIndex> <radius>: buildings around it, nearest first: sid|x,y,z
        size_t idx = 0;
        float r = 1000;
        in >> idx >> r;
        auto squad = SortedSquad(w);
        kc::Vec3 p;
        if (idx >= squad.size() || !kenshi::GetPosition(w.FindSquad(squad[idx]), p)) return "err";
        std::vector<void*> objs;
        kenshi::ObjectsNear(p, r, objs);
        std::vector<std::pair<float, std::string>> out;
        for (void* o : objs) {
            kc::Handle bh;
            kc::Vec3 q;
            std::string sid;
            if (kenshi::IsCharacter(o) || !kenshi::ObjectHandle(o, bh) || bh.type != 0 || !kenshi::ObjectPosition(o, q) || !kenshi::ObjectTemplate(o, sid)) continue;
            char b[160];
            snprintf(b, sizeof(b), "%s|%.0f,%.0f,%.0f", sid.c_str(), q.x, q.y, q.z);
            out.emplace_back((q.x - p.x) * (q.x - p.x) + (q.z - p.z) * (q.z - p.z), b);
        }
        std::sort(out.begin(), out.end());
        std::ostringstream o;
        o << "ok " << out.size();
        for (size_t i = 0; i < out.size() && i < 40; ++i) o << ' ' << out[i].second;
        return o.str();
    }
    if (cmd == "wallsnear") {   // wallsnear <squadIndex> <radius>: buildings around it with their box, nearest first: sid|cx,cy,cz|hx,hy,hz (3f)
        size_t idx = 0;
        float r = 3000;
        in >> idx >> r;
        auto squad = SortedSquad(w);
        kc::Vec3 p;
        if (idx >= squad.size() || !kenshi::GetPosition(w.FindSquad(squad[idx]), p)) return "err";
        std::vector<void*> objs;
        kenshi::ObjectsNear(p, r, objs);
        std::vector<std::pair<float, std::string>> out;
        for (void* o : objs) {
            kc::Handle bh;
            std::string sid;
            float box[6] = {};   // Building +0x27C centre, +0x288 half size (as RefreshNavmesh reads it)
            if (kenshi::IsCharacter(o) || !kenshi::ObjectHandle(o, bh) || bh.type != 0 || !kenshi::ObjectTemplate(o, sid) ||
                !kenshi::ReadRaw(o, 0x27C, box, sizeof(box)))
                continue;
            bool finite = true;
            for (float v : box) finite = finite && std::isfinite(v) && std::fabs(v) < 1e7f;
            if (!finite || std::max(box[3], box[5]) < 50.0f) continue;   // furniture and small things
            char b[200];
            snprintf(b, sizeof(b), "%s|%.0f,%.0f,%.0f|%.0f,%.0f,%.0f", sid.c_str(), box[0], box[1], box[2], box[3], box[4], box[5]);
            out.emplace_back((box[0] - p.x) * (box[0] - p.x) + (box[2] - p.z) * (box[2] - p.z), b);
        }
        std::sort(out.begin(), out.end());
        std::ostringstream o;
        o << "ok " << out.size();
        for (size_t i = 0; i < out.size() && i < 40; ++i) o << ' ' << out[i].second;
        return o.str();
    }
    // ---- squad window and AI settings (experiment squadui). Characters by name, '_' for spaces.
    auto squadChar = [&](std::string n) -> kenshi::Character* {
        std::replace(n.begin(), n.end(), '_', ' ');
        std::vector<kenshi::Character*> all;
        kenshi::PlayerCharacters(all);
        for (kenshi::Character* c : all) { std::string cn; if (kenshi::CharacterName(c, cn) && cn == n) return c; }
        return nullptr;
    };
    if (cmd == "squadsfull") {   // squadsfull: every squad in the squad window's order, empty ones too: "| name: a,b | ..."
        std::vector<void*> sq;
        kenshi::PlayerSquads(sq);
        std::ostringstream o;
        o << "ok";
        for (void* q : sq) {
            std::string n;
            kenshi::SquadName(q, n);
            o << " | " << n << ":";
            std::vector<kenshi::Character*> m;
            kenshi::SquadMembers(q, m);
            for (size_t i = 0; i < m.size(); ++i) { std::string cn; kenshi::CharacterName(m[i], cn); o << (i ? "," : " ") << cn; }
        }
        return o.str();
    }
    if (cmd == "squadrename") {   // squadrename <position> <name>: the squad window's name box, as typed ('_' for spaces)
        size_t pos = 0;
        std::string name;
        in >> pos >> name;
        std::replace(name.begin(), name.end(), '_', ' ');
        std::vector<void*> sq;
        kenshi::PlayerSquads(sq);
        if (pos >= sq.size() || name.empty()) return "err no such squad";
        kenshi::SetSquadName(sq[pos], name);
        return "ok";
    }
    if (cmd == "squadnew") {   // squadnew <name>: the squad window's "new squad" button, then its name box
        std::string name;
        in >> name;
        std::replace(name.begin(), name.end(), '_', ' ');
        void* q = nullptr;
        kenshi::KeepSelection([&] { q = kenshi::NewSquad(); });
        if (!q) return "err";
        if (!name.empty()) kenshi::SetSquadName(q, name);
        return "ok";
    }
    if (cmd == "squadorder") {   // squadorder <from> <to>: a squad dragged in the squad window (Faction::changePlatoonIndex)
        size_t from = 0, to = 0;
        in >> from >> to;
        std::vector<void*> sq;
        kenshi::PlayerSquads(sq);
        if (from >= sq.size() || to >= sq.size()) return "err no such squad";
        return kenshi::SetSquadOrder(sq[from], kenshi::SquadFactionIndex(sq[to])) ? "ok" : "err";
    }
    if (cmd == "squadlead") {   // squadlead <name>: that portrait dropped on its squad's first one (swapCharacters: it leads)
        std::string who;
        in >> who;
        kenshi::Character* c = squadChar(who);
        if (!c) return "err no " + who;
        std::vector<kenshi::Character*> m;
        kenshi::SquadMembers(kenshi::SquadOf(c), m);
        if (m.empty() || m[0] == c) return "ok already";
        using FnSwap = void (*)(void*, int, int);
        reinterpret_cast<FnSwap>(kenshi::FnAddr(kenshi::FnSquadSwapCharacters))(kenshi::SquadOf(c), kenshi::SquadMemberIndex(c), kenshi::SquadMemberIndex(m[0]));
        return "ok";
    }
    if (cmd == "charrename") {   // charrename <name> <new name>: the character window's rename
        std::string who, name;
        in >> who >> name;
        std::replace(name.begin(), name.end(), '_', ' ');
        kenshi::Character* c = squadChar(who);
        if (!c) return "err no " + who;
        return kenshi::SetCharacterName(c, name) ? "ok" : "err";
    }
    if (cmd == "aiorder") {   // aiorder <name> <standingOrder>: the squad bar's toggle for that character alone, as the UI does
        std::string who;
        int order = 0;
        in >> who >> order;
        kenshi::Character* c = squadChar(who);
        if (!c) return "err no " + who;
        kenshi::WithSelection(c, [&] { reinterpret_cast<void (*)(void*, int)>(kenshi::FnAddr(kenshi::FnSetOrderSelected))(kenshi::Player(), order); });
        return "ok";
    }
    if (cmd == "aimodes") {   // aimodes <name>: standing orders (bits, see "modes"), fight style, speed order
        std::string who;
        in >> who;
        kenshi::Character* c = squadChar(who);
        if (!c) return "err no " + who;
        uint8_t style = 0, gait = 0;
        float pace = 0;
        const uint16_t m = kenshi::ReadModes(c, style);
        kenshi::ReadPace(c, gait, pace);
        return "ok " + std::to_string(m) + " " + std::to_string(style) + " " + std::to_string(gait);
    }
    if (cmd == "aishared") {   // aishared <name>: 1 when nobody owns it (its AI settings are anyone's) in this machine's view
        std::string who;
        in >> who;
        kenshi::Character* c = squadChar(who);
        kc::Handle h;
        if (!c || !kenshi::GetHandle(c, h)) return "err no " + who;
        return std::string("ok ") + (KenshiWorld::View()->shared.count(h) ? "1" : "0");
    }
    if (cmd == "jobsof") {   // jobsof <name>: its job list (Tâches panel) by kind, in order
        std::string who;
        in >> who;
        kenshi::Character* c = squadChar(who);
        if (!c) return "err no " + who;
        std::string o = "ok " + std::to_string(kenshi::PermajobCount(c));
        for (int i = 0, n = kenshi::PermajobCount(c); i < n; ++i) o += " " + std::to_string(kenshi::PermajobType(c, i));
        return o;
    }
    if (cmd == "jobfor") {   // jobfor <name> <task> <subjectName>: a permanent job, as the UI gives it (addJobSelectedCharacters)
        std::string who, subj;
        int task = 0;
        in >> who >> task >> subj;
        kenshi::Character* c = squadChar(who);
        kenshi::Character* s2 = squadChar(subj);
        kc::Vec3 p;
        if (!c || !s2 || !kenshi::GetPosition(s2, p)) return "err";
        const float loc[3] = {p.x, p.y, p.z};
        using FnAddJob = void (*)(void*, int, void*, bool, bool, const float*);
        kenshi::WithSelection(c, [&] { reinterpret_cast<FnAddJob>(kenshi::FnAddr(kenshi::FnAddJobSelected))(kenshi::Player(), task, s2, true, true, loc); });
        return "ok";
    }
    if (cmd == "charinfo") {   // charinfo <name>: what its character windows show: skills, hunger, blood, lowest limb
        std::string who;
        in >> who;
        kenshi::Character* c = squadChar(who);
        std::vector<float> st;
        if (!c || !kenshi::ReadStats(c, st)) return "err no " + who;
        std::ostringstream o;
        o << "ok ";
        for (size_t i = 0; i < st.size(); ++i) o << (i ? "," : "") << int(st[i] * 10);
        kc::EntityVitals v;
        if (kenshi::ReadVitals(c, v)) {
            float low = 1e9f;
            for (const auto& p : v.parts) low = std::min(low, p.flesh);
            o << " hunger=" << int(v.hunger) << " blood=" << int(v.blood) << " limb=" << int(low);
        }
        return o.str();
    }
    if (cmd == "squads") {   // squads: the player's squads as this machine has them: "name: member,member | ..."
        std::vector<kc::IWorld::WorldSquad> ws;
        w.ReadSquads(ws);
        std::ostringstream o;
        o << "ok";
        for (const auto& sq : ws) {
            o << " | " << sq.name << ":";
            for (const auto& h : sq.members) {
                std::string n;
                kenshi::CharacterName(w.FindSquad(h), n);
                o << " " << n;
            }
        }
        return o.str();
    }
    if (cmd == "squadmove") {   // squadmove <name> <withName|new>: drop that portrait on the squad of another member (or a new squad), as the UI does ('_' for spaces)
        std::string who, with;
        in >> who >> with;
        for (auto* str : {&who, &with}) std::replace(str->begin(), str->end(), '_', ' ');
        std::vector<kenshi::Character*> all;
        kenshi::PlayerCharacters(all);
        auto byName = [&](const std::string& n) -> kenshi::Character* {
            for (kenshi::Character* c : all) { std::string cn; if (kenshi::CharacterName(c, cn) && cn == n) return c; }
            return nullptr;
        };
        kenshi::Character* c = byName(who);
        if (!c) return "err no " + who;
        void* target = nullptr;
        if (with != "new") {
            kenshi::Character* o = byName(with);
            if (!o) return "err no " + with;
            target = kenshi::SquadOf(o);
        } else {
            HostCallScope scope;   // the "new squad" button itself is not synchronized: only the move is
            target = kenshi::NewSquad();
        }
        std::vector<kenshi::Character*> members;
        kenshi::SquadMembers(target, members);
        using FnAddAt = void (*)(void*, void*, int);
        reinterpret_cast<FnAddAt>(kenshi::FnAddr(kenshi::FnSquadAddCharacterAt))(target, c, int(members.size()));
        return "ok";
    }
    if (cmd == "crashtest") {   // crashtest: (test) this game crashes now, as a stray write would (the crash report and KenshiCoop-lastcrash.txt)
        // on a thread of its own: the command channel catches what its own thread throws
        CreateThread(nullptr, 0, [](LPVOID) -> DWORD { *static_cast<volatile int*>(nullptr) = 1; return 0; }, nullptr, 0, nullptr);
        return "ok crashing";
    }
    if (cmd == "groupspeed") {   // groupspeed: per squad member, the movement's order (+0x20, 3 = group speed), its group object (+0x10), the group's member count (+0x20), speeds (+0xB4, +0xB8, +0xBC)
        std::string out = "ok";
        auto squad = SortedSquad(w);
        for (size_t i = 0; i < squad.size(); ++i) {
            kenshi::Character* c = w.FindSquad(squad[i]);
            void* m = c ? kenshi::MovementOf(c) : nullptr;
            int32_t order = -1;
            void* grp = nullptr;
            uint64_t members = 0;
            float a = 0, b = 0, d = 0;
            if (m) {
                kenshi::ReadRaw(m, 0x20, &order, sizeof(order));
                kenshi::ReadRaw(m, 0x10, &grp, sizeof(grp));
                if (grp) kenshi::ReadRaw(grp, 0x20, &members, sizeof(members));
                kenshi::ReadRaw(m, 0xB4, &a, sizeof(a));
                kenshi::ReadRaw(m, 0xB8, &b, sizeof(b));
                kenshi::ReadRaw(m, 0xBC, &d, sizeof(d));
            }
            char t[160];
            snprintf(t, sizeof(t), " [%zu order=%d group=%p members=%llu speed=%.1f/%.1f/%.1f]", i, order, grp, (unsigned long long)members, double(a), double(b), double(d));
            out += t;
        }
        return out;
    }
    if (cmd == "orderreq") {   // orderreq <selectIndex> <standingOrder>: the squad bar's toggle for that member alone, as the UI does
        size_t sel = 0;
        int order = 0;
        in >> sel >> order;
        auto squad = SortedSquad(w);
        if (sel >= squad.size()) return "err no such squad member";
        kenshi::WithSelection(w.FindSquad(squad[sel]), [&] {
            reinterpret_cast<void (*)(void*, int)>(kenshi::FnAddr(kenshi::FnSetOrderSelected))(kenshi::Player(), order);
        });
        return "ok";
    }
    if (cmd == "modes") {   // modes <squadIndex>: standing orders as bits (1 stealth, 2 defensive, 4 ranged, 8 taunt, 16 hold, 32 passive, 64 chase) and fight style
        size_t idx = 0;
        in >> idx;
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err";
        uint8_t style = 0;
        const uint16_t m = kenshi::ReadModes(w.FindSquad(squad[idx]), style);
        return "ok " + std::to_string(m) + " " + std::to_string(style);
    }
    // ---- fix G5
    if (cmd == "attackreq") {   // attackreq <selectIndex> [key]: that member alone is ordered to attack the last spawned NPC or that one (a right click's addOrderSelectedCharacters)
        size_t sel = 0;
        in >> sel;
        auto squad = SortedSquad(w);
        kenshi::Character* t = w.Find(SpawnedOr(in));
        kc::Vec3 tp;
        if (sel >= squad.size() || !t || !kenshi::GetPosition(t, tp)) return "err need a squad member and a spawned NPC";
        if (auto r = LocalTaskRefused(s, w, w.FindSquad(squad[sel]), kc::TaskVia::AddOrder, 5, t); !r.empty()) return r;
        const float loc[3] = {tp.x, tp.y, tp.z};
        using FnAddOrder = void (*)(void*, void*, int, void*, bool, bool, const float*);
        kenshi::WithSelection(w.FindSquad(squad[sel]), [&] {
            reinterpret_cast<FnAddOrder>(kenshi::FnAddr(kenshi::FnAddOrderSelected))(kenshi::Player(), nullptr, 5, t, false, false, loc);   // ATTACK
        });
        return "ok";
    }
    if (cmd == "combat") {   // combat <squadIndex>: 1 and its target when that member is in combat mode
        size_t idx = 0;
        in >> idx;
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err";
        kc::Handle t;
        const bool on = kenshi::ReadCombat(w.FindSquad(squad[idx]), t);
        return std::string("ok ") + (on ? "1 " + Key(t) : "0");
    }
    if (cmd == "selectset") {   // selectset <i> [<j>...]: the player's selection becomes exactly those squad members (as clicks would)
        auto squad = SortedSquad(w);
        if (!kenshi::Player()) return "err";
        std::vector<kenshi::Character*> want;
        size_t i = 0;
        while (in >> i)
            if (i < squad.size())
                if (kenshi::Character* c = w.FindSquad(squad[i])) want.push_back(c);
        std::string why;
        // unselectAll keeps the main selected character: SelectExactly takes it out when it is not wanted
        if (!kenshi::SelectExactly(want, &why)) return "err " + why;
        return "ok " + std::to_string(want.size());
    }
    // ---- actor safety
    if (cmd == "selected") {   // selected: squad indices (this machine's order) of the player's selection, sorted
        auto squad = SortedSquad(w);
        std::vector<kc::Handle> sel;
        kenshi::SelectedHandles(sel);
        std::vector<size_t> idx;
        size_t other = 0;
        for (const auto& h : sel) {
            auto it = std::find(squad.begin(), squad.end(), h);
            if (it != squad.end()) idx.push_back(size_t(it - squad.begin()));
            else ++other;
        }
        std::sort(idx.begin(), idx.end());
        std::string out = "ok";
        for (size_t k : idx) out += " " + std::to_string(k);
        if (other) out += " +" + std::to_string(other);
        return out;
    }
    if (cmd == "charstate") {   // charstate <squadIndex>: tasks=<task system> jobs=<Tâches> in=<0 nothing,1 bed,2 cage> dialog=<0/1> pos=x,z
        size_t idx = 0;
        in >> idx;
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err no such squad member";
        kenshi::Character* c = w.FindSquad(squad[idx]);
        kc::Vec3 p;
        if (!c || !kenshi::GetPosition(c, p)) return "err";
        int inside = -1;
        kenshi::ReadInSomething(c, inside);
        void* d = kenshi::CharacterDialogue(c);
        const bool talking = d && kenshi::DialogueTarget(d) != nullptr;
        char b[200];
        snprintf(b, sizeof(b), "ok tasks=%zu jobs=%d in=%d dialog=%d pos=%.1f,%.1f", kenshi::LocalTaskCount(c), kenshi::PermajobCount(c), inside,
                 talking ? 1 : 0, p.x, p.z);
        return b;
    }
    if (cmd == "actorstats") {   // actorstats: (host) refusals of client requests, refusals for their target, leaks, selection restore failures
        char b[200];
        snprintf(b, sizeof(b), "ok refused=%u target=%d leaks=%d restorefail=%d", unsigned(s.actorRefusals()), w.targetRefusals(), ActorLeaks(),
                 kenshi::SelectionRestoreFailures());
        return b;
    }
    if (cmd == "results") {   // results: (client) answers of the host: rejected count, then the last ones as seq:state:reason
        std::string out = "ok " + std::to_string(s.rejectedCount());
        const auto& r = s.results();
        for (size_t k = r.size() > 12 ? r.size() - 12 : 0; k < r.size(); ++k)
            out += " " + std::to_string(r[k].seq) + ":" + std::to_string(int(r[k].state)) + ":" + std::to_string(int(r[k].reason));
        return out;
    }
    if (cmd == "forgeorder") {
        // forgeorder <actorIndex> <via> <task> <subject>: (client) an order sent to the host as is, without
        // our own checks: a forged request. actorIndex: squad index (any owner). subject: none, self,
        // squad<i>, npc (nearest living NPC), item (nearest loose item), building (nearest building)
        size_t idx = 0;
        int via = 0, task = 0;
        std::string subj = "none";
        in >> idx >> via >> task >> subj;
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err no such squad member";
        kenshi::Character* me = w.FindSquad(squad[idx]);
        kc::Vec3 mp, p;
        if (!me || !kenshi::GetPosition(me, mp)) return "err";
        const kc::Handle hostHandle = w.HostHandleOf(squad[idx]);
        uint32_t netId = 0;
        s.ForEachEntity([&](uint32_t id, const kc::Handle& h, uint8_t, bool, bool) { if (h == hostHandle) netId = id; });
        if (!netId) return "err that character is not followed";
        kc::Command c;
        c.netId = netId;
        c.kind = via == 0 ? kc::CommandKind::MoveTo : kc::CommandKind::Task;
        c.via = kc::TaskVia(via ? via : 1);
        c.task = task;
        c.pos = mp;
        void* o = nullptr;
        if (subj == "self") o = me;
        else if (subj.rfind("squad", 0) == 0) {
            const size_t k = size_t(std::atoi(subj.c_str() + 5));
            if (k < squad.size()) o = w.FindSquad(squad[k]);
        } else if (subj == "npc") {
            std::vector<kenshi::Character*> all;
            kenshi::ActiveCharacters(all);
            float best = 1e30f;
            for (kenshi::Character* ch : all) {
                kc::Handle h;
                if (!kenshi::GetHandle(ch, h) || w.FindSquad(h) || kenshi::IsDead(ch) || kenshi::IsDown(ch) || !kenshi::GetPosition(ch, p)) continue;
                const float d = (p.x - mp.x) * (p.x - mp.x) + (p.z - mp.z) * (p.z - mp.z);
                if (d < best) { best = d; o = ch; }
            }
        } else if (subj == "item" || subj == "building") {
            std::vector<void*> objs;
            if (subj == "item") kenshi::LooseItemsNear(mp, 400.0f, objs);
            else kenshi::ObjectsNear(mp, 600.0f, objs);
            float best = 1e30f;
            for (void* ob : objs) {
                if (!kenshi::ObjectPosition(ob, p)) continue;
                const float d = (p.x - mp.x) * (p.x - mp.x) + (p.z - mp.z) * (p.z - mp.z);
                if (d < best) { best = d; o = ob; }
            }
        } else if (subj != "none") {
            return "err unknown subject kind";
        }
        if (subj != "none" && !o) return "err no such subject around";
        if (o) {
            kc::Handle sh;
            if (kenshi::ObjectHandle(o, sh)) c.subject = kenshi::IsCharacter(o) ? w.HostHandleOf(sh) : sh;
            if (!kenshi::IsCharacter(o)) { kenshi::ObjectTemplate(o, c.itemSid); kenshi::ObjectPosition(o, c.subjectPos); }
        }
        return s.SendRawCommandForTest(c) ? "ok netId=" + std::to_string(netId) : "err not connected";
    }
    if (cmd == "selorder") {   // selorder <standingOrder>: the squad bar's toggle on the current selection, as a click does
        int order = 0;
        in >> order;
        reinterpret_cast<void (*)(void*, int)>(kenshi::FnAddr(kenshi::FnSetOrderSelected))(kenshi::Player(), order);
        std::vector<kc::Handle> sel;
        kenshi::SelectedHandles(sel);
        return "ok " + std::to_string(sel.size()) + " selected";
    }
    if (cmd == "npcreq") {   // npcreq <selectIndex> <task> <namePart>: that member alone gets the order on the nearest NPC whose name has that part ('_' for spaces), as a right click does
        size_t sel = 0;
        int task = 0;
        std::string part;
        in >> sel >> task >> part;
        std::replace(part.begin(), part.end(), '_', ' ');
        auto squad = SortedSquad(w);
        if (sel >= squad.size()) return "err no such squad member";
        kenshi::Character* me = w.FindSquad(squad[sel]);
        kc::Vec3 mp, p;
        if (!kenshi::GetPosition(me, mp)) return "err";
        std::vector<kenshi::Character*> all;
        kenshi::ActiveCharacters(all);
        kenshi::Character* best = nullptr;
        float bestD = 1e30f;
        for (kenshi::Character* c : all) {
            kc::Handle h;
            std::string name;
            if (!kenshi::GetHandle(c, h) || w.FindSquad(h) || kenshi::IsDead(c) || kenshi::IsDown(c) || !kenshi::GetPosition(c, p)) continue;
            if (!part.empty() && (!kenshi::CharacterName(c, name) || name.find(part) == std::string::npos)) continue;
            const float d = (p.x - mp.x) * (p.x - mp.x) + (p.z - mp.z) * (p.z - mp.z);
            if (d < bestD) { bestD = d; best = c; }
        }
        if (!best) return "err no such NPC around";
        if (auto r = LocalTaskRefused(s, w, me, kc::TaskVia::TaskNearest, task, best); !r.empty()) return r;
        std::string name;
        kenshi::CharacterName(best, name);
        bool ok = false;
        kenshi::WithSelection(me, [&] { ok = kenshi::CallAddTaskNearest(task, best); });
        return ok ? "ok " + name + " at " + std::to_string(int(std::sqrt(bestD))) : "err call failed";
    }
    if (cmd == "jobs") {   // jobs <squadIndex>: its job list (Tâches panel), by kind
        size_t idx = 0;
        in >> idx;
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err";
        kenshi::Character* c = w.FindSquad(squad[idx]);
        const int n = kenshi::PermajobCount(c);
        std::string o = "ok " + std::to_string(n);
        for (int i = 0; i < n; ++i) o += " " + std::to_string(kenshi::PermajobType(c, i));
        return o;
    }
    if (cmd == "jobspanel") {   // jobspanel: the Tâches panel against its character's jobs (kenshi::ReadJobsPanel): shown=<squad index, -1 another, -2 none>
        kenshi::JobsPanelView p;
        kenshi::ReadJobsPanel(p);
        int shown = p.shown ? -1 : -2;
        auto squad = SortedSquad(w);
        for (size_t i = 0; i < squad.size() && p.shown; ++i)
            if (w.FindSquad(squad[i]) == p.shown) shown = int(i);
        char b[160];
        snprintf(b, sizeof(b), "ok panel=%d shown=%d jobs=%d rows=%d stale=%d jobsOn=%d", p.panel ? 1 : 0, shown, p.jobs, p.rows, p.stale ? 1 : 0, p.jobsOn ? 1 : 0);
        return b;
    }
    if (cmd == "jobreq") {   // jobreq <selectIndex> <task> <subjectIndex>: that member alone gets a permanent job on the other (addJobSelectedCharacters, as the UI does)
        size_t sel = 0, subj = 0;
        int task = 0;
        in >> sel >> task >> subj;
        auto squad = SortedSquad(w);
        if (sel >= squad.size() || subj >= squad.size()) return "err no such squad member";
        kenshi::Character* s2 = w.FindSquad(squad[subj]);
        kc::Vec3 p;
        if (!kenshi::GetPosition(s2, p)) return "err";
        if (auto r = LocalTaskRefused(s, w, w.FindSquad(squad[sel]), kc::TaskVia::AddJob, task, s2); !r.empty()) return r;
        const float loc[3] = {p.x, p.y, p.z};
        using FnAddJob = void (*)(void*, int, void*, bool, bool, const float*);
        kenshi::WithSelection(w.FindSquad(squad[sel]), [&] {
            // the first bool (KenshiLib's "shift") makes it a permanent job, in the Tâches panel
            // (OrdersReceiver +0x88 list); false only gives a passing order (+0x70 list). Only a task
            // whose TaskData is a permajob lands there: 31 STAY_CLOSE_TO_TARGET is the panel's "follow"
            // job, 44 FOLLOW_PLAYER_ORDER is the passing follow order and never becomes a job.
            reinterpret_cast<FnAddJob>(kenshi::FnAddr(kenshi::FnAddJobSelected))(kenshi::Player(), task, s2, true, true, loc);
        });
        return "ok";
    }
    if (cmd == "jobremove") {   // jobremove <squadIndex> <slot>: the Tâches panel's cross on that job (Character::removePermajob)
        size_t idx = 0;
        int slot = 0;
        in >> idx >> slot;
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err";
        kenshi::Character* c = w.FindSquad(squad[idx]);
        if (slot < 0 || slot >= kenshi::PermajobCount(c)) return "err no such job";
        reinterpret_cast<void (*)(void*, int)>(kenshi::FnAddr(kenshi::FnCharRemovePermajob))(c, slot);
        return "ok";
    }
    if (cmd == "whoseidx") {   // whoseidx: each squad index as this machine sees it: m mine, s nobody's (shared), o another player's or the host's
        auto squad = SortedSquad(w);
        auto v = KenshiWorld::View();
        std::string o = "ok";
        for (size_t i = 0; i < squad.size(); ++i)
            o += " " + std::to_string(i) + ":" + (v->controllable.count(squad[i]) ? "m" : v->shared.count(squad[i]) ? "s" : "o");
        return o;
    }
    if (cmd == "jobmove") {   // jobmove <squadIndex> <from> <to>: a job dragged in the Tâches panel (Character::movePermajob; to -1: the end)
        size_t idx = 0;
        int from = 0, to = 0;
        in >> idx >> from >> to;
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err";
        kenshi::Character* c = w.FindSquad(squad[idx]);
        const int n = kenshi::PermajobCount(c);
        if (from < 0 || from >= n || to < -1 || to >= n) return "err no such job";
        reinterpret_cast<void (*)(void*, int, int)>(kenshi::FnAddr(kenshi::FnCharMovePermajob))(c, from, to);
        return "ok";
    }
    if (cmd == "carryreq") {   // carryreq <selectIndex> <targetIndex>: that member alone is ordered to carry the other (as a right click does)
        size_t sel = 0, tgt = 0;
        in >> sel >> tgt;
        auto squad = SortedSquad(w);
        if (sel >= squad.size() || tgt >= squad.size()) return "err";
        if (auto r = LocalTaskRefused(s, w, w.FindSquad(squad[sel]), kc::TaskVia::TaskNearest, 225, w.FindSquad(squad[tgt])); !r.empty()) return r;
        bool ok = false;
        kenshi::WithSelection(w.FindSquad(squad[sel]), [&] { ok = kenshi::CallAddTaskNearest(225, w.FindSquad(squad[tgt])); });   // LIFT_PERSON_PLAYER_ORDER
        return ok ? "ok" : "err";
    }
    if (cmd == "carrynpc" || cmd == "carrydrop") {   // carrynpc|carrydrop <squadIndex>: (host) that member picks up the last spawned NPC / puts its body down
        size_t idx = 0;
        in >> idx;
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err";
        kenshi::Character* me = w.FindSquad(squad[idx]);
        HostCallScope scope;
        if (cmd == "carrydrop") return kenshi::DropCarried(me) ? "ok" : "err";
        kenshi::Character* body = w.Find(lastSpawned_);
        if (!body) return "err no spawned NPC";
        return kenshi::CarryCharacter(me, body) ? "ok " + Key(lastSpawned_) : "err refused";
    }
    if (cmd == "carrying") {   // carrying <squadIndex>: who that member carries (host handle key) or none
        size_t idx = 0;
        in >> idx;
        auto squad = SortedSquad(w);
        kc::Handle c;
        if (idx >= squad.size()) return "err";
        if (!kenshi::ReadCarried(w.FindSquad(squad[idx]), c)) return "ok none";
        return "ok " + Key(w.HostHandleOf(c));
    }
    if (cmd == "paused") return std::string("ok ") + (kenshi::GetPaused() ? "1" : "0") + " " + std::to_string(kenshi::GetFrameSpeed());
    if (cmd == "animstats") {   // animstats: animation clock corrections since the last call (client)
        char b[80];
        snprintf(b, sizeof(b), "ok %llu %llu", static_cast<unsigned long long>(w.masterCorrections), static_cast<unsigned long long>(w.masterChecks));
        w.masterCorrections = w.masterChecks = 0;
        return b;
    }
    if (cmd == "ownidx") {   // ownidx [playerId]: squad indices (this machine's order) of that player's characters (default: mine)
        int id = -1;
        if (!(in >> id)) id = s.localId();
        auto squad = SortedSquad(w);
        std::string out = "ok";
        for (size_t i = 0; i < squad.size(); ++i)
            if (s.ownerOf(w.HostHandleOf(squad[i])) == id) out += " " + std::to_string(i);
        return out;
    }
    if (cmd == "admin") {   // admin <verb> ...: (host) the Administration section's actions (plugin/admin.cpp); refused elsewhere
        std::string line;
        std::getline(in, line);
        bool ok = false;
        std::string r = AdminRun(line, s, w, &ok);
        for (auto& ch : r) if (ch == '\n') ch = '|';
        return (ok ? "ok " : "err ") + r;
    }
    if (cmd == "tpplayer") {   // tpplayer <playerId>: (host) that player's characters next to squad member 0, as the admin teleport does
        int id = -1;
        in >> id;
        auto squad = SortedSquad(w);
        std::vector<kc::Handle> who;
        for (const auto& h : squad) if (s.ownerOf(h) == id) who.push_back(h);
        kc::Vec3 p;
        if (who.empty() || squad.empty() || !kenshi::GetPosition(w.FindSquad(squad[0]), p)) return "err";
        s.ExpectStall(uint8_t(id), 120.0);   // fix G6: as the admin "tp"
        return "ok " + std::to_string(w.TeleportCharacters(who, p));
    }
    // ---- fix G6
    if (cmd == "squadbar") {   // squadbar: how many portraits the squad bar shows, and the squad count here
        std::vector<kenshi::Character*> shown;
        kenshi::SquadMembers(kenshi::ShownSquad(), shown);
        return "ok " + std::to_string(shown.size()) + " " + std::to_string(w.CharacterCount()) + " gen=" + std::to_string(w.WorldGeneration());
    }
    if (cmd == "floor") {   // floor <squadIndex> [group]: its floor group (9: ground floor); with a group: put it there (host)
        int i = -1, g = -1;
        in >> i >> g;
        auto squad = SortedSquad(w);
        if (i < 0 || i >= int(squad.size())) return "err";
        kenshi::Character* c = w.FindSquad(squad[i]);
        int32_t cur = 0;
        if (!c || !kenshi::ReadFloorGroup(c, cur)) return "err";
        if (g >= 0) {
            HostCallScope scope;
            if (g < 9 || !kenshi::PlaceOnFloor(c, g)) kenshi::WriteFloorGroup(c, g);   // the game's own path when it can
            kenshi::ReadFloorGroup(c, cur);
        }
        return "ok " + std::to_string(cur);
    }
    if (cmd == "gamespeed") {   // gamespeed: the game's speed as this machine runs it (the speed buttons show the same value)
        char b[48];
        snprintf(b, sizeof b, "ok speed=%.3f", double(kenshi::GetFrameSpeed()));
        return b;
    }
    if (cmd == "floorseen") {   // floorseen <n>: write PlayerInterface's "floor last seen" (+0x290; -1: none, so the next update shows the focus' floor)
        int v = -1;
        in >> v;
        void* pi = kenshi::Player();
        if (!pi) return "err";
        *reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(pi) + kenshi::off::PI_focusFloor) = v;
        return "ok";
    }
    if (cmd == "indoors") {   // indoors <squadIndex>: the building that character is inside (its handle), as this game has it
        size_t i = 0;
        in >> i;
        auto squad = SortedSquad(w);
        kenshi::Character* c = i < squad.size() ? w.FindSquad(squad[i]) : nullptr;
        kc::Handle b;
        if (!c || !kenshi::IndoorsOf(c, b)) return "err";
        std::string sid;
        void* o = kenshi::ResolveObject(b);
        if (o) kenshi::ObjectTemplate(o, sid);
        return "ok " + Key(b) + " " + (sid.empty() ? "-" : sid);
    }
    if (cmd == "floorview") {   // floorview: the character the floor view follows, its floor as last seen, the floor shown
        void* pi = kenshi::Player();
        if (!pi) return "err";
        kc::Handle focus;
        const bool has = kenshi::FloorFocus(focus);
        const int32_t seen = *reinterpret_cast<const int32_t*>(reinterpret_cast<const uint8_t*>(pi) + kenshi::off::PI_focusFloor);
        const int32_t shown = *reinterpret_cast<const int32_t*>(reinterpret_cast<const uint8_t*>(pi) + kenshi::off::PI_viewFloor);
        std::string name;
        if (kenshi::Character* fc = has ? kenshi::Resolve(focus) : nullptr) kenshi::CharacterName(fc, name);
        for (char& ch : name) if (ch == ' ') ch = '_';
        return "ok focus=" + (has ? Key(w.HostHandleOf(focus)) : std::string("none")) + " name=" + (name.empty() ? "-" : name) +
               " seen=" + std::to_string(seen) + " shown=" + std::to_string(shown);
    }
    if (cmd == "logcount") {   // logcount <text>: log lines containing it ('_' for spaces) since the first logcount of that text
        std::string text;
        in >> text;
        std::replace(text.begin(), text.end(), '_', ' ');
        return text.empty() ? "err" : "ok " + std::to_string(LogWatch(text));
    }
    if (cmd == "camerafree") {   // camerafree: what moving the camera with the keys does (stopTrackCharacter: the tracked character dropped)
        return kenshi::StopTrackCharacter() ? "ok" : "err";
    }
    if (cmd == "buildmode") {   // buildmode [0|1]: open / close build mode as the B key does; then: active, paused, speed, build-mode pauses lifted
        int on = -1;
        in >> on;
        if ((on == 0 || on == 1) && !kenshi::SetBuildMode(on == 1)) return "err";   // no HostCallScope: as the player's own key
        char b[96];
        snprintf(b, sizeof b, "ok active=%d paused=%d speed=%.2f unpaused=%d", int(kenshi::BuildModeActive()), int(kenshi::GetPaused()),
                 double(kenshi::GetFrameSpeed()), w.hostBuildUnpaused);
        return b;
    }
    if (cmd == "consolewin") {   // consolewin: is the host console window there, and how much log does it show
        HWND wnd = FindWindowA("KenshiCoopHostConsole", nullptr);
        if (!wnd) return "ok none";
        HWND edit = nullptr;
        int longest = 0;
        for (HWND c = GetWindow(wnd, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
            const int n = GetWindowTextLengthA(c);
            if (n > longest) { longest = n; edit = c; }
        }
        return "ok window visible=" + std::to_string(IsWindowVisible(wnd) ? 1 : 0) + " log=" + std::to_string(longest);
    }
    if (cmd == "resync") {   // resync [playerId]: (host) that player (0: everyone) reloads the host's world
        int id = 0;
        in >> id;
        return "ok " + std::to_string(s.RequestResync(uint8_t(std::clamp(id, 0, 255))));
    }
    if (cmd == "objreq") {   // objreq <selectIndex> <task> <name part>: that member alone is ordered to use the nearest object whose name has that text ('_' for spaces)
        size_t sel = 0;
        int task = 0;
        std::string part;
        in >> sel >> task >> part;
        std::replace(part.begin(), part.end(), '_', ' ');
        auto squad = SortedSquad(w);
        if (sel >= squad.size()) return "err";
        kenshi::Character* me = w.FindSquad(squad[sel]);
        kc::Vec3 p, op;
        if (!kenshi::GetPosition(me, p)) return "err";
        std::vector<void*> objs;
        kenshi::ObjectsNear(p, 1500, objs);
        void* best = nullptr;
        float bestD = 1e30f;
        std::string bestName;
        for (void* o : objs) {
            std::string sid, name;
            if (!kenshi::ObjectTemplate(o, sid) || !kenshi::TemplateDisplayName(sid, name) || name.find(part) == std::string::npos || !kenshi::ObjectPosition(o, op)) continue;
            const float d = (op.x - p.x) * (op.x - p.x) + (op.z - p.z) * (op.z - p.z);
            if (d < bestD) { bestD = d; best = o; bestName = name; }
        }
        if (!best) return "err nothing called " + part;
        kenshi::ObjectPosition(best, op);
        bool ok = false;
        // the UI's path for furniture: a new task on that object's handle, with the building it is in
        // (the click gives it; here: the nearest house-like building)
        void* dest = nullptr;
        float destD = 1e30f;
        for (void* o : objs) {
            std::string sid, name;
            kc::Vec3 hp;
            if (!kenshi::ObjectTemplate(o, sid) || !kenshi::TemplateDisplayName(sid, name) || !kenshi::ObjectPosition(o, hp)) continue;
            if (name.find("Maison") == std::string::npos && name.find("Cabane") == std::string::npos && name.find("Abri") == std::string::npos &&
                name.find("Tente") == std::string::npos && name.find("Tour") == std::string::npos)
                continue;
            const float d = (hp.x - op.x) * (hp.x - op.x) + (hp.z - op.z) * (hp.z - op.z);
            if (d < destD) { destD = d; dest = o; }
        }
        kenshi::WithSelection(me, [&] { ok = kenshi::CallNewPlayerTaskOn(task, best, op, dest); });
        return (ok ? "ok " : "err ") + bestName + " at " + std::to_string(int(std::sqrt(bestD)));
    }
    if (cmd == "objjob") {   // objjob <selectIndex> <task> <name part>: that member alone gets a PERMANENT job on the nearest object with that name (addJobSelectedCharacters, the JOBS button's path)
        size_t sel = 0;
        int task = 0;
        std::string part;
        in >> sel >> task >> part;
        std::replace(part.begin(), part.end(), '_', ' ');
        auto squad = SortedSquad(w);
        if (sel >= squad.size()) return "err";
        kenshi::Character* me = w.FindSquad(squad[sel]);
        kc::Vec3 p, op;
        if (!kenshi::GetPosition(me, p)) return "err";
        std::vector<void*> objs;
        kenshi::ObjectsNear(p, 1500, objs);
        void* best = nullptr;
        float bestD = 1e30f;
        std::string bestName;
        for (void* o : objs) {
            std::string sid, name;
            if (!kenshi::ObjectTemplate(o, sid) || !kenshi::TemplateDisplayName(sid, name) || name.find(part) == std::string::npos || !kenshi::ObjectPosition(o, op)) continue;
            const float d = (op.x - p.x) * (op.x - p.x) + (op.z - p.z) * (op.z - p.z);
            if (d < bestD) { bestD = d; best = o; bestName = name; }
        }
        if (!best || !kenshi::ObjectPosition(best, op)) return "err nothing called " + part;
        const float loc[3] = {op.x, op.y, op.z};
        using FnAddJob = void (*)(void*, int, void*, bool, bool, const float*);
        kenshi::WithSelection(me, [&] { reinterpret_cast<FnAddJob>(kenshi::FnAddr(kenshi::FnAddJobSelected))(kenshi::Player(), task, best, true, true, loc); });
        return "ok " + bestName + " at " + std::to_string(int(std::sqrt(bestD)));
    }
    if (cmd == "furnparent") {   // furnparent <name part>: what the nearest object with that name is furniture of (tests)
        std::string part;
        size_t around = 0;
        in >> part >> around;   // optional: around that squad member instead of member 0
        std::replace(part.begin(), part.end(), '_', ' ');
        auto squad = SortedSquad(w);
        kc::Vec3 p, op;
        if (around >= squad.size() || !kenshi::GetPosition(w.FindSquad(squad[around]), p)) return "err";
        std::vector<void*> objs;
        kenshi::ObjectsNear(p, 1500, objs);
        std::ostringstream o;
        o << "ok";
        int n = 0;
        for (void* obj : objs) {
            std::string sid, name;
            if (!kenshi::ObjectTemplate(obj, sid) || !kenshi::TemplateDisplayName(sid, name) || name.find(part) == std::string::npos) continue;
            void* parent = kenshi::FurnitureParent(obj);
            std::string psid, pname;
            if (parent && kenshi::ObjectTemplate(parent, psid)) kenshi::TemplateDisplayName(psid, pname);
            uint8_t raw[0x28] = {};
            for (size_t k = 0; k < sizeof(raw); ++k) raw[k] = reinterpret_cast<const uint8_t*>(obj)[0x238 + k];
            char hex[100];
            snprintf(hex, sizeof(hex), "%02x%02x%02x%02x%02x%02x%02x%02x %02x%02x%02x%02x", raw[0], raw[1], raw[2], raw[3], raw[4], raw[5], raw[6], raw[7], raw[8], raw[9], raw[10], raw[11]);
            o << " | " << name << " -> " << (parent ? pname : "none") << " [" << hex << "]";
            if (++n >= 6) break;
        }
        return o.str();
    }
    if (cmd == "containerreq" || cmd == "contake" || cmd == "conput") {
        // containerreq <selectIndex> <name part>: right click on the nearest container with that name (loot order)
        // contake <selectIndex> <name part>: in the open window, take its first item into that member's bag
        // conput <selectIndex> <name part>: in the open window, put that member's first loose item into the container
        size_t sel = 0;
        std::string part, wantSid;   // conput: [item template] to put that item
        in >> sel >> part >> wantSid;
        std::replace(part.begin(), part.end(), '_', ' ');
        auto squad = SortedSquad(w);
        if (sel >= squad.size()) return "err";
        kenshi::Character* me = w.FindSquad(squad[sel]);
        kc::Vec3 p, op;
        if (!kenshi::GetPosition(me, p)) return "err";
        std::vector<void*> objs;
        kenshi::ObjectsNear(p, 1500, objs);
        void* best = nullptr;
        float bestD = 1e30f;
        std::string bestName;
        for (void* o : objs) {
            std::string sid, name;
            std::vector<kc::ItemState> items;
            // a name part or the template's sid (0.3.4: machineout passes the stove's sid, whose
            // translated name it does not know; "no container called 1944-gamedata.base" on 13/10)
            if (!kenshi::ObjectTemplate(o, sid) || !kenshi::TemplateDisplayName(sid, name) ||
                (part != "any" && sid != part && name.find(part) == std::string::npos) || !kenshi::ObjectPosition(o, op) ||
                !kenshi::ReadInventory(o, items) || (cmd == "contake" && items.empty()))
                continue;
            const float d = (op.x - p.x) * (op.x - p.x) + (op.z - p.z) * (op.z - p.z);
            if (d < bestD) { bestD = d; best = o; bestName = name; }
        }
        if (!best) return "err no container called " + part;
        kenshi::ObjectPosition(best, op);
        if (cmd == "containerreq") {
            if (auto r = LocalTaskRefused(s, w, me, kc::TaskVia::TaskNearest, 26, best); !r.empty()) return r;
            bool ok = false;
            kenshi::WithSelection(me, [&] { ok = kenshi::CallAddTaskNearestObject(26, best, op); });
            return (ok ? "ok " : "err ") + bestName + " at " + std::to_string(int(std::sqrt(bestD)));
        }
        if (cmd == "conput") {
            std::vector<kc::ItemState> mine;
            kenshi::ReadInventory(me, mine);
            const kc::ItemState* loose = nullptr;
            for (const auto& it : mine) if (!it.equipped && (wantSid.empty() || it.templateSid == wantSid)) { loose = &it; break; }
            if (!loose) return "err nothing loose to put";
            kc::InvOp mv;
            mv.kind = kc::InvOpKind::Move;
            mv.item = *loose;
            // the container's own section: a storage chest has only "backpack_content" (17/10: "main"
            // answered "no room" for every item)
            const std::string secs = kenshi::DescribeSections(best, nullptr);
            mv.toSection = secs.find("main:") != std::string::npos || secs.find(':') == std::string::npos ? "main" : secs.substr(0, secs.find(':'));
            mv.toX = -1;
            mv.toY = -1;
            std::string why;
            HostCallScope scope;   // the window's own move (the client's diff then asks the host)
            const bool ok = kenshi::MoveInventoryItem(me, best, mv, &why);
            return (ok ? "ok put " : "err ") + loose->templateSid + (ok ? "" : " " + why) + " into " + bestName;
        }
        std::vector<kc::ItemState> items;
        kenshi::ReadInventory(best, items);
        if (items.empty()) return "err the container is empty";
        // 23/11: contake <i> <part> <item sid>: that item (a bench's product, not its first input)
        if (!wantSid.empty()) {
            auto it = std::find_if(items.begin(), items.end(), [&](const kc::ItemState& x) { return x.templateSid == wantSid; });
            if (it == items.end()) return "err no " + wantSid + " in " + bestName;
            std::swap(items[0], *it);
        }
        kc::InvOp mv;
        mv.kind = kc::InvOpKind::Move;
        mv.item = items[0];
        mv.toSection = "main";
        mv.toX = -1;
        mv.toY = -1;
        std::string why;
        HostCallScope scope;   // the window's own move (the client's diff then asks the host)
        const bool ok = kenshi::MoveInventoryItem(best, me, mv, &why);
        return (ok ? "ok took " : "err ") + items[0].templateSid + (ok ? "" : " " + why) + " from " + bestName + " (" + std::to_string(items.size()) + " stacks)";
    }
    if (cmd == "secnames") {   // secnames <sid|name part> [itemSid]: the nearest such object's inventory sections (around squad member 0), and whether member 0's item of that kind is allowed there
        std::string part, itemSid;
        in >> part >> itemSid;
        std::replace(part.begin(), part.end(), '_', ' ');
        auto squad = SortedSquad(w);
        kenshi::Character* me = squad.empty() ? nullptr : w.FindSquad(squad[0]);
        kc::Vec3 p, op;
        if (!me || !kenshi::GetPosition(me, p)) return "err";
        std::vector<void*> objs;
        kenshi::ObjectsNear(p, 1500, objs);
        void* best = nullptr;
        float bestD = 1e30f;
        for (void* o : objs) {
            std::string sid, name;
            if (!kenshi::ObjectTemplate(o, sid) || !kenshi::TemplateDisplayName(sid, name) || (sid != part && name.find(part) == std::string::npos) ||
                !kenshi::ObjectPosition(o, op))
                continue;
            const float d = (op.x - p.x) * (op.x - p.x) + (op.z - p.z) * (op.z - p.z);
            if (d < bestD) { bestD = d; best = o; }
        }
        if (!best) return "err none called " + part;
        void* item = nullptr;
        if (!itemSid.empty()) item = kenshi::FindItemOfKind(me, itemSid);
        return "ok " + kenshi::DescribeSections(best, item) + (itemSid.empty() ? "" : (item ? " (item found)" : " (no such item on member 0)"));
    }
    if (cmd == "contcount") {   // contcount <name part>: stacks in the nearest container with that name (around squad member 0)
        std::string part;
        in >> part;
        std::replace(part.begin(), part.end(), '_', ' ');
        auto squad = SortedSquad(w);
        kc::Vec3 p, op;
        if (squad.empty() || !kenshi::GetPosition(w.FindSquad(squad[0]), p)) return "err";
        std::vector<void*> objs;
        kenshi::ObjectsNear(p, 1500, objs);
        int best = -1;
        float bestD = 1e30f;
        for (void* o : objs) {
            std::string sid, name;
            std::vector<kc::ItemState> items;
            if (!kenshi::ObjectTemplate(o, sid) || !kenshi::TemplateDisplayName(sid, name) || (part != "any" && name.find(part) == std::string::npos) ||
                !kenshi::ObjectPosition(o, op) || !kenshi::ReadInventory(o, items) || items.empty())
                continue;
            const float d = (op.x - p.x) * (op.x - p.x) + (op.z - p.z) * (op.z - p.z);
            if (d < bestD) { bestD = d; best = int(items.size()); }
        }
        return "ok " + std::to_string(best) + " windows=" + std::to_string(kenshi::OpenInventoryWindows());
    }
    if (cmd == "robuststats") {   // robuststats: (client) characters freed from a wall and far walkers put back, since the last call
        const std::string out = "ok stuck=" + std::to_string(w.stuckFixes) + " far=" + std::to_string(w.farSnaps);
        w.stuckFixes = w.farSnaps = 0;
        return out;
    }
    if (cmd == "strand") {
        // strand <dx> <dy> <dz>: (client) our copy of the NPC nearest to squad member 0 is moved by that
        // much here only (into a wall, under a floor): the client must bring it back by itself
        float dx = 0, dy = 0, dz = 0;
        in >> dx >> dy >> dz;
        auto squad = SortedSquad(w);
        kc::Vec3 mp, p;
        if (squad.empty() || !kenshi::GetPosition(w.FindSquad(squad[0]), mp)) return "err";
        std::vector<kenshi::Character*> all;
        kenshi::ActiveCharacters(all);
        kenshi::Character* best = nullptr;
        float bestD = 1e30f;
        kc::Handle bestH;
        for (kenshi::Character* c : all) {
            kc::Handle h;
            if (!kenshi::GetHandle(c, h) || w.FindSquad(h) || kenshi::IsDead(c) || kenshi::IsRagdoll(c) || !kenshi::GetPosition(c, p)) continue;
            const float d = (p.x - mp.x) * (p.x - mp.x) + (p.z - mp.z) * (p.z - mp.z);
            if (d < bestD) { bestD = d; best = c; bestH = h; }
        }
        if (!best || !kenshi::GetPosition(best, p)) return "err no NPC around";
        kc::Quat q;
        kenshi::GetRotation(best, q);
        HostCallScope scope;
        kenshi::Teleport(best, {p.x + dx, p.y + dy, p.z + dz}, q);
        return "ok " + Key(w.HostHandleOf(bestH));
    }
    if (cmd == "bedreq" || cmd == "minereq") {
        // bedreq <selectIndex>: that member alone is ordered to sleep in the nearest free bed (as a right click does)
        // minereq <selectIndex>: ... to work the nearest mine or machine that mines
        size_t sel = 0;
        in >> sel;
        auto squad = SortedSquad(w);
        if (sel >= squad.size()) return "err no such squad member";
        kenshi::Character* me = w.FindSquad(squad[sel]);
        kc::Vec3 p, op;
        if (!kenshi::GetPosition(me, p)) return "err";
        std::vector<void*> objs;
        kenshi::ObjectsNear(p, 2000, objs);
        const bool bed = cmd == "bedreq";
        void* best = nullptr;
        float bestD = 1e30f;
        std::string bestName;
        for (void* o : objs) {
            const int f = kenshi::BuildingFunctionOf(o);
            if (bed ? f != 6 : (f != 1 && f != 27)) continue;   // BF_BED; BF_MINE, BF_MINE_NATURAL
            uint64_t operators = 0;
            if (bed && kenshi::ReadOperatorCount(o, operators) && operators) continue;   // taken
            std::string sid, name;
            if (!kenshi::ObjectTemplate(o, sid) || !kenshi::ObjectPosition(o, op)) continue;
            kenshi::TemplateDisplayName(sid, name);
            const float d = (op.x - p.x) * (op.x - p.x) + (op.z - p.z) * (op.z - p.z);
            if (d < bestD) { bestD = d; best = o; bestName = name; }
        }
        if (!best) return bed ? "err no free bed around" : "err no mine around";
        kenshi::ObjectPosition(best, op);
        bool ok = false;
        void* dest = kenshi::FurnitureParent(best);
        kenshi::WithSelection(me, [&] { ok = kenshi::CallNewPlayerTaskOn(bed ? 258 : 87, best, op, dest); });   // USE_BED_ORDER / OPERATE_MACHINERY
        return (ok ? "ok " : "err ") + bestName + " at " + std::to_string(int(std::sqrt(bestD)));
    }
    // ---- 0.3.5 lot 4 (night-items): the real UI paths of the 16 October item bugs
    if (cmd == "storagejob" || cmd == "peekbuilding") {
        // storagejob <selectIndex> <name part|sid> [shift]: a right click (newPlayerTaskSelectedCharacters, task 26)
        //   on the nearest object with that name, Shift held if "shift" (the game's permanent storage job)
        // peekbuilding <selectIndex> <name part|sid>: that building's inventory panel, as a left click opens it
        size_t sel = 0;
        std::string part, flag;
        in >> sel >> part >> flag;
        std::replace(part.begin(), part.end(), '_', ' ');
        auto squad = SortedSquad(w);
        if (sel >= squad.size() || part.empty()) return "err usage: " + cmd + " <selectIndex> <name part|sid> [shift]";
        kenshi::Character* me = w.FindSquad(squad[sel]);
        kc::Vec3 p, op;
        if (!kenshi::GetPosition(me, p)) return "err";
        std::vector<void*> objs;
        kenshi::ObjectsNear(p, 3000, objs);
        void* best = nullptr;
        float bestD = 1e30f;
        std::string bestName;
        for (void* o : objs) {
            std::string sid, name;
            std::vector<kc::ItemState> items;
            if (kenshi::IsCharacter(o) || !kenshi::ObjectTemplate(o, sid) || !kenshi::TemplateDisplayName(sid, name) ||
                (sid != part && name.find(part) == std::string::npos) || !kenshi::ObjectPosition(o, op) || !kenshi::ReadInventory(o, items))
                continue;
            const float d = (op.x - p.x) * (op.x - p.x) + (op.z - p.z) * (op.z - p.z);
            if (d < bestD) { bestD = d; best = o; bestName = name; }
        }
        if (!best) return "err no building with an inventory called " + part;
        kenshi::ObjectPosition(best, op);
        bool ok = false;
        if (cmd == "peekbuilding") {
            kenshi::WithSelection(me, [&] { ok = kenshi::DebugShowBuildingPanel(best); });
        } else {
            kenshi::ScopedShift shift(flag == "shift");
            void* dest = kenshi::FurnitureParent(best);
            kenshi::WithSelection(me, [&] { ok = kenshi::CallNewPlayerTaskOn(26, best, op, dest); });
        }
        return (ok ? "ok " : "err ") + bestName + " at " + std::to_string(int(std::sqrt(bestD)));
    }
    if (cmd == "buildupgrade") {
        // buildupgrade <name part|sid> [1|2]: (0.3.7) the UPGRADE click on the nearest such building of ours (squad member 0's
        // surroundings), through the delegate thunk the game's button goes through (our hook, the host's replay)
        std::string part;
        int variant = 1;
        in >> part >> variant;
        std::replace(part.begin(), part.end(), '_', ' ');
        auto squad = SortedSquad(w);
        if (squad.empty() || part.empty()) return "err usage: buildupgrade <name part|sid> [1|2]";
        kc::Vec3 p, op;
        if (!kenshi::GetPosition(w.FindSquad(squad[0]), p)) return "err";
        std::vector<void*> objs;
        kenshi::ObjectsNear(p, 3000, objs);
        void* best = nullptr;
        float bestD = 1e30f;
        for (void* o : objs) {
            std::string sid, name;
            kc::Handle oh;
            if (kenshi::IsCharacter(o) || !kenshi::ObjectHandle(o, oh) || oh.type != 0 || !kenshi::ObjectTemplate(o, sid) || !kenshi::TemplateDisplayName(sid, name) ||
                (sid != part && name.find(part) == std::string::npos) || !kenshi::ObjectPosition(o, op))
                continue;
            const float d = (op.x - p.x) * (op.x - p.x) + (op.z - p.z) * (op.z - p.z);
            if (d < bestD) { bestD = d; best = o; }
        }
        if (!best) return "err no building called " + part;
        if (variant == 0) {   // what it would become, no click
            std::string a, b2;
            if (void* g = UpgradeTargetSeh(best, 0x268)) kenshi::GameDataSidOf(g, a);
            if (void* g = UpgradeTargetSeh(best, 0x270)) kenshi::GameDataSidOf(g, b2);
            return "ok target268=" + (a.empty() ? std::string("none") : a) + " target270=" + (b2.empty() ? std::string("none") : b2);
        }
        return UpgradeClickSeh(kenshi::FnAddr(variant == 2 ? kenshi::FnUpgradeThunkB : kenshi::FnUpgradeThunkA), best) ? "ok" : "err the click crashed";
    }
    if (cmd == "buildclick") {
        // buildclick <selectIndex> <name part|sid> [shift]: (0.3.6) the right click of the real cursor path
        // (PlayerInterface's building function, not the order call): its checks, our hook and its fallback
        size_t sel = 0;
        std::string part, flag;
        in >> sel >> part >> flag;
        std::replace(part.begin(), part.end(), '_', ' ');
        auto squad = SortedSquad(w);
        if (sel >= squad.size() || part.empty()) return "err usage: buildclick <selectIndex> <name part|sid> [shift]";
        kenshi::Character* me = w.FindSquad(squad[sel]);
        kc::Vec3 p, op;
        if (!kenshi::GetPosition(me, p)) return "err";
        std::vector<void*> objs;
        kenshi::ObjectsNear(p, 3000, objs);
        void* best = nullptr;
        float bestD = 1e30f;
        std::string bestName;
        for (void* o : objs) {
            std::string sid, name;
            std::vector<kc::ItemState> items;
            if (kenshi::IsCharacter(o) || !kenshi::ObjectTemplate(o, sid) || !kenshi::TemplateDisplayName(sid, name) ||
                (sid != part && name.find(part) == std::string::npos) || !kenshi::ObjectPosition(o, op) || !kenshi::ReadInventory(o, items))
                continue;
            const float d = (op.x - p.x) * (op.x - p.x) + (op.z - p.z) * (op.z - p.z);
            if (d < bestD) { bestD = d; best = o; bestName = name; }
        }
        if (!best) return "err no building with an inventory called " + part;
        bool ok = false;
        kenshi::ScopedShift shift(flag == "shift");
        kenshi::WithSelection(me, [&] { ok = kenshi::CallBuildingRightClick(best); });
        return (ok ? "ok " : "err ") + bestName + " at " + std::to_string(int(std::sqrt(bestD)));
    }
    if (cmd == "mousedrop") {
        // mousedrop <squadIndex|bag:squadIndex|hostCharacterKey> <weapon|armour|item|sid|name_part>: a drag from the
        // open window showing that inventory (a loot window on a body: its key), released over the world
        std::string who, kind;
        in >> who >> kind;
        if (kind.empty()) return "err usage: mousedrop <squadIndex|bag:squadIndex|key> <kind>";
        void* holder = nullptr;
        const bool fromBag = who.rfind("bag:", 0) == 0;
        if (fromBag) who = who.substr(4);
        if (who.find(':') != std::string::npos) {   // a character's key (a body)
            kc::Handle h;
            sscanf(who.c_str(), "%u:%u:%u:%u:%u", &h.type, &h.container, &h.containerSerial, &h.index, &h.serial);
            holder = w.Find(h);
        } else {
            if (who.rfind("squad", 0) == 0) who = who.substr(5);
            const size_t idx = std::strtoul(who.c_str(), nullptr, 10);
            auto squad = SortedSquad(w);
            if (idx < squad.size()) holder = w.FindSquad(squad[idx]);
        }
        if (holder && fromBag) holder = kenshi::WornBackpack(static_cast<kenshi::Character*>(holder));
        if (!holder) return "err no such inventory";
        void* item = kenshi::FindItemOfKind(holder, kind);
        if (!item) return "err no " + kind + " there";
        kc::ItemState st;
        kenshi::DescribeInventoryItem(item, st);
        return kenshi::DebugMouseDrop(holder, item) + " " + st.templateSid + " x" + std::to_string(st.quantity);
    }
    if (cmd == "teamloot") {   // teamloot <selectIndex> <squadIndex>: that member right-clicks "loot" on a team mate (another player's character)
        size_t sel = 0, mate = 0;
        in >> sel >> mate;
        auto squad = SortedSquad(w);
        if (sel >= squad.size() || mate >= squad.size() || sel == mate) return "err usage: teamloot <selectIndex> <squadIndex>";
        kenshi::Character* me = w.FindSquad(squad[sel]);
        kenshi::Character* t = w.FindSquad(squad[mate]);
        if (!me || !t) return "err not here";
        bool ok = false;
        kenshi::WithSelection(me, [&] { ok = kenshi::CallAddTaskNearest(26, t); });
        return ok ? "ok" : "err call failed";
    }
    if (cmd == "localbed") {   // localbed <squadIndex>: (client, 0.3.4 test) our copy alone goes into the nearest free bed here (a stale bed: the host has it free)
        if (!s.isClient()) return "err client only";
        size_t idx = 0;
        in >> idx;
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err no such squad member";
        kenshi::Character* me = w.FindSquad(squad[idx]);
        kc::Vec3 p, op;
        if (!kenshi::GetPosition(me, p)) return "err";
        std::vector<void*> objs;
        kenshi::ObjectsNear(p, 2000, objs);
        void* best = nullptr;
        float bestD = 1e30f;
        for (void* o : objs) {
            uint64_t operators = 0;
            if (kenshi::BuildingFunctionOf(o) != 6 || (kenshi::ReadOperatorCount(o, operators) && operators) || !kenshi::ObjectPosition(o, op)) continue;
            const float d = (op.x - p.x) * (op.x - p.x) + (op.z - p.z) * (op.z - p.z);
            if (d < bestD) { bestD = d; best = o; }
        }
        if (!best) return "err no free bed around";
        // localbed <i> game (0.3.5): the call made as the local game's tasks make it (no HostCallScope):
        // refused on a copy the host drives (hk_setInBed), the copy stays out of the bed
        std::string how;
        in >> how;
        bool ok = false;
        if (how == "game") {
            ok = kenshi::SetInBed(me, true, best);
        } else {
            HostCallScope scope;
            ok = kenshi::SetInBed(me, true, best);
        }
        int v = -1;
        kenshi::ReadInSomething(me, v);
        return (ok ? "ok inSomething=" : "err inSomething=") + std::to_string(v) + " refused=" + std::to_string(KenshiWorld::bedsRefused.load());
    }
    if (cmd == "insomething") {   // insomething <squadIndex>: 0 nothing, 1 in bed, 2 in a cage
        size_t idx = 0;
        in >> idx;
        auto squad = SortedSquad(w);
        int v = -1;
        if (idx < squad.size()) kenshi::ReadInSomething(w.FindSquad(squad[idx]), v);
        return "ok " + std::to_string(v);
    }
    if (cmd == "towns") return w.TownPositions();   // towns: every town, "sid|name|x,y,z|owner" each
    if (cmd == "campos") return DescribeCamera();   // campos: this machine's camera eye, world units "ok x,y,z fwd=fx,fz"
    if (cmd == "mapthreats") return DescribeMapThreats();   // mapthreats: host (0.3.5), hostile squads of the map feed and where each marker comes from
    if (cmd == "inview")   // inview: character updates switched to the game's in-view (full) path by hk_charUpdateView since the start
        return "ok forced=" + std::to_string(w.charsForcedInView.load()) + " leftfar=" + std::to_string(w.charsLeftFar.load());
    if (cmd == "farleave") {   // farleave 0|1: client, leave the host characters it no longer streams to us to the game's far update (3b; 1 by default)
        int on = 1;
        in >> on;
        w.farLeaveEnabled = on != 0;
        return std::string("ok farleave=") + (w.farLeaveEnabled ? "1" : "0");
    }
    if (cmd == "perf")   // perf: our per-frame work and the frame time since the previous "perf" (3b)
        return "ok " + FramePerfReport();
    if (cmd == "standins") {   // standins: client, the host's characters here near / far from ours (3b)
        if (!s.isClient()) return "err client only";
        const kc::Session::StandInStats st = s.standInStats();
        std::ostringstream o;
        o << "ok followed=" << st.followed << " present=" << st.present << " squad=" << st.squad << " near=" << st.nearUs << " far=" << st.farFromUs
          << " dormant=" << st.dormant << " lowrate=" << st.lowRate << " leftfar=" << st.leftFar << " farset=" << w.FarCharacterCount() << " standins_near=" << st.standInsNear
          << " standins_far=" << st.standInsFar << " radius=" << st.radius;
        return o.str();
    }
    if (cmd == "extras") {   // extras: client (0.3.5), our game's own members for the host's squads since the start
        if (!s.isClient()) return "err client only";
        std::ostringstream o;
        o << "ok refused=" << w.extrasRefused.load() << " notrefusable=" << w.extrasNotRefusable.load() << " removed=" << w.extrasRemoved.load()
          << " kept=" << w.extrasKept.load() << " copieslost=" << w.extrasCopiesLost.load();
        return o.str();
    }
    if (cmd == "streamcount") {   // streamcount <playerId>: host (0.3.5), characters sent to that player in full and at a low rate
        int pid = 0;
        in >> pid;
        if (!s.isHost()) return "err host only";
        return "ok near=" + std::to_string(s.streamedTo(uint8_t(pid))) + " far=" + std::to_string(s.farStreamedTo(uint8_t(pid)));
    }
    if (cmd == "squadsync") {   // squadsync: client (0.3.5), the other players' characters here: present, how far from the host's latest
        if (!s.isClient()) return "err client only";
        int others = 0, present = 0, over20 = 0;
        float maxOff = 0;
        s.ForEachEntity([&](uint32_t, const kc::Handle& h, uint8_t owner, bool squad, bool here) {
            if (!squad || owner == s.localId()) return;
            ++others;
            if (!here) return;
            ++present;
            kc::EntityState latest, rendered;
            kc::Vec3 p;
            kenshi::Character* c = w.Find(h);
            if (!c || !kenshi::GetPosition(c, p) || !s.TargetOf(h, latest, rendered)) return;
            const float d = std::sqrt((p.x - latest.pos.x) * (p.x - latest.pos.x) + (p.z - latest.pos.z) * (p.z - latest.pos.z));
            maxOff = std::max(maxOff, d);
            over20 += d > 20.0f ? 1 : 0;
        });
        std::ostringstream o;
        o << "ok others=" << others << " present=" << present << " maxoff=" << int(maxOff) << " over20=" << over20 << " missingSquad=" << s.missingSquad();
        return o.str();
    }
    if (cmd == "dormant") {   // dormant: client (0.3.4), the copies no longer streamed to us and how far each is from where the host last had it
        if (!s.isClient()) return "err client only";
        std::vector<std::pair<kc::Handle, kc::Vec3>> copies;
        s.DormantCopies(copies);
        float maxD = 0;
        int over20 = 0, found = 0;
        for (const auto& [h, at] : copies) {
            kc::Vec3 p;
            kenshi::Character* c = w.Find(h);
            if (!c || !kenshi::GetPosition(c, p)) continue;
            ++found;
            const float d = std::sqrt((p.x - at.x) * (p.x - at.x) + (p.z - at.z) * (p.z - at.z));
            maxD = std::max(maxD, d);
            over20 += d > 20.0f ? 1 : 0;
        }
        std::ostringstream o;
        o << "ok n=" << copies.size() << " found=" << found << " maxdrift=" << int(maxD) << " over20=" << over20 << " halts=" << w.dormantHalts.load()
          << " putback=" << w.dormantPutBack.load() << " anchored=" << w.dormantAnchored.load() << " moved=" << w.dormantMoved.load() << " followed=" << w.dormantFollowed.load();
        return o.str();
    }
    if (cmd == "copyfix") {   // copyfix: client (0.3.4), copies put on the host's floor and host walkers seen getting nowhere since the start
        if (!s.isClient()) return "err client only";
        return "ok floors=" + std::to_string(w.floorPlacements.load()) + " stalled=" + std::to_string(w.stalledWalkers.load());
    }
    if (cmd == "posturecheck") {   // posturecheck: client (0.3.4), copies the host has standing that lie, sit in a bed or cage, or hang on nobody here
        if (!s.isClient()) return "err client only";
        std::string keys;
        const int n = w.PostureMismatches(keys);
        return "ok n=" + std::to_string(n) + " freed=" + std::to_string(w.captiveFreed) + " remade=" + std::to_string(s.standInsRemade()) +
               (keys.empty() ? std::string() : " keys=" + keys.substr(1));
    }
    // ---- 0.3.5 night-posture (A_FAIRE 16/10 points 7, 8, 10, 12)
    if (cmd == "sneak") {   // sneak <squadIndex|key>: order=<stealth standing order> state=<Character+0xE0, 1 sneaking> anim=<AnimationClass+0x248> moving=<0/1> key=<its key> anims=<playing, weight >= 0.3>
        std::string arg;
        in >> arg;
        kenshi::Character* c = nullptr;
        kc::Handle h;
        if (arg.find(':') != std::string::npos) {
            sscanf(arg.c_str(), "%u:%u:%u:%u:%u", &h.type, &h.container, &h.containerSerial, &h.index, &h.serial);
            c = w.Find(h);
        } else {
            auto squad = SortedSquad(w);
            size_t idx = 0;
            try { idx = size_t(std::stoul(arg)); } catch (...) { return "err sneak <squadIndex|key>"; }
            if (idx >= squad.size()) return "err no such squad member";
            h = squad[idx];
            c = w.FindSquad(h);
        }
        if (!c) return "err not here";
        uint8_t style = 0;
        const uint16_t m = kenshi::ReadModes(c, style);
        std::vector<kenshi::PlayingAnim> playing;
        kenshi::ReadPlayingAnims(c, playing);
        std::string names;
        for (const auto& a : playing)
            if (!a.fadingOut && a.weight >= 0.3f) {
                std::string n = a.anim;
                std::replace(n.begin(), n.end(), ' ', '_');
                names += (names.empty() ? "" : ",") + n;
            }
        return "ok order=" + std::to_string((m & kc::kModeStealth) ? 1 : 0) + " state=" + std::to_string(kenshi::StealthState(c)) +
               " anim=" + std::to_string(kenshi::AnimStealthFlag(c)) + " moving=" + std::to_string(kenshi::IsMoving(c) ? 1 : 0) + " key=" + Key(h) +
               " anims=" + (names.empty() ? "-" : names);
    }
    if (cmd == "labels") {   // labels: the game's labels over the world here: nametags=N progress=<task progress bars> shown=<those shown>
        int tags = 0, bars = 0, shown = 0;
        kenshi::CountScreenLabels(tags, bars, shown);
        return "ok nametags=" + std::to_string(tags) + " progress=" + std::to_string(bars) + " shown=" + std::to_string(shown);
    }
    if (cmd == "nightstats")   // nightstats: client, local bed entries refused, stealth states imposed, leftover orders cleared
        return "ok bedsrefused=" + std::to_string(KenshiWorld::bedsRefused.load()) + " stealthimposed=" + std::to_string(KenshiWorld::stealthImposed.load()) +
               " orderscleared=" + std::to_string(w.ordersCleared);
    if (cmd == "orders") {   // orders <squadIndex|key>: orders=<AITaskSystem orders> tasks=<its actions> in=<inSomething> unconscious=<0/1> ragdoll=<0/1>
        std::string arg;
        in >> arg;
        kenshi::Character* c = nullptr;
        if (arg.find(':') != std::string::npos) {
            kc::Handle h;
            sscanf(arg.c_str(), "%u:%u:%u:%u:%u", &h.type, &h.container, &h.containerSerial, &h.index, &h.serial);
            c = w.Find(h);
        } else {
            auto squad = SortedSquad(w);
            size_t idx = 0;
            try { idx = size_t(std::stoul(arg)); } catch (...) { return "err orders <squadIndex|key>"; }
            if (idx < squad.size()) c = w.FindSquad(squad[idx]);
        }
        if (!c) return "err not here";
        int inside = -1;
        kenshi::ReadInSomething(c, inside);
        return "ok orders=" + std::to_string(kenshi::LocalOrderCount(c)) + " tasks=" + std::to_string(kenshi::LocalTaskCount(c)) + " in=" +
               std::to_string(inside) + " unconscious=" + std::to_string(kenshi::IsUnconscious(c) ? 1 : 0) + " ragdoll=" +
               std::to_string(kenshi::IsRagdoll(c) ? 1 : 0) + " dead=" + std::to_string(kenshi::IsDead(c) ? 1 : 0) + BodyFacts(c);
    }
    if (cmd == "sleepers") {   // sleepers: characters in a bed here (inSomething 1), of all the active ones
        std::vector<kenshi::Character*> all;
        kenshi::ActiveCharacters(all);
        int n = 0;
        for (kenshi::Character* c : all) {
            int inside = 0;
            if (kenshi::ReadInSomething(c, inside) && inside == 1) ++n;
        }
        return "ok sleepers=" + std::to_string(n) + " active=" + std::to_string(all.size());
    }
    if (cmd == "sethour") {   // sethour <hour of day>: (host) the clock set to that hour today (clients follow the host's time)
        double hour = 0, now = 0;
        in >> hour;
        if (!s.isHost() && s.state() != kc::SessionState::Idle) return "err host only";
        if (!kenshi::GetGameHours(now) || hour < 0 || hour >= 24) return "err";
        const double day = std::floor(now / 24.0);
        return kenshi::SetGameHours(day * 24.0 + hour) ? "ok" : "err call failed";
    }
    if (cmd == "wakesquad") {   // wakesquad <squadIndex>: (host) that squad member gets up now (knocked out: conscious again, out of its ragdoll)
        size_t idx = 0;
        in >> idx;
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err no such squad member";
        HostCallScope scope;
        return kenshi::StandUp(w.FindSquad(squad[idx])) ? "ok" : "err";
    }
    if (cmd == "movestats")   // movestats: host, movement updates of characters near a client player since the start (3f)
        return "ok full=" + std::to_string(w.moveNearFull.load()) + " outofview=" + std::to_string(w.moveNearOutOfView.load()) +
               " split=" + std::to_string(w.moveNearSplit.load()) + " longstep=" + std::to_string(w.moveNearLongStep.load()) +
               " maxstepms=" + std::to_string(w.moveNearMaxStepMs.load());
    if (cmd == "navcheck") {   // navcheck <key|squadIndex>...: how the game moves them here (3f): in view, every frame, on the navmesh, navmesh under them
        std::ostringstream o;
        o << "ok";
        auto squad = SortedSquad(w);
        for (std::string k; in >> k;) {
            kc::Handle h;
            if (k.find(':') == std::string::npos) {
                const size_t i = size_t(std::strtoul(k.c_str(), nullptr, 10));
                if (i < squad.size()) h = squad[i];
            } else {
                sscanf(k.c_str(), "%u:%u:%u:%u:%u", &h.type, &h.container, &h.containerSerial, &h.index, &h.serial);
            }
            kenshi::Character* c = h.valid() ? w.Find(h) : nullptr;
            kenshi::MoveProbe m;
            kc::Vec3 p;
            if (!c || !kenshi::ReadMoveProbe(c, m) || !kenshi::GetPosition(c, p)) {
                o << " " << k << "|absent";
                continue;
            }
            o << " " << Key(h) << "|view=" << m.inView << "|every=" << m.everyFrame << "|nav=" << m.onNavmesh << "|face=" << m.faceKey << "|state=" << m.state
              << "|path=" << m.pathState << "|posvalid=" << kenshi::NavPositionValid(p) << "|at=" << int(p.x) << "," << int(p.y) << "," << int(p.z);
        }
        return o.str();
    }
    if (cmd == "navat") {   // navat <x> <y> <z>: is there navmesh under that point here (1/0, -1 unreadable) (3f)
        kc::Vec3 p;
        if (!(in >> p.x >> p.y >> p.z)) return "err usage: navat <x> <y> <z>";
        return "ok " + std::to_string(kenshi::NavPositionValid(p));
    }
    if (cmd == "floaters")   // floaters: damage numbers made and sent (host), made off the host's camera for a client's zone, shown here (client)
        return "ok made=" + std::to_string(w.floatersMade.load()) + " forced=" + std::to_string(w.woundsForcedInView.load()) +
               " shown=" + std::to_string(w.floatersShown.load());
    if (cmd == "motionrec") {   // motionrec <seconds> <hz> <file> <key>...: those characters sampled at that rate here (pos, facing, moving), then the file is written
        double secs = 5, hz = 10;
        std::string file;
        in >> secs >> hz >> file;
        if (file.empty() || secs <= 0 || hz <= 0 || hz > 60) return "err usage: motionrec <seconds> <hz> <file> <key>...";
        g_motion = MotionRec{};
        for (std::string k; in >> k;) {
            kc::Handle h;
            if (sscanf(k.c_str(), "%u:%u:%u:%u:%u", &h.type, &h.container, &h.containerSerial, &h.index, &h.serial) == 5) g_motion.who.push_back(h);
        }
        if (g_motion.who.empty()) return "err no character keys";
        g_motion.file = file;
        g_motion.step = 1.0 / hz;
        g_motion.t0 = g_motion.next = NowSeconds();
        g_motion.until = g_motion.t0 + secs;
        g_motion.out.setf(std::ios::fixed);
        g_motion.out.precision(3);
        g_motion.on = true;
        DeleteFileA(file.c_str());
        return "ok " + std::to_string(g_motion.who.size());
    }
    if (cmd == "camto") {   // camto <squadIndex>: the camera goes to that squad member
        size_t idx = 0;
        in >> idx;
        auto squad = SortedSquad(w);
        return idx < squad.size() && kenshi::FocusCamera(w.FindSquad(squad[idx])) ? "ok" : "err";
    }
    if (cmd == "kosquad") {   // kosquad <squadIndex>: (host) that squad member is knocked out
        size_t idx = 0;
        in >> idx;
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err no such squad member";
        HostCallScope scope;
        return kenshi::ForceKnockout(w.FindSquad(squad[idx]), 60.0f) ? "ok" : "err";
    }
    if (cmd == "convo") {   // convo <squadIndex> <k>: (host) the k-th nearest NPC starts a conversation with that squad member
        size_t sel = 0, k = 0;
        in >> sel >> k;
        auto squad = SortedSquad(w);
        if (sel >= squad.size()) return "err no such squad member";
        kenshi::Character* me = w.FindSquad(squad[sel]);
        kc::Vec3 mp, p;
        if (!kenshi::GetPosition(me, mp)) return "err";
        std::vector<kenshi::Character*> all;
        kenshi::ActiveCharacters(all);
        std::vector<std::pair<float, kenshi::Character*>> nearby;
        for (kenshi::Character* c : all) {
            kc::Handle h;
            if (!kenshi::GetHandle(c, h) || w.FindSquad(h) || kenshi::IsDead(c) || kenshi::IsDown(c) || !kenshi::GetPosition(c, p)) continue;
            nearby.emplace_back((p.x - mp.x) * (p.x - mp.x) + (p.z - mp.z) * (p.z - mp.z), c);
        }
        std::sort(nearby.begin(), nearby.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        if (k >= nearby.size()) return "err not that many NPCs";
        std::string name;
        kenshi::CharacterName(nearby[k].second, name);
        HostCallScope scope;
        const bool ok = kenshi::CallStartPlayerConversation(nearby[k].second, me);
        return (ok ? "ok " : "err ") + name + " at " + std::to_string(int(std::sqrt(nearby[k].first)));
    }
    if (cmd == "dialog") {   // dialog: the conversation window this client shows (client)
        const auto& d = s.dialog();
        std::ostringstream o;
        o << "ok open=" << d.open << " id=" << d.id << " waiting=" << d.waiting << " actor=" << d.actor << " turn=" << d.turn << " name=" << d.name << " | "
          << d.text << " |";
        for (const auto& r : d.replies) o << " [" << r << "]";
        return o.str();
    }
    if (cmd == "answer") {   // answer <index|leave>: pick that answer in the conversation window, or walk away (client)
        std::string a;
        in >> a;
        if (a == "leave") { s.LeaveDialog(); return "ok"; }
        s.AnswerDialog(a.empty() ? 0 : std::atoi(a.c_str()));
        return "ok";
    }
    if (cmd == "dialogs") {   // dialogs: (host) conversations shown on clients' screens, refusals "occupé", conversations swept, pauses undone
        std::ostringstream o;
        const auto list = w.RemoteDialogList();
        o << "ok n=" << list.size() << " open=" << s.openDialogs() << " busy=" << w.dialogsBusyRefused << " orderbusy=" << s.dialogBusyRefusals()
          << " swept=" << w.dialogsSwept << " unpaused=" << w.hostDialogUnpaused << " same=" << w.dialogsSameOwnerRefused << " held=" << w.dialogLinesHeld << " |";
        for (const auto& d : list) o << " " << d.id << ":" << d.pc << ">" << d.other;
        return o.str();
    }
    if (cmd == "npcevent") {   // npcevent <squadIndex> <event> [k|npc|dlg]: (host) the k-th nearest NPC (or the last spawned, or the one of the last client conversation) sends that dialogue event to that squad member (1 talk, 3 guard check)
        size_t sel = 0;
        int ev = 1;
        std::string which;
        in >> sel >> ev >> which;
        auto squad = SortedSquad(w);
        if (sel >= squad.size()) return "err no such squad member";
        kenshi::Character* me = w.FindSquad(squad[sel]);
        kenshi::Character* npc = nullptr;
        if (which == "npc") npc = w.Find(lastSpawned_);
        else if (which == "dlg") npc = DialogNpc(w);
        else {
            std::string part;
            if (which.rfind("name:", 0) == 0) {
                part = which.substr(5);
                std::replace(part.begin(), part.end(), '_', ' ');
            }
            const size_t k = which.empty() || !part.empty() ? 0 : std::strtoul(which.c_str(), nullptr, 10);
            kc::Vec3 mp, p;
            if (!kenshi::GetPosition(me, mp)) return "err";
            std::vector<kenshi::Character*> all;
            kenshi::ActiveCharacters(all);
            std::vector<std::pair<float, kenshi::Character*>> nearby;
            for (kenshi::Character* c : all) {
                kc::Handle h;
                if (!kenshi::GetHandle(c, h) || w.FindSquad(h) || kenshi::IsDead(c) || kenshi::IsDown(c) || kenshi::IsAnimal(c) || !kenshi::GetPosition(c, p))
                    continue;   // (an animal has nothing to say)
                if (std::string nm; !part.empty() && (!kenshi::CharacterName(c, nm) || nm.find(part) == std::string::npos)) continue;
                nearby.emplace_back((p.x - mp.x) * (p.x - mp.x) + (p.z - mp.z) * (p.z - mp.z), c);
            }
            std::sort(nearby.begin(), nearby.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            if (k < nearby.size()) npc = nearby[k].second;
        }
        if (!npc) return "err no such NPC";
        std::string name;
        kenshi::CharacterName(npc, name);
        bool ok = false;
        {
            HostCallScope scope;
            ok = kenshi::CallDialogueEvent(npc, me, ev);
        }
        // talking=1: the NPC's dialogue now has that character as its partner (a line that only says
        // something, with no conversation, leaves it at 0)
        void* d = kenshi::CharacterDialogue(npc);
        const bool talking = d && !kenshi::DialogueEnded(d) && kenshi::DialogueTarget(d) == me;
        return (ok ? "ok " : "err ") + name + " talking=" + (talking ? "1" : "0");
    }
    if (cmd == "talksel") {   // talksel <k|name:part>: the current selection (selectset) is ordered to talk to the k-th nearest NPC of its first member, as one right click does (0.3.2)
        std::string which;
        in >> which;
        std::vector<kc::Handle> sel;
        kenshi::SelectedHandles(sel);
        kenshi::Character* me = sel.empty() ? nullptr : w.FindSquad(sel.front());
        kc::Vec3 mp, p;
        if (!me || !kenshi::GetPosition(me, mp)) return "err no selection";
        std::string part;
        if (which.rfind("name:", 0) == 0) { part = which.substr(5); std::replace(part.begin(), part.end(), '_', ' '); }
        const size_t k = which.empty() || !part.empty() ? 0 : std::strtoul(which.c_str(), nullptr, 10);
        std::vector<kenshi::Character*> all;
        kenshi::ActiveCharacters(all);
        std::vector<std::pair<float, kenshi::Character*>> nearby;
        for (kenshi::Character* c : all) {
            kc::Handle h;
            if (!kenshi::GetHandle(c, h) || w.FindSquad(h) || kenshi::IsDead(c) || kenshi::IsDown(c) || kenshi::IsAnimal(c) || !kenshi::GetPosition(c, p)) continue;
            // on a client, never a character only this game has (the recruits test's own Skinner and Ribs,
            // made here next to the squad: "talksel 0" picked Ribs on 12 and 13 October)
            if (s.isClient() && !w.HostHasCopyOf(h)) continue;
            if (std::string nm; !part.empty() && (!kenshi::CharacterName(c, nm) || nm.find(part) == std::string::npos)) continue;
            nearby.emplace_back((p.x - mp.x) * (p.x - mp.x) + (p.z - mp.z) * (p.z - mp.z), c);
        }
        std::sort(nearby.begin(), nearby.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        if (k >= nearby.size()) return "err no such NPC";
        kenshi::Character* npc = nearby[k].second;
        std::string name;
        kenshi::CharacterName(npc, name);
        const bool ok = kenshi::CallAddTaskNearest(kc::kTaskTalk, npc);
        return (ok ? "ok " : "err ") + std::to_string(sel.size()) + " " + name;
    }
    if (cmd == "recruitnpc") {   // recruitnpc [key]: (host) the last spawned NPC (or that one) joins the player faction, the game's recruit (0.3.2 tests: a newcomer the host gives with G)
        if (s.isClient()) return "err host only";
        kenshi::Character* c = w.Find(SpawnedOr(in));
        if (!c) return "err no such NPC";
        bool ok = false;
        {
            HostCallScope scope;
            ok = kenshi::RecruitCharacter(c);
        }
        std::string name;
        kenshi::CharacterName(c, name);
        return (ok && kenshi::InPlayerSquad(c) ? "ok " : "err ") + name;
    }
    if (cmd == "squadidx") {   // squadidx <name>: (0.3.2) the squad index (this machine's order, as give/taskreq take it) of that character ('_' for spaces)
        std::string name;
        in >> name;
        std::replace(name.begin(), name.end(), '_', ' ');
        auto squad = SortedSquad(w);
        for (size_t i = 0; i < squad.size(); ++i) {
            std::string n;
            if (kenshi::Character* c = w.FindSquad(squad[i]); c && kenshi::CharacterName(c, n) && n == name) return "ok " + std::to_string(i);
        }
        return "err not in the squad";
    }
    if (cmd == "squadcheck") {   // squadcheck: (0.3.2) every squad character of the session: name:owner:present:inFaction(here), and the counts
        std::ostringstream o;
        int n = 0, missing = 0, outside = 0;
        std::string list;
        s.ForEachEntity([&](uint32_t, const kc::Handle& h, uint8_t owner, bool squad, bool present) {
            if (!squad) return;
            ++n;
            const bool in = present && w.InPlayerFactionHere(h);
            missing += !present;
            outside += present && !in;
            std::string nm = w.CharacterNameOf(h);
            std::replace(nm.begin(), nm.end(), ' ', '_');
            list += " " + nm + ":" + std::to_string(owner) + ":" + (present ? "1" : "0") + ":" + (in ? "1" : "0");
        });
        o << "ok n=" << n << " missing=" << missing << " outside=" << outside << " conflicts=" << w.AliasConflicts() << " |" << list;
        return o.str();
    }
    // 0.3.4: talkclick <selectIndex> <k|name:part> [click|nogame|unlinked]: (client) that squad member
    // alone is selected and the k-th nearest standing NPC (or the nearest whose name has that part) is
    // right-clicked: "click" through the game's own cursor function (its order, or our fallback when it
    // gives none), "nogame" as if the game had given no order (our fallback alone), "unlinked" a talk
    // order whose NPC handle means nothing on the host (the host finds it by kind and place).
    // Answer: ok <name> hooks=<order hooks entered> sent=<fallback talk orders> logged=<lines>
    if (cmd == "talkclick") {
        size_t sel = 0;
        std::string which, mode = "click";
        in >> sel >> which >> mode;
        auto squad = SortedSquad(w);
        if (sel >= squad.size()) return "err no such squad member";
        kenshi::Character* me = w.FindSquad(squad[sel]);
        kc::Vec3 mp, p;
        if (!me || !kenshi::GetPosition(me, mp)) return "err";
        std::string part;
        if (which.rfind("name:", 0) == 0) {
            part = which.substr(5);
            std::replace(part.begin(), part.end(), '_', ' ');
        }
        const size_t k = which.empty() || !part.empty() ? 0 : std::strtoul(which.c_str(), nullptr, 10);
        std::vector<kenshi::Character*> all;
        kenshi::ActiveCharacters(all);
        std::vector<std::pair<float, kenshi::Character*>> nearby;
        for (kenshi::Character* c : all) {
            kc::Handle h;
            if (!kenshi::GetHandle(c, h) || w.FindSquad(h) || kenshi::IsDead(c) || kenshi::IsDown(c) || kenshi::IsAnimal(c) || kenshi::InPlayerSquad(c) ||
                !kenshi::GetPosition(c, p))
                continue;
            if (std::string nm; !part.empty() && (!kenshi::CharacterName(c, nm) || nm.find(part) == std::string::npos)) continue;
            nearby.emplace_back((p.x - mp.x) * (p.x - mp.x) + (p.z - mp.z) * (p.z - mp.z), c);
        }
        std::sort(nearby.begin(), nearby.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        if (k >= nearby.size()) return "err no such NPC";
        kenshi::Character* npc = nearby[k].second;
        std::string name;
        kenshi::CharacterName(npc, name);
        const int sent0 = w.talkClicksSent, logged0 = w.talkClicksLogged;
        bool ok = false;
        if (mode == "unlinked") {
            kc::Handle nh;
            if (!kenshi::GetHandle(npc, nh)) return "err";
            kc::Command c;
            c.kind = kc::CommandKind::Task;
            c.via = kc::TaskVia::TaskNearest;
            c.task = kc::kTaskTalk;
            c.add = true;
            c.subject = nh;
            c.subject.serial ^= 0x5A5A5A5Au;   // a handle nobody has
            kenshi::ObjectTemplate(npc, c.itemSid);
            kenshi::GetPosition(npc, c.subjectPos);
            c.pos = c.subjectPos;
            w.QueueLocalOrder(squad[sel], c);
            ok = true;
        } else {
            kenshi::WithSelection(me, [&] {
                if (mode == "nogame") {
                    w.ClickGaveNoOrder(npc, false);
                    ok = true;
                } else {
                    ok = kenshi::CallCharacterRightClick(npc);
                }
            });
        }
        return std::string(ok ? "ok " : "err ") + name + " sent=" + std::to_string(w.talkClicksSent - sent0) +
               " logged=" + std::to_string(w.talkClicksLogged - logged0) + " cantalk=" + std::to_string(kenshi::CallCanTalk(npc));
    }
    if (cmd == "talkto") {   // talkto <selectIndex> <k|npc|dlg|name:part>: select that squad member alone, order it to talk to the k-th nearest NPC (npc: the last spawned; dlg: the NPC of the last client conversation, host; name:part the nearest whose name has that part, '_' for spaces)
        size_t sel = 0;
        std::string which;
        in >> sel >> which;
        auto squad = SortedSquad(w);
        if (sel >= squad.size()) return "err no such squad member";
        kenshi::Character* me = w.FindSquad(squad[sel]);
        kenshi::Character* npc = nullptr;
        if (which == "npc") npc = w.Find(lastSpawned_);
        else if (which == "dlg") npc = DialogNpc(w);
        else {
            const size_t k = which.empty() ? 0 : std::strtoul(which.c_str(), nullptr, 10);
            kc::Vec3 mp, p;
            if (!kenshi::GetPosition(me, mp)) return "err";
            std::vector<kenshi::Character*> all;
            kenshi::ActiveCharacters(all);
            std::vector<std::pair<float, kenshi::Character*>> nearby;
            for (kenshi::Character* c : all) {
                kc::Handle h;
                if (!kenshi::GetHandle(c, h) || w.FindSquad(h) || kenshi::IsDead(c) || kenshi::IsDown(c) || kenshi::IsAnimal(c) || !kenshi::GetPosition(c, p))
                    continue;   // (an animal has nothing to say)
                nearby.emplace_back((p.x - mp.x) * (p.x - mp.x) + (p.z - mp.z) * (p.z - mp.z), c);
            }
            std::sort(nearby.begin(), nearby.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            if (which.rfind("name:", 0) == 0) {   // the nearest whose name (or race-job name) has that part
                std::string part = which.substr(5);
                for (char& ch : part) if (ch == '_') ch = ' ';
                for (const auto& [d, c] : nearby) {
                    std::string nm;
                    if (kenshi::CharacterName(c, nm) && nm.find(part) != std::string::npos) { npc = c; break; }
                }
                if (!npc) return "err no NPC named " + part + " around";
            } else if (k < nearby.size()) {
                npc = nearby[k].second;
            }
        }
        if (!npc) return "err no such NPC";
        if (auto r = LocalTaskRefused(s, w, me, kc::TaskVia::TaskNearest, kc::kTaskTalk, npc); !r.empty()) return r;
        std::string name;
        kenshi::CharacterName(npc, name);
        bool ok = false;
        kenshi::WithSelection(me, [&] { ok = kenshi::CallAddTaskNearest(kc::kTaskTalk, npc); });
        return (ok ? "ok " : "err ") + name;
    }
    if (cmd == "fxhurry") return "ok " + std::to_string(w.HurryEffects());   // fxhurry: every effect group places one now
    if (cmd == "setweather") {   // setweather <regionSid> <seasonSid> <weatherSid>
        std::string region, season, weather;
        in >> region >> season >> weather;
        if (weather.empty()) return "err usage: setweather <regionSid> <seasonSid> <weatherSid>";
        w.ForceWeather(region, season, weather);
        return "ok";
    }
    if (cmd == "weathers") {   // weathers <file>: regions, their effect groups and the weathers they can have
        std::string file;
        in >> file;
        std::ofstream o(file, std::ios::trunc);
        if (!o) return "err cannot write " + file;
        o << w.WeatherGroups();
        return "ok";
    }
    if (cmd == "loot") {   // loot <target> [squadIndex]: what a loot order on a body does on a client
        std::string k;
        size_t idx = 0;
        in >> k >> idx;
        kc::Handle h;
        sscanf(k.c_str(), "%u:%u:%u:%u:%u", &h.type, &h.container, &h.containerSerial, &h.index, &h.serial);
        auto squad = SortedSquad(w);
        kenshi::Character* t = w.Find(h);
        if (!t || idx >= squad.size()) return "err bad target or looter";
        w.RequestLoot(squad[idx], t);
        return "ok";
    }
    if (cmd == "hours") {   // hours: the game clock
        double now = -1;
        kenshi::GetGameHours(now);
        char buf[64];
        snprintf(buf, sizeof buf, "ok %.4f", now);
        return buf;
    }
    if (cmd == "lootorder") {   // lootorder <target>: the right-click "loot" path, with the current selection
        std::string k;
        in >> k;
        kc::Handle h;
        sscanf(k.c_str(), "%u:%u:%u:%u:%u", &h.type, &h.container, &h.containerSerial, &h.index, &h.serial);
        kenshi::Character* t = w.Find(h);
        if (!t) return "err no such character";
        return kenshi::CallAddTaskNearest(26, t) ? "ok" : "err call failed";
    }
    if (cmd == "merchants" || cmd == "tradeopen") {
        // merchants [squadIndex]: NPCs around squad member 0 (or that one) who sell from shop counters ("name(counters)[stacks]" each:
        //   a guard living in a barracks has "counters" too, empty racks: the stacks tell the shop)
        // tradeopen <squadIndex> <name part|any> [near]: the game asks for a trade window between that
        //   squad member and the nearest such merchant (what "let's trade" in a conversation does); on
        //   the host, for another player's character, it opens on that player's screen. near: the
        //   member is first put next to the merchant (host)
        size_t sel = 0;
        std::string part = "any", nearArg;
        if (cmd == "tradeopen") in >> sel >> part >> nearArg;
        else if (!(in >> sel)) sel = 0;   // merchants [squadIndex]: around that member (default 0)
        std::replace(part.begin(), part.end(), '_', ' ');
        auto squad = SortedSquad(w);
        if (sel >= squad.size()) return "err no such squad member";
        kenshi::Character* me = w.FindSquad(squad[sel]);
        kc::Vec3 mp, p;
        if (!kenshi::GetPosition(me, mp)) return "err";
        std::vector<kenshi::Character*> all;
        kenshi::ActiveCharacters(all);
        std::string list;
        kenshi::Character* best = nullptr;
        float bestD = 1e30f;
        size_t bestCounters = 0;
        for (kenshi::Character* c : all) {
            kc::Handle h;
            std::string name;
            std::vector<void*> counters;
            if (!kenshi::GetHandle(c, h) || w.FindSquad(h) || kenshi::IsDead(c) || !kenshi::GetPosition(c, p)) continue;
            const float d = (p.x - mp.x) * (p.x - mp.x) + (p.z - mp.z) * (p.z - mp.z);
            if (d > 1500.0f * 1500.0f || !kenshi::CharacterName(c, name) || !kenshi::ShopCounters(c, counters)) continue;
            if (part != "any" && name.find(part) == std::string::npos) continue;
            size_t stacks = 0;
            for (void* f : counters)
                if (std::vector<kc::ItemState> items; kenshi::ReadInventory(f, items)) stacks += items.size();
            list += " " + name + "(" + std::to_string(counters.size()) + ")[" + std::to_string(stacks) + "]";
            if (d < bestD) { bestD = d; best = c; bestCounters = counters.size(); }
        }
        if (cmd == "merchants") return "ok" + list;
        if (!best) return "err no merchant around";
        std::string name;
        kenshi::CharacterName(best, name);
        if (nearArg == "near" && kenshi::GetPosition(best, p)) {
            kc::Quat q;
            kenshi::GetRotation(me, q);
            HostCallScope scope;
            kenshi::Teleport(me, {p.x + 8.0f, p.y + 1.0f, p.z + 8.0f}, q);
            bestD = 128.0f;
        }
        return kenshi::OpenTradeWindow(me, best) ? "ok " + name + " " + std::to_string(bestCounters) + " at " + std::to_string(int(std::sqrt(bestD)))
                                                 : "err call failed";
    }
    if (cmd == "tradestate") {   // tradestate: the trade window here (client: the one the host opened for us)
        const auto t = s.tradeView();
        void* npc = kenshi::NpcTrader();
        std::string name = "-";
        if (npc) kenshi::CharacterName(static_cast<kenshi::Character*>(npc), name);
        int32_t mine = 0, theirs = 0;
        kenshi::ReadPlayerMoney(mine);
        if (npc) kenshi::MoneyOf(static_cast<kenshi::Character*>(npc), theirs);
        return "ok pending=" + std::to_string(t.pending) + " open=" + std::to_string(t.open) + " counters=" + std::to_string(t.counters) +
               " unsent=" + std::to_string(t.unsentSpend) + " hosttrades=" + std::to_string(s.hostTrades()) + " windows=" +
               std::to_string(kenshi::OpenInventoryWindows()) + " cats=" + std::to_string(mine) + " merchant=" + name + " merchantcats=" +
               std::to_string(theirs);
    }
    if (cmd == "tradelist") {   // tradelist [merchant|player]: the items of that side of the open trade window
        std::string side = "merchant";
        in >> side;
        std::vector<kenshi::WindowItem> items;
        if (!kenshi::TradeWindowItems(side != "player", items)) return "err no trade window";
        std::string out = "ok " + std::to_string(items.size());
        for (const auto& it : items)
            out += " " + it.state.templateSid + ":" + std::to_string(it.state.quantity) + "@" + it.section + ":" + std::to_string(it.x) + "," + std::to_string(it.y);
        return out;
    }
    if (cmd == "tradebuy" || cmd == "tradesell") {
        // tradebuy [index]: right click on the merchant's item #index (one unit is bought, the game's way)
        // tradesell [index]: right click on our item #index (one unit is sold); worn gear only when
        // nothing else is carried (bought gear is often put on at once)
        size_t idx = 0;
        in >> idx;
        const bool buy = cmd == "tradebuy";
        std::vector<kenshi::WindowItem> items;
        if (!kenshi::TradeWindowItems(buy, items)) return "err no trade window";
        std::vector<kenshi::WindowItem> pick;
        for (const auto& it : items)
            if (buy || !it.state.equipped) pick.push_back(it);
        if (!buy && pick.empty()) pick = items;
        if (idx >= pick.size()) return "err only " + std::to_string(pick.size()) + " items";
        int32_t before = 0, after = 0;
        kenshi::ReadPlayerMoney(before);
        const int r = kenshi::TradeRightClick(buy, pick[idx]);
        kenshi::ReadPlayerMoney(after);
        return (r == 0 ? "ok " : "err result=" + std::to_string(r) + " ") + pick[idx].state.templateSid + " cats " + std::to_string(before) + "->" +
               std::to_string(after);
    }
    if (cmd == "squadanimals") {   // squadanimals: the squad indexes (SortedSquad order) that are animals, with their stacks
        auto squad = SortedSquad(w);
        std::string out;
        int n = 0;
        for (size_t i = 0; i < squad.size(); ++i) {
            kenshi::Character* c = w.FindSquad(squad[i]);
            if (!kenshi::IsAnimal(c)) continue;
            std::vector<kc::ItemState> items;
            kenshi::ReadInventory(c, items);
            out += " " + std::to_string(i) + ":" + Key(squad[i]) + ":" + std::to_string(items.size());
            ++n;
        }
        return "ok " + std::to_string(n) + out;
    }
    if (cmd == "animalshop") {
        // animalshop <buyerSquadIndex> [radius] [basePrice]: what a farmer's "animals for sale?" does: the
        // game's animal window between that squad member and the nearest NPC (not an animal), offering
        // every live animal of no squad within radius (default 500) of the member. On the host, for
        // another player's character, it opens on that player's screen.
        size_t sel = 0;
        float radius = 500.0f;
        int price = 0;
        in >> sel;
        if (!(in >> radius)) radius = 500.0f;
        if (!(in >> price)) price = 0;
        auto squad = SortedSquad(w);
        if (sel >= squad.size()) return "err no such squad member";
        kenshi::Character* me = w.FindSquad(squad[sel]);
        kc::Vec3 mp, p;
        if (!kenshi::GetPosition(me, mp)) return "err";
        std::vector<kenshi::Character*> all, animals;
        kenshi::ActiveCharacters(all);
        kenshi::Character* seller = nullptr;
        float bestD = 1e30f;
        for (kenshi::Character* c : all) {
            kc::Handle h;
            if (!kenshi::GetHandle(c, h) || w.FindSquad(h) || kenshi::IsDead(c) || kenshi::IsDown(c) || kenshi::InPlayerSquad(c) || !kenshi::GetPosition(c, p)) continue;
            const float d = (p.x - mp.x) * (p.x - mp.x) + (p.z - mp.z) * (p.z - mp.z);
            if (kenshi::IsAnimal(c)) { if (d <= radius * radius) animals.push_back(c); continue; }
            if (d < bestD) { bestD = d; seller = c; }
        }
        if (!seller) return "err no NPC around to sell";
        if (animals.empty()) return "err no animal of no squad within " + std::to_string(int(radius));
        std::string name;
        kenshi::CharacterName(seller, name);
        return kenshi::OpenAnimalShopWindow(seller, me, animals, price, nullptr) ? "ok seller=" + name + " animals=" + std::to_string(animals.size())
                                                                                 : "err the game's window could not be made";
    }
    if (cmd == "animalshopstate") {   // animalshopstate: the animal window here (entries price:ticked), offers kept / animals sold (host), offer open (client)
        void* win = kenshi::TradingWindow();
        void* h = win ? kenshi::TradingWindowHandler(win) : nullptr;
        std::vector<kenshi::ShopEntry> entries;
        if (h) kenshi::AnimalShopEntries(h, entries);
        std::string list;
        for (const auto& e : entries) list += " " + Key(e.animal) + ":" + std::to_string(e.price) + (e.ticked ? ":x" : "");
        return "ok window=" + std::to_string(win ? 1 : 0) + " visible=" + std::to_string(win && kenshi::TradingWindowVisible(win) ? 1 : 0) + " entries=" +
               std::to_string(entries.size()) + " offers=" + std::to_string(s.animalOffers()) + " sold=" + std::to_string(s.animalsSold()) + " offer=" +
               std::to_string(s.animalShopOpen()) + " |" + list;
    }
    if (cmd == "animalbuy") {   // animalbuy <entry> [entry...]: tick those animals in the open animal window and press its confirm button
        void* win = kenshi::TradingWindow();
        void* h = win ? kenshi::TradingWindowHandler(win) : nullptr;
        if (!h || !kenshi::TradingWindowVisible(win)) return "err no animal window open here";
        size_t i = 0;
        int n = 0;
        while (in >> i) { if (!kenshi::TickAnimalEntry(h, i, true)) return "err no entry " + std::to_string(i); ++n; }
        if (!n) return "err usage: animalbuy <entry> [entry...]";
        int32_t before = 0, after = 0;
        kenshi::ReadPlayerMoney(before);
        const bool ok = kenshi::PressTradingConfirm(win);
        kenshi::ReadPlayerMoney(after);
        return (ok ? "ok " : "err ") + std::string("cats ") + std::to_string(before) + "->" + std::to_string(after) + " window=" +
               std::to_string(kenshi::TradingWindow() && kenshi::TradingWindowVisible(kenshi::TradingWindow()) ? 1 : 0);
    }
    // ---- 0.3.5 lot 5 (night-actions): slave shops, progress bars, disguise, current order
    if (cmd == "slaveshop") {
        // slaveshop <squadIndex> <buy|sell> [radius] [price]: (tests, when no slaver's dialogue is at hand)
        // what the slaver's dialogue actions do: the game's slave window between that member and the
        // nearest NPC; buy: the slaves of no squad within radius (any NPC of no squad when none is a
        // slave); sell: that member's squad mates within radius. On the host, for another player's
        // character, it opens on that player's screen.
        size_t sel = 0;
        std::string kind = "buy";
        float radius = 600.0f;
        int price = 0;
        in >> sel >> kind;
        if (!(in >> radius)) radius = 600.0f;
        if (!(in >> price)) price = 0;
        auto squad = SortedSquad(w);
        if (sel >= squad.size()) return "err no such squad member";
        kenshi::Character* me = w.FindSquad(squad[sel]);
        kc::Vec3 mp, p;
        if (!kenshi::GetPosition(me, mp)) return "err";
        const bool sell = kind == "sell";
        std::vector<kenshi::Character*> all, offered, anyNpc;
        kenshi::ActiveCharacters(all);
        kenshi::Character* seller = nullptr;
        float bestD = 1e30f;
        for (kenshi::Character* c : all) {
            kc::Handle h;
            if (c == me || !kenshi::GetHandle(c, h) || kenshi::IsDead(c) || kenshi::IsAnimal(c) || !kenshi::GetPosition(c, p)) continue;
            const float d = (p.x - mp.x) * (p.x - mp.x) + (p.z - mp.z) * (p.z - mp.z);
            const bool ours = w.FindSquad(h) || kenshi::InPlayerSquad(c);
            if (sell) {
                if (ours && d <= radius * radius) offered.push_back(c);
            } else if (!ours && !kenshi::IsDown(c)) {
                kenshi::Captivity cap;
                if (d <= radius * radius) (kenshi::ReadCaptivity(c, cap) && cap.slaveState == 1 ? offered : anyNpc).push_back(c);
            }
            if (!ours && !kenshi::IsDown(c) && d < bestD) {
                kenshi::Captivity cap;
                if (!(kenshi::ReadCaptivity(c, cap) && cap.slaveState == 1)) { bestD = d; seller = c; }
            }
        }
        if (!sell && offered.empty()) {
            for (kenshi::Character* c : anyNpc) if (c != seller) offered.push_back(c);
        }
        if (!seller) return "err no NPC around to deal with";
        if (offered.empty()) return std::string("err nobody to ") + (sell ? "sell" : "buy") + " within " + std::to_string(int(radius));
        std::string name;
        kenshi::CharacterName(seller, name);
        return kenshi::OpenCharTradeWindow(sell ? kenshi::FnSlaveSellCtor : kenshi::FnSlaveBuyCtor, seller, me, offered, price, nullptr, nullptr)
                   ? "ok seller=" + name + " offered=" + std::to_string(offered.size())
                   : "err the game's window could not be made";
    }
    if (cmd == "slaveshopstate") {   // slaveshopstate: the slave window here (entries price:ticked), offers kept / characters traded (host), offer open (client)
        void* win = kenshi::TradingWindow();
        void* h = win ? kenshi::TradingWindowHandler(win) : nullptr;
        std::vector<kenshi::ShopEntry> entries;
        if (h) kenshi::AnimalShopEntries(h, entries);
        std::string list;
        for (const auto& e : entries) list += " " + Key(e.animal) + ":" + std::to_string(e.price) + (e.ticked ? ":x" : "");
        return "ok window=" + std::to_string(win ? 1 : 0) + " visible=" + std::to_string(win && kenshi::TradingWindowVisible(win) ? 1 : 0) + " entries=" +
               std::to_string(entries.size()) + " offers=" + std::to_string(s.slaveOffers()) + " traded=" + std::to_string(s.slavesTraded()) + " offer=" +
               std::to_string(s.slaveShopOpen()) + " |" + list;
    }
    if (cmd == "progressstate") {   // progressstate: client: the bars shown (netId:permille); host: progress updates sent; the overlay's lines
        std::string out = "ok shown=" + std::to_string(s.progressShown().size()) + " sent=" + std::to_string(s.progressSent()) + " " + ProgressHookStats();
        for (const auto& [id, v] : s.progressShown()) out += " " + std::to_string(id) + ":" + std::to_string(int(v * 1000.0f + 0.5f));
        for (const auto& l : s.actionLines()) out += " | " + l;
        return out;
    }
    if (cmd == "disguisestate") {   // disguisestate <squadIndex>: that member's disguise here (uniform level, faction, blown seconds) and the session's
        size_t idx = 0;
        in >> idx;
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err no such squad member";
        kc::DisguiseInfo d;
        if (!w.ReadDisguise(squad[idx], d)) return "err unreadable";
        std::string fac = d.factionSid.empty() ? "none" : d.factionSid;
        std::replace(fac.begin(), fac.end(), ' ', '_');
        char b[256];
        snprintf(b, sizeof(b), "ok level=%.2f faction=%s blown=%.0f disguised=%d known=%zu", double(d.level), fac.c_str(), double(d.blown),
                 kc::actions::Disguised(d) ? 1 : 0, s.disguises().size());
        return b;
    }
    if (cmd == "currentorder") {   // currentorder <squadIndex>: the order it is carrying out (AITaskSystem +0x80): its kind and subject; its jobs
        size_t idx = 0;
        in >> idx;
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err no such squad member";
        kenshi::Character* c = w.FindSquad(squad[idx]);
        int type = -1;
        kc::Handle subj;
        const bool has = kenshi::CurrentOrder(c, type, subj);
        return "ok order=" + std::to_string(has ? type : -1) + " subject=" + (subj.valid() ? Key(subj) : std::string("none")) + " jobs=" +
               std::to_string(kenshi::PermajobCount(c)) + " moving=" + std::to_string(kenshi::IsMoving(c) ? 1 : 0);
    }
    if (cmd == "prospect") {   // prospect <squadIndex>: select that member alone and press the orders bar's PROSPECT button (as a click)
        size_t sel = 0;
        in >> sel;
        auto squad = SortedSquad(w);
        if (sel >= squad.size()) return "err no such squad member";
        kenshi::Character* me = w.FindSquad(squad[sel]);
        bool ok = false;
        kenshi::WithSelection(me, [&] { ok = kenshi::PressProspectButton(); });
        return ok ? "ok" : "err call failed";
    }
    if (cmd == "prospectstate") {   // prospectstate: the prospecting window here: visible, and the place, skill and name it shows
        bool visible = false;
        kc::Vec3 p;
        float skill = 0;
        std::string name;
        if (!kenshi::ProspectingState(visible, p, skill, name)) return "err no prospecting window";
        std::replace(name.begin(), name.end(), ' ', '_');
        std::ostringstream o;
        o << "ok visible=" << (visible ? 1 : 0) << " pos=" << int(p.x) << "," << int(p.z) << " skill=" << skill << " name=" << name;
        return o.str();
    }
    if (cmd == "caravan" || cmd == "caravanbeast" || cmd == "caravanopen") {
        // caravan: the nearest living stranger without a home building whose squad has pack animals
        // (a travelling trader): "trader=<name> key=<key> home=0 members=N animals=M stock=<stacks of
        // each member> back=<stacks in the worn backpacks its window sells from> packs=<members wearing
        // one>". caravanbeast: its first pack animal becomes
        // the target of kill/npcstate. caravanopen <squadIndex>: that squad member goes next to the
        // trader and opens the trade window (the game's own call).
        size_t idx = 0;
        in >> idx;
        auto squad = SortedSquad(w);
        kc::Vec3 mp, p;
        kenshi::Character* me = idx < squad.size() ? w.FindSquad(squad[idx]) : nullptr;
        if (!me || !kenshi::GetPosition(me, mp)) return "err no squad";
        std::vector<kenshi::Character*> all;
        kenshi::ActiveCharacters(all);
        kenshi::Character* best = nullptr;
        float bestD = 1e30f;
        for (kenshi::Character* c : all) {
            kc::Handle h;
            if (kenshi::IsAnimal(c) || !kenshi::GetHandle(c, h) || w.FindSquad(h) || kenshi::IsDead(c) || kenshi::HasHomeBuilding(c) ||
                !kenshi::GetPosition(c, p))
                continue;
            void* sq = kenshi::SquadOf(c);
            bool beast = false;
            for (kenshi::Character* o : all)
                if (o != c && kenshi::IsAnimal(o) && kenshi::SquadOf(o) == sq && !kenshi::IsDead(o)) beast = true;
            const float d = (p.x - mp.x) * (p.x - mp.x) + (p.z - mp.z) * (p.z - mp.z);
            if (sq && beast && d < bestD) { bestD = d; best = c; }
        }
        if (!best) return "err no caravan around";
        void* sq = kenshi::SquadOf(best);
        int members = 0, animals = 0, back = 0, packs = 0;
        std::string stock;
        kenshi::Character* firstBeast = nullptr;
        for (kenshi::Character* o : all) {
            if (kenshi::SquadOf(o) != sq) continue;
            ++members;
            if (kenshi::IsAnimal(o)) { ++animals; if (!firstBeast && !kenshi::IsDead(o)) firstBeast = o; }
            std::vector<kc::ItemState> items;
            kenshi::ReadInventory(o, items);
            stock += (stock.empty() ? "" : ",") + std::to_string(items.size());
            if (void* pack = kenshi::WornBackpack(o)) {
                std::vector<kc::ItemState> inside;
                kenshi::ReadInventory(pack, inside);
                back += int(inside.size());
                ++packs;
            }
        }
        std::string name;
        kenshi::CharacterName(best, name);
        kc::Handle th;
        kenshi::GetHandle(best, th);
        if (cmd == "caravanbeast") {
            kc::Handle bh;
            if (!firstBeast || !kenshi::GetHandle(firstBeast, bh)) return "err no living pack animal";
            lastSpawned_ = bh;
            std::vector<kc::ItemState> items;
            kenshi::ReadInventory(firstBeast, items);
            return "ok " + Key(bh) + " stacks=" + std::to_string(items.size());
        }
        if (cmd == "caravanopen") {
            if (kenshi::GetPosition(best, p)) {
                kc::Quat q;
                kenshi::GetRotation(me, q);
                HostCallScope scope;
                kenshi::Teleport(me, {p.x + 6.0f, p.y + 1.0f, p.z + 6.0f}, q);
            }
            return kenshi::OpenTradeWindow(me, best) ? "ok " + name : "err call failed";
        }
        std::replace(name.begin(), name.end(), ' ', '_');
        return "ok trader=" + name + " key=" + Key(th) + " home=0 members=" + std::to_string(members) + " animals=" + std::to_string(animals) +
               " stock=" + stock + " back=" + std::to_string(back) + " packs=" + std::to_string(packs) + " at=" + std::to_string(int(std::sqrt(bestD)));
    }
    if (cmd == "shopcounters") {   // shopcounters <name part>: what that merchant sells from: "name/function/stacks" each
        std::string part;
        in >> part;
        std::replace(part.begin(), part.end(), '_', ' ');
        std::vector<kenshi::Character*> all;
        kenshi::ActiveCharacters(all);
        for (kenshi::Character* c : all) {
            std::string name;
            std::vector<void*> counters;
            if (!kenshi::CharacterName(c, name) || name.find(part) == std::string::npos || !kenshi::ShopCounters(c, counters)) continue;
            std::string out = "ok " + name + ":";
            for (void* f : counters) {
                std::string sid, shown;
                std::vector<kc::ItemState> items;
                kenshi::ObjectTemplate(f, sid);
                kenshi::TemplateDisplayName(sid, shown);
                kenshi::ReadInventory(f, items);
                out += " " + shown + "/" + std::to_string(kenshi::BuildingFunctionOf(f)) + "/" + std::to_string(items.size());
            }
            return out;
        }
        return "err no such merchant";
    }
    // ---- lot A: doors and locks. <who> is a squad index (around whom to look); <what> picks the
    // nearest object: "door" (any door), "lock" (any locked-able furniture: chest, cage...), or a part
    // of its name ('_' for spaces).
    if (cmd == "doors" || cmd == "doorstate" || cmd == "doorset" || cmd == "doorlocal" || cmd == "doorbutton" || cmd == "doororder" ||
        cmd == "doorsknown") {
        if (cmd == "doorsknown")
            return "ok known=" + std::to_string(s.doorsKnown()) + " applied=" + std::to_string(s.doorsApplied()) + " givenup=" + std::to_string(w.DoorsGivenUp());
        size_t who = 0;
        std::string what = "door", action;
        int task = 0;
        in >> who;
        if (cmd == "doororder") in >> task;
        in >> what >> action;
        std::replace(what.begin(), what.end(), '_', ' ');
        auto squad = SortedSquad(w);
        if (who >= squad.size()) return "err no such squad member";
        kenshi::Character* me = w.FindSquad(squad[who]);
        kc::Vec3 mp, p;
        if (!kenshi::GetPosition(me, mp)) return "err";
        std::vector<void*> objs;
        kenshi::ObjectsNear(mp, cmd == "doors" ? 600.0f : 1500.0f, objs);
        void* best = nullptr;
        float bestD = 1e30f;
        kc::DoorState bestState;
        std::string bestName, list;
        int count = 0;
        for (void* o : objs) {
            kc::DoorState d;
            std::string sid, name;
            if (!kenshi::ReadDoor(o, d) || !kenshi::ObjectTemplate(o, sid) || !kenshi::ObjectPosition(o, p)) continue;
            kenshi::TemplateDisplayName(sid, name);
            const bool isDoor = d.kind == kc::DoorKind::Door;
            if (what == "door" ? !isDoor : what == "lock" ? isDoor : name.find(what) == std::string::npos) continue;
            const float dd = (p.x - mp.x) * (p.x - mp.x) + (p.y - mp.y) * (p.y - mp.y) + (p.z - mp.z) * (p.z - mp.z);
            ++count;
            if (cmd == "doors" && count <= 25)
                list += " " + name + "/" + (isDoor ? "d" : "l") + std::to_string(d.state) + "/f" + std::to_string(d.flags) + "/L" +
                        std::to_string(d.lockLevel) + "@" + std::to_string(int(std::sqrt(dd)));
            if (dd < bestD) { bestD = dd; best = o; bestState = d; bestName = name; }
        }
        if (cmd == "doors") return "ok " + std::to_string(count) + list;
        if (!best) return "err no such door around";
        auto describe = [&](void* o) {
            kc::DoorState d;
            kc::Vec3 at{};
            kenshi::ReadDoor(o, d);
            kenshi::ObjectPosition(o, at);
            char b[200];
            snprintf(b, sizeof(b), "ok %s kind=%d state=%d flags=%d level=%d amount=%.2f at=%.1f,%.1f,%.1f", bestName.c_str(), int(d.kind), int(d.state),
                     int(d.flags), d.lockLevel, double(d.openAmount), at.x, at.y, at.z);
            return std::string(b);
        };
        if (cmd == "doorstate") return describe(best);
        if (cmd == "doorbutton") {   // the door panel's button, exactly as a click (clients: goes to the host)
            if (bestState.kind != kc::DoorKind::Door) return "err not a door";
            return kenshi::PressDoorButton(best, action == "lock" ? kc::DoorAction::LockButton : kc::DoorAction::OpenButton) ? describe(best)
                                                                                                                       : "err call failed";
        }
        if (cmd == "doororder") {   // the order a right click gives (72 open, 73 close, 76 pick lock, 77 lock, 78 unlock, 81 bash)
            kenshi::GetPosition(me, mp);
            kenshi::ObjectPosition(best, p);
            if (auto r = LocalTaskRefused(s, w, me, kc::TaskVia::TaskNearest, task, best); !r.empty()) return r;
            bool ok = false;
            kenshi::WithSelection(me, [&] { ok = kenshi::CallAddTaskNearestObject(task, best, p); });
            return (ok ? "ok " : "err ") + bestName + " at " + std::to_string(int(std::sqrt(bestD)));
        }
        // doorset (as the host's game would: through HostCallScope) / doorlocal (no scope: what the
        // client's own game would try, which must be refused there)
        kc::DoorState d = bestState;
        if (action == "open") d.state = 1;
        else if (action == "close") d.state = 0;
        else if (action == "lock") d.flags |= kc::kDoorLocked;
        else if (action == "unlock") d.flags &= uint8_t(~kc::kDoorLocked);
        else if (action == "break") d.flags |= kc::kDoorBroken;
        else if (action == "fix") d.flags &= uint8_t(~kc::kDoorBroken);
        else return "err action: open close lock unlock break fix";
        if ((action == "lock" || action == "unlock") && !(d.flags & kc::kDoorHasLock)) return "err it has no lock";
        if (cmd == "doorset") {
            HostCallScope scope;
            if (!kenshi::ApplyDoorState(best, d)) return "err apply failed";
        } else if (!kenshi::ApplyDoorState(best, d)) {
            return "err apply failed";
        }
        return describe(best);
    }
    if (cmd == "console") {   // console <line>: a host console command, as typed in the window (output in the log)
        std::string line;
        std::getline(in, line);
        while (!line.empty() && line.front() == ' ') line.erase(line.begin());
        HostConsoleInject(line);
        return "ok";
    }
    if (cmd == "bug") {   // bug [note...]: (0.3.5) this player asks for a bug report, as "/bug <note>" typed in the console (host or client)
        std::string note;
        std::getline(in, note);
        HostConsoleInject("/bug" + note);
        return "ok";
    }
    if (cmd == "buglast") return "ok " + (LastBugReport().empty() ? std::string("none") : LastBugReport());   // buglast: (host) the last report written here (path)
    if (cmd == "vitals") {   // vitals <squadIndex>: blood and the lowest body part health
        size_t idx = 0;
        in >> idx;
        auto squad = SortedSquad(w);
        kc::EntityVitals v;
        if (idx >= squad.size() || !w.ReadVitals(squad[idx], v)) return "err";
        float low = 1e9f;
        for (const auto& p : v.parts) low = std::min(low, p.flesh);
        char b[96];
        snprintf(b, sizeof(b), "ok blood=%.1f lowest=%.1f flags=%d", v.blood, low, int(v.flags));
        return b;
    }
    if (cmd == "closewindows") return kenshi::CloseInventoryWindows() ? "ok" : "err";   // every inventory / trade window here
    if (cmd == "hunger") {   // hunger <squadIndex> [value]: (0.3.15) its hunger (MedicalSystem +0x60 = Character +0x4B8, 0..3, 3 full; shares food below 2.25) and the food not digested yet (+0x64 = Character +0x4BC, "c4bc"); a value sets the hunger (host)
        size_t idx = 0;
        float value = -1;
        in >> idx >> value;
        auto squad = SortedSquad(w);
        kenshi::Character* c = idx < squad.size() ? w.FindSquad(squad[idx]) : nullptr;
        if (!c) return "err";
        if (value >= 0 && (!s.isHost() || !kenshi::SetHunger(c, value))) return "err host only";
        float hunger = 0, a = 0, b = 0;
        kc::EntityVitals v;
        if (kenshi::ReadVitals(c, v)) hunger = v.hunger;
        kenshi::ReadRaw(c, 0x4B8, &a, sizeof(a));
        kenshi::ReadRaw(c, 0x4BC, &b, sizeof(b));
        char buf[96];
        snprintf(buf, sizeof(buf), "ok hunger=%.1f c4b8=%.3f c4bc=%.3f", hunger, a, b);
        return buf;
    }
    if (cmd == "bagitem") {   // bagitem <templateSid> <n> <squadIndex>: (0.3.15, host) n new items into the backpack that member wears (its first section)
        std::string sid;
        int32_t n = 1;
        size_t idx = 0;
        in >> sid >> n >> idx;
        if (!s.isHost()) return "err host only";
        auto squad = SortedSquad(w);
        kenshi::Character* c = idx < squad.size() ? w.FindSquad(squad[idx]) : nullptr;
        void* bag = c ? kenshi::WornBackpack(c) : nullptr;
        if (!bag) return "err no backpack worn";
        const auto secs = kenshi::SectionNames(bag);
        if (secs.empty()) return "err the backpack has no section";
        std::string why;
        HostCallScope scope;
        return kenshi::GiveNewItemInto(bag, sid, n, secs[0], &why) ? "ok " + sid + " x" + std::to_string(n) + " in " + secs[0] : "err " + why;
    }
    // ---- lot E: buildings
    if (cmd == "buildtypes") {   // buildtypes <name part>: building templates ("sid=name" each, '_' for spaces)
        std::string part;
        in >> part;
        std::replace(part.begin(), part.end(), '_', ' ');
        std::vector<std::pair<std::string, std::string>> found;
        kenshi::BuildingTemplates(part, found, 20);
        std::string out = "ok " + std::to_string(found.size());
        for (auto& [sid, name] : found) {
            std::replace(name.begin(), name.end(), ' ', '_');
            out += " " + sid + "=" + name;
        }
        return out;
    }
    if (cmd == "buildplace" || cmd == "furnplace" || cmd == "buildplaceat" || cmd == "buildcheck" || cmd == "buildcheckat") {
        // buildplace <sid> <dx> <dz> [yawDeg] [squadIndex] [force]: a placement as build mode makes it, next to squad member 0 (or that one)
        //   (client: asked of the host; host: built and announced). Checked first as build mode
        //   checks a spot (CheckPlacement): "err invalid spot: <why>" and nothing is placed. "force"
        //   (client only) skips that local check, so that the host's own check is what refuses it.
        // buildplaceat <sid> <x> <z> [yawDeg] [force]: the same at a world position
        // buildcheck <sid> <dx> <dz> [yawDeg] [squadIndex] / buildcheckat <sid> <x> <z> [yawDeg]:
        //   only the check ("ok valid" or "err invalid spot: <why>")
        // furnplace <sid> <building name part> <dx> <dz>: a piece of furniture inside the nearest such
        //   building of ours (position relative to that building)
        const bool at = cmd == "buildplaceat" || cmd == "buildcheckat";
        const bool onlyCheck = cmd == "buildcheck" || cmd == "buildcheckat";
        std::string sid, part, tok;
        float dx = 0, dz = 0, yaw = 0;
        size_t near0 = 0;
        bool force = false;
        if (cmd == "furnplace") in >> sid >> part >> dx >> dz;
        else {
            in >> sid >> dx >> dz >> yaw;
            while (in >> tok) {
                if (tok == "force") force = true;
                else if (!at) near0 = std::strtoul(tok.c_str(), nullptr, 10);
            }
        }
        std::replace(part.begin(), part.end(), '_', ' ');
        kc::Vec3 me;
        if (!at) {
            auto squad = SortedSquad(w);
            if (near0 >= squad.size() || !kenshi::GetPosition(w.FindSquad(squad[near0]), me)) return "err no squad";
        }
        if (!kenshi::GameDataBySid(sid)) return "err unknown template " + sid;
        kc::BuildPlace p;
        p.sid = sid;
        const float a = yaw * 3.14159265f / 180.0f;
        p.rot = {std::cos(a / 2), 0, std::sin(a / 2), 0};
        if (cmd == "furnplace") {
            void* parent = w.NearestBuilding(me, part, 2000.0f, 2);
            std::string psid;
            kc::Vec3 ppos;
            if (!parent || !kenshi::ObjectTemplate(parent, psid) || !kenshi::ObjectPosition(parent, ppos)) return "err no building of ours named " + part;
            p.pos = {dx, 0.0f, dz};
            p.parentSid = psid;
            p.parentPos = ppos;
            p.indoorsSid = psid;
            p.indoorsPos = ppos;
        } else {
            // height: above the terrain (with water), as build mode gives it to the factory
            p.pos = at ? kc::Vec3{dx, 0.0f, dz} : kc::Vec3{me.x + dx, 0.0f, me.z + dz};
            std::string why, whyFr;
            const bool valid = w.CheckPlacement(p, why, whyFr);
            char where[64];
            snprintf(where, sizeof(where), " at %.1f,%.1f", double(p.pos.x), double(p.pos.z));
            if (onlyCheck) return valid ? std::string("ok valid") + where : "err invalid spot: " + why + where;
            if (!valid && !(force && !s.isHost())) return "err invalid spot: " + why + where;
            if (!valid) Log("debug placement of %s: invalid here (%s), sent anyway (force)", sid.c_str(), why.c_str());
        }
        return w.DebugPlace(p) ? "ok " + sid + (s.isHost() ? " built" : " asked") : "err placement failed";
    }
    if (cmd == "groundat") {   // groundat <x> <z>: the ground there (-99: unknown here), build mode's reference height, land / water / unknown
        float x = 0, z = 0, g = 0, ww = 0;
        in >> x >> z;
        if (!KenshiWorld::GroundAt(x, z, g, ww)) return "err no game";
        char b[96];
        snprintf(b, sizeof(b), "ok %.1f %.1f %s", double(g), double(ww), g == -99.0f ? "unknown" : (g < 98.0f ? "water" : "land"));
        return b;
    }
    if (cmd == "toastlast") {   // toastlast: the last notices shown at the top of the screen here (" | " between them)
        std::string out = "ok";
        for (const auto& t : w.RecentToasts()) out += (out.size() > 2 ? " | " : " ") + t;
        return out;
    }
    if (cmd == "chatlast") {   // chatlast [n]: the last chat lines here, notices from the host included (" | " between lines)
        size_t n = 5;
        in >> n;
        const auto& lines = s.chatLog();
        std::string out = "ok";
        for (size_t i = lines.size() > n ? lines.size() - n : 0; i < lines.size(); ++i) out += (out.size() > 2 ? " | " : " ") + lines[i];
        return out;
    }
    if (cmd == "buildlist") {   // buildlist [name part] [radius] [squadIndex]: buildings around squad member 0 or that one ("sid@x,y,z:progress/flags" each)
        std::string part = "any";
        float radius = 1500.0f;
        size_t near0 = 0;
        in >> part >> radius;
        if (!(in >> near0)) near0 = 0;
        if (!(radius > 0) || radius > 5000.0f) radius = 1500.0f;
        std::replace(part.begin(), part.end(), '_', ' ');
        auto squad = SortedSquad(w);
        kc::Vec3 me;
        if (near0 >= squad.size() || !kenshi::GetPosition(w.FindSquad(squad[near0]), me)) return "err no squad";
        std::vector<void*> objs;
        kenshi::ObjectsNear(me, radius, objs);
        std::vector<std::pair<float, std::string>> found;   // nearest first: both games list the same ones
        int buildings = 0;
        for (void* o : objs) {
            std::string sid, name;
            kc::Vec3 p;
            float progress = 0;
            uint8_t flags = 0;
            // the object itself, not a handle round trip (furniture and town buildings resolve badly)
            if (kenshi::IsCharacter(o) || !KenshiWorld::ReadBuildStateOf(o, progress, flags)) continue;
            ++buildings;
            if (!kenshi::ObjectTemplate(o, sid) || !kenshi::ObjectPosition(o, p)) continue;
            if (!kenshi::TemplateDisplayName(sid, name)) name = sid;
            if (part != "any" && name.find(part) == std::string::npos && sid.find(part) == std::string::npos) continue;
            char b[200];
            snprintf(b, sizeof(b), " %s@%.1f,%.1f,%.1f:%.1f/%u", sid.c_str(), p.x, p.y, p.z, progress, unsigned(flags));
            const float dx = p.x - me.x, dz = p.z - me.z;
            found.push_back({dx * dx + dz * dz, b});
        }
        std::sort(found.begin(), found.end());
        const int n = int(std::min<size_t>(found.size(), 40));
        std::string out;
        for (int i = 0; i < n; ++i) out += found[size_t(i)].second;
        if (n == 0) return "ok 0 (objects=" + std::to_string(objs.size()) + " buildings=" + std::to_string(buildings) + " radius=" + std::to_string(int(radius)) + ")";
        return "ok " + std::to_string(n) + out;
    }
    if (cmd == "buildcount") return "ok followed=" + std::to_string(s.buildingCount()) + " found=" + std::to_string(s.buildingsResolved());
    if (cmd == "buildprogress" || cmd == "buildbuy" || cmd == "builddismantle" || cmd == "buildforsale" || cmd == "buildpause") {
        // buildpause <name part> [squadIndex]: the PAUSE CONSTRUCTION button of the nearest unfinished building of ours (a client asks the host)
        // buildprogress <name part> <amount>: (host) workers' progress on the nearest unfinished building of ours
        // buildbuy <name part>: confirm buying the nearest building for sale (as its window does)
        // builddismantle <name part>: confirm dismantling the nearest building of ours (as its window does)
        // buildforsale [name part]: the nearest building for sale and its price
        // builddismantle <name part> [squadIndex]: near that squad member (default 0)
        std::string part = "any";
        float amount = 0;
        size_t nearIdx = 0;
        in >> part;
        if (cmd == "builddismantle" || cmd == "buildpause") { if (!(in >> nearIdx)) nearIdx = 0; }
        else in >> amount;
        std::replace(part.begin(), part.end(), '_', ' ');
        auto squad = SortedSquad(w);
        kc::Vec3 me;
        if (nearIdx >= squad.size() || !kenshi::GetPosition(w.FindSquad(squad[nearIdx]), me)) return "err no squad";
        const int want = cmd == "buildprogress" || cmd == "buildpause" ? 3 : (cmd == "builddismantle" ? 2 : 1);
        void* b = w.NearestBuilding(me, part, 3000.0f, want);
        std::string sid;
        kc::Vec3 p;
        if (!b || !kenshi::ObjectTemplate(b, sid) || !kenshi::ObjectPosition(b, p)) return "err no such building";
        char where[160];
        snprintf(where, sizeof(where), "%s@%.1f,%.1f,%.1f", sid.c_str(), p.x, p.y, p.z);
        using AmountFn = void (*)(void*, float);
        using AnswerFn = void (*)(void*, int);
        using PriceFn = int (*)(void*);
        if (cmd == "buildprogress") {
            if (!s.isHost()) return "err host only";
            HostCallScope scope;
            reinterpret_cast<AmountFn>(kenshi::FnAddr(kenshi::FnAddConstructionProgress))(b, amount);
            return std::string("ok ") + where;
        }
        if (cmd == "buildpause") {   // no HostCallScope: the button's own function, through our hook
            reinterpret_cast<void (*)(void*, void*)>(kenshi::FnAddr(kenshi::FnTogglePauseConstruction))(b, nullptr);
            return std::string("ok ") + where;
        }
        if (cmd == "buildforsale") return "ok " + std::string(where) + " price=" + std::to_string(reinterpret_cast<PriceFn>(kenshi::FnAddr(kenshi::FnCalculateSaleValue))(b));
        // no HostCallScope: exactly what the building's window does (a client asks the host)
        reinterpret_cast<AnswerFn>(kenshi::FnAddr(cmd == "buildbuy" ? kenshi::FnBuyMeCallback : kenshi::FnConfirmDismantle))(b, 2);
        return std::string("ok ") + where;
    }
    // ---- construction, purchases and supplies (coop_test construct / buyhouse / farlong)
    if (cmd == "givemoney") {   // givemoney <n>: (host) the player faction gets n more cats
        int32_t n = 0, m = 0;
        in >> n;
        if (!s.isHost()) return "err host only";
        if (!kenshi::ReadPlayerMoney(m) || !kenshi::WritePlayerMoney(m + n)) return "err no money";
        kenshi::ReadPlayerMoney(m);
        return "ok " + std::to_string(m);
    }
    if (cmd == "itemtypes") {   // itemtypes <name part>: item templates ("sid=name" each, '_' for spaces)
        std::string part;
        in >> part;
        std::replace(part.begin(), part.end(), '_', ' ');
        std::vector<std::pair<std::string, std::string>> found;
        kenshi::ItemTemplates(part, found, 20);
        std::string out = "ok " + std::to_string(found.size());
        for (auto& [sid, name] : found) {
            std::replace(name.begin(), name.end(), ' ', '_');
            out += " " + sid + "=" + name;
        }
        return out;
    }
    if (cmd == "giveitem") {   // giveitem <templateSid|name part> <n> <squadIndex|npc>: (host) n new items into that member's inventory (npc: the last spawnnpc)
        std::string what, who;
        int32_t n = 1;
        in >> what >> n >> who;
        if (!s.isHost()) return "err host only";
        const std::string rawSid = what;   // a template id may hold '_' itself ("2225-chris_r.mod")
        std::replace(what.begin(), what.end(), '_', ' ');
        auto squad = SortedSquad(w);
        kenshi::Character* target = nullptr;
        if (who == "npc") target = w.Find(lastSpawned_);
        else if (size_t idx = who.empty() ? 0 : size_t(std::strtoul(who.c_str(), nullptr, 10)); idx < squad.size()) target = w.FindSquad(squad[idx]);
        if (!target) return "err no such character";
        // a name can belong to several records (the item, and e.g. a research or a dialogue line called
        // "Building Materials", which the item factory refuses): items first (ItemTemplates), then
        // each candidate until one is an item the factory makes
        std::vector<std::string> cands;
        if (kenshi::GameDataBySid(rawSid)) cands.push_back(rawSid);
        else if (kenshi::GameDataBySid(what)) cands.push_back(what);
        std::vector<std::pair<std::string, std::string>> found;
        kenshi::ItemTemplates(what, found, 64);
        for (const auto& f : found) cands.push_back(f.first);
        if (cands.empty()) return "err unknown item " + what;
        std::string why, all;
        HostCallScope scope;
        for (const auto& sid : cands) {
            if (kenshi::GiveNewItem(target, sid, n, &why)) return "ok " + sid + " x" + std::to_string(n);
            if (all.size() < 400) all += (all.empty() ? "" : "; ") + why;
        }
        return "err " + all;
    }
    if (cmd == "invcount") {   // invcount <squadIndex|all> <templateSid|name part>: how many of those items that member (or the whole squad) carries
        std::string who, part;
        in >> who >> part;
        std::replace(part.begin(), part.end(), '_', ' ');
        auto squad = SortedSquad(w);
        long total = 0;
        for (size_t i = 0; i < squad.size(); ++i) {
            if (who != "all" && who != std::to_string(i)) continue;
            std::vector<kc::ItemState> items;
            if (!kenshi::ReadInventory(w.FindSquad(squad[i]), items)) continue;
            for (const auto& it : items) {
                std::string name;
                if (!kenshi::TemplateDisplayName(it.templateSid, name)) name = it.templateSid;
                if (it.templateSid == part || name.find(part) != std::string::npos) total += it.quantity;
            }
        }
        return "ok " + std::to_string(total);
    }
    if (cmd == "buildreq") {   // buildreq <selectIndex> <task> [name part]: that member alone is ordered to work on the nearest unfinished building of ours (newPlayerTaskSelectedCharacters, as a right click does)
        size_t sel = 0;
        int task = 0;
        std::string part = "any";
        in >> sel >> task >> part;
        std::replace(part.begin(), part.end(), '_', ' ');
        auto squad = SortedSquad(w);
        if (sel >= squad.size()) return "err no such squad member";
        kenshi::Character* me = w.FindSquad(squad[sel]);
        kc::Vec3 mp, bp;
        if (!kenshi::GetPosition(me, mp)) return "err";
        // dismantling (96) works on a finished building too
        void* b = w.NearestBuilding(mp, part, 3000.0f, task == 96 ? 2 : 3);
        std::string sid;
        if (!b || !kenshi::ObjectTemplate(b, sid) || !kenshi::ObjectPosition(b, bp)) return "err no unfinished building of ours";
        bool ok = false;
        kenshi::WithSelection(me, [&] { ok = kenshi::CallNewPlayerTaskOn(task, b, bp, b); });
        char where[160];
        snprintf(where, sizeof(where), "%s@%.1f,%.1f,%.1f", sid.c_str(), bp.x, bp.y, bp.z);
        return (ok ? "ok " : "err call failed ") + std::string(where);
    }
    if (cmd == "buildspawn") {   // buildspawn <sid> <dx> <dz>: (this machine only) a building created finished next to squad member 0
        std::string sid;
        float dx = 0, dz = 0;
        in >> sid >> dx >> dz;
        auto squad = SortedSquad(w);
        kc::Vec3 me;
        if (squad.empty() || !kenshi::GetPosition(w.FindSquad(squad[0]), me)) return "err no squad";
        return w.SpawnFinishedBuilding(sid, {me.x + dx, me.y, me.z + dz}) ? "ok" : "err";
    }
    if (cmd == "buildphys") {   // buildphys <name part> [fix]: the nearest building's physics state (fix: call vt 0xE0)
        std::string part, fix;
        in >> part >> fix;
        std::replace(part.begin(), part.end(), '_', ' ');
        auto squad = SortedSquad(w);
        kc::Vec3 me;
        if (squad.empty() || !kenshi::GetPosition(w.FindSquad(squad[0]), me)) return "err no squad";
        return w.BuildingPhysics(part, me, fix == "fix");
    }
    if (cmd == "buildinfo") {   // buildinfo [name part] [squadIndex]: the nearest building (any owner): sid@pos forsale ours price
        std::string part = "any";
        size_t near0 = 0;
        in >> part;
        if (!(in >> near0)) near0 = 0;
        std::replace(part.begin(), part.end(), '_', ' ');
        auto squad = SortedSquad(w);
        kc::Vec3 me, p;
        if (near0 >= squad.size() || !kenshi::GetPosition(w.FindSquad(squad[near0]), me)) return "err no squad";
        void* b = nullptr;
        if (const size_t at = part.find('@'); at != std::string::npos) {   // sid@x,y,z: that very building
            kc::Vec3 q;
            if (sscanf(part.c_str() + at + 1, "%f,%f,%f", &q.x, &q.y, &q.z) == 3) b = w.BuildingAt(part.substr(0, at), q);
        } else {
            b = w.NearestBuilding(me, part, 3000.0f, 0);
        }
        std::string sid;
        if (!b || !kenshi::ObjectTemplate(b, sid) || !kenshi::ObjectPosition(b, p)) return "err no such building";
        using PriceFn = int (*)(void*);
        char o[240];
        snprintf(o, sizeof(o), "ok %s@%.1f,%.1f,%.1f forsale=%d ours=%d price=%d", sid.c_str(), p.x, p.y, p.z, KenshiWorld::IsBuildingForSale(b) ? 1 : 0,
                 KenshiWorld::IsPlayerBuilding(b) ? 1 : 0, reinterpret_cast<PriceFn>(kenshi::FnAddr(kenshi::FnCalculateSaleValue))(b));
        return o;
    }
    // ---- lot D: prisons
    if (cmd == "cage" || cmd == "chain" || cmd == "enslave" || cmd == "captive") {
        // cage <squadIndex> [off]: (host) into the nearest cage (BF_CAGE) within 300 m, or out of it
        // chain <squadIndex> [off]: (host) the game's own shackling (equips shackles) / unshackling
        // enslave <squadIndex> <0-3>: (host) slave state (0 not, 1 slave, 2 escaping, 3 ex-slave)
        // captive <squadIndex>: what holds it captive here (in=2: in a cage) and where it is
        size_t idx = 0;
        std::string arg;
        in >> idx >> arg;
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err no such squad member";
        kenshi::Character* c = w.FindSquad(squad[idx]);
        if (!c) return "err not here";
        if (cmd == "captive") {
            kenshi::Captivity k;
            if (!kenshi::ReadCaptivity(c, k)) return "err";
            std::string cage = "-", sid;
            if (k.cage && kenshi::ObjectTemplate(k.cage, sid)) cage = sid;
            const std::string fac = kenshi::FactionSidOf(k.slaveOf);
            kc::Vec3 p;
            kenshi::GetPosition(c, p);
            char b[400];
            snprintf(b, sizeof(b), "ok in=%d cage=%s chained=%d slave=%d slaveof=%s escaped=%d kidnapped=%d sentence=%.1f pos=%.2f,%.2f,%.2f captives=%zu",
                     k.inSomething, cage.c_str(), k.chained ? 1 : 0, k.slaveState, fac.empty() ? "-" : fac.c_str(), k.escaped ? 1 : 0,
                     k.kidnapped ? 1 : 0, double(k.sentence), p.x, p.y, p.z, s.captiveCount());
            return b;
        }
        HostCallScope scope;
        if (cmd == "cage") {
            if (arg == "off") return kenshi::SetPrisonMode(c, false, nullptr) ? "ok out" : "err call failed";
            kc::Vec3 p;
            if (!kenshi::GetPosition(c, p)) return "err";
            void* cage = kenshi::NearestCage(p, 3000.0f);
            if (!cage) return "err no cage around";
            std::string sid, name;
            kenshi::ObjectTemplate(cage, sid);
            kenshi::TemplateDisplayName(sid, name);
            const bool ok = kenshi::SetPrisonMode(c, true, cage);
            int now = 0;
            kenshi::ReadInSomething(c, now);
            return (ok ? "ok " : "err ") + name + " in=" + std::to_string(now);
        }
        if (cmd == "chain") return kenshi::CallSetChainedMode(c, arg != "off") ? "ok" : "err call failed";
        int state = 1;
        try { state = std::stoi(arg); } catch (...) { return "err state 0-3"; }
        return kenshi::CallSetSlaveState(c, state) ? "ok" : "err call failed";
    }
    if (cmd == "lootstats") {   // client loot orders: pending, windows opened, orders dropped (expired or body lost)
        return "ok pending=" + std::to_string(w.PendingLootCount()) + " opened=" + std::to_string(w.lootOpened) + " dropped=" + std::to_string(w.lootDropped);
    }
    if (cmd == "tradegui") {   // the trade window request the game has not consumed yet (type 0 = none)
        int type = -1;
        std::memcpy(&type, reinterpret_cast<const void*>(kenshi::Addr(kenshi::rva::TradeGui) + 0x58), 4);
        return "ok " + std::to_string(type);
    }
    if (std::string out; RangedDebugCommand(s, w, in, cmd, out)) return out;   // lot C: rangedlist, shoot, shots, turrets, turretaim, rangedaim
    if (cmd == "trace") {   // trace <handle> <frames>: log the client's position corrections of a character
        std::string k;
        in >> k >> w.traceFrames;
        sscanf(k.c_str(), "%u:%u:%u:%u:%u", &w.traceHandle.type, &w.traceHandle.container, &w.traceHandle.containerSerial,
               &w.traceHandle.index, &w.traceHandle.serial);
        return "ok";
    }
    if (cmd == "invmove") {   // invmove <from> <to> <itemIndex|main|worn> [qty]: what an inventory drag & drop does
        std::string fromS, toS, which;
        size_t idx = 0;
        int qty = 0;
        int toX = -1, toY = -1;
        std::string toSec = "main";
        in >> fromS >> toS >> which >> qty >> toX >> toY >> toSec;
        auto squad = SortedSquad(w);
        auto pick = [&](const std::string& s) -> kc::Handle {
            if (s == "spawned") return lastSpawned_;
            if (s.rfind("squad", 0) == 0) { size_t i = std::stoul(s.substr(5)); return i < squad.size() ? squad[i] : kc::Handle{}; }
            kc::Handle h;
            sscanf(s.c_str(), "%u:%u:%u:%u:%u", &h.type, &h.container, &h.containerSerial, &h.index, &h.serial);
            return h;
        };
        // bag:<who> is the backpack that character wears
        auto holder = [&](const std::string& s) -> void* {
            if (s.rfind("bag:", 0) == 0) return kenshi::WornBackpack(w.Find(pick(s.substr(4))));
            return w.Find(pick(s));
        };
        void* a = holder(fromS);
        void* b = holder(toS);
        std::vector<kc::ItemState> items;
        if (!a || !b || !kenshi::ReadInventory(a, items)) return "err bad characters";
        if (which == "main" || which == "worn") {   // first loose item / first equipped item
            idx = items.size();
            for (size_t i = 0; i < items.size() && idx == items.size(); ++i)
                if ((which == "main") == (items[i].section == "main")) idx = i;
        } else {
            idx = std::strtoul(which.c_str(), nullptr, 10);
        }
        if (idx >= items.size()) return "err no such item";
        kc::InvOp op;
        op.item = items[idx];
        if (qty > 0) op.item.quantity = std::min(qty, op.item.quantity);
        op.toSection = toSec;
        if (toS.rfind("bag:", 0) == 0 && toSec == "main") op.toSection = kenshi::FirstSectionName(b);   // a backpack's own section
        op.toX = int16_t(toX);   // -1: anywhere it fits
        op.toY = int16_t(toY);
        std::string e;
        HostCallScope scope;
        return kenshi::MoveInventoryItem(a, b, op, &e) ? "ok " + op.item.templateSid : "err " + e;
    }
    if (cmd == "bag") {   // bag <who>: the backpack it wears: "ok <template> <stacks> sid:qty ..." (spawned|squadN|key)
        std::string who;
        in >> who;
        auto squad = SortedSquad(w);
        kc::Handle h;
        if (who == "spawned") h = lastSpawned_;
        else if (who.rfind("squad", 0) == 0) { size_t i = std::stoul(who.substr(5)); if (i < squad.size()) h = squad[i]; }
        else sscanf(who.c_str(), "%u:%u:%u:%u:%u", &h.type, &h.container, &h.containerSerial, &h.index, &h.serial);
        void* pack = kenshi::WornBackpack(w.Find(h));
        if (!pack) return "err no worn backpack";
        std::string sid;
        kenshi::ObjectTemplate(pack, sid);
        std::vector<kc::ItemState> items;
        kenshi::ReadInventory(pack, items);
        std::string out = "ok " + sid + " " + std::to_string(items.size());
        for (const auto& it : items) out += " " + it.templateSid + ":" + std::to_string(it.quantity);
        return out;
    }
    if (cmd == "baginv") {   // baginv <who>: the backpack it wears, every stack with its place: "ok <n> sid:qty@section:x,y ..." (spawned|squadN|key)
        std::string who;
        in >> who;
        auto squad = SortedSquad(w);
        kc::Handle h;
        if (who == "spawned") h = lastSpawned_;
        else if (who.rfind("squad", 0) == 0) { size_t i = std::stoul(who.substr(5)); if (i < squad.size()) h = squad[i]; }
        else sscanf(who.c_str(), "%u:%u:%u:%u:%u", &h.type, &h.container, &h.containerSerial, &h.index, &h.serial);
        void* pack = kenshi::WornBackpack(w.Find(h));
        if (!pack) return "err no worn backpack";
        std::vector<kc::ItemState> items;
        kenshi::ReadInventory(pack, items);
        std::string out = "ok " + std::to_string(items.size());
        for (const auto& it : items)
            out += " " + it.templateSid + ":" + std::to_string(it.quantity) + "@" + it.section + ":" + std::to_string(it.x) + "," + std::to_string(it.y);
        return out;
    }
    if (cmd == "bagbonus") {   // bagbonus <squadIndex>: its worn backpack, each section's stacking bonus: "ok <sid> <section>:min=,mult=,one=[,<item sid><=max>] ..."
        size_t idx = 0;
        in >> idx;
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err no such squad member";
        const std::string info = kenshi::BackpackStackInfo(w.FindSquad(squad[idx]));
        return info.empty() ? "err no worn backpack" : "ok " + info;
    }
    if (cmd == "invitems") {   // invitems <who>: that character's stacks in invmove's index order: "ok <n> sid:qty@section:x,y ..." (spawned|squadN|key)
        std::string who;
        in >> who;
        auto squad = SortedSquad(w);
        kc::Handle h;
        if (who == "spawned") h = lastSpawned_;
        else if (who.rfind("squad", 0) == 0) { size_t i = std::stoul(who.substr(5)); if (i < squad.size()) h = squad[i]; }
        else sscanf(who.c_str(), "%u:%u:%u:%u:%u", &h.type, &h.container, &h.containerSerial, &h.index, &h.serial);
        std::vector<kc::ItemState> items;
        if (!kenshi::ReadInventory(w.Find(h), items)) return "err bad character";
        std::string out = "ok " + std::to_string(items.size());
        for (const auto& it : items)
            out += " " + it.templateSid + ":" + std::to_string(it.quantity) + "@" + it.section + ":" + std::to_string(it.x) + "," + std::to_string(it.y);
        return out;
    }
    if (cmd == "wearbag") {   // wearbag <squadIndex> [name part]: (host) a new backpack put on that member (its backpack slot), unless it wears one
        size_t idx = 0;
        std::string part;
        in >> idx >> part;
        std::replace(part.begin(), part.end(), '_', ' ');
        if (!s.isHost()) return "err host only";
        auto squad = SortedSquad(w);
        if (idx >= squad.size()) return "err no such squad member";
        std::string why;
        HostCallScope scope;
        const std::string sid = kenshi::WearNewBackpack(w.FindSquad(squad[idx]), part, &why);
        return sid.empty() ? "err " + why : "ok " + sid;
    }
    if (cmd == "invcheck") {
        // invcheck [all] [repair]: the inventories of the player's characters (all: every active character)
        //   and of their backpacks, each list against its sections (kenshi::CheckInventories): "ok clean
        //   inventories=N items=M", or "err problems=K inventories=N items=M | <problem>; <problem>..."
        // invcheck each <0|1>: also check both inventories after every item move the host replays
        //   (lines "INVCHECK after ..." in the log)
        std::string a;
        bool all = false, repair = false;
        while (in >> a) {
            if (a == "each") {
                int on = 1;
                in >> on;
                w.SetInvCheckEachOp(on != 0);
                return std::string("ok each=") + (on ? "1" : "0");
            }
            if (a == "all") all = true;
            if (a == "repair") repair = true;
        }
        std::vector<std::string> lines;
        int inventories = 0, items = 0;
        HostCallScope scope;
        const int n = w.CheckInventories(all, repair, lines, inventories, items);
        for (const std::string& l : lines) Log("invcheck: %s", l.c_str());
        const std::string counts = "inventories=" + std::to_string(inventories) + " items=" + std::to_string(items) +
                                   " repairs=" + std::to_string(w.invRepairs()) + " each=" + (w.invCheckEachOp() ? "1" : "0");
        if (n == 0) return "ok clean " + counts;
        std::string out = "err problems=" + std::to_string(n) + " " + counts + " |";
        for (size_t i = 0; i < lines.size() && out.size() < 1500; ++i) out += (i ? "; " : " ") + lines[i];
        return out;
    }
    if (cmd == "invsecs") {   // invsecs <who>: that character's items as "index:section" (spawned|squadN|key)
        std::string who;
        in >> who;
        auto squad = SortedSquad(w);
        kc::Handle h;
        if (who == "spawned") h = lastSpawned_;
        else if (who.rfind("squad", 0) == 0) { size_t i = std::stoul(who.substr(5)); if (i < squad.size()) h = squad[i]; }
        else sscanf(who.c_str(), "%u:%u:%u:%u:%u", &h.type, &h.container, &h.containerSerial, &h.index, &h.serial);
        kenshi::Character* c = w.Find(h);
        std::vector<kc::ItemState> items;
        if (!c || !kenshi::ReadInventory(c, items)) return "err bad character";
        std::string r = "ok " + std::to_string(items.size());
        for (size_t i = 0; i < items.size(); ++i) r += " " + std::to_string(i) + ":" + items[i].section;
        return r;
    }
    if (cmd == "invswap") {   // invswap <from> <to> <section>: what dropping <from>'s item there on <to>'s (occupied) slot does
        std::string fromS, toS, sec;
        in >> fromS >> toS >> sec;
        auto squad = SortedSquad(w);
        auto pick = [&](const std::string& s) -> kc::Handle {
            if (s == "spawned") return lastSpawned_;
            if (s.rfind("squad", 0) == 0) { size_t i = std::stoul(s.substr(5)); return i < squad.size() ? squad[i] : kc::Handle{}; }
            kc::Handle h;
            sscanf(s.c_str(), "%u:%u:%u:%u:%u", &h.type, &h.container, &h.containerSerial, &h.index, &h.serial);
            return h;
        };
        kenshi::Character* a = w.Find(pick(fromS));
        kenshi::Character* b = w.Find(pick(toS));
        std::vector<kc::ItemState> ia, ib;
        if (!a || !b || !kenshi::ReadInventory(a, ia) || !kenshi::ReadInventory(b, ib)) return "err bad characters";
        // "any": the first worn section (not the bag) occupied on both sides
        if (sec == "any") {
            sec.clear();
            for (const auto& x : ia)
                if (x.section != "main" && std::any_of(ib.begin(), ib.end(), [&](const kc::ItemState& y) { return y.section == x.section; })) { sec = x.section; break; }
            if (sec.empty()) {
                std::string sa, sb;
                for (const auto& x : ia) sa += " " + x.section;
                for (const auto& x : ib) sb += " " + x.section;
                return "err no common occupied section; from:" + sa + " | to:" + sb;
            }
        }
        auto inSec = [&](const std::vector<kc::ItemState>& v) { return std::find_if(v.begin(), v.end(), [&](const kc::ItemState& i) { return i.section == sec; }); };
        auto xa = inSec(ia);
        auto xb = inSec(ib);
        if (xa == ia.end() || xb == ib.end()) return "err nothing in " + sec + " on both";
        kc::InvOp opA, opB;
        opA.item = *xa; opA.toSection = xb->section; opA.toX = xb->x; opA.toY = xb->y;
        opB.item = *xb; opB.toSection = xa->section; opB.toX = xa->x; opB.toY = xa->y;
        std::string e;
        HostCallScope scope;
        return kenshi::SwapInventoryItems(a, b, opA, opB, &e) ? "ok " + xa->templateSid + " <-> " + xb->templateSid : "err " + e;
    }
    if (cmd == "pause") { int on = 1; in >> on; return kenshi::CallUserPause(on != 0) ? "ok" : "err"; }
    if (cmd == "speed") { float v = 1; in >> v; return kenshi::CallSetFrameSpeed(v) ? "ok" : "err"; }
    if (cmd == "state") {   // state <file> [radius]
        std::string file;
        float radius = 3000;
        in >> file >> radius;
        g_dumpSession = &s;
        std::ofstream o(file, std::ios::trunc);
        if (!o) return "err cannot write " + file;
        o.setf(std::ios::fixed);
        o.precision(3);
        const kc::TimeState t = w.GetTime();
        o << "session " << StateStr(s.state()) << " id=" << int(s.localId()) << '\n';
        o << "time speed=" << t.speed << " paused=" << t.paused << " hours=" << t.gameHours << '\n';
        std::vector<kc::RegionWeather> wr;
        w.ReadWeather(wr);
        for (const auto& r : wr)
            o << "weather " << r.regionSid << " season=" << r.seasonSid << " type=" << r.weatherSid << " str=" << r.strength
              << " end=" << r.endMinutes << '\n';
        o << w.EffectsReport();
        std::vector<kc::Vec3> centers;
        for (const auto& h : SortedSquad(w)) {
            DumpCharacter(o, "squad", w, h);
            kc::EntityState st;
            if (w.Read(h, st)) centers.push_back(st.pos);
        }
        s.ForEachEntity([&](uint32_t netId, const kc::Handle& h, uint8_t owner, bool squad, bool present) {
            o << "entity " << netId << ' ' << Key(h) << " owner=" << int(owner) << " squad=" << squad << " present=" << present << '\n';
        });
        std::vector<kenshi::Character*> all;
        kenshi::ActiveCharacters(all);
        for (kenshi::Character* c : all) {
            kc::Handle h;
            kc::Vec3 p;
            if (!kenshi::GetHandle(c, h) || !kenshi::GetPosition(c, p)) continue;
            bool inRange = false;
            for (const auto& ctr : centers) {
                const float dx = ctr.x - p.x, dy = ctr.y - p.y, dz = ctr.z - p.z;
                if (dx * dx + dy * dy + dz * dz <= radius * radius) { inRange = true; break; }
            }
            if (inRange) DumpCharacter(o, "char", w, h);
        }
        kenshi::DeadBodies(all);
        for (kenshi::Character* c : all) {
            kc::Handle h;
            kc::Vec3 p;
            if (!kenshi::GetHandle(c, h) || !kenshi::GetPosition(c, p)) continue;
            o << "dead " << Key(w.HostHandleOf(h)) << " isdead=" << kenshi::IsDead(c) << " pos=" << p.x << ',' << p.y << ',' << p.z << '\n';
            bool inRange = false;
            for (const auto& ctr : centers) {
                const float dx = ctr.x - p.x, dy = ctr.y - p.y, dz = ctr.z - p.z;
                if (dx * dx + dy * dy + dz * dz <= radius * radius) { inRange = true; break; }
            }
            if (inRange) DumpCharacter(o, "char", w, h);   // corpses are compared like everyone else
        }
        o << "end\n";
        return "ok";
    }
    return "err unknown command " + cmd;
}

} // namespace

void DebugPoll(kc::Session& s, KenshiWorld& w, bool live) {
    const double now = NowSeconds();
    if (g_motion.on && now >= g_motion.next) {   // motionrec: one sample of every character asked for
        g_motion.next += g_motion.step;
        if (g_motion.next < now) g_motion.next = now + g_motion.step;   // a long frame: no burst of catch-up samples
        if (live && w.Ready())
            for (const kc::Handle& h : g_motion.who) {
                kenshi::Character* c = w.Find(h);
                kc::Vec3 p, fd, dest;
                bool mv = false;
                float sp = 0;
                if (!c || !kenshi::GetPosition(c, p)) continue;
                // the drawn rotation's forward (what a player sees; the movement's facing vector can
                // differ from it: the moonwalk of 11 October had the facing right, the body reversed)
                kc::Quat rq;
                bool face = kenshi::GetRotation(c, rq);
                if (face) fd = kenshi::ForwardOf(rq);
                else face = kenshi::GetFacing(c, fd);
                kenshi::GetMovement(c, dest, mv, sp);
                g_motion.out << "m " << (now - g_motion.t0) << ' ' << Key(h) << ' ' << p.x << ',' << p.y << ',' << p.z << ' '
                             << (face ? fd.x : 0.0f) << ',' << (face ? fd.z : 0.0f) << ' ' << int(mv) << ' ' << sp << ' '
                             << int(kenshi::IsDown(c) || kenshi::IsDead(c)) << '\n';
            }
        if (now >= g_motion.until) {
            std::ofstream f(g_motion.file, std::ios::trunc);
            f << g_motion.out.str() << "end\n";
            g_motion.on = false;
        }
    }
    if (now < g_nextPoll) return;
    g_nextPoll = now + 0.1;
    const std::wstring dir = GameDir();
    const std::wstring pid = std::to_wstring(GetCurrentProcessId());
    const std::wstring cmdPath = dir + L"kcp_cmd_" + pid + L".txt";
    std::ifstream f(cmdPath);
    if (!f) return;
    std::vector<std::string> lines;
    for (std::string line; std::getline(f, line);) if (!line.empty()) lines.push_back(line);
    f.close();
    DeleteFileW(cmdPath.c_str());
    std::ofstream out(dir + L"kcp_out_" + pid + L".txt", std::ios::app);
    for (const std::string& line : lines) {
        std::istringstream in(line);
        std::string id, cmd;
        in >> id >> cmd;
        std::string result;
        try {
            result = Execute(s, w, live, in, cmd);
        } catch (const std::exception& e) {
            result = std::string("err exception ") + e.what();
        }
        Log("debug: %s -> %s", line.c_str(), result.c_str());
        out << id << ' ' << result << '\n';
    }
}

} // namespace kcp
