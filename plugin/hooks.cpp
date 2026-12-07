#include "hooks.h"

#include <windows.h>

#include <MinHook.h>

#include <intrin.h>

#include <algorithm>
#include <atomic>
#include <iterator>
#include <cmath>
#include <cstddef>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "kc/copy_rules.h"
#include "map.h"
#include "ranged.h"
#include "util.h"
#include "world.h"

namespace kcp {

namespace {

TickFn g_tick = nullptr;
std::atomic<double> g_lastLiveTick{-1e9};
// Ogre may fire frame events on another thread than the game's main loop: ticks are serialized,
// and a tick that would overlap another one (or re-enter it) is simply skipped.
std::mutex g_tickMutex;
std::atomic<DWORD> g_liveThread{0}, g_menuThread{0};
thread_local int g_hostCall = 0;   // >0 while KenshiCoop itself is calling into the game
thread_local int g_animReplay = 0; // >0 while KenshiCoop replays one of the host's animations
thread_local int g_noEditor = 0;    // >0 while the game's character editor must not open here (NoEditorScope)
int g_editorsSkipped = 0;           // tests and logs: editors not opened because of a NoEditorScope
// 0.3.4: order hooks entered on this thread (the game's own UI calls). A right click on a character
// that entered none gave no order at all (hk_charCursor).
thread_local unsigned t_orderHooks = 0;

// ---- originals
using MainLoopFn = void (*)(void* gw, float t);
using PlayerMoveFn = void (*)(void* pi, const float* pos, void* building);
using AddOrderFn = void (*)(void* pi, void* building, int task, void* subject, bool shift, bool addDontClear, const float* loc);
using NewTaskFn = void (*)(void* pi, int task, const void* targetHand, void* building, const float* clickPos, bool addDontClear);
using AddTaskNearestFn = void (*)(void* pi, void* building, int task, void* subject, bool shift, const float* loc, bool noAnimals);
using AddJobFn = void (*)(void* pi, int task, void* subject, bool shift, bool add, const float* loc);
using SetOrderFn = void (*)(void* pi, int order);
using StopMoveFn = void (*)(void* pi);
using MoveOrderFn = void (*)(void* chr, void* building, void* subject, const float* loc);
using AIUpdateFn = void (*)(void* ai, float t);
using MedDamageFn = void (*)(void* med, void* part, const void* damage, bool loadingSavestate, bool canSever, const float* force);
using MedKnockoutFn = void (*)(void* med, float skill01);
using DeclareDeadFn = void (*)(void* chr);
using VoidFn = void (*)(void* self);

MainLoopFn o_mainLoop = nullptr;
PlayerMoveFn o_playerMove = nullptr;
AddOrderFn o_addOrder = nullptr;
AddTaskNearestFn o_addTaskNearest = nullptr;
AddJobFn o_addJob = nullptr;
NewTaskFn o_newTask = nullptr;
SetOrderFn o_setOrder = nullptr;
StopMoveFn o_stopMove = nullptr;
MoveOrderFn o_moveOrder = nullptr;
AIUpdateFn o_aiUpdate4 = nullptr;
AIUpdateFn o_aiPeriodic = nullptr;
MedDamageFn o_medDamage = nullptr;
MedKnockoutFn o_medKnockout = nullptr;
using CollapseFn = void (*)(void* med, bool medic, bool agony);
CollapseFn o_collapse = nullptr;
using CreateLabelFn = void* (*)(void* gui, const void* text, const float* colour, int size, int speed);
using LabelTrackFn = void (*)(void* label, const void* hand, const float* offset);
using LabelColorFn = void (*)(void* label, const float* colour);
CreateLabelFn o_createLabel = nullptr;
using GiveItemFn = bool (*)(void* chr, void* item, bool dropOnFail, bool destroyOnFail);
using DropItemFn = void (*)(void* chr, void* item);
GiveItemFn o_giveItem = nullptr;
using PickupFn = void (*)(void* pi, void* item);
PickupFn o_pickup = nullptr;
DropItemFn o_dropItem = nullptr;
DropItemFn o_dropItemAnimal = nullptr;
using InvDropFn = void (*)(void* inv, void* item);
InvDropFn o_invDrop = nullptr;
LabelTrackFn o_labelTrack = nullptr;
LabelColorFn o_labelColor = nullptr;
// host: the damage number addWound is building (created, then tracked, then coloured)
thread_local void* t_floaterLabel = nullptr;
thread_local kc::AnimEvent t_floater;
thread_local kenshi::Character* t_floaterChar = nullptr;
DeclareDeadFn o_declareDead = nullptr;
using RagdollModeFn = void (*)(void*, bool, int);
RagdollModeFn o_ragdollMode = nullptr;
using CreateCharFn = void* (*)(void* factory, void* faction, const float* pos, void* owner, void* data, void* home, float age);
CreateCharFn o_createChar = nullptr;
VoidFn o_regionUpdateBT = nullptr;
using EffectCtorFn = void* (*)(void* self, void* effect, void* biome, const float* pos);
EffectCtorFn o_effectCtor = nullptr;
VoidFn o_effectAffect = nullptr;
VoidFn o_effectStop = nullptr;
VoidFn o_regionUpdateEffects = nullptr;
using CombatAnimFn = void (*)(void* ac, void* technique, float speed, void* extra);
using PlayActionFn = void (*)(void* ac, void* anim, float speedMult, float weight, bool stumble);
using AnimBoolFn = bool (*)(void* ac);
using AnimBoolStrFn = bool (*)(void* ac, const void* name);
using AnimPtrFn = void (*)(void* ac, void* anim);
using AnimSetBoolFn = void (*)(void* ac, bool on);
using AnimCarryFn = void (*)(void* ac, bool carried, bool left, bool right);
CombatAnimFn o_animStartCombat = nullptr, o_animRunCombat = nullptr;
VoidFn o_animEndCombat = nullptr, o_animEndStumble = nullptr;
PlayActionFn o_animPlayAction = nullptr;
AnimBoolFn o_animStopAction = nullptr;
AnimBoolStrFn o_animStopActionNamed = nullptr;
AnimPtrFn o_animStartStumble = nullptr;
AnimSetBoolFn o_animSetCombatMode = nullptr;
AnimCarryFn o_animSetCarryMode = nullptr;
AnimSetBoolFn o_animGuardLegs = nullptr, o_animGuardUpper = nullptr;
using DrawWeaponFn = bool (*)(void* chr, void* item, void* section);
DrawWeaponFn o_drawWeapon = nullptr;
using SingleAnimUpdateFn = void (*)(void* single, float masterTime, float frameTime, bool sounds);
SingleAnimUpdateFn o_singleAnimUpdate = nullptr;
using TrackAnimMoveFn = void (*)(void* mov, bool on);
TrackAnimMoveFn o_trackAnimMove = nullptr;
using AnimSelectFn = void (*)(void* ac, float t);
AnimSelectFn o_animSelect = nullptr;
using CombatMoveFn = void (*)(void* mov, float ft, const float* pos, const float* dir, bool moving, float* repulsion, float* facingOut,
                              bool defensive, int state, float raceSpeedMult);
CombatMoveFn o_combatMove = nullptr;
VoidFn o_sheatheWeapon = nullptr;
VoidFn o_seasonGetNewWeather = nullptr;
using WriteCrashDumpFn = void (*)(void* exceptionPointers, const char* name);
WriteCrashDumpFn o_writeCrashDump = nullptr;

void SafeTick(bool live) {
    // C++ exceptions must never unwind into game code.
    try {
        g_tick(live);
    } catch (const std::exception& e) {
        Log("tick exception: %s", e.what());
    } catch (...) {
        Log("tick exception (unknown)");
    }
}

void TickSEH(bool live) {
    // No scope is open when the main loop's tick starts (it runs from GameWorld's main loop, never
    // inside one of our calls; ticks never nest: g_tickMutex). One still counted was left by an
    // exception caught outside the tick (kc/call_scopes.h). Not for the frame listener's tick: a
    // frame drawn while one of our calls loads something could run it inside that call's scope.
    if (live) RepairCallScopes(kc::ScopeCounts{}, "before the tick");
    const kc::ScopeCounts mark = MarkCallScopes();
    __try {
        SafeTick(live);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static int reported = 0;
        if (reported++ < 5) Log("tick: access violation caught (code %08lx)", GetExceptionCode());
    }
    // after a clean tick or a caught exception alike: an exception caught by one of our own
    // __try wrappers inside the tick may have left scopes open too
    RepairCallScopes(mark, "tick");
}

void hk_mainLoop(void* gw, float t) {
    SetCrashPhase("game main loop (its own frame: AI, GUI, physics)");
    o_mainLoop(gw, t);
    g_lastLiveTick.store(NowSeconds());
    RunTick(true);
}

// Classifies the current selection: are all selected characters ours to command?
struct SelectionInfo {
    std::vector<kc::Handle> mine;
    std::vector<kc::Handle> others;   // other players' characters
    size_t foreign = 0;
};
SelectionInfo ClassifySelection(const HookView& v) {
    SelectionInfo s;
    std::vector<kc::Handle> sel;
    kenshi::SelectedHandles(sel);
    for (const auto& h : sel) {
        if (v.controllable.count(h)) s.mine.push_back(h);
        else if (h.type == kenshi::kItemTypeCharacter || h.type == kenshi::kItemTypeAnimalCharacter) { ++s.foreign; s.others.push_back(h); }
    }
    return s;
}

void ToastForeign() {
    if (KenshiWorld* w = TheWorld()) w->Toast("Ce personnage appartient à un autre joueur.");
}

// Host: other players' characters in the host's selection (a click or a box on them, a squad the
// game selected) are taken out of it, so that the host's own order (move, stop, passive...) goes to
// the host's characters only. It used to be refused as a whole: the host could no longer move his
// own character, and a standing order he clicked (passive) showed on the squad bar but was never
// set. False when nothing of the host's is left to order.
bool HostDropForeign(const SelectionInfo& s) {
    if (!s.foreign) return true;
    for (const auto& h : s.others)
        if (void* o = kenshi::Resolve(h)) kenshi::UnselectObject(o);
    Log("host order: %zu character(s) of other players taken out of the host's selection", s.others.size());
    if (KenshiWorld* w = TheWorld()) w->Toast("Les persos des autres joueurs sont retirés de ta sélection : chacun commande les siens.");
    return !s.mine.empty();
}

// Admin panel: the last ground point the local player ordered a move to (right click on the ground),
// the "point" an admin teleport can send characters to.
std::atomic<bool> g_haveMovePoint{false};
float g_movePoint[3] = {};

void hk_playerMove(void* pi, const float* pos, void* building) {
    ++t_orderHooks;
    if (!g_hostCall && pos && std::isfinite(pos[0]) && std::isfinite(pos[1]) && std::isfinite(pos[2])) {
        g_movePoint[0] = pos[0], g_movePoint[1] = pos[1], g_movePoint[2] = pos[2];
        g_haveMovePoint = true;
    }
    auto v = KenshiWorld::View();
    if (g_hostCall || !v->active) return o_playerMove(pi, pos, building);
    const SelectionInfo s = ClassifySelection(*v);
    if (v->client) {
        // Clients never move characters locally: the order goes to the host.
        if (KenshiWorld* w = TheWorld()) {
            for (const auto& h : s.mine) {
                kc::Command c;
                c.kind = kc::CommandKind::MoveTo;
                c.pos = {pos[0], pos[1], pos[2]};
                w->QueueLocalOrder(h, c);
            }
        }
        if (s.foreign) ToastForeign();
        return;
    }
    if (!HostDropForeign(s)) return;
    o_playerMove(pi, pos, building);
}

// Orders the player gives that only NPC jobs use (shopping trips, storage chores, the job centre):
// not available to client players. Trading goes through the merchant's conversation (the host sends
// the trade window to the player, see hk_showTrade) and containers through ClientLootContainer.
bool OpensWindow(int task) {
    switch (task) {
    case 55:    // RECRUIT_AT_JOBCENTER
    case 118:   // SHOPPING
    case 119:   // BUY_SHIT
    case 124:   // OPERATE_STORAGE
    case 284:   // LOOT_CONTAINER
        return true;
    default:
        return false;
    }
}

// The game's addJobSelectedCharacters, an exception caught here (inside the caller's scopes, which
// then close normally).
bool AddJobSeh(void* pi, int task, void* subject, bool shift, bool add, const float* loc) {
    const kc::ScopeCounts mark = MarkCallScopes();
    __try {
        o_addJob(pi, task, subject, shift, add, loc);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        RepairCallScopes(mark, "addJob");
        return false;
    }
}

// A player order given through the game's UI. The host runs every order: on a client it becomes
// a command for each of the player's selected characters (or the nearest one), executed by the
// host's game for that character alone; the result comes back like everything else. On the host
// an order is refused only when the selection contains another player's character.
// Returns true when the caller must run the original function.
bool RouteOrder(kc::TaskVia via, int task, void* subject, const kc::Handle* subjectHandle, void* building, const float* loc,
                bool shift, bool add) {
    auto v = KenshiWorld::View();
    if (g_hostCall || !v->active) return true;
    const SelectionInfo s = ClassifySelection(*v);
    if (!v->client) {
        if (!HostDropForeign(s)) return false;
        if (via != kc::TaskVia::SetOrder || !s.foreign) return true;
        // A squad bar toggle with another player's character in the selection: the game's
        // setOrderSelectedCharacters takes on/off from the "main" selected character (a global
        // hand, the last one clicked), which can be the other player's character, or nothing once
        // it is unselected; it then turned the host's passive character passive again instead of
        // off. Done here from the host's own first character, on the host's characters only.
        kenshi::Character* first = kenshi::Resolve(s.mine.front());
        const bool on = task >= 10 && first ? !kenshi::GetStandingOrder(first, task) : true;
        HostCallScope scope;
        for (const auto& h : s.mine)
            if (kenshi::Character* c = kenshi::Resolve(h)) kenshi::SetStandingOrder(c, task, on);
        Log("host mode %d %s on %zu own character(s), the other players' left out", task, on ? "on" : "off", s.mine.size());
        return false;
    }
    KenshiWorld* w = TheWorld();
    if (!w) return false;
    // (0.3.5: a Shift + right click on a storage is sent as task 26 with Shift, which the host's
    // newPlayerTask makes its permanent job 124 itself; 124 never comes from a client: see ClientLootContainer)
    if (OpensWindow(task)) {
        Log("client order refused (task %d opens a window)", task);
        w->Toast("Cette action n'est pas encore disponible en multijoueur.");
        return false;
    }
    // AI settings (squad bar toggles, fight style, speed, permanent jobs) and base work at a workstation
    // (kc::IsBaseWorkTask: machine, farm, hauling, building, medic) of a character nobody owns (a
    // recruit never given to a player): anyone's, the host runs them in arrival order
    const bool settings = via == kc::TaskVia::SetOrder || (via == kc::TaskVia::AddJob && shift) || kc::IsBaseWorkTask(task);
    std::vector<kc::Handle> sharedSel;
    if (settings)
        for (const auto& h : s.others) if (v->shared.count(h)) sharedSel.push_back(h);
    const bool talk = task == kc::kTaskTalk || task == kc::kTaskTalkNearest;
    if (s.mine.empty() && sharedSel.empty()) {
        // 0.3.4: a talk order nobody of ours could give, said in the log (12 October: two players could
        // not talk to an NPC, and the host never got their talk order)
        if (talk) {
            void* t = subject ? subject : (subjectHandle ? kenshi::ResolveObject(*subjectHandle) : nullptr);
            w->TalkNotSent(t, s.foreign ? "none of the selected characters is ours (another player's or an NPC is selected)"
                                        : "none of our characters is selected");
        }
        if (s.foreign) ToastForeign();
        return false;
    }
    kc::Command c;
    c.kind = kc::CommandKind::Task;
    c.via = via;
    c.task = task;
    c.shift = shift;
    c.add = add;
    if (via == kc::TaskVia::SetOrder) {
        // the value wanted, not a toggle: the host sets exactly that (two players clicking: the last one
        // wins, instead of switching it back). From the first selected character, as the game does.
        const kc::Handle& first = !s.mine.empty() ? s.mine.front() : sharedSel.front();
        kenshi::Character* fc = w->FindSquad(first);
        c.shift = true;
        c.add = task > 10 && fc ? !kenshi::GetStandingOrder(fc, task) : true;
    }
    if (loc) c.pos = {loc[0], loc[1], loc[2]};
    if (subjectHandle) c.subject = *subjectHandle;
    else if (subject) kenshi::ObjectHandle(subject, c.subject);
    // what and where the subject is: the host finds it by that when its handle differs there
    void* subj = subject ? subject : (subjectHandle ? kenshi::ResolveObject(*subjectHandle) : nullptr);
    if (subj && !kenshi::IsCharacter(subj)) {
        kenshi::ObjectTemplate(subj, c.itemSid);
        kenshi::ObjectPosition(subj, c.subjectPos);
    } else if (subj && talk) {
        // 0.3.4: the NPC too, by its kind and where we see it: the host finds it that way when our copy
        // is not linked to its NPC (a local character, a stand-in without its alias)
        kenshi::ObjectTemplate(subj, c.itemSid);
        kenshi::ObjectPosition(subj, c.subjectPos);
    }
    if (building) {
        kenshi::ObjectHandle(building, c.building);
        kenshi::ObjectTemplate(building, c.buildingSid);
        kenshi::ObjectPosition(building, c.buildingPos);
    }
    std::vector<kc::Handle> who = s.mine;
    who.insert(who.end(), sharedSel.begin(), sharedSel.end());
    if (via == kc::TaskVia::TaskNearest && loc && who.size() > 1) {   // the game picks the nearest one
        kc::Handle best = who.front();
        float bestD = 1e30f;
        for (const auto& h : who) {
            kc::Vec3 p;
            kenshi::Character* ch = w->FindSquad(h);
            if (!ch || !kenshi::GetPosition(ch, p)) continue;
            const float d = (p.x - loc[0]) * (p.x - loc[0]) + (p.z - loc[2]) * (p.z - loc[2]);
            if (d < bestD) { bestD = d; best = h; }
        }
        who = {best};
    }
    Log("client order task %d (via %d%s) for %zu character(s) asked of the host", task, int(via), shift && via != kc::TaskVia::SetOrder ? ", Shift: a permanent job" : "",
        who.size());
    for (const auto& h : who) w->QueueLocalOrder(h, c);
    if (via == kc::TaskVia::SetOrder) {
        // a squad bar toggle (JOBS, PASSIVE...): set on our copies at once, and kept a few seconds
        // whatever the host's periodic modes say (they follow the host's game ~once a second): the
        // button lights up now, and a second click toggles back from what the player sees (0.3.3: two
        // clicks on JOBS in 2 s sent "on" twice... the second one, computed from the host's old
        // value, turned it off)
        if (const uint16_t bit = kc::ModeBitOfOrder(task)) {
            HostCallScope scope;
            for (const auto& h : who)
                if (kenshi::Character* ch = w->FindSquad(h)) {
                    kenshi::SetStandingOrder(ch, task, c.add);
                    w->PredictMode(h, bit, c.add);
                }
            Log("client mode %d %s on %zu character(s) here at once (until the host's state comes back)", task, c.add ? "on" : "off", who.size());
        }
    }
    // A permanent job: the Tâches panel (AddJob with shift), or Shift + right click on a workstation
    // (newPlayerTaskSelectedCharacters with the Shift flag: the game's addJobSelectedCharacters with
    // shift, see hk_newTask). Our copy takes it too, so the panel shows it at once; the host's job
    // lists (Session::ClientJobs) then keep it or take it away like any other.
    const bool permanentJob = shift && ((via == kc::TaskVia::AddJob && loc) || (via == kc::TaskVia::NewTask && kc::IsBaseWorkTask(task)));
    if (permanentJob && o_addJob) {
        // Only with a subject of the kind the task expects (the host's check, kc::TaskTargetAllowed):
        // the game's addJob with a wrong one crashed here (task 27 on a squad mate, 10 oct.), and the
        // exception, caught by the tick, left this HostCallScope counted: from then on this client
        // ran every order itself, until a BUILD on an NPC crashed it (kenshi_x64+0x883B78).
        void* target = subject ? subject : subj;
        static const float kNoPlace[3] = {0.0f, 0.0f, 0.0f};   // newPlayerTask gives addJob no place (Vector3 zero)
        const float* jobLoc = via == kc::TaskVia::NewTask ? kNoPlace : loc;
        for (const auto& h : who) {
            kenshi::Character* ch = w->FindSquad(h);
            if (!ch) continue;
            std::string why;
            const uint32_t flags = w->TargetFlagsOf(ch, target, c.subject.valid() || !c.itemSid.empty());
            if (!kc::TaskTargetAllowed(kc::TaskVia::AddJob, task, flags, &why)) {
                Log("client job %d not shown ahead here: %s (subject flags %#x); the host decides", task, why.c_str(), unsigned(flags));
                continue;
            }
            const int before = kenshi::PermajobCount(ch);
            bool ran = false;
            kenshi::WithSelection(ch, [&] {
                HostCallScope scope;
                ran = AddJobSeh(kenshi::Player(), task, target, true, add, jobLoc);
            });
            if (!ran) Log("client job %d: the game's addJob failed here (exception caught); the host decides", task);
            if (kenshi::PermajobCount(ch) > before) w->NoteLocalJob(h, kenshi::PermajobType(ch, kenshi::PermajobCount(ch) - 1));
        }
    }
    if (s.foreign > sharedSel.size()) ToastForeign();
    return false;
}

// ---- fix G5: the Tâches panel. On a client, removing or moving a job of one of our characters (the
// panel's cross, a drag, the game's "remove job" of the selection) is done by the host's game, which
// runs the jobs; our copy does it too, and the host's job lists keep it in line (Session::ClientJobs).
// Another player's character keeps its jobs.
using PermajobIntFn = void (*)(void* c, int i);
using PermajobMoveFn = void (*)(void* c, int from, int to);
PermajobIntFn o_removePermajob = nullptr;
PermajobIntFn o_removeJob = nullptr;
PermajobMoveFn o_movePermajob = nullptr;
// False when the local game must not do it.
bool ClientJobChange(void* chr, kc::TaskVia via, int task, int a, int b) {
    auto v = KenshiWorld::View();
    if (g_hostCall || !v->active || !v->client || !kenshi::IsCharacter(chr)) return true;
    kc::Handle h;
    KenshiWorld* w = TheWorld();
    if (!w || !kenshi::GetHandle(static_cast<kenshi::Character*>(chr), h)) return true;
    if (!v->controllable.count(h) && !v->shared.count(h)) {   // a nobody's character: anyone may change its jobs
        if (!v->squadForeign.count(chr)) return true;   // not a player's character
        ToastForeign();
        return false;
    }
    if (task < 0) return true;
    kc::Command c;
    c.kind = kc::CommandKind::Task;
    c.via = via;
    c.task = task;
    c.pos = {float(a), float(b), 0.0f};
    w->QueueLocalOrder(h, c);
    // our copy does it at once: the host's lists, which do not have it yet, wait a moment (else the
    // next one put the job back, or in its old place, until the host's change came in)
    w->NoteJobEdit(h);
    Log("client job change (via %d, task %d, slot %d -> %d) asked of the host", int(via), task, a, b);
    return true;
}
void hk_removePermajob(void* c, int slot) {
    const int task = kenshi::PermajobType(static_cast<kenshi::Character*>(c), slot);
    kc::actions::JobRef removed;   // 0.3.5 lot 5 (A_FAIRE 16/10 point 2): what it may be doing for that job ends with it (host)
    removed.type = task;
    kc::Vec3 at;
    kenshi::PermajobTarget(static_cast<kenshi::Character*>(c), slot, removed.subject, at);
    if (ClientJobChange(c, kc::TaskVia::RemovePermajob, task, slot, 0)) {
        // 0.3.10: a job whose object was freed (rob1's crash at kenshi_x64+0x507378): taken out, not deleted
        if (kenshi::PermajobBroken(static_cast<kenshi::Character*>(c), slot)) {
            const bool ok = kenshi::DropBrokenPermajob(static_cast<kenshi::Character*>(c), slot);
            Log("jobs: slot %d (task %d) held a freed job object: taken out of the list without the game's delete (%s)", slot, task, ok ? "ok" : "failed");
            return;
        }
        o_removePermajob(c, slot);
        kenshi::ClearPermajobTail(static_cast<kenshi::Character*>(c));   // 0.3.13: no deleted job left past the end
        JobRemoved(c, removed.type, removed.subject, "removed from its job list");
    }
}
void hk_movePermajob(void* c, int from, int to) {
    // 0.3.13 (audit 07/11, the root cause of rob1's 21:51:23 crash at 0x507378): the game's movePermajob
    // (0x5078A0) reads data[from] BEFORE checking `from` and re-inserts it even when from >= count. Removals
    // only shift the array down, so data[count] still holds the job just deleted: a drag in the Tâches panel
    // with a row index from before a removal (the panel is not rebuilt while the button is down) put the
    // freed job back in the list, and the next removal deleted it again. A move outside the list is refused,
    // on every machine. to == -1 (append) stays the game's.
    if (kenshi::IsCharacter(c)) {
        const int n = kenshi::PermajobCount(static_cast<kenshi::Character*>(c));
        if (from < 0 || from >= n || to < -1 || to >= n || from == to) {
            Log("jobs: move %d -> %d refused: the list has %d job(s) (a stale panel row)", from, to, n);
            return;
        }
    }
    const int task = kenshi::PermajobType(static_cast<kenshi::Character*>(c), from);
    if (ClientJobChange(c, kc::TaskVia::MovePermajob, task, from, to)) o_movePermajob(c, from, to);
}
void hk_removeJob(void* c, int task) {
    if (ClientJobChange(c, kc::TaskVia::RemoveJob, task, 0, 0)) {
        o_removeJob(c, task);
        kc::actions::JobRef removed;   // 0.3.5 lot 5: every job of that kind
        removed.type = task;
        JobRemoved(c, removed.type, removed.subject, "every job of that kind removed");
    }
}

// Looting a knocked-out or dead character from a client: the looter walks there through the host
// and the game's loot window opens locally once it is close. Items moved in that window are
// replayed by the host (Session::ClientInventoryDiff).
constexpr int kTaskLootTarget = 26;   // TaskType::LOOT_TARGET
bool ClientLoot(int task, kenshi::Character* target) {
    auto v = KenshiWorld::View();
    if (g_hostCall || !v->active || !v->client || task != kTaskLootTarget || !target) return false;
    // a body, or an NPC's pack animal standing there (the game lets one steal from its pack: the host
    // decides the crime, see Session::HostInvOp)
    kc::Handle th;
    const bool beast = kenshi::IsAnimal(target) && kenshi::GetHandle(target, th) && TheWorld() && !TheWorld()->FindSquad(th);
    // 0.3.5 (lot 4, point 17): a team mate, another player's (or the host's) character of the player
    // faction: its inventory window opens here, like the game's for one's own squad. Rule A (the session)
    // decides what moves: its pack animal and its backpack are the team's, its own inventory is not. The
    // host's game used to make it a merchant (the player base's counters), refusing every move at price 0.
    const bool team = !beast && v->squadForeign.count(target) && !kenshi::IsDead(target);
    if (!team && !beast && !kenshi::IsDown(target) && !kenshi::IsDead(target) && !kenshi::IsRagdoll(target)) return false;
    KenshiWorld* w = TheWorld();
    if (!w) return false;
    const SelectionInfo s = ClassifySelection(*v);
    if (s.mine.empty()) {
        if (s.foreign) ToastForeign();
        return true;
    }
    if (team) Log("team mate's inventory: opened here (rule A: its pack animal and backpack are shared, its own inventory is its player's)");
    kc::Handle looter = s.mine.front();
    kc::Vec3 tp, p;
    float best = -1;
    if (kenshi::GetPosition(target, tp))
        for (const auto& h : s.mine)
            if (kenshi::Character* c = w->FindSquad(h); c && kenshi::GetPosition(c, p)) {
                const float d = (p.x - tp.x) * (p.x - tp.x) + (p.z - tp.z) * (p.z - tp.z);
                if (best < 0 || d < best) { best = d; looter = h; }
            }
    w->RequestLoot(looter, target, team);
    return true;
}

// A right click on a container (chest, shelf, safe) on a client: the nearest of our selected
// characters goes there through the host, and the game's loot window opens here once it arrived.
// 0.3.5 (lot 4, point 21): only a plain right click. With Shift it is the game's permanent job on that
// container ("store in this storage": newPlayerTask makes task 26 the job 124), an order like any other:
// every Shift + right click on Stock Fruivert gave "goes to look into" on 16 October, never the job.
bool ClientLootContainer(int task, void* subject, bool shift) {
    auto v = KenshiWorld::View();
    if (g_hostCall || !v->active || !v->client || task != kTaskLootTarget || !subject || kenshi::IsCharacter(subject)) return false;
    if (shift) {
        Log("Shift + right click on a container: the game's permanent job, sent as an order (not a look inside)");
        return false;
    }
    std::vector<kc::ItemState> items;
    if (!kenshi::ReadInventory(subject, items)) return false;   // not a container
    KenshiWorld* w = TheWorld();
    if (!w) return false;
    const SelectionInfo s = ClassifySelection(*v);
    if (s.mine.empty()) { if (s.foreign) ToastForeign(); return true; }
    kc::Vec3 at, p;
    kenshi::ObjectPosition(subject, at);
    kenshi::Character* best = nullptr;
    float bestD = 1e30f;
    for (const auto& h : s.mine)
        if (kenshi::Character* c = w->FindSquad(h); c && kenshi::GetPosition(c, p)) {
            const float d = (p.x - at.x) * (p.x - at.x) + (p.z - at.z) * (p.z - at.z);
            if (d < bestD) { bestD = d; best = c; }
        }
    if (best) w->QueueContainerRequest(best, subject);
    std::string sid;
    kenshi::ObjectTemplate(subject, sid);
    Log("right click on %s without Shift: a look inside (task 26; Shift + right click gives its permanent job)", w->TemplateName(sid).c_str());
    return true;
}

void hk_addOrder(void* pi, void* building, int task, void* subject, bool shift, bool addDontClear, const float* loc) {
    ++t_orderHooks;
    if (ClientLoot(task, kenshi::IsCharacter(subject) ? static_cast<kenshi::Character*>(subject) : nullptr)) return;
    if (ClientLootContainer(task, subject, shift || (!g_hostCall && kenshi::ShiftHeld()))) return;
    if (RouteOrder(kc::TaskVia::AddOrder, task, subject, nullptr, building, loc, shift, addDontClear))
        o_addOrder(pi, building, task, subject, shift, addDontClear, loc);
}
void hk_newTask(void* pi, int task, const void* targetHand, void* building, const float* clickPos, bool addDontClear) {
    ++t_orderHooks;
    kc::Handle th;
    const bool haveTarget = kenshi::HandleFromHand(targetHand, th);
    // Shift held: the game's newPlayerTaskSelectedCharacters makes the order a permanent job (solo:
    // Shift + right click on a machine, a farm, a storage...). It reads the flag itself, so a client's
    // Shift never reached the host (0.3.3: always false), whose game read the HOST player's own key
    // instead: a client's job was permanent only when the host happened to hold Shift. Read here, sent
    // in the command (Command.shift), and the host runs the order with it (RunPlayerTask).
    const bool shift = !g_hostCall && KenshiWorld::ClientActive() && kenshi::ShiftHeld();
    // Shift + right click on a storage building: no loot window, the game's permanent "operate storage"
    // job (task 26 made 124 by newPlayerTask)
    const bool storageJob = shift && task == kTaskLootTarget && haveTarget && th.type == 0;
    if (!storageJob) {
        if (ClientLoot(task, haveTarget ? kenshi::Resolve(th) : nullptr)) return;
        if (haveTarget && ClientLootContainer(task, kenshi::ResolveObject(th), shift)) return;
    }
    if (RouteOrder(kc::TaskVia::NewTask, task, nullptr, haveTarget ? &th : nullptr, building, clickPos, shift, addDontClear))
        o_newTask(pi, task, targetHand, building, clickPos, addDontClear);
}
// The right-click "loot" on a body goes through this one (the nearest selected character acts).
void hk_addTaskNearest(void* pi, void* building, int task, void* subject, bool shift, const float* loc, bool noAnimals) {
    ++t_orderHooks;
    if (ClientLoot(task, kenshi::IsCharacter(subject) ? static_cast<kenshi::Character*>(subject) : nullptr)) return;
    if (ClientLootContainer(task, subject, shift || (!g_hostCall && kenshi::ShiftHeld()))) return;
    if (RouteOrder(kc::TaskVia::TaskNearest, task, subject, nullptr, building, loc, shift, noAnimals))
        o_addTaskNearest(pi, building, task, subject, shift, loc, noAnimals);
}
void hk_addJob(void* pi, int task, void* subject, bool shift, bool add, const float* loc) {
    ++t_orderHooks;
    if (RouteOrder(kc::TaskVia::AddJob, task, subject, nullptr, nullptr, loc, shift, add)) o_addJob(pi, task, subject, shift, add, loc);
}
void hk_setOrder(void* pi, int order) {
    ++t_orderHooks;
    if (RouteOrder(kc::TaskVia::SetOrder, order, nullptr, nullptr, nullptr, nullptr, false, false)) o_setOrder(pi, order);
}
void hk_stopMove(void* pi) {
    ++t_orderHooks;
    auto v = KenshiWorld::View();
    if (g_hostCall || !v->active) return o_stopMove(pi);
    const SelectionInfo s = ClassifySelection(*v);
    if (v->client) {
        if (KenshiWorld* w = TheWorld()) {
            for (const auto& h : s.mine) {
                kc::Command c;
                c.kind = kc::CommandKind::Stop;
                w->QueueLocalOrder(h, c);
            }
        }
        return;
    }
    if (!HostDropForeign(s)) return;
    o_stopMove(pi);
}

// Safety net below the UI layer: nothing but KenshiCoop may order a character this machine does
// not control.
void hk_moveOrder(void* chr, void* building, void* subject, const float* loc) {
    if (!g_hostCall) {
        auto v = KenshiWorld::View();
        if (v->active && (v->client || v->squadForeign.count(chr))) return;
    }
    o_moveOrder(chr, building, subject, loc);
}

// Clients have no brains at all: the host's world decides what every character does.
void hk_aiUpdate4(void* ai, float t) {
    if (!KenshiWorld::ClientActive()) o_aiUpdate4(ai, t);
}
void hk_aiPeriodic(void* ai, float t) {
    if (!KenshiWorld::ClientActive()) o_aiPeriodic(ai, t);
}

// Clients never decide damage, knockouts or deaths: only the host's values (applied by
// KenshiCoop inside a HostCallScope) and save-game loading may change health.
void hk_medDamage(void* med, void* part, const void* damage, bool loadingSavestate, bool canSever, const float* force) {
    if (KenshiWorld::ClientActive() && !g_hostCall && !loadingSavestate) return;
    if (!loadingSavestate && med && kenshi::GodMode(static_cast<uint8_t*>(med) - 0x458)) return;   // admin god mode
    o_medDamage(med, part, damage, loadingSavestate, canSever, force);
}
void hk_medKnockout(void* med, float skill01) {
    if (KenshiWorld::ClientActive() && !g_hostCall) return;
    if (med && kenshi::GodMode(static_cast<uint8_t*>(med) - 0x458)) return;
    o_medKnockout(med, skill01);
}
// ---- conversations and the AI's decisions
// The host's world decides everything an NPC does: on clients every decision point of the AI is
// refused (squad AI, crimes and bounties, faction relations, raids, conversations), and the host's
// speech bubbles and conversation windows are replayed. The task system itself keeps running: it
// is what walks a character to the destination the host's state gives it (refusing it leaves
// characters sliding, facing nowhere); what a task could decide is refused one hook at a time.
bool ClientRefuses() { return KenshiWorld::ClientActive() && !g_hostCall; }

using SayFn = void (*)(void* d, const void* text, void* line);
SayFn o_say = nullptr;
void hk_say(void* d, const void* text, void* line) {
    if (ClientRefuses()) return;
    if (!g_hostCall && KenshiWorld::View()->active) {
        std::string s;
        if (KenshiWorld* w = TheWorld(); w && kenshi::ReadStdString(text, s) && !s.empty()) w->NoteSay(d, s);
    }
    o_say(d, text, line);
}
using DialogBoolFn = void (*)(void* d, bool on);
DialogBoolFn o_setInDialog = nullptr;
void hk_setInDialog(void* d, bool on) {
    auto v = KenshiWorld::View();
    // Clients never show the game's own conversation window (a conversation from the save, or one
    // the local game starts): conversations are the host's, shown in our window.
    if (v->active && v->client && on && !g_hostCall) return;
    // another player's conversation: it opens on their screen, not on the host's
    if (v->active && !v->client) {   // any thread: the game prepares conversations on worker threads too
        KenshiWorld* w = TheWorld();
        if (w && w->NoteDialogWindow(d, on)) return;
        // The host's own conversation: in single player the game pauses while its window is open
        // (userPause(true) when the window opens, 0x727875). With other players in the game it does
        // not: the world goes on for everyone (off the main thread the call is only queued, nothing changes).
        if (on && w && !v->squadForeign.empty()) {
            const bool before = kenshi::GetPaused();
            o_setInDialog(d, on);
            // 0.3.8: not here: userPause(false) in the middle of the window's creation crashed the
            // host's renderer three times (16-120 ms later, 26 and 30 Oct); EndFrame does it
            if (!before && kenshi::GetPaused()) w->dialogUnpausePending = true;
            return;
        }
    }
    o_setInDialog(d, on);
}
// Build mode: in single player the game pauses while it is open (PlayerBuildMode::activate,
// 0x4E65E0, calls GameWorld::togglePause(true) first). The host's pause stops every player, so with
// other players in the game it does not (A_FAIRE 3n): togglePause(false) right after, which leaves
// the game paused only if the host had paused it himself (togglePause keeps the pause while the
// speed is 0, as userPause leaves it). A client's own build mode pauses only its game, and its
// clock follows the host's again on the next frame (KenshiWorld::EndFrame).
using BuildActivateFn = void (*)(void* bm, bool levelEditor);
BuildActivateFn o_buildActivate = nullptr;
void hk_buildActivate(void* bm, bool levelEditor) {
    auto v = KenshiWorld::View();
    const bool coop = v->active && !v->client && !v->squadForeign.empty() && !levelEditor;
    const bool before = kenshi::GetPaused();
    o_buildActivate(bm, levelEditor);
    if (!coop || before || !kenshi::GetPaused()) return;
    // 0.3.9: lifted by EndFrame, not inside the game's call (as the host's conversation, 0.3.8)
    if (KenshiWorld* w = TheWorld()) w->buildUnpausePending = true;
}
using DialogFn = void (*)(void* d);
DialogFn o_setResponses = nullptr, o_setReplyText = nullptr;
void hk_setResponses(void* d) {
    auto v = KenshiWorld::View();
    if (v->active && !v->client) {
        if (KenshiWorld* w = TheWorld(); w && w->NoteDialogText(d)) return;
    }
    o_setResponses(d);
}
void hk_setReplyText(void* d) {
    auto v = KenshiWorld::View();
    if (v->active && !v->client) {
        if (KenshiWorld* w = TheWorld(); w && w->NoteDialogText(d)) return;
    }
    o_setReplyText(d);
}
using ReplyClickedFn = void (*)(void* d, int index);
ReplyClickedFn o_replyClicked = nullptr;
using SendEventFn = bool (*)(void* d, void* who, int ev);
SendEventFn o_sendEvent = nullptr;
bool hk_sendEvent(void* d, void* who, int ev) { return ClientRefuses() ? false : o_sendEvent(d, who, ev); }
using SendEventOverrideFn = bool (*)(void* d, void* who, int ev, bool force);
SendEventOverrideFn o_sendEventOverride = nullptr;
bool hk_sendEventOverride(void* d, void* who, int ev, bool force) { return ClientRefuses() ? false : o_sendEventOverride(d, who, ev, force); }
using StartConvFn = bool (*)(void* d, void* target, void* line, int ev, bool force);
StartConvFn o_startConv = nullptr;
// Host: one conversation at a time per NPC. An NPC in another player's conversation does not start
// another one (nor is it pulled into one): the character asking is told "occupé".
bool HostRefusesConversation(void* d, void* target) {
    auto v = KenshiWorld::View();
    if (!v->active || v->client) return false;
    KenshiWorld* w = TheWorld();
    return w && !w->ConversationAllowed(d, target);
}
bool hk_startConv(void* d, void* target, void* line, int ev, bool force) {
    if (ClientRefuses() || HostRefusesConversation(d, target)) return false;
    return o_startConv(d, target, line, ev, force);
}
using StartPlayerConvFn = bool (*)(void* d, void* target, void* line);
StartPlayerConvFn o_startPlayerConv = nullptr;
bool hk_startPlayerConv(void* d, void* target, void* line) {
    if (ClientRefuses() || HostRefusesConversation(d, target)) return false;
    return o_startPlayerConv(d, target, line);
}
using PtrFn = void (*)(void* self, void* p);
PtrFn o_doActions = nullptr, o_assessCrimes = nullptr, o_assignBounty = nullptr;
void hk_doActions(void* d, void* line) { if (!ClientRefuses()) o_doActions(d, line); }
void hk_assessCrimes(void* s, void* c) { if (!ClientRefuses()) o_assessCrimes(s, c); }
void hk_assignBounty(void* b, void* f) { if (!ClientRefuses()) o_assignBounty(b, f); }
using FloatBoolFn = void (*)(void* self, float t, bool b);
FloatBoolFn o_dialogAssessment = nullptr;
void hk_dialogAssessment(void* s, float t, bool b) { if (!ClientRefuses()) o_dialogAssessment(s, t, b); }
using FloatFn = void (*)(void* self, float t);
FloatFn o_bbUpdate = nullptr, o_bbPeriodic = nullptr, o_uniquePeriodic = nullptr;
void hk_bbUpdate(void* b, float t) { if (!ClientRefuses()) o_bbUpdate(b, t); }
void hk_bbPeriodic(void* b, float t) { if (!ClientRefuses()) o_bbPeriodic(b, t); }
void hk_uniquePeriodic(void* m, float t) { if (!ClientRefuses()) o_uniquePeriodic(m, t); }
VoidFn o_warPeriodic = nullptr;
void hk_warPeriodic(void* m) { if (!ClientRefuses()) o_warPeriodic(m); }
using AffectAmountFn = void (*)(void* r, void* f, float amount, float mult);
AffectAmountFn o_affectAmount = nullptr;
void hk_affectAmount(void* r, void* f, float amount, float mult) { if (!ClientRefuses()) o_affectAmount(r, f, amount, mult); }
using AffectEventFn = void (*)(void* r, void* f, int ev, float mult);
AffectEventFn o_affectEvent = nullptr;
void hk_affectEvent(void* r, void* f, int ev, float mult) { if (!ClientRefuses()) o_affectEvent(r, f, ev, mult); }
using SetRelationFn = void (*)(void* r, void* f, float to);
SetRelationFn o_setRelation = nullptr;
void hk_setRelation(void* r, void* f, float to) { if (!ClientRefuses()) o_setRelation(r, f, to); }
using SetCrimeFn = bool (*)(void* b, int crime, void* against, const void* agnst);
SetCrimeFn o_setCrime = nullptr;
bool hk_setCrime(void* b, int crime, void* against, const void* agnst) { return ClientRefuses() ? false : o_setCrime(b, crime, against, agnst); }

// Squads: on a client, dropping one of our portraits on a squad asks the host (another member of
// that squad tells it which one; none: a new squad); other players' characters stay where they
// are. The host organises everyone's squads.
using AddAtFn = void (*)(void* squad, void* c, int index);
AddAtFn o_addAt = nullptr;
void hk_addAt(void* squad, void* c, int index) {
    auto v = KenshiWorld::View();
    if (g_hostCall || !v->active || !kenshi::IsCharacter(c)) return o_addAt(squad, c, index);
    kc::Handle h;
    kenshi::GetHandle(static_cast<kenshi::Character*>(c), h);
    const bool mine = v->controllable.count(h) != 0;
    if (!v->client) return o_addAt(squad, c, index);   // the host organises everyone's squads
    KenshiWorld* w = TheWorld();
    if (!mine || !w) { if (w) ToastForeign(); return; }
    // a squad request naming the host's squad (a new squad of ours the host does not have yet: it makes
    // it, with this character): the squad window's empty squads are not known by a member
    std::vector<kenshi::Character*> members;
    kenshi::SquadMembers(squad, members);
    int at = int(members.size());   // addCharacterAt's index counts every member: our request counts the squad's characters
    for (size_t i = 0; i < members.size(); ++i)
        if (kenshi::SquadMemberIndex(members[i]) >= index) { at = int(i); break; }
    Log("client squad change asked of the host");
    w->QueueSquadRequest(static_cast<kenshi::Character*>(c), squad, at);
}

// A portrait dropped on another one of its squad: the two swap places (index 0 leads the squad). On a
// client it is asked of the host for the one of ours (the other, if not ours, only shifts there).
using SwapFn = void (*)(void* squad, int a, int b);
SwapFn o_swap = nullptr;
void hk_swap(void* squad, int a, int b) {
    auto v = KenshiWorld::View();
    if (g_hostCall || !v->active || !v->client) return o_swap(squad, a, b);
    KenshiWorld* w = TheWorld();
    std::vector<kenshi::Character*> members;
    kenshi::SquadMembers(squad, members);
    kenshi::Character* ca = nullptr;
    kenshi::Character* cb = nullptr;
    int ia = -1, ib = -1;
    for (size_t i = 0; i < members.size(); ++i) {
        if (kenshi::SquadMemberIndex(members[i]) == a) { ca = members[i]; ia = int(i); }
        if (kenshi::SquadMemberIndex(members[i]) == b) { cb = members[i]; ib = int(i); }
    }
    auto ours = [&](kenshi::Character* ch) { kc::Handle h; return ch && kenshi::GetHandle(ch, h) && v->controllable.count(h); };
    if (!w || ia < 0 || ib < 0) return;
    if (ours(ca)) w->QueueSquadRequest(ca, squad, ib);
    else if (ours(cb)) w->QueueSquadRequest(cb, squad, ia);
    else { ToastForeign(); return; }
    Log("client squad swap asked of the host");
}

// The game's character editor was confirmed: its characters have new looks (and maybe a new name)
// to show everyone. The editor commits them while it closes.
using GuiFn = void (*)(void* gui);
GuiFn o_closeEditor = nullptr;
void hk_closeEditor(void* gui) {
    std::vector<kenshi::Character*> chars;
    kenshi::EditorCharacters(chars);
    o_closeEditor(gui);
    if (KenshiWorld* w = TheWorld(); w && KenshiWorld::View()->active)
        for (kenshi::Character* c : chars) w->NoteEdited(c);
}

// 0.3.4: the animal shop's confirm (0x6AAC20) ends with showCharacterEditor(bought animals, 1) (call at
// 0x6AB5A3), as the player's own purchase names its animals. Run on the host for another player's
// purchase (SellAnimals) it opened the editor on the host's screen, unseen: the host's game paused at
// that very moment (animalshop test 13/10: game clock stopped at the sale), and the animal, in the
// player's platoon, never reached the squad list (PlayerInterface's update rebuilds it from the
// faction's platoons every frame, 0x801E26, but returns early while one of ForgottenGUI's blocking
// windows is up, 0x80168A -> 0x6E2F00), so it never became a squad character of the mod (animalshop,
// 12/10 and 13/10). Inside a NoEditorScope the editor is not opened: the list it is given by value
// is freed the way the editor frees it (the game's delete on its storage).
using ShowEditorFn = void (*)(void* gui, void* chars, int mode, const void* races);
ShowEditorFn o_showEditor = nullptr;
void hk_showEditor(void* gui, void* chars, int mode, const void* races) {
    if (g_noEditor > 0) {
        const uint32_t n = kenshi::DropCharacterList(chars);
        ++g_editorsSkipped;
        Log("character editor of %u character(s) (mode %d) not opened here: asked during another player's purchase", n, mode);
        return;
    }
    o_showEditor(gui, chars, mode, races);
}

// Trade windows: on the host, a merchant's "let's trade" in another player's conversation asks the
// game for a trade window between that player's character and the merchant. It must open on that
// player's screen, not ours: the session sends it there (with the shop's stock).
// Every trade window goes through ForgottenGUI::showTradeWindow (the dialogue's "trade" action, the
// loot/trade task of a right click): this is the one place to catch them. Whoever calls it: the
// client's own order and its dialogue answer run inside a HostCallScope. And either side: the
// dialogue action passes (its target, its owner), so a conversation the player started arrives
// with the merchant first and the player second.
using ShowTradeFn = void (*)(void* gui, const void* a, const void* b, int type);
ShowTradeFn o_showTrade = nullptr;
void hk_showTrade(void* gui, const void* a, const void* b, int type) {
    auto v = KenshiWorld::View();
    KenshiWorld* w = TheWorld();
    if (w && v->active && !v->client) {
        kc::Handle ha, hb;
        const bool haveA = kenshi::HandleFromHand(a, ha), haveB = kenshi::HandleFromHand(b, hb);
        kenshi::Character* ca = haveA ? kenshi::Resolve(ha) : nullptr;
        kenshi::Character* cb = haveB ? kenshi::Resolve(hb) : nullptr;
        // the player second only for the dialogue's trade (type 1): in a loot (type 3) `a` is always the
        // looter, and the host's character looting another player's body must keep its window
        const bool fa = ca && v->squadForeign.count(ca), fb = !fa && type == 1 && cb && v->squadForeign.count(cb);
        if (fa || fb) {
            // TW_MONEY_TRADING (a merchant's "let's trade"), or TW_AUTO on a merchant standing there
            // (a right click on it): a trade window for that player
            const kc::Handle& player = fa ? ha : hb;
            const kc::Handle& trader = fa ? hb : ha;
            kenshi::Character* other = fa ? cb : ca;
            const bool haveOther = fa ? haveB : haveA;
            // (a pack animal is not a merchant: a right click on it is a loot window, opened by the
            // player's own game, items replayed here)
            const bool merchant = other && !kenshi::IsDead(other) && !kenshi::IsDown(other) && !kenshi::IsUnconscious(other) && !kenshi::IsAnimal(other);
            if (haveOther && (type == 1 || (type == 3 && merchant))) {
                w->QueueTradeRequest(player, trader);
                Log("trade window type %d for another player's character (%s side%s): sent to that player", type, fa ? "first" : "second",
                    g_hostCall ? ", from its own order" : "");
            } else {
                Log("trade window type %d for another player's character: not opened here", type);
            }
            return;
        }
        if (!g_hostCall && type == 1 && haveB) w->NoteHostTradeWindow(ha, hb);
    }
    o_showTrade(gui, a, b, type);
}

// ---- lot D: prisons. Being put in a cage or taken out, shackled or freed, enslaved: the host's
// game decides for every character; on clients only the host's state is imposed (ApplyCaptive).
using PrisonModeFn = void (*)(void* c, bool on, void* cage);
PrisonModeFn o_prisonMode = nullptr;
void hk_prisonMode(void* c, bool on, void* cage) {
    if (KenshiWorld::ClientActive() && !g_hostCall && KenshiWorld::View()->replicated.count(c)) return;
    o_prisonMode(c, on, cage);
}
using ChainedModeFn = void (*)(void* c, bool on, const void* owner);
ChainedModeFn o_chainedMode = nullptr;
void hk_chainedMode(void* c, bool on, const void* owner) {
    if (KenshiWorld::ClientActive() && !g_hostCall && KenshiWorld::View()->replicated.count(c)) return;
    o_chainedMode(c, on, owner);
}
using SlaveStateFn = void (*)(void* sbd, int state);
SlaveStateFn o_slaveState = nullptr;
void hk_slaveState(void* sbd, int state) {
    if (KenshiWorld::ClientActive() && !g_hostCall) return;
    o_slaveState(sbd, state);
}

// A building's own inventory panel (click on a mine, a farm, a machine): on a client its local copy
// holds nothing the host produced. The panel still opens, and the host is asked for the real contents.
// 0.3.5 (lot 4, point 19): nobody walks for a look (16 October: each left click on a well made rob1's
// character run there). A machine's inventory is already kept in step on every client; another building
// (a storage) is asked of the host (ContainerPeek). Taking or putting an item walks our character there
// first, as the game does (Session::HoldMovesForWalk).
using ShowInvBuildingFn = void* (*)(void* gui, const void* owner);
ShowInvBuildingFn o_showInvBuilding = nullptr;
void* hk_showInvBuilding(void* gui, const void* owner) {
    void* r = o_showInvBuilding(gui, owner);
    auto v = KenshiWorld::View();
    kc::Handle h;
    if (g_hostCall || !v->active || !v->client || !owner || !kenshi::HandleFromHand(owner, h)) return r;
    void* obj = kenshi::ResolveObject(h);
    std::vector<kc::ItemState> items;
    if (!obj || kenshi::IsCharacter(obj) || !kenshi::ReadInventory(obj, items)) return r;
    KenshiWorld* w = TheWorld();
    const SelectionInfo s = ClassifySelection(*v);
    kc::Vec3 at, p;
    kenshi::ObjectPosition(obj, at);
    kenshi::Character* best = nullptr;
    float bestD = 1e30f;
    for (const auto& sh : s.mine)
        if (kenshi::Character* c = w ? w->FindSquad(sh) : nullptr; c && kenshi::GetPosition(c, p)) {
            const float d = (p.x - at.x) * (p.x - at.x) + (p.z - at.z) * (p.z - at.z);
            if (d < bestD) { bestD = d; best = c; }
        }
    if (w) w->QueueContainerPeek(best, obj);   // best may be null: the session names our nearest character
    return r;
}

// A recruitment in a client's conversation (the dialogue's "join" action): the host's game must not
// show the character editor some recruits ask for (a "join with edit" line), on the host's screen,
// for a character that is the client's. Recruited without it here; the session gives the newcomer
// to that player and opens the editor on their screen (EditCharacter).
using RecruitFn = bool (*)(void* pi, void* c, bool editor);
RecruitFn o_recruit = nullptr;
bool hk_recruit(void* pi, void* c, bool editor) {
    auto v = KenshiWorld::View();
    KenshiWorld* w = TheWorld();
    kc::Handle pc, before;
    if (g_hostCall || !v->active || v->client || !w || !kenshi::IsCharacter(c) || !w->RemoteRecruitOf(c, pc)) return o_recruit(pi, c, editor);
    kenshi::GetHandle(static_cast<kenshi::Character*>(c), before);
    const bool r = o_recruit(pi, c, false);
    w->NoteRecruit(before, reinterpret_cast<uint64_t>(c), pc, editor);
    Log("recruitment in another player's conversation%s: theirs", editor ? " (its character editor goes to them, not shown here)" : "");
    return r;
}

// Picking a body up on a client happens only when the host's character does (see ApplyCarry).
using PickFn = void (*)(void* c, void* who);
PickFn o_pickChar = nullptr;
void hk_pickChar(void* c, void* who) {
    if (KenshiWorld::ClientActive() && !g_hostCall) return;
    o_pickChar(c, who);
}

// Standing orders (stealth, hold, passive...) of the host's characters are the host's: on clients the
// local game may not flip them (it did, now and then, put a character in stealth by itself).
using StandingFn = void (*)(void* c, int order, bool on);
StandingFn o_standing = nullptr;
void hk_standing(void* c, int order, bool on) {
    if (KenshiWorld::ClientActive() && !g_hostCall && KenshiWorld::View()->replicated.count(c)) return;
    o_standing(c, order, on);
}

// ---- 0.3.5 night-posture
// A_FAIRE 16/10 point 12: on clients the local task system still runs the tasks a copy brought from the
// save (Task_UseBed 0x351770, Task_OperateMachine 0x358670), and they put host-driven copies into
// beds of their own choosing every frame; the mod took them out again every 2 s (~2650 log lines in
// one evening). The decision itself is refused now (kc::copy::RefuseLocalBed): Character::setInBed(true)
// on a copy the host drives, outside the mod's own calls. The save's loading (Character vt 0x2B8,
// 0x627B30, its call returns to 0x627D62) still lays a sleeper in its bed; the host's beds come through
// ApplyCaptive (HostCallScope).
using SetInBedFn = void (*)(void* c, bool on, void* bed);
SetInBedFn o_setInBed = nullptr;
constexpr uintptr_t kSetInBedFromLoad = 0x627D62;
std::atomic<int> g_bedRefusalsLogged{0};
void hk_setInBed(void* c, bool on, void* bed) {
    if (on && KenshiWorld::ClientActive() && !g_hostCall) {
        const uintptr_t from = reinterpret_cast<uintptr_t>(_ReturnAddress()) - kenshi::Addr(0);
        const bool driven = KenshiWorld::View()->replicated.count(c) > 0;
        if (kc::copy::RefuseLocalBed(true, false, on, driven, from == kSetInBedFromLoad)) {
            KenshiWorld::bedsRefused.fetch_add(1, std::memory_order_relaxed);
            if (g_bedRefusalsLogged.fetch_add(1, std::memory_order_relaxed) < 8) {
                kc::Handle h;
                kenshi::GetHandle(static_cast<kenshi::Character*>(c), h);
                Log("beds: the local game put the host-driven %u:%u:%u:%u:%u into a bed (call from 0x%llX): refused, its bed is the host's", h.type,
                    h.container, h.containerSerial, h.index, h.serial, static_cast<unsigned long long>(from));
            }
            return;
        }
    }
    o_setInBed(c, on, bed);
}
// A_FAIRE 16/10 point 8: a copy's stealth state (Character+0xE0, 1 = sneaking: the sneaking walk and
// the stealth icon) is the host's. The copy's own Character::update sets it every frame, from AI
// actions that do not run on clients: it stayed 0 while the host's character sneaked. The state
// asked here is replaced (kc::copy::CopyStealthMode) for copies the host drives.
using SetStealthFn = void (*)(void* c, int mode);
SetStealthFn o_setStealth = nullptr;
void hk_setStealthMode(void* c, int mode) {
    if (KenshiWorld::ClientActive() && !g_hostCall) {
        auto v = KenshiWorld::View();
        if (v->replicated.count(c)) {
            const int want = kc::copy::CopyStealthMode(mode, v->sneaking.count(c) > 0);
            if (want != mode) {
                KenshiWorld::stealthImposed.fetch_add(1, std::memory_order_relaxed);
                mode = want;
            }
        }
    }
    o_setStealth(c, mode);
}

// Experience is the host's too: every gain (combat, training, walking, first aid...) ends in
// increaseStat, refused on clients; the host's skill levels arrive in Progress messages.
using IncreaseStatFn = void (*)(float* stat, float amount, float upperLimit);
IncreaseStatFn o_increaseStat = nullptr;
void hk_increaseStat(float* stat, float amount, float upperLimit) {
    if (KenshiWorld::ClientActive() && !g_hostCall) return;
    o_increaseStat(stat, amount, upperLimit);
}
// Nor do they decide a collapse (pain, crippled limbs): it would leave a character the host has
// standing lying on the ground, flickering between hurt and unconscious.
void hk_collapse(void* med, bool medic, bool agony) {
    if (KenshiWorld::ClientActive() && !g_hostCall) return;
    o_collapse(med, medic, agony);
}
// A client's "pick up" goes to the host: the nearest selected character of ours walks there and the
// host's game takes it (the pickup then reaches everyone like any other).
void hk_pickup(void* pi, void* item) {
    ++t_orderHooks;
    auto v = KenshiWorld::View();
    if (g_hostCall || !v->active || !v->client) return o_pickup(pi, item);
    kc::Handle ih;
    kc::ItemState st;
    kc::Vec3 at;
    KenshiWorld* w = TheWorld();
    if (!w || !item || !kenshi::DescribeGroundItem(item, ih, st, at)) return;
    const SelectionInfo s = ClassifySelection(*v);
    kc::Handle best;
    float bestD = 1e30f;
    for (const auto& h : s.mine) {
        kc::Vec3 p;
        kenshi::Character* c = w->Find(h);
        if (!c || !kenshi::GetPosition(c, p)) continue;
        const float d = (p.x - at.x) * (p.x - at.x) + (p.z - at.z) * (p.z - at.z);
        if (d < bestD) { bestD = d; best = h; }
    }
    if (!best.valid()) { if (s.foreign) ToastForeign(); return; }
    kc::Command c;
    c.kind = kc::CommandKind::PickUp;
    c.pos = at;
    c.itemSid = st.templateSid;
    w->QueueLocalOrder(best, c);
}
// 0.3.4: the cursor over a character (PlayerInterface, 0x7FB410): each frame it sets the cursor, and
// on the frame of a right click (+0x2F3) it gives the order the game chose: talk, attack, loot, carry...
// through the order functions hooked above. A client's click that entered none of them gave no order
// at all (the game's own checks on our copy of that character said no): KenshiWorld::ClickGaveNoOrder
// says why in the log and, for a standing NPC, asks the host to talk to it anyway.
using CursorFn = void (*)(void* pi, void* target);
CursorFn o_charCursor = nullptr;
void ClickGaveNoOrderSafe(KenshiWorld* w, void* target, bool otherMode) {
    try {   // C++ exceptions must never unwind into game code
        w->ClickGaveNoOrder(static_cast<kenshi::Character*>(target), otherMode);
    } catch (...) {
        Log("click on a character: exception caught");
    }
}
void hk_charCursor(void* pi, void* target) {
    if (g_hostCall || !KenshiWorld::ClientActive()) return o_charCursor(pi, target);
    bool right = false, left = false, otherMode = false;
    if (!kenshi::ReadCursorClick(pi, right, left, otherMode) || !right || left || !kenshi::IsCharacter(target)) return o_charCursor(pi, target);
    const unsigned before = t_orderHooks;
    o_charCursor(pi, target);
    if (t_orderHooks != before) return;
    if (KenshiWorld* w = TheWorld()) ClickGaveNoOrderSafe(w, target, otherMode);
}
// 23/10: the cursor over a building (PlayerInterface, 0x7FC6E0), as hk_charCursor for a character. On
// the frame of a right click it gives the game's order through the hooks above, unless its own checks
// on our copy say no: Stock Aliments gave rob1 nothing at all, while the host's game would take the
// order (a client's copy of a storage is empty and need not be the player's here). A right click on a
// building with an inventory that entered no order hook is sent as the game's order 26 would be: a
// look inside through the host, or with Shift its permanent job (the host's game decides).
using BuildingCursorFn = bool (*)(void* pi, void* building, const float* pos, bool flag);
BuildingCursorFn o_buildingCursor = nullptr;
void StorageClickGaveNoOrder(void* building, bool shift) {
    static void* last = nullptr;
    static unsigned long long lastAt = 0;
    const unsigned long long now = GetTickCount64();
    if (building == last && now - lastAt < 300) return;   // one click, one order
    last = building;
    lastAt = now;
    std::string sid;
    kenshi::ObjectTemplate(building, sid);
    KenshiWorld* w = TheWorld();
    Log("right click on %s gave no order here (the game's checks on our copy): sent as its order 26%s", w ? w->TemplateName(sid).c_str() : sid.c_str(),
        shift ? " with Shift (its permanent job)" : " (a look inside)");
    if (ClientLootContainer(kTaskLootTarget, building, shift)) return;   // no Shift: a look inside
    kc::Vec3 at;
    kenshi::ObjectPosition(building, at);
    const float loc[3] = {at.x, at.y, at.z};
    RouteOrder(kc::TaskVia::TaskNearest, kTaskLootTarget, building, nullptr, nullptr, loc, true, false);
}
// "Run at the same pace": the game's own group computes the slowest walking speed of its members every
// frame. A member whose movement is gone (destroyed with its zone, or the world reloaded) makes it read
// null + 0x50 in Havok's vector code (kenshi_x64+0x14B286, via 0x7F592C): plopette 23/10 23:35 in a fight,
// rob1 26/10 22:15 when the host loaded another save. The game goes on without a limit then.
// 0.3.13 (audit): the second argument is an object pointer (0x660043: mov rdx,[rsi+3A8h]; 0x7F599A uses it as one)
using GroupSpeedFn = float (*)(void* group, void* other);
GroupSpeedFn o_groupSpeed = nullptr;
float GroupSpeedSeh(void* group, void* other, bool* failed) {
    __try {
        return o_groupSpeed(group, other);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *failed = true;
        return 999.0f;   // no limit (the value an unlimited movement keeps)
    }
}
float hk_groupSpeed(void* group, void* other) {
    bool failed = false;
    const float r = GroupSpeedSeh(group, other, &failed);
    if (failed) {
        static kc::LogLimiter limit{3, 60.0};
        uint32_t held = 0;
        if (limit.Allow(NowSeconds(), &held))
            Log("group speed: a member of the game's movement group has no movement any more (the crash of 23/10 and 26/10): no limit this frame%s",
                held ? (" [" + std::to_string(held) + " more such lines not written]").c_str() : "");
    }
    return r;
}
bool hk_buildingCursor(void* pi, void* building, const float* pos, bool flag) {
    if (g_hostCall || !KenshiWorld::ClientActive()) return o_buildingCursor(pi, building, pos, flag);
    bool right = false, left = false, otherMode = false;
    if (!kenshi::ReadCursorClick(pi, right, left, otherMode) || !right || left || otherMode || !building || kenshi::IsCharacter(building))
        return o_buildingCursor(pi, building, pos, flag);
    const unsigned before = t_orderHooks;
    const bool r = o_buildingCursor(pi, building, pos, flag);
    if (t_orderHooks != before) return r;
    std::vector<kc::ItemState> items;
    if (!kenshi::ReadInventory(building, items)) return r;   // not a storage
    try {   // C++ exceptions must never unwind into game code
        StorageClickGaveNoOrder(building, kenshi::ShiftHeld());
    } catch (...) {
        Log("click on a building: exception caught");
    }
    return r;
}
// Items on the ground belong to the host's world: its pickups and drops are replayed on clients,
// whose own are refused (any character's: an item taken here only would sit in an inventory the
// host does not have, and the next sync would delete it). An item the game just made, never out
// there, is no pickup: given as usual.
bool hk_giveItem(void* chr, void* item, bool dropOnFail, bool destroyOnFail) {
    if (!item || !kenshi::ItemLoose(item)) return o_giveItem(chr, item, dropOnFail, destroyOnFail);   // inventory to inventory
    if (KenshiWorld::ClientActive()) {
        if (!g_hostCall && (KenshiWorld::View()->replicated.count(chr) || kenshi::ItemPlacedInWorld(item))) return false;
        return o_giveItem(chr, item, dropOnFail, destroyOnFail);
    }
    kc::GroundEvent e;
    e.kind = kc::GroundKind::PickedUp;
    // Only an item that was out there is a pickup: one the game just made (a merchant's restock, a new
    // NPC's gear) is loose too until this give, and was announced to clients that never had it (v0.3.0
    // session: 8624 "host picked up item ...: we do not have it", in bursts of a squad's gear).
    const bool known = kenshi::ItemPlacedInWorld(item) && kenshi::DescribeGroundItem(item, e.item, e.state, e.pos);
    const bool ok = o_giveItem(chr, item, dropOnFail, destroyOnFail);
    if (ok && known && KenshiWorld::View()->active)
        if (KenshiWorld* w = TheWorld()) w->NoteGround(e);
    return ok;
}
// A character's own drop (the game's: a full inventory, the AI; the inventory window's, through
// Inventory::dropItem below). Humans and pack animals each have their own.
void DropItemCommon(DropItemFn orig, void* chr, void* item) {
    if (KenshiWorld::ClientActive() && !g_hostCall) {
        // Never dropped here: the host's world has the ground. From one of the player's characters the
        // host does it (and everyone sees it); from any other, nothing happens (the item stays).
        auto v = KenshiWorld::View();
        KenshiWorld* w = TheWorld();
        if (w && item && kenshi::IsCharacter(chr) && KenshiWorld::DropSourceAllowed(*v, chr)) w->QueueLocalDrop(chr, item);
        else if (item) {
            kc::ItemState st;
            kenshi::DescribeInventoryItem(item, st);
            Log("ground: a drop of %s by a character we cannot ask the host for was not done here", st.templateSid.c_str());
        }
        return;
    }
    orig(chr, item);
    if (!KenshiWorld::ClientActive() && item)
        if (KenshiWorld* w = TheWorld()) w->NoteItemDropped(item);
}
void hk_dropItem(void* chr, void* item) { DropItemCommon(o_dropItem, chr, item); }
void hk_dropItemAnimal(void* chr, void* item) { DropItemCommon(o_dropItemAnimal, chr, item); }
// An item released over the world from an inventory window (a character's, a pack animal's, a
// chest's, a backpack's): the inventory asks its owner (callbackObject) to drop it, then lets it go.
// Host: announced once it is in the world (whichever owner did it). Client: a character the host
// drives or a building of the host's world: the host drops it; the item leaves our inventory as the
// game would have it (the host's inventory comes back anyway).
void hk_invDrop(void* inv, void* item) {
    if (KenshiWorld::ClientActive() && !g_hostCall && item) {
        // Asked of the host when it can be (one of our characters, the backpack one of them wears, a
        // chest we have open, a body with one of ours by it), refused at once otherwise: never the
        // game's own drop here, which put the item on our ground only, or lost it (v0.3.0 session).
        // A backpack is named itself (its own inventory), not through its wearer's dropItem.
        if (KenshiWorld* w = TheWorld()) w->ClientInventoryDrop(inv, kenshi::InventoryCallback(inv), item);
        return;
    }
    o_invDrop(inv, item);
    if (!KenshiWorld::ClientActive() && item)
        if (KenshiWorld* w = TheWorld()) w->NoteItemDropped(item);
}
// 0.3.5 (lot 4, point 14): an item released over the world from the mouse (ItemOnMouse::<drop to world>).
// The game drops it through Inventory::dropItem (hk_invDrop above) only when its window's trade data says
// that side may drop: never the body's side of a loot window, whose item went back to the body with no
// line anywhere (16 October, plopette: a dozen loot windows, nothing dropped, nothing logged). On a client,
// a body (knocked out or dead) lets the item through for the length of the call: hk_invDrop then asks
// the host when one of our characters stands by it (drop sources), or refuses it, logged and said.
using MouseDropFn = void (*)(void* mouse);
MouseDropFn o_mouseDrop = nullptr;
void hk_mouseDrop(void* mouse) {
    if (!g_hostCall && KenshiWorld::ClientActive()) {
        kenshi::MouseDrop d;
        if (kenshi::ReadMouseDrop(mouse, d) && d.mayDrop && *d.mayDrop == 0 && kenshi::IsCharacter(d.holder)) {
            auto* body = static_cast<kenshi::Character*>(d.holder);
            if (kenshi::IsDown(body) || kenshi::IsDead(body) || kenshi::IsRagdoll(body) || kenshi::IsUnconscious(body)) {
                kc::ItemState s;
                kenshi::DescribeInventoryItem(d.item, s);
                Log("loot window: %s x%d released over the ground from a body's side: let through to the inventory drop (the game alone puts it back silently)",
                    s.templateSid.c_str(), s.quantity);
                *d.mayDrop = 1;
                o_mouseDrop(mouse);
                if (uint8_t* again = kenshi::TradeDataDropFlag(d.gui)) *again = 0;   // the window may have closed meanwhile
                return;
            }
        }
    }
    o_mouseDrop(mouse);
}
std::string ColourHex(const float* c) {
    char b[16];
    auto u = [](float f) { return unsigned(std::lround(std::fmin(1.0f, std::fmax(0.0f, f)) * 255)); };
    snprintf(b, sizeof(b), "%02X%02X%02X%02X", u(c[0]), u(c[1]), u(c[2]), u(c[3]));
    return b;
}
// Damage numbers are made by addWound, which clients never run: the host's are shown on clients.
void* hk_createLabel(void* gui, const void* text, const float* colour, int size, int speed) {
    void* label = o_createLabel(gui, text, colour, size, speed);
    const uintptr_t from = reinterpret_cast<uintptr_t>(_ReturnAddress()) - kenshi::Base();
    if (label && colour && from >= kenshi::kAddWoundBegin && from < kenshi::kAddWoundEnd && !KenshiWorld::ClientActive() &&
        KenshiWorld::View()->active) {
        std::string s;
        if (text) kenshi::ReadStdString(text, s);
        t_floaterLabel = label;
        t_floaterChar = nullptr;
        t_floater = kc::AnimEvent{};
        t_floater.kind = kc::AnimKind::Floater;
        t_floater.name = ColourHex(colour) + "|" + s;
        t_floater.flags = uint8_t((size & 0xF) | ((speed & 0xF) << 4));
    }
    return label;
}
// Far-zone sync (faraway test, 11 October): the game runs two movement updates for a character. In
// the camera's view (Character +0x1A9, CH_inView, set every frame by 0x5C9F60), CharMovement takes
// the full path (0x147FD0, through 0x660A3D: physics, the real floors and walls, every frame); out of
// it, a cut-down one (0x148AC0: a few steps a second, another idea of the ground). Player-faction
// characters are always in view (0x5C79C0, faction +0x250), NPCs only near the camera. On the host,
// NPCs around a client player far from the host's camera took the cut-down path while the client's
// copies, in its camera's view, took the full one: 33 to 68 units of height apart (guards on Admag's
// walls, paladins on Okran's Shield), sleepers walking to their bed on the client and not on the host,
// and positions written on a client's copy out of its own view not taken at all. Both games now run
// the full update for those characters: on the host, the NPCs near a client player's own characters
// (HookView::remoteNear, also the damage numbers' set); on a client, every character the host drives.
using CharUpdateViewFn = uint8_t (*)(void* chr);
CharUpdateViewFn o_charUpdateView = nullptr;
// the characters whose CH_inView this hook set (the game's own test said "not in view"), for
// hk_addWound's count of damage numbers made off the host's camera (game thread only)
std::unordered_set<const void*> g_forcedInView;
uint8_t hk_charUpdateView(void* chr) {
    const uint8_t r = o_charUpdateView(chr);
    if (chr) {
        uint8_t* f = reinterpret_cast<uint8_t*>(chr) + kenshi::CH_inView;
        bool forced = false;
        if (*f == 0) {
            auto v = KenshiWorld::View();
            // client (3b): not the host's characters it no longer streams to us (HookView::farAway): far
            // from our characters, nobody sees them here, and 200 of them in full update cost a client
            // most of its frame rate when the players spread out (11 October evening)
            const bool leftFar = v->active && v->client && v->farAway && v->farAway->count(chr) > 0;
            forced = v->active && !leftFar && (v->client ? v->replicated.count(chr) > 0 : (v->remoteNear && v->remoteNear->count(chr) > 0));
            // 0.3.7 (client): the full update (physics, floors and walls, every frame) is for what our camera can
            // reach: a host character further than full_update_radius from all of our own characters keeps the
            // game's cheap update, like one the host no longer streams. The 26/10 game had ~100 copies in full
            // update at all times ("full updates forced 3000-6000/s"), most of the frame time of the weakest PC.
            bool farFromUs = false;
            if (forced && v->client && v->fullRadius2 > 0 && !v->ownPositions.empty()) {
                kc::Vec3 p;
                if (kenshi::GetPosition(reinterpret_cast<kenshi::Character*>(chr), p)) {
                    float best = 1e30f;
                    for (const kc::Vec3& o : v->ownPositions) best = std::min(best, (p.x - o.x) * (p.x - o.x) + (p.z - o.z) * (p.z - o.z));
                    farFromUs = best > v->fullRadius2;
                }
            }
            if (farFromUs) forced = false;
            if (forced || leftFar || farFromUs)
                if (KenshiWorld* w = TheWorld()) ++(forced ? w->charsForcedInView : w->charsLeftFar);
            if (forced) *f = 1;
        }
        // Host: the world's update loop (0x786EF0) updates a character every frame only when its
        // +0xE4 byte is set; the others, 6 per frame in turn, catching up their time in one go
        // (kenshi::CH_everyFrame). Near a client player they moved in 20-unit bounds on the host,
        // and so on the client (farprobe, 11 October: "saccadé"): set for them.
        // (Host only: forced on a client too, its game ran its own walk on the copies every frame,
        // fighting the host's positions and facing: moonwalk and shaking, 11 October.)
        if (!KenshiWorld::ClientActive()) {
            auto v = KenshiWorld::View();
            if (v->active && v->remoteNear && v->remoteNear->count(chr)) *(reinterpret_cast<uint8_t*>(chr) + kenshi::CH_everyFrame) = 1;
        }
        if (forced) g_forcedInView.insert(chr);
        else g_forcedInView.erase(chr);
    }
    return r;
}
// The host's game makes a damage number only for a character its camera sees (Character +0x1A9,
// kenshi::CH_inView): a client player fighting away from the host's camera saw none until the host
// looked at them (10 October session). For a character near a client player's own characters, the
// flag is set for the duration of the call (0.3.1); the number appears off the host's screen and goes
// to that player through hk_createLabel. Nothing else in addWound reads that flag (disassembly).
// Since hk_charUpdateView those characters are usually in view already: counted all the same.
// The flag was not enough (faraway test, 11 October: forced, no number made): beyond 4000 units of
// the camera addWound skips the whole visual part before reading it (kenshi::SetFarWoundVisuals).
using AddWoundFn = uint64_t (*)(void* medical, uint64_t a2, uint64_t a3, void* a4, void* a5, void* a6, void* a7, void* a8);
AddWoundFn o_addWound = nullptr;
uint64_t hk_addWound(void* medical, uint64_t a2, uint64_t a3, void* a4, void* a5, void* a6, void* a7, void* a8) {
    uint8_t* flag = nullptr;
    uint8_t* seen = nullptr;   // the wounded one's CH_inView, when it is near a client player's characters
    if (!KenshiWorld::ClientActive() && medical) {
        auto v = KenshiWorld::View();
        if (v->active && v->remoteNear && !v->remoteNear->empty())
            if (kenshi::Character* c = kenshi::MedicalCharacter(medical); c && v->remoteNear->count(c)) {
                uint8_t* f = reinterpret_cast<uint8_t*>(c) + kenshi::CH_inView;
                seen = f;
                if (*f == 0) {
                    *f = 1;
                    flag = f;
                    if (KenshiWorld* w = TheWorld()) ++w->woundsForcedInView;
                } else if (g_forcedInView.count(c)) {   // in view only through hk_charUpdateView: off the host's camera too
                    if (KenshiWorld* w = TheWorld()) ++w->woundsForcedInView;
                }
            }
    }
    // more than 4000 units from the host's camera, addWound skips its visual part, damage numbers
    // included (kenshi::SetFarWoundVisuals): lifted for this call
    const bool farVisuals = seen && kenshi::SetFarWoundVisuals(true);
    const uint64_t r = o_addWound(medical, a2, a3, a4, a5, a6, a7, a8);
    if (farVisuals) kenshi::SetFarWoundVisuals(false);
    if (flag && *flag == 1) *flag = 0;   // as it was (the game sets it again on its next frame anyway)
    return r;
}
void hk_labelTrack(void* label, const void* hand, const float* offset) {
    o_labelTrack(label, hand, offset);
    if (label && label == t_floaterLabel) {
        t_floaterChar = kenshi::CharacterOfHand(hand);
        if (t_floaterChar)
            if (KenshiWorld* w = TheWorld()) {
                w->NoteAnim(t_floaterChar, t_floater);
                ++w->floatersMade;
            }
    }
}
void hk_labelColor(void* label, const float* colour) {
    o_labelColor(label, colour);
    if (label && colour && label == t_floaterLabel && t_floaterChar) {
        kc::AnimEvent e;
        e.kind = kc::AnimKind::FloaterColor;
        e.name = ColourHex(colour);
        if (KenshiWorld* w = TheWorld()) w->NoteAnim(t_floaterChar, e);
    }
}
void hk_declareDead(void* chr) {
    if (KenshiWorld::ClientActive() && !g_hostCall) return;
    o_declareDead(chr);
}
// Nor do the characters the host drives fall over on their own (local knockout from the host's
// health values, a hit that would knock down locally...): they go down when, and where, the
// host's do. Others (bodies of a zone that just streamed in, far from everyone) lie down as usual.
// Clients never populate the world by themselves (wandering squads, bar patrons...): every
// character comes from the host's world. Every caller of the factory copes with a null result
// (it is how the game refuses a second copy of a unique character).
void* hk_createRandomCharacter(void* factory, void* faction, const float* pos, void* owner, void* data, void* home, float age) {
    if (KenshiWorld::ClientActive() && !g_hostCall) return nullptr;
    return o_createChar(factory, faction, pos, owner, data, home, age);
}

// 0.3.5 (night-stream, A_FAIRE 16/10 point 12): the other way a client's game makes characters of its
// own. 303 "not removed: the local character 'Vagabond Affamé' / 'Garde caravane' / 'Chasseur
// Esclaves'... is in a squad here with our copy of a host character" in the 16/10 session: those are
// not random characters (createRandomCharacter is refused above) but members an ActivePlatoon makes
// itself (its member spawns, 0x36F6B0 and its siblings, call RootObjectFactory::create directly with
// the squad as the owner). A squad that already holds a copy of one of the host's characters is the
// host's squad: whoever joins it comes from the host, never from our game. A squad loading from the
// save makes its members together, before any of them is linked to the host: not refused. Only at the
// three call sites that ignore the result (kenshi::FactoryCreateResultUnused); the fourth one uses it
// at once, so there it is only counted and told (the stranger is removed later, KenshiWorld::Reconcile).
using FactoryCreateFn = void* (*)(void* factory, void* data, const float* pos, uint64_t a4, uint64_t a5, uint64_t a6, uint64_t a7, void* owner,
                                  uint64_t a9, uint64_t a10, uint64_t a11, uint64_t a12);
FactoryCreateFn o_factoryCreate = nullptr;
std::mutex g_extraLogMutex;
kc::LogLimiter g_extraLog{6, 30.0};
void* hk_factoryCreate(void* factory, void* data, const float* pos, uint64_t a4, uint64_t a5, uint64_t a6, uint64_t a7, void* owner, uint64_t a9,
                       uint64_t a10, uint64_t a11, uint64_t a12) {
    if (owner && KenshiWorld::ClientActive() && !g_hostCall && kenshi::IsActivePlatoon(owner)) {
        auto v = KenshiWorld::View();
        if (v->active && v->client && !v->replicated.empty() && !kenshi::IsPlayerSquad(owner)) {
            std::vector<kenshi::Character*> members;
            kenshi::SquadAllMembers(owner, members);
            kenshi::Character* copy = nullptr;
            for (kenshi::Character* m : members)
                if (v->replicated.count(m) && !kenshi::IsDead(m)) { copy = m; break; }
            if (copy) {
                const uintptr_t site = reinterpret_cast<uintptr_t>(_ReturnAddress()) - kenshi::Base();
                const bool refuse = kenshi::FactoryCreateResultUnused(site);
                KenshiWorld* w = TheWorld();
                if (w) ++(refuse ? w->extrasRefused : w->extrasNotRefusable);
                std::string what = kenshi::GameDataName(data);
                void* recordData = nullptr;   // the member record's template (its first field)
                if (what.empty() && a9 && kenshi::ReadRaw(reinterpret_cast<const void*>(a9), 0, &recordData, sizeof(recordData))) what = kenshi::GameDataName(recordData);
                std::string who;
                kenshi::CharacterName(copy, who);
                {
                    std::lock_guard<std::mutex> lk(g_extraLogMutex);
                    uint32_t held = 0;
                    if (g_extraLog.Allow(NowSeconds(), &held))
                        Log("extra NPC: our game wanted to add '%s' to the squad of our copy '%s' (a host squad, %zu members): %s (call site kenshi_x64+0x%llX)%s",
                            what.c_str(), who.c_str(), members.size(), refuse ? "refused" : "made (that call uses it at once): it goes later",
                            static_cast<unsigned long long>(site), held ? (" [" + std::to_string(held) + " more such lines not written]").c_str() : "");
                }
                if (refuse) return nullptr;
            }
        }
    }
    return o_factoryCreate(factory, data, pos, a4, a5, a6, a7, owner, a9, a10, a11, a12);
}

// 0.3.15 (A_FAIRE 23/11 point 3): food in another player's backpack. With the game's "Share Food"
// option a hungry player character eats from the backpacks of its squad's members within 200 units
// (the loop at 0x5D2B19, in the food check 0x5D29C0). Each player has squads of their own, so food in a
// friend's backpack was never eaten. On the host, at that loop only, the squad it reads is ours: the
// character's own squad first, then every other player squad's members. The game keeps its own rules
// (option on, range, backpacks only, which food).
using PlatoonOfFn = void* (*)(void* chr);
PlatoonOfFn o_platoonOf = nullptr;
constexpr uintptr_t kFoodLoopFirst = 0x5D2B1E, kFoodLoopNext = 0x5D2B4F, kFoodLoopEnd = 0x5D2BD6;   // return addresses
struct FoodSharers {   // what the loop reads of an ActivePlatoon: its member count (+0x58) and array (+0x60)
    uint8_t pad[0x58]{};
    uint32_t count = 0, capacity = 0;
    void** data = nullptr;
};
static_assert(offsetof(FoodSharers, count) == 0x58 && offsetof(FoodSharers, data) == 0x60, "ActivePlatoon members lektor");
thread_local FoodSharers t_foodSharers;
thread_local std::vector<void*> t_foodSharerList;
thread_local bool t_foodSharersOn = false;
kc::LogLimiter g_foodLog{6, 60.0};
std::mutex g_foodLogMutex;
void* hk_platoonOf(void* chr) {
    void* own = o_platoonOf(chr);
    const uintptr_t at = reinterpret_cast<uintptr_t>(_ReturnAddress()) - kenshi::Base();
    if (at != kFoodLoopFirst && at != kFoodLoopNext && at != kFoodLoopEnd) return own;
    if (at == kFoodLoopFirst) {   // the loop starts: its list is made once, read by its next calls
        t_foodSharersOn = false;
        if (KenshiWorld::ClientActive() || !own || !KenshiWorld::View()->active) return own;
        std::vector<void*> squads;
        kenshi::PlayerSquads(squads);
        std::vector<kenshi::Character*> members;
        kenshi::SquadAllMembers(own, members);
        t_foodSharerList.assign(members.begin(), members.end());
        const size_t mine = t_foodSharerList.size();
        for (void* sq : squads) {
            if (sq == own) continue;
            kenshi::SquadAllMembers(sq, members);
            t_foodSharerList.insert(t_foodSharerList.end(), members.begin(), members.end());
        }
        if (t_foodSharerList.size() == mine) return own;
        t_foodSharers.count = t_foodSharers.capacity = static_cast<uint32_t>(t_foodSharerList.size());
        t_foodSharers.data = t_foodSharerList.data();
        t_foodSharersOn = true;
        std::lock_guard<std::mutex> lk(g_foodLogMutex);
        uint32_t held = 0;
        if (g_foodLog.Allow(NowSeconds(), &held)) {
            std::string who;
            kenshi::CharacterName(static_cast<kenshi::Character*>(chr), who);
            Log("food: %s is hungry: looks in the backpacks of its squad (%zu) and of the other player squads (%zu) within reach%s", who.c_str(), mine,
                t_foodSharerList.size() - mine, held ? (" [" + std::to_string(held) + " more such lines not written]").c_str() : "");
        }
    }
    return t_foodSharersOn ? static_cast<void*>(&t_foodSharers) : own;
}

void hk_ragdollMode(void* chr, bool on, int part) {
    // A body that is dead or unconscious here (only ever because the host's is: deaths and knockouts
    // are replayed in a HostCallScope) may go back into ragdoll whenever the game asks: refusing it
    // left the game's own later ragdoll calls on corpses (a zone or physics reload, a body back in
    // range) without effect, and every corpse stood up on the clients after a while.
    if (on && KenshiWorld::ClientActive() && !g_hostCall && KenshiWorld::View()->replicated.count(chr) &&
        !kenshi::IsDead(static_cast<kenshi::Character*>(chr)) && !kenshi::IsUnconscious(static_cast<kenshi::Character*>(chr)))
        return;
    // host: a body the admin TP is moving gets up until it got there (fix G7)
    if (on && !g_hostCall)
        if (KenshiWorld* w = TheWorld(); w && w->HoldsUpright(chr)) return;
    o_ragdollMode(chr, on, part);
}

// Weather: the host reports each region after the game advances it; clients impose the host's
// weather first and never roll a new one themselves.
void hk_regionUpdateBT(void* region) {
    KenshiWorld* w = TheWorld();
    if (w) w->WeatherRegionTick(region, false);
    o_regionUpdateBT(region);
    if (w) w->WeatherRegionTick(region, true);
}
// Weather effects: a client places the host's effects (KenshiWorld::WeatherRegionTick) where the
// host's game put them; the game's spawn code still runs, only the place it chose is replaced.
void* hk_effectCtor(void* self, void* effect, void* biome, const float* pos) {
    const float* forced = kenshi::EffectSpawnPosition();
    return o_effectCtor(self, effect, biome, forced ? forced : pos);
}
// What a lightning bolt or a gas cloud does to the characters it reaches is the host's call.
void hk_effectAffect(void* handler) {
    if (KenshiWorld::ClientActive() && !g_hostCall) return;
    o_effectAffect(handler);
}
// A client's weather never ends by itself (the host's does, and is then imposed): when the game
// thinks the current weather is over it still asks to rebuild the effect groups, which would wipe
// every effect placed for the host. Only a weather switch the host made rebuilds them.
void hk_regionUpdateEffects(void* region) {
    if (KenshiWorld::ClientActive())
        if (KenshiWorld* w = TheWorld(); w && !w->TakeEffectsRebuild(region)) return;
    o_regionUpdateEffects(region);
}
// Animations beyond walking (attacks, blocks, actions, stumbles, combat and carry modes): the host
// reports every one its characters start or stop; a client never starts them by itself on the
// host's characters and plays the host's instead (KenshiWorld::ApplyAnim, inside a HostCallScope).
// Returns true when the call must not run here.
bool AnimHookBlocked(void* ac, kc::AnimEvent* report) {
    kenshi::Character* c = kenshi::AnimOwner(ac);
    if (!c) return false;
    if (KenshiWorld::ClientActive()) {
        const bool blocked = !g_animReplay && KenshiWorld::View()->replicated.count(c) > 0;
        static std::atomic<int> logged{0};
        if (!g_animReplay && !blocked && report && logged.fetch_add(1) < 10)
            Log("anim not blocked here: kind=%d name='%s' (character not driven by the host)", int(report->kind), report->name.c_str());
        return blocked;
    }
    if (report && KenshiWorld::View()->active)
        if (KenshiWorld* w = TheWorld()) w->NoteAnim(c, std::move(*report));
    return false;
}
void hk_animStartCombat(void* ac, void* technique, float speed, void* extra) {
    kc::AnimEvent e;
    e.kind = kc::AnimKind::Combat;
    e.name = kenshi::TechniqueName(technique);
    e.a = speed;
    if (!AnimHookBlocked(ac, &e)) o_animStartCombat(ac, technique, speed, extra);
}
void hk_animRunCombat(void* ac, void* technique, float speed, void* extra) {
    kc::AnimEvent e;
    e.kind = kc::AnimKind::CombatRun;
    e.name = kenshi::TechniqueName(technique);
    e.a = speed;
    if (!AnimHookBlocked(ac, &e)) o_animRunCombat(ac, technique, speed, extra);
}
void hk_animEndCombat(void* ac) {
    kc::AnimEvent e;
    e.kind = kc::AnimKind::EndCombat;
    if (!AnimHookBlocked(ac, &e)) o_animEndCombat(ac);
}
void hk_animPlayAction(void* ac, void* anim, float speedMult, float weight, bool stumble) {
    kc::AnimEvent e;
    e.kind = kc::AnimKind::Action;
    e.name = kenshi::AnimDataName(anim);
    e.a = speedMult;
    e.b = weight;
    e.flags = stumble ? 1 : 0;
    if (!AnimHookBlocked(ac, &e)) o_animPlayAction(ac, anim, speedMult, weight, stumble);
}
bool hk_animStopAction(void* ac) {
    kc::AnimEvent e;
    e.kind = kc::AnimKind::StopAction;
    return AnimHookBlocked(ac, &e) ? false : o_animStopAction(ac);
}
bool hk_animStopActionNamed(void* ac, const void* name) {
    kc::AnimEvent e;
    e.kind = kc::AnimKind::StopAction;
    if (name) kenshi::ReadStdString(name, e.name);
    return AnimHookBlocked(ac, &e) ? false : o_animStopActionNamed(ac, name);
}
void hk_animStartStumble(void* ac, void* anim) {
    kc::AnimEvent e;
    e.kind = kc::AnimKind::Stumble;
    e.name = kenshi::AnimDataName(anim);
    if (!AnimHookBlocked(ac, &e)) o_animStartStumble(ac, anim);
}
void hk_animEndStumble(void* ac) {
    kc::AnimEvent e;
    e.kind = kc::AnimKind::EndStumble;
    if (!AnimHookBlocked(ac, &e)) o_animEndStumble(ac);
}
// The game sets these every frame: only changes are reported.
void hk_animSetCombatMode(void* ac, bool on) {
    kenshi::Character* c = kenshi::AnimOwner(ac);
    kenshi::AnimModes m;
    kc::AnimEvent e;
    e.kind = kc::AnimKind::CombatMode;
    e.flags = on ? 1 : 0;
    const bool changed = !c || !kenshi::ReadAnimModes(c, m) || m.combat != on;
    if (!AnimHookBlocked(ac, changed ? &e : nullptr)) o_animSetCombatMode(ac, on);
}
void HookGuard(void* ac, bool on, bool legs) {
    kenshi::Character* c = kenshi::AnimOwner(ac);
    kenshi::AnimModes m;
    kc::AnimEvent e;
    e.kind = legs ? kc::AnimKind::GuardLegs : kc::AnimKind::GuardUpper;
    e.flags = on ? 1 : 0;
    const bool changed = !c || !kenshi::ReadAnimModes(c, m) || (legs ? m.guardLegs : m.guardUpper) != on;
    if (!AnimHookBlocked(ac, changed ? &e : nullptr)) (legs ? o_animGuardLegs : o_animGuardUpper)(ac, on);
}
void hk_animGuardLegs(void* ac, bool on) { HookGuard(ac, on, true); }
void hk_animGuardUpper(void* ac, bool on) { HookGuard(ac, on, false); }
void hk_animSetCarryMode(void* ac, bool carried, bool left, bool right) {
    kenshi::Character* c = kenshi::AnimOwner(ac);
    kenshi::AnimModes m;
    kc::AnimEvent e;
    e.kind = kc::AnimKind::Carry;
    e.flags = uint8_t((carried ? 1 : 0) | (left ? 2 : 0) | (right ? 4 : 0));
    const bool changed = !c || !kenshi::ReadAnimModes(c, m) || m.carried != carried || m.carryLeft != left || m.carryRight != right;
    if (!AnimHookBlocked(ac, changed ? &e : nullptr)) o_animSetCarryMode(ac, carried, left, right);
}
// Weapons drawn and put away follow the host too (otherwise a client sees the host's fighter
// swinging bare hands).
bool WeaponHookBlocked(void* chr, kc::AnimEvent* report) {
    kenshi::Character* c = kenshi::IsCharacter(chr) ? static_cast<kenshi::Character*>(chr) : nullptr;
    if (!c) return false;
    if (KenshiWorld::ClientActive()) return !g_animReplay && KenshiWorld::View()->replicated.count(c) > 0;
    if (KenshiWorld::View()->active)
        if (KenshiWorld* w = TheWorld()) w->NoteAnim(c, std::move(*report));
    return false;
}
bool hk_drawWeapon(void* chr, void* item, void* section) {
    kc::AnimEvent e;
    e.kind = kc::AnimKind::DrawWeapon;
    std::string sec;
    if (section) kenshi::ReadStdString(section, sec);
    e.name = kenshi::ItemTemplate(item) + "\t" + sec;
    return WeaponHookBlocked(chr, &e) ? false : o_drawWeapon(chr, item, section);
}
void hk_sheatheWeapon(void* chr) {
    kc::AnimEvent e;
    e.kind = kc::AnimKind::Sheathe;
    if (!WeaponHookBlocked(chr, &e)) o_sheatheWeapon(chr);
}
// A host-driven character whose animations we mirror does not pick its own: what the host's plays
// (created by KenshiWorld::ApplyAnimFrame, timed by the update hook) is all it plays.
void hk_animSelect(void* ac, float t) {
    if (KenshiWorld::ClientActive() && KenshiWorld::View()->anims.count(ac)) return;
    o_animSelect(ac, t);
}
// A host-driven character goes where the host's is, never where its own animations would carry it
// (lunges, steps back): both together made it jump.
void hk_trackAnimMove(void* mov, bool on) {
    if (on && KenshiWorld::ClientActive() && KenshiWorld::View()->facing.count(mov)) on = false;
    o_trackAnimMove(mov, on);
}
// What is on screen: each animation of a host-driven character plays at the host's time and
// weight; one the host does not play is silenced. Runs right before the game advances it.
std::atomic<uint64_t> g_animHookCalls{0}, g_animHookTargets{0}, g_animHookMatched{0}, g_animHookSilenced{0};
void hk_singleAnimUpdate(void* single, float masterTime, float frameTime, bool sounds) {
    g_animHookCalls.fetch_add(1, std::memory_order_relaxed);
    if (KenshiWorld::ClientActive()) {
        auto v = KenshiWorld::View();
        if (!v->anims.empty()) {
            auto it = v->anims.find(kenshi::SingleAnimOwner(single));
            std::string name;
            if (it != v->anims.end() && kenshi::SingleAnimName(single, name)) {
                g_animHookTargets.fetch_add(1, std::memory_order_relaxed);
                const auto& target = *it->second;
                const kc::AnimEntry* match = nullptr;
                for (const auto& e : target.anims)
                    if (e.anim == name) { match = &e; break; }
                if (match) {
                    g_animHookMatched.fetch_add(1, std::memory_order_relaxed);
                    const float late = float(NowSeconds() - target.sampledAt) * v->gameSpeed;
                    const float want = match->time + match->speed * late;
                    float mine = want;
                    kenshi::ReadSingleAnimTime(single, mine);
                    // keep our own smooth progress unless it drifted: jumping the time every frame jitters
                    const float t = kenshi::SyncedAnimTime(single, mine, want, match->looped, v->gameSpeed);
                    kenshi::WriteSingleAnim(single, t, match->speed, match->weight, match->desired);
                } else {
                    g_animHookSilenced.fetch_add(1, std::memory_order_relaxed);
                    float t = 0;
                    kenshi::WriteSingleAnim(single, t, 0.0f, 0.0f, 0.0f);
                }
            }
        }
    }
    o_singleAnimUpdate(single, masterTime, frameTime, sounds);
}
// Walking, a client's game turns each copy toward its own path (another way up the stairs of Okran's
// Fist: 25 of 33 walkers there faced backwards while the host's faced forwards, 11 October). Apply's
// FaceDirection ran before the game's movement update, which turned them back: the host's facing is
// put back right after it (fights: hk_combatMove).
using MoveUpdateFn = void (*)(void* mov, float dt);
MoveUpdateFn o_moveUpdate = nullptr;
// Host (3f, 11 October evening: nass4's squad and the enemies walked through walls in a fight far from
// the host's camera, the client in sync). CharMovement::update takes the full movement update
// (HavokCharacter::update: the path, and the navmesh's edges as walls) only for a character in view
// AND for a step under 0.5 s of game time (0x660A3D / 0x660A47); a longer step goes through the
// cut-down moveAlongPath (0x148AC0) in one go. hk_charUpdateView puts the characters near a client
// player in view and on the every-frame list, but a long frame on the host (a far zone loading, the
// host's own hitches) at x2/x3 is still a step of 0.5 s or more. Such a step is split here into
// pieces the full update takes, for those characters only. Counted for "movestats" and the host's
// "host perf" line (the in-game test tells which kind of step those fights had).
void HostNearMove(void* mov, kenshi::Character* c, float dt) {
    KenshiWorld* w = TheWorld();
    if (w && std::isfinite(dt)) {
        const int ms = int(std::min(dt, 600.0f) * 1000.0f);
        int seen = w->moveNearMaxStepMs.load(std::memory_order_relaxed);
        while (ms > seen && !w->moveNearMaxStepMs.compare_exchange_weak(seen, ms, std::memory_order_relaxed)) {}
    }
    if (!kenshi::InView(c)) {
        if (w) ++w->moveNearOutOfView;
        o_moveUpdate(mov, dt);
        return;
    }
    constexpr float kPiece = 0.4f;   // under kFullMoveMaxStep
    constexpr int kMaxPieces = 8;    // 3.2 s: beyond, a frozen game; the game's own step
    if (!(dt >= kenshi::off::kFullMoveMaxStep) || !(dt <= kPiece * kMaxPieces)) {
        if (w) ++(dt >= kenshi::off::kFullMoveMaxStep ? w->moveNearLongStep : w->moveNearFull);
        o_moveUpdate(mov, dt);
        return;
    }
    const int n = int(std::ceil(dt / kPiece));
    for (int i = 0; i < n; ++i) o_moveUpdate(mov, dt / float(n));
    if (w) ++w->moveNearSplit;
}
void hk_moveUpdate(void* mov, float dt) {
    if (mov && !KenshiWorld::ClientActive()) {
        auto v = KenshiWorld::View();
        if (!v->speedCap.empty())   // 0.3.6: "run at the same pace" for characters the game has no group for
            if (auto cap = v->speedCap.find(mov); cap != v->speedCap.end()) kenshi::WriteSpeedCapOf(mov, cap->second);
        if (v->active && v->remoteNear && !v->remoteNear->empty())
            if (kenshi::Character* c = kenshi::MovementOwner(mov); c && v->remoteNear->count(c)) {
                HostNearMove(mov, c, dt);
                return;
            }
    }
    o_moveUpdate(mov, dt);
    if (!mov || !KenshiWorld::ClientActive()) return;
    auto v = KenshiWorld::View();
    auto it = v->facing.find(mov);
    if (it == v->facing.end()) return;
    const kc::Vec3& want = it->second;
    if (want.x * want.x + want.z * want.z < 0.25f) return;
    kenshi::FaceMovement(mov, want);
    // the facing alone was not enough: the body's rotation (what is drawn) stayed on the client's
    // path, 160-180 degrees off (11 October): the host's rotation, written after the update
    if (auto o = v->orient.find(mov); o != v->orient.end()) kenshi::WriteRotation(static_cast<kenshi::Character*>(o->second.first), o->second.second);
}
// In a fight, a client's game turns each fighter toward its own idea of the target: the host's
// facing replaces it.
void hk_combatMove(void* mov, float ft, const float* pos, const float* dir, bool moving, float* repulsion, float* facingOut, bool defensive,
                   int state, float raceSpeedMult) {
    o_combatMove(mov, ft, pos, dir, moving, repulsion, facingOut, defensive, state, raceSpeedMult);
    if (!facingOut || !KenshiWorld::ClientActive()) return;
    auto v = KenshiWorld::View();
    auto it = v->facing.find(mov);
    if (it == v->facing.end()) return;
    facingOut[0] = it->second.x;
    facingOut[1] = it->second.y;
    facingOut[2] = it->second.z;
}
// Diagnostics: who stops the effects a client placed for the host.
void hk_effectStop(void* handler) {
    if (KenshiWorld::ClientActive() && !g_hostCall)
        if (KenshiWorld* w = TheWorld()) w->NoteEffectStop(handler, reinterpret_cast<uintptr_t>(_ReturnAddress()) - kenshi::Base());
    o_effectStop(handler);
}
// The game's crash reporter, called from the catch(...) around its main loop: a crash in the
// game's frame never reaches an unhandled-exception filter (the 20-minute soak's client crash was
// only logged at exit, 2.5 min later, with an unrelated stack). Report it here first.
void hk_writeCrashDump(void* exceptionPointers, const char* name) {
    ReportCrash(exceptionPointers, "game crash reporter");
    o_writeCrashDump(exceptionPointers, name);
}

void hk_seasonGetNewWeather(void* season) {
    if (KenshiWorld::ClientActive() && !g_hostCall) return;
    o_seasonGetNewWeather(season);
}

bool CallMoveOrderSEH(void* chr, const float* pos) {
    __try {
        o_moveOrder(chr, nullptr, nullptr, pos);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ---- lot E: buildings. Build mode builds its placed previews through <PreviewGroup>::
// createBuildings, which calls the factory once per building with the final values: a client builds
// nothing (the host builds it, then everyone); the host's own placements are noted for everyone.
// Buying and dismantling confirmed by a client are asked of the host; clients never build nor
// dismantle by themselves (the host's progress is imposed).
thread_local int g_buildCapture = 0;   // >0 inside build mode's createBuildings (not our own calls)
using CreateFromPreviewsFn = void (*)(void* group);
CreateFromPreviewsFn o_createFromPreviews = nullptr;
void hk_createFromPreviews(void* group) {
    if (g_hostCall || !KenshiWorld::View()->active) return o_createFromPreviews(group);
    ++g_buildCapture;
    o_createFromPreviews(group);
    --g_buildCapture;
}
using CreateBuildingFn = void* (*)(void* factory, void* data, const float* pos, void* town, void* faction, const float* rot, void* cb, void* layout,
                                   void* doorOf, void* save, void* indoors, bool invisible, bool completed, bool foliage, int floor, bool outside);
CreateBuildingFn o_createBuilding = nullptr;
// createBuilding nests a createBuilding for each upper floor of a building (a cabin's roof, a two-storey
// house's floor: 4092 / 4093-TwoStorey.mod). Only the outermost call is a placement: the floors come
// with it on every machine. Captured too, the roof went to the clients as a building of its own, built
// on top of the cabin's own (which the floor view hides): the client stayed under a roof it never hid
// (11 October).
thread_local int g_createDepth = 0;
void* hk_createBuilding(void* factory, void* data, const float* pos, void* town, void* faction, const float* rot, void* cb, void* layout,
                        void* doorOf, void* save, void* indoors, bool invisible, bool completed, bool foliage, int floor, bool outside) {
    KenshiWorld* w = TheWorld();
    if (g_buildCapture <= 0 || g_hostCall || g_createDepth > 0 || !w || !data || !pos || !rot) {
        ++g_createDepth;
        void* b = o_createBuilding(factory, data, pos, town, faction, rot, cb, layout, doorOf, save, indoors, invisible, completed, foliage, floor, outside);
        --g_createDepth;
        return b;
    }
    KenshiWorld::BuildArgs a;
    a.data = data;
    a.pos = {pos[0], pos[1], pos[2]};
    a.rot = {rot[0], rot[1], rot[2], rot[3]};
    a.town = town;
    a.callback = cb;
    a.layout = layout;
    a.indoors = indoors;
    a.floor = floor;
    a.outside = outside;
    if (KenshiWorld::ClientActive()) {   // the host builds it (build mode copes with nothing built)
        w->NoteBuildCapture(a, nullptr);
        return nullptr;
    }
    ++g_createDepth;   // its floors, created inside this call, are not placements of their own
    void* b = o_createBuilding(factory, data, pos, town, faction, rot, cb, layout, doorOf, save, indoors, invisible, completed, foliage, floor, outside);
    --g_createDepth;
    if (b) w->NoteBuildCapture(a, b);
    return b;
}
using BuildingAnswerFn = void (*)(void* building, int answer);
BuildingAnswerFn o_buyMe = nullptr;
BuildingAnswerFn o_confirmDismantle = nullptr;
void hk_buyMe(void* building, int answer) {
    auto v = KenshiWorld::View();
    KenshiWorld* w = TheWorld();
    if (g_hostCall || !v->active || !w) return o_buyMe(building, answer);
    if (v->client) {
        if (answer == 2) w->NoteLocalBuildAction(building, kc::BuildActionKind::Buy, answer);
        return;
    }
    o_buyMe(building, answer);
    if (answer == 2) w->NoteHostBought(building);
}
void hk_confirmDismantle(void* building, int answer) {
    auto v = KenshiWorld::View();
    KenshiWorld* w = TheWorld();
    if (g_hostCall || !v->active || !w) return o_confirmDismantle(building, answer);
    // 0.3.15: the host's own "yes" goes through the session as a client's does (Session::HostBuildings follows
    // the building before the game destroys it, so that every client is told it is gone)
    if (answer == 2 && w->NoteLocalBuildAction(building, kc::BuildActionKind::Dismantle, answer)) return;
    if (!v->client) o_confirmDismantle(building, answer);
}
// 0.3.7: the UPGRADE button of a building's panel (a MyGUI delegate on a virtual member: the thunks
// `mov rax,[rcx]; jmp [rax+258h]` / `[rax+260h]` call the Building's vtable slots 0x258 / 0x260).
// 0.3.8: no longer a hook on those thunks: shared by every class with such a delegate, any call of
// theirs went through our C++ (arguments past the second, float registers, a struct return not kept).
// The base Building's vtable entries are swapped for these instead: only a Building's upgrade comes
// here (see KenshiWorld::NoteUiUpgrade); the game's own direct calls (0xDEF25, 0xDF035, 0x2A5ECA) do not.
using UpgradeFn = void (*)(void* self, void* widget);
constexpr uintptr_t kBuildingVtable = 0x16EA4A8, kUpgradeEntryA = 0x27EDA, kUpgradeEntryB = 0x1D791;
// 0.3.10 (06/11 session: rob1 could not upgrade a farm, and the host's farm upgrade never reached the
// clients): two classes have upgrade entries of their own, which call the base ones directly and then
// fix their own state. FarmBuilding (vtable 0x1689948): A 0x36C1E -> 0xDEF10, B 0x1967D -> 0xDF020
// (the plants' growth rescaled to the new plot count). WallBuilding (0x16EDFC8): A 0x26C97 -> 0x2A5E20.
// Their vtables are patched too; the class's own entry is what runs (here, on the host, on each client).
constexpr uintptr_t kKnownUpgradeA[] = {kUpgradeEntryA, 0x36C1E, 0x26C97};
constexpr uintptr_t kKnownUpgradeB[] = {kUpgradeEntryB, 0x1967D};
bool IsKnownUpgrade(uintptr_t rva, int variant) {
    if (variant == 2) return std::find(std::begin(kKnownUpgradeB), std::end(kKnownUpgradeB), rva) != std::end(kKnownUpgradeB);
    return std::find(std::begin(kKnownUpgradeA), std::end(kKnownUpgradeA), rva) != std::end(kKnownUpgradeA);
}
struct UpgradeOriginals {
    uintptr_t a = 0, b = 0;   // RVAs of the game's entries this vtable held
};
std::unordered_map<uintptr_t, UpgradeOriginals> g_upgradeOriginals;   // vtable RVA -> its own entries
// The game's own upgrade entry for this object's class (an RVA turned into an address), the base one
// when its vtable is not one we patched.
uintptr_t OriginalUpgrade(const void* self, int variant) {
    uintptr_t vt = 0;
    if (self && kenshi::ReadRaw(self, 0, &vt, sizeof(vt)) && vt) {
        auto it = g_upgradeOriginals.find(vt - kenshi::Addr(0));
        if (it != g_upgradeOriginals.end()) return kenshi::Addr(variant == 2 ? it->second.b : it->second.a);
    }
    return kenshi::Addr(variant == 2 ? kUpgradeEntryB : kUpgradeEntryA);
}
void hk_upgradeA(void* self, void* widget) {
    KenshiWorld* w = TheWorld();
    if (!g_hostCall && KenshiWorld::View()->active && w && self && w->NoteUiUpgrade(self, 1)) return;
    reinterpret_cast<UpgradeFn>(OriginalUpgrade(self, 1))(self, widget);
}
void hk_upgradeB(void* self, void* widget) {
    KenshiWorld* w = TheWorld();
    if (!g_hostCall && KenshiWorld::View()->active && w && self && w->NoteUiUpgrade(self, 2)) return;
    reinterpret_cast<UpgradeFn>(OriginalUpgrade(self, 2))(self, widget);
}
bool g_upgradeSlotsPatched = false;
// write `to` over the vtable entry when it holds `from` (the vtable is in .rdata: read-only)
bool SwapVtableEntry(uintptr_t slotRva, uintptr_t from, uintptr_t to) {
    auto* at = reinterpret_cast<uintptr_t*>(kenshi::Addr(slotRva));
    if (*at != from) return false;
    DWORD old = 0;
    if (!VirtualProtect(at, sizeof(uintptr_t), PAGE_READWRITE, &old)) return false;
    *at = to;
    VirtualProtect(at, sizeof(uintptr_t), old, &old);
    return true;
}
// 0.3.9: every class deriving from Building without its own upgrade (a well, a farm...) has its own vtable
// holding the same two entries: all of them are patched, found in the game's .rdata (slot 0x258 = entry A
// and slot 0x260 = entry B side by side). Only the base vtable was in 0.3.8: a client's upgrade of a well
// ran alone on its copy and never reached the host.
std::vector<uintptr_t> g_upgradeVtables;   // RVA of each vtable patched
void FindUpgradeVtables() {
    g_upgradeVtables.clear();
    g_upgradeOriginals.clear();
    const uintptr_t base = kenshi::Addr(0);
    auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s) {
        if (memcmp(s->Name, ".rdata", 6) != 0) continue;
        const uintptr_t lo = base + s->VirtualAddress, hi = lo + s->Misc.VirtualSize;
        for (uintptr_t p = lo; p + 0x268 <= hi; p += 8) {
            const uintptr_t a = *reinterpret_cast<const uintptr_t*>(p + 0x258), b = *reinterpret_cast<const uintptr_t*>(p + 0x260);
            if (a < base || b < base || !IsKnownUpgrade(a - base, 1) || !IsKnownUpgrade(b - base, 2)) continue;
            g_upgradeVtables.push_back(p - base);
            g_upgradeOriginals[p - base] = {a - base, b - base};
        }
    }
    if (std::find(g_upgradeVtables.begin(), g_upgradeVtables.end(), kBuildingVtable) == g_upgradeVtables.end()) {
        g_upgradeVtables.push_back(kBuildingVtable);
        g_upgradeOriginals[kBuildingVtable] = {kUpgradeEntryA, kUpgradeEntryB};
    }
}
void PatchUpgradeSlots(bool on) {
    if (on == g_upgradeSlotsPatched) return;
    const uintptr_t ha = reinterpret_cast<uintptr_t>(&hk_upgradeA), hb = reinterpret_cast<uintptr_t>(&hk_upgradeB);
    if (on) FindUpgradeVtables();
    int patched = 0, own = 0;
    for (uintptr_t vt : g_upgradeVtables) {
        const UpgradeOriginals& o = g_upgradeOriginals[vt];
        const uintptr_t a = kenshi::Addr(o.a), b = kenshi::Addr(o.b);
        if (on) {
            const bool okA = SwapVtableEntry(vt + 0x258, a, ha);
            const bool okB = SwapVtableEntry(vt + 0x260, b, hb);
            if (okA && okB) {
                ++patched;
                if (o.a != kUpgradeEntryA || o.b != kUpgradeEntryB) ++own;
            }
        } else {
            SwapVtableEntry(vt + 0x258, ha, a);
            SwapVtableEntry(vt + 0x260, hb, b);
        }
    }
    g_upgradeSlotsPatched = on;
    if (on) {
        if (patched) Log("upgrade: UPGRADE goes through the mod on %d building vtables (%d with an upgrade of their own: farms, walls)", patched, own);
        else Log("upgrade: no building vtable holds the game's upgrade entries: UPGRADE left to the game");
    }
}
// 0.3.14: the PAUSE CONSTRUCTION button of a site's panel (a MyGUI delegate on Building vt 0x2A8, one entry
// for every building class: 0x546F40 only flips ConstructionState +1). A client's click flipped its own copy
// alone, the host's workers went on building: it is asked of the host instead (KenshiWorld::NoteUiPause).
using TogglePauseFn = void (*)(void* building, void* widget);
TogglePauseFn o_togglePause = nullptr;
void hk_togglePause(void* building, void* widget) {
    KenshiWorld* w = TheWorld();
    if (!g_hostCall && KenshiWorld::View()->active && w && building && w->NoteUiPause(building)) return;
    o_togglePause(building, widget);
}
using BuildProgressFn = void (*)(void* building, float amount);
BuildProgressFn o_addConstruction = nullptr;
void hk_addConstruction(void* building, float amount) {
    // A client refused all of it once, so a town only it had loaded stayed in red sticks: the game
    // raises a town's buildings this way when its zone loads. Only the players' own wait for the host.
    if (KenshiWorld::ClientActive() && !g_hostCall && KenshiWorld::IsPlayerBuilding(building)) return;
    o_addConstruction(building, amount);
}
using DismantleProgressFn = bool (*)(void* building, float amount);
DismantleProgressFn o_addDismantle = nullptr;
bool hk_addDismantle(void* building, float amount) {
    if (KenshiWorld::ClientActive() && !g_hostCall) return false;
    return o_addDismantle(building, amount);
}
using WorldDestroyFn = bool (*)(void* world, void* obj, bool justUnloaded, const char* info);
WorldDestroyFn o_worldDestroy = nullptr;
bool hk_worldDestroy(void* world, void* obj, bool justUnloaded, const char* info) {
    // A trade or loot window showing this character keeps its address (ShopTrader+0xC0): its next
    // refresh called getMoney on the freed merchant (12 October, client crash at kenshi_x64+0x95484b
    // selling worn trousers to a stand-in merchant replaced while the window was open). Closed first,
    // whoever destroys it (the mod, the game, a zone unloading).
    if (obj && kenshi::IsCharacter(obj) && kenshi::InventoryWindowShows(obj)) {
        kenshi::CloseInventoryWindows();
        Log("closed the inventory windows: the character they show is being destroyed%s", justUnloaded ? " (zone unloaded)" : "");
    }
    if (!justUnloaded && obj)
        if (KenshiWorld* w = TheWorld()) w->NoteObjectDestroyed(obj);
    // why a character left our game (a client's stand-in found gone says it: its zone unloaded here?),
    // and its address is dropped from everything of ours that holds it (KenshiWorld::PurgeDestroyed)
    if (obj && KenshiWorld::View()->active && kenshi::IsCharacter(obj))
        if (KenshiWorld* w = TheWorld()) w->NoteCharacterDestroyed(obj, justUnloaded, info);
    return o_worldDestroy(world, obj, justUnloaded, info);
}

// A client in a session never saves: its world is the host's, and a save (quick save, the save
// menu, an autosave) would write it over one of the player's own save slots. Refused.
using SaveFn = void (*)(void* sm, void* name, bool autosave);
SaveFn o_saveManagerSave = nullptr;
void hk_saveManagerSave(void* sm, void* name, bool autosave) {
    if (KenshiWorld::ClientActive()) {
        Log("client: the game's %s refused (the world is the host's: it must not overwrite a save of this player)", autosave ? "autosave" : "save");
        return;
    }
    // player statistics (0.3.5): saved under another name, the world takes its statistics along
    std::string saveName;
    if (!autosave && name && kenshi::ReadStdString(name, saveName))
        if (KenshiWorld* w = TheWorld()) w->NoteHostSave(saveName);
    o_saveManagerSave(sm, name, autosave);
}

struct HookDef {
    kenshi::Fn fn;
    void* detour;
    void** original;
};

std::vector<void*> g_installed;

} // namespace

void RunTick(bool live) {
    if (!g_tick) return;
    const DWORD tid = GetCurrentThreadId();
    std::atomic<DWORD>& seen = live ? g_liveThread : g_menuThread;
    if (seen.exchange(tid) != tid) Log("%s tick runs on thread %lu", live ? "main-loop" : "frame-listener", tid);
    std::unique_lock<std::mutex> lk(g_tickMutex, std::try_to_lock);
    if (!lk.owns_lock()) return;   // another tick is running (other thread, or re-entered by the game)
    TickSEH(live);
}

double LastLiveTick() { return g_lastLiveTick.load(); }

std::string AnimHookStats() {
    char b[160];
    snprintf(b, sizeof(b), "calls=%llu targets=%llu matched=%llu silenced=%llu", (unsigned long long)g_animHookCalls.load(),
             (unsigned long long)g_animHookTargets.load(), (unsigned long long)g_animHookMatched.load(), (unsigned long long)g_animHookSilenced.load());
    return b;
}

bool InHostCall() { return g_hostCall > 0; }

kc::ScopeCounts MarkCallScopes() { return kc::ScopeCounts{g_hostCall, g_animReplay}; }
int RepairCallScopes(const kc::ScopeCounts& mark, const char* where) {
    kc::ScopeCounts live{g_hostCall, g_animReplay};
    if (live.host == mark.host && live.anim == mark.anim) return 0;
    const int before = live.host;
    const int leaked = kc::RepairScopeCounts(live, mark);
    g_hostCall = live.host;
    g_animReplay = live.anim;
    static int reported = 0;
    if (reported++ < 20)
        Log("%s: %d KenshiCoop call scope(s) left open by a caught exception (count %d, should be %d): put back, or this game "
            "would run every order itself",
            where, leaked, before, mark.host);
    return leaked;
}

HostCallScope::HostCallScope() { ++g_hostCall; }
// never below zero: a repair (RepairCallScopes) may have closed this scope already
HostCallScope::~HostCallScope() { if (g_hostCall > 0) --g_hostCall; }
NoEditorScope::NoEditorScope() { ++g_noEditor; }
NoEditorScope::~NoEditorScope() { if (g_noEditor > 0) --g_noEditor; }
int EditorsSkipped() { return g_editorsSkipped; }
AnimReplayScope::AnimReplayScope() { ++g_animReplay; ++g_hostCall; }
AnimReplayScope::~AnimReplayScope() {
    if (g_animReplay > 0) --g_animReplay;
    if (g_hostCall > 0) --g_hostCall;
}

namespace {
bool SaySeh(void* d, const void* gs) {
    __try {
        o_say(d, gs, nullptr);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool ReplyClickedSeh(void* d, int index) {
    __try {
        o_replyClicked(d, index);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
} // namespace

bool ReplaySay(kenshi::Character* c, const std::string& text, bool shout) {
    void* d = kenshi::CharacterDialogue(c);
    if (!d || !o_say) return false;
    alignas(8) uint8_t gs[0x28];
    kenshi::GameStringView(text, gs);
    kenshi::SetDialogueShouting(d, shout);
    CallScopeGuard scopeRepair("dialogue");
    HostCallScope scope;
    return SaySeh(d, gs);
}

bool CallReplyClicked(void* dialogue, int index) {
    if (!kenshi::DialogueOwner(dialogue)) return false;
    if (!o_replyClicked) o_replyClicked = reinterpret_cast<ReplyClickedFn>(kenshi::FnAddr(kenshi::FnDialogueReplyClicked));
    CallScopeGuard scopeRepair("dialogue");
    HostCallScope scope;
    return ReplyClickedSeh(dialogue, index);
}

namespace {
// The game's own "order the selected characters" functions, with only that character selected: the
// order goes through every check and special case the game has (carrying, beds, shops, speed groups).
bool CallTaskSeh(void* pi, const kc::Command& cmd, void* subject, void* building, const float* loc, const void* hand) {
    const kc::ScopeCounts mark = MarkCallScopes();
    __try {
        switch (cmd.via) {
        case kc::TaskVia::AddOrder: o_addOrder(pi, building, cmd.task, subject, cmd.shift, cmd.add, loc); break;
        case kc::TaskVia::NewTask: o_newTask(pi, cmd.task, hand, building, loc, cmd.add); break;
        case kc::TaskVia::TaskNearest: o_addTaskNearest(pi, building, cmd.task, subject, cmd.shift, loc, cmd.add); break;
        case kc::TaskVia::AddJob: o_addJob(pi, cmd.task, subject, cmd.shift, cmd.add, loc); break;
        case kc::TaskVia::SetOrder: o_setOrder(pi, cmd.task); break;
        default: return false;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        RepairCallScopes(mark, "a client's order");
        return false;
    }
}
} // namespace

// Host: a client's order, given to that character alone; the host player's selection, squad bar and
// details panel are left exactly as they were.
namespace {
std::atomic<int> g_actorLeaks{0};
}
int ActorLeaks() { return g_actorLeaks.load(); }

bool RunPlayerTask(kenshi::Character* c, const kc::Command& cmd, void* subject, void* building, std::string* refused) {
    void* pi = kenshi::Player();
    if (!pi || !kenshi::IsCharacter(c)) return false;
    if (cmd.via == kc::TaskVia::RemovePermajob || cmd.via == kc::TaskVia::MovePermajob || cmd.via == kc::TaskVia::RemoveJob) {
        // the Tâches panel: on that character itself. The slot the client saw, if it holds that job
        // here, else the first job of that kind.
        HostCallScope scope;
        if (cmd.via == kc::TaskVia::RemoveJob) return kenshi::RemoveJobKind(c, cmd.task);
        const int hint = int(cmd.pos.x);
        int slot = kenshi::PermajobType(c, hint) == cmd.task ? hint : -1;
        for (int i = 0, n = kenshi::PermajobCount(c); slot < 0 && i < n; ++i)
            if (kenshi::PermajobType(c, i) == cmd.task) slot = i;
        if (slot < 0) return false;
        if (cmd.via == kc::TaskVia::RemovePermajob) return kenshi::RemovePermajob(c, slot);
        const int last = kenshi::PermajobCount(c) - 1;
        const int to = cmd.pos.y < 0.0f ? last : std::min(int(cmd.pos.y), last);   // -1: the game's "to the end"
        if (to == slot) return true;   // already there (the client's list was behind the host's)
        return kenshi::MovePermajob(c, slot, to);
    }
    if (cmd.via == kc::TaskVia::SetOrder) {
        // the squad bar's toggles, set on the character itself: the game's selection function
        // decides from the host's own toggle buttons, not from that character
        HostCallScope scope;
        const int order = cmd.task;
        // shift: the client sent the value it wants (add); older clients: a toggle
        const bool on = cmd.shift ? cmd.add : order > 10 ? !kenshi::GetStandingOrder(c, order) : true;
        kenshi::SetStandingOrder(c, order, on);
        return true;
    }
    const float loc[3] = {cmd.pos.x, cmd.pos.y, cmd.pos.z};
    alignas(8) uint8_t hand[kenshi::off::HandSize];
    kc::Handle target = cmd.subject;
    if (subject) kenshi::ObjectHandle(subject, target);   // found by kind and place: its handle here
    kenshi::MakeHand(target, hand);
    // a witness: the host player's own selected characters get nothing from it (checked after)
    struct Watch { kenshi::Character* c; size_t tasks; int jobs; };
    std::vector<Watch> watch;
    {
        std::vector<kc::Handle> sel;
        kenshi::SelectedHandles(sel);
        for (const auto& h : sel)
            if (kenshi::Character* o = kenshi::Resolve(h); o && o != c) watch.push_back({o, kenshi::LocalTaskCount(o), kenshi::PermajobCount(o)});
    }
    bool ok = false;
    std::string why;
    const bool exact = kenshi::WithSelection(std::vector<kenshi::Character*>{c}, [&] {
        HostCallScope scope;
        // newPlayerTaskSelectedCharacters reads the Shift key itself (a permanent job when held): the
        // client's Shift, never the host player's own key (0.3.3: a client's order became a permanent
        // job only when the host happened to hold Shift). Put back right after.
        if (cmd.via == kc::TaskVia::NewTask) {
            kenshi::ScopedShift withClientShift(cmd.shift);
            ok = CallTaskSeh(pi, cmd, subject, building, loc, hand);
        } else {
            ok = CallTaskSeh(pi, cmd, subject, building, loc, hand);
        }
    }, &why);
    if (!exact) {
        Log("refused: client task %d (via %d) not run: the selection could not be made exactly its actor (%s); nothing else got it", cmd.task,
            int(cmd.via), why.c_str());
        if (refused) *refused = "Action refusée : ton personnage n'a pas pu recevoir cet ordre seul chez l'hôte (rien n'a été fait).";
        return false;
    }
    if (!why.empty()) Log("client task %d: %s", cmd.task, why.c_str());
    for (const auto& w : watch)
        if (kenshi::LocalTaskCount(w.c) > w.tasks || kenshi::PermajobCount(w.c) > w.jobs) {
            g_actorLeaks.fetch_add(1);
            Log("SAFETY: a character of the host's selection got a task from a client's order (task %d, via %d)", cmd.task, int(cmd.via));
        }
    return ok;
}

bool LastMoveOrderPoint(kc::Vec3& out) {
    if (!g_haveMovePoint) return false;
    out = {g_movePoint[0], g_movePoint[1], g_movePoint[2]};
    return true;
}

void ForgetMoveOrderPoint() { g_haveMovePoint = false; }

bool CallPlayerMoveOrder(kenshi::Character* c, const kc::Vec3& pos) {
    if (!o_moveOrder || !kenshi::IsCharacter(c)) return false;
    const float p[3] = {pos.x, pos.y, pos.z};
    HostCallScope scope;
    return CallMoveOrderSEH(c, p);
}

// ---- lot A: doors (plugin/doors.cpp)
namespace doorhooks {
bool hk_open(void*);
bool hk_close(void*);
void hk_lock(void*);
void hk_unlock(void*);
void hk_openButton(void*, void*);
void hk_lockButton(void*, void*);
extern bool (*o_open)(void*);
extern bool (*o_close)(void*);
extern void (*o_lock)(void*);
extern void (*o_unlock)(void*);
extern void (*o_openButton)(void*, void*);
extern void (*o_lockButton)(void*, void*);
} // namespace doorhooks
// ---- end lot A
// ---- animal shops and prospecting (plugin/shops.cpp)
namespace shophooks {
void* hk_animalCtor(void*, kenshi::Character*, kenshi::Character*, void*, int);
bool hk_animalConfirm(void*);
void hk_tradeWindowShow(void*, bool);
void hk_prospectButton(void*, void*);
extern void* (*o_animalCtor)(void*, kenshi::Character*, kenshi::Character*, void*, int);
extern bool (*o_animalConfirm)(void*);
extern void (*o_tradeWindowShow)(void*, bool);
extern void (*o_prospectButton)(void*, void*);
void* hk_slaveBuyCtor(void*, kenshi::Character*, kenshi::Character*, void*, int);   // 0.3.5 lot 5: slave shops
void* hk_slaveSellCtor(void*, kenshi::Character*, kenshi::Character*, void*, int);
bool hk_slaveBuyConfirm(void*);
bool hk_slaveSellConfirm(void*);
extern void* (*o_slaveBuyCtor)(void*, kenshi::Character*, kenshi::Character*, void*, int);
extern void* (*o_slaveSellCtor)(void*, kenshi::Character*, kenshi::Character*, void*, int);
extern bool (*o_slaveBuyConfirm)(void*);
extern bool (*o_slaveSellConfirm)(void*);
} // namespace shophooks
// ---- 0.3.5 lot 5: progress bars of timed tasks, jobs removed (plugin/actions.cpp)
namespace actionhooks {
void hk_progressAdd(void*, void*, float);
void hk_progressSet(void*, void*, float);
extern void (*o_progressAdd)(void*, void*, float);
extern void (*o_progressSet)(void*, void*, float);
} // namespace actionhooks
// ---- workshop (plugin/workshop.cpp)
namespace workshophooks {
bool hk_start(void*, void*);
void hk_stop(void*, void*);
bool hk_pay(void*, void*);
void hk_progress(void*, float);
bool hk_learn(void*);
void* hk_addCraft(void*, void*, void*, float, const int*);
void hk_removeCraft(void*, int);
void hk_queueAdd(void*, void*);
void hk_queueRemove(void*, void*);
void hk_queueRemoved(void*, int, void*);
void hk_queueRepeat(void*, void*);
void hk_grid(void*);
void hk_power(void*, void*);
void hk_batt(void*, void*);
extern bool (*o_start)(void*, void*);
extern void (*o_stop)(void*, void*);
extern bool (*o_pay)(void*, void*);
extern void (*o_progress)(void*, float);
extern bool (*o_learn)(void*);
extern void* (*o_addCraft)(void*, void*, void*, float, const int*);
extern void (*o_removeCraft)(void*, int);
extern void (*o_queueAdd)(void*, void*);
extern void (*o_queueRemove)(void*, void*);
extern void (*o_queueRemoved)(void*, int, void*);
extern void (*o_queueRepeat)(void*, void*);
extern void (*o_grid)(void*);
extern void (*o_power)(void*, void*);
extern void (*o_batt)(void*, void*);
} // namespace workshophooks

// 0.3.13 (audit 07/11, the host's crash at every game exit, 22:27:58 and 22:34:44: tier0_s64.dll_unloaded
// +0xc387, crashhandler64.dll_unloaded +0x468d): Kenshi never calls dllStopPlugin; its WinMain ends with
// SteamAPI_Shutdown, which unloads Steam's DLLs while the mod's relay thread still polls Steam P2P. The
// export is detoured: the mod's own threads stop first (exit cleanup, set by main.cpp), then Steam.
namespace {
using SteamShutdownFn = void (*)();
SteamShutdownFn o_steamShutdown = nullptr;
void (*g_exitCleanup)() = nullptr;
std::atomic<bool> g_exitDone{false};
void ExitCleanupSeh() {
    __try { g_exitCleanup(); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
void hk_steamShutdown() {
    ExitCleanupNow();
    o_steamShutdown();
    // Its only call site is the very end of WinMain (0x74559D, after the app object's deletion): nothing is
    // left but the CRT's exit, whose static destructors crashed on their own (07/11 test, a client closed
    // normally: kenshi_x64+0x6C7F8 reading [0+0xF8] 0.2 s after the mod's threads stopped). The process ends
    // here instead, as "Quitter le jeu" does: saves are written when made, Steam is already shut down.
    Log("exit: Steam shut down: the process ends here");
    LogClose();
    TerminateProcess(GetCurrentProcess(), 0);
}
} // namespace

void SetExitCleanup(void (*fn)()) { g_exitCleanup = fn; }
void ExitCleanupNow() {
    if (g_exitDone.exchange(true)) return;
    if (g_exitCleanup) ExitCleanupSeh();
}

bool InstallHooks(TickFn tick, std::string* err) {
    g_tick = tick;
    const HookDef defs[] = {
        {kenshi::FnMainLoop, reinterpret_cast<void*>(&hk_mainLoop), reinterpret_cast<void**>(&o_mainLoop)},
        {kenshi::FnPlayerMove, reinterpret_cast<void*>(&hk_playerMove), reinterpret_cast<void**>(&o_playerMove)},
        {kenshi::FnAddOrderSelected, reinterpret_cast<void*>(&hk_addOrder), reinterpret_cast<void**>(&o_addOrder)},
        {kenshi::FnAddTaskNearest, reinterpret_cast<void*>(&hk_addTaskNearest), reinterpret_cast<void**>(&o_addTaskNearest)},
        {kenshi::FnAddJobSelected, reinterpret_cast<void*>(&hk_addJob), reinterpret_cast<void**>(&o_addJob)},
        {kenshi::FnNewPlayerTaskSelected, reinterpret_cast<void*>(&hk_newTask), reinterpret_cast<void**>(&o_newTask)},
        {kenshi::FnSetOrderSelected, reinterpret_cast<void*>(&hk_setOrder), reinterpret_cast<void**>(&o_setOrder)},
        {kenshi::FnStopCharactersMovement, reinterpret_cast<void*>(&hk_stopMove), reinterpret_cast<void**>(&o_stopMove)},
        {kenshi::FnPlayerMoveOrderDefault, reinterpret_cast<void*>(&hk_moveOrder), reinterpret_cast<void**>(&o_moveOrder)},
        {kenshi::FnAIUpdate4Frame, reinterpret_cast<void*>(&hk_aiUpdate4), reinterpret_cast<void**>(&o_aiUpdate4)},
        {kenshi::FnAIPeriodicUpdate, reinterpret_cast<void*>(&hk_aiPeriodic), reinterpret_cast<void**>(&o_aiPeriodic)},
        {kenshi::FnMedApplyDamage, reinterpret_cast<void*>(&hk_medDamage), reinterpret_cast<void**>(&o_medDamage)},
        {kenshi::FnMedKnockout, reinterpret_cast<void*>(&hk_medKnockout), reinterpret_cast<void**>(&o_medKnockout)},
        {kenshi::FnDeclareDead, reinterpret_cast<void*>(&hk_declareDead), reinterpret_cast<void**>(&o_declareDead)},
        {kenshi::FnReassessCollapse, reinterpret_cast<void*>(&hk_collapse), reinterpret_cast<void**>(&o_collapse)},
        {kenshi::FnPickupItem, reinterpret_cast<void*>(&hk_pickup), reinterpret_cast<void**>(&o_pickup)},
        {kenshi::FnIncreaseStat, reinterpret_cast<void*>(&hk_increaseStat), reinterpret_cast<void**>(&o_increaseStat)},
        {kenshi::FnSquadAddCharacterAt, reinterpret_cast<void*>(&hk_addAt), reinterpret_cast<void**>(&o_addAt)},
        {kenshi::FnSquadSwapCharacters, reinterpret_cast<void*>(&hk_swap), reinterpret_cast<void**>(&o_swap)},
        {kenshi::FnCloseCharacterEditor, reinterpret_cast<void*>(&hk_closeEditor), reinterpret_cast<void**>(&o_closeEditor)},
        {kenshi::FnShowCharacterEditor, reinterpret_cast<void*>(&hk_showEditor), reinterpret_cast<void**>(&o_showEditor)},   // 0.3.4
        {kenshi::FnSetStandingOrder, reinterpret_cast<void*>(&hk_standing), reinterpret_cast<void**>(&o_standing)},
        {kenshi::FnPickupCharacter, reinterpret_cast<void*>(&hk_pickChar), reinterpret_cast<void**>(&o_pickChar)},
        {kenshi::FnShowTradeWindow, reinterpret_cast<void*>(&hk_showTrade), reinterpret_cast<void**>(&o_showTrade)},
        {kenshi::FnShowInventoryBuilding, reinterpret_cast<void*>(&hk_showInvBuilding), reinterpret_cast<void**>(&o_showInvBuilding)},
        {kenshi::FnRecruit, reinterpret_cast<void*>(&hk_recruit), reinterpret_cast<void**>(&o_recruit)},
        {kenshi::FnCharacterCursor, reinterpret_cast<void*>(&hk_charCursor), reinterpret_cast<void**>(&o_charCursor)},   // 0.3.4
        {kenshi::FnBuildingCursor, reinterpret_cast<void*>(&hk_buildingCursor), reinterpret_cast<void**>(&o_buildingCursor)},   // 23/10
        {kenshi::FnGroupSpeed, reinterpret_cast<void*>(&hk_groupSpeed), reinterpret_cast<void**>(&o_groupSpeed)},   // 26/10
        // ---- fix G5
        {kenshi::FnCharRemovePermajob, reinterpret_cast<void*>(&hk_removePermajob), reinterpret_cast<void**>(&o_removePermajob)},
        {kenshi::FnCharMovePermajob, reinterpret_cast<void*>(&hk_movePermajob), reinterpret_cast<void**>(&o_movePermajob)},
        {kenshi::FnCharRemoveJob, reinterpret_cast<void*>(&hk_removeJob), reinterpret_cast<void**>(&o_removeJob)},
        // ---- lot D: prisons
        {kenshi::FnSetPrisonMode, reinterpret_cast<void*>(&hk_prisonMode), reinterpret_cast<void**>(&o_prisonMode)},
        {kenshi::FnSetChainedMode, reinterpret_cast<void*>(&hk_chainedMode), reinterpret_cast<void**>(&o_chainedMode)},
        {kenshi::FnSetSlaveState, reinterpret_cast<void*>(&hk_slaveState), reinterpret_cast<void**>(&o_slaveState)},
        {kenshi::FnDialogueSay, reinterpret_cast<void*>(&hk_say), reinterpret_cast<void**>(&o_say)},
        {kenshi::FnDialogueSetInDialog, reinterpret_cast<void*>(&hk_setInDialog), reinterpret_cast<void**>(&o_setInDialog)},
        {kenshi::FnBuildModeActivate, reinterpret_cast<void*>(&hk_buildActivate), reinterpret_cast<void**>(&o_buildActivate)},
        {kenshi::FnDialogueSetResponses, reinterpret_cast<void*>(&hk_setResponses), reinterpret_cast<void**>(&o_setResponses)},
        {kenshi::FnDialogueSetReplyText, reinterpret_cast<void*>(&hk_setReplyText), reinterpret_cast<void**>(&o_setReplyText)},
        {kenshi::FnDialogueSendEvent, reinterpret_cast<void*>(&hk_sendEvent), reinterpret_cast<void**>(&o_sendEvent)},
        {kenshi::FnDialogueSendEventOverride, reinterpret_cast<void*>(&hk_sendEventOverride), reinterpret_cast<void**>(&o_sendEventOverride)},
        {kenshi::FnDialogueStartConversation, reinterpret_cast<void*>(&hk_startConv), reinterpret_cast<void**>(&o_startConv)},
        {kenshi::FnDialogueStartPlayerConversation, reinterpret_cast<void*>(&hk_startPlayerConv), reinterpret_cast<void**>(&o_startPlayerConv)},
        {kenshi::FnDialogueDoActions, reinterpret_cast<void*>(&hk_doActions), reinterpret_cast<void**>(&o_doActions)},
        {kenshi::FnSensoryDialogAssessment, reinterpret_cast<void*>(&hk_dialogAssessment), reinterpret_cast<void**>(&o_dialogAssessment)},
        {kenshi::FnSensoryAssessCrimes, reinterpret_cast<void*>(&hk_assessCrimes), reinterpret_cast<void**>(&o_assessCrimes)},
        {kenshi::FnBlackboardUpdate, reinterpret_cast<void*>(&hk_bbUpdate), reinterpret_cast<void**>(&o_bbUpdate)},
        {kenshi::FnBlackboardPeriodic, reinterpret_cast<void*>(&hk_bbPeriodic), reinterpret_cast<void**>(&o_bbPeriodic)},
        {kenshi::FnFactionWarPeriodic, reinterpret_cast<void*>(&hk_warPeriodic), reinterpret_cast<void**>(&o_warPeriodic)},
        {kenshi::FnUniqueSquadPeriodic, reinterpret_cast<void*>(&hk_uniquePeriodic), reinterpret_cast<void**>(&o_uniquePeriodic)},
        {kenshi::FnAffectRelationsAmount, reinterpret_cast<void*>(&hk_affectAmount), reinterpret_cast<void**>(&o_affectAmount)},
        {kenshi::FnAffectRelationsEvent, reinterpret_cast<void*>(&hk_affectEvent), reinterpret_cast<void**>(&o_affectEvent)},
        {kenshi::FnSetRelation, reinterpret_cast<void*>(&hk_setRelation), reinterpret_cast<void**>(&o_setRelation)},
        {kenshi::FnSetCrime, reinterpret_cast<void*>(&hk_setCrime), reinterpret_cast<void**>(&o_setCrime)},
        {kenshi::FnAssignBounty, reinterpret_cast<void*>(&hk_assignBounty), reinterpret_cast<void**>(&o_assignBounty)},
        {kenshi::FnGiveItem, reinterpret_cast<void*>(&hk_giveItem), reinterpret_cast<void**>(&o_giveItem)},
        {kenshi::FnDropItemHuman, reinterpret_cast<void*>(&hk_dropItem), reinterpret_cast<void**>(&o_dropItem)},
        {kenshi::FnDropItemAnimal, reinterpret_cast<void*>(&hk_dropItemAnimal), reinterpret_cast<void**>(&o_dropItemAnimal)},
        {kenshi::FnInventoryDropItem, reinterpret_cast<void*>(&hk_invDrop), reinterpret_cast<void**>(&o_invDrop)},
        {kenshi::FnMouseDropToWorld, reinterpret_cast<void*>(&hk_mouseDrop), reinterpret_cast<void**>(&o_mouseDrop)},   // 0.3.5 lot 4
        {kenshi::FnCreateScreenLabel, reinterpret_cast<void*>(&hk_createLabel), reinterpret_cast<void**>(&o_createLabel)},
        {kenshi::FnMedAddWound, reinterpret_cast<void*>(&hk_addWound), reinterpret_cast<void**>(&o_addWound)},
        {kenshi::FnCharUpdateView, reinterpret_cast<void*>(&hk_charUpdateView), reinterpret_cast<void**>(&o_charUpdateView)},
        {kenshi::FnLabelSetTracking, reinterpret_cast<void*>(&hk_labelTrack), reinterpret_cast<void**>(&o_labelTrack)},
        {kenshi::FnLabelSetColor, reinterpret_cast<void*>(&hk_labelColor), reinterpret_cast<void**>(&o_labelColor)},
        {kenshi::FnRagdollMode, reinterpret_cast<void*>(&hk_ragdollMode), reinterpret_cast<void**>(&o_ragdollMode)},
        {kenshi::FnCharacterPlatoon, reinterpret_cast<void*>(&hk_platoonOf), reinterpret_cast<void**>(&o_platoonOf)},   // 0.3.15
        {kenshi::FnCreateRandomCharacter, reinterpret_cast<void*>(&hk_createRandomCharacter), reinterpret_cast<void**>(&o_createChar)},
        {kenshi::FnFactoryCreate, reinterpret_cast<void*>(&hk_factoryCreate), reinterpret_cast<void**>(&o_factoryCreate)},   // 0.3.5
        {kenshi::FnRegionUpdateBT, reinterpret_cast<void*>(&hk_regionUpdateBT), reinterpret_cast<void**>(&o_regionUpdateBT)},
        {kenshi::FnSeasonGetNewWeather, reinterpret_cast<void*>(&hk_seasonGetNewWeather), reinterpret_cast<void**>(&o_seasonGetNewWeather)},
        {kenshi::FnEffectHandlerCtor, reinterpret_cast<void*>(&hk_effectCtor), reinterpret_cast<void**>(&o_effectCtor)},
        {kenshi::FnEffectAffectObjects, reinterpret_cast<void*>(&hk_effectAffect), reinterpret_cast<void**>(&o_effectAffect)},
        {kenshi::FnEffectStop, reinterpret_cast<void*>(&hk_effectStop), reinterpret_cast<void**>(&o_effectStop)},
        {kenshi::FnRegionUpdateEffects, reinterpret_cast<void*>(&hk_regionUpdateEffects), reinterpret_cast<void**>(&o_regionUpdateEffects)},
        {kenshi::FnAnimStartCombat, reinterpret_cast<void*>(&hk_animStartCombat), reinterpret_cast<void**>(&o_animStartCombat)},
        {kenshi::FnAnimRunCombat, reinterpret_cast<void*>(&hk_animRunCombat), reinterpret_cast<void**>(&o_animRunCombat)},
        {kenshi::FnAnimEndCombat, reinterpret_cast<void*>(&hk_animEndCombat), reinterpret_cast<void**>(&o_animEndCombat)},
        {kenshi::FnAnimPlayAction, reinterpret_cast<void*>(&hk_animPlayAction), reinterpret_cast<void**>(&o_animPlayAction)},
        {kenshi::FnAnimStopAction, reinterpret_cast<void*>(&hk_animStopAction), reinterpret_cast<void**>(&o_animStopAction)},
        {kenshi::FnAnimStopActionNamed, reinterpret_cast<void*>(&hk_animStopActionNamed), reinterpret_cast<void**>(&o_animStopActionNamed)},
        {kenshi::FnAnimStartStumble, reinterpret_cast<void*>(&hk_animStartStumble), reinterpret_cast<void**>(&o_animStartStumble)},
        {kenshi::FnAnimEndStumble, reinterpret_cast<void*>(&hk_animEndStumble), reinterpret_cast<void**>(&o_animEndStumble)},
        {kenshi::FnAnimSetCombatMode, reinterpret_cast<void*>(&hk_animSetCombatMode), reinterpret_cast<void**>(&o_animSetCombatMode)},
        {kenshi::FnAnimSetCarryMode, reinterpret_cast<void*>(&hk_animSetCarryMode), reinterpret_cast<void**>(&o_animSetCarryMode)},
        {kenshi::FnDrawWeapon, reinterpret_cast<void*>(&hk_drawWeapon), reinterpret_cast<void**>(&o_drawWeapon)},
        {kenshi::FnSheatheWeapon, reinterpret_cast<void*>(&hk_sheatheWeapon), reinterpret_cast<void**>(&o_sheatheWeapon)},
        {kenshi::FnAnimGuardLegs, reinterpret_cast<void*>(&hk_animGuardLegs), reinterpret_cast<void**>(&o_animGuardLegs)},
        {kenshi::FnAnimGuardUpper, reinterpret_cast<void*>(&hk_animGuardUpper), reinterpret_cast<void**>(&o_animGuardUpper)},
        {kenshi::FnAnimationSelection, reinterpret_cast<void*>(&hk_animSelect), reinterpret_cast<void**>(&o_animSelect)},
        {kenshi::FnTrackAnimationMovement, reinterpret_cast<void*>(&hk_trackAnimMove), reinterpret_cast<void**>(&o_trackAnimMove)},
        {kenshi::FnSingleAnimUpdate, reinterpret_cast<void*>(&hk_singleAnimUpdate), reinterpret_cast<void**>(&o_singleAnimUpdate)},
        {kenshi::FnCombatMovementUpdate, reinterpret_cast<void*>(&hk_combatMove), reinterpret_cast<void**>(&o_combatMove)},
        {kenshi::FnCharMovementUpdate, reinterpret_cast<void*>(&hk_moveUpdate), reinterpret_cast<void**>(&o_moveUpdate)},
        // ---- lot A: doors
        {kenshi::FnDoorOpen, reinterpret_cast<void*>(&doorhooks::hk_open), reinterpret_cast<void**>(&doorhooks::o_open)},
        {kenshi::FnDoorClose, reinterpret_cast<void*>(&doorhooks::hk_close), reinterpret_cast<void**>(&doorhooks::o_close)},
        {kenshi::FnDoorLock, reinterpret_cast<void*>(&doorhooks::hk_lock), reinterpret_cast<void**>(&doorhooks::o_lock)},
        {kenshi::FnDoorUnlock, reinterpret_cast<void*>(&doorhooks::hk_unlock), reinterpret_cast<void**>(&doorhooks::o_unlock)},
        {kenshi::FnDoorOpenButton, reinterpret_cast<void*>(&doorhooks::hk_openButton), reinterpret_cast<void**>(&doorhooks::o_openButton)},
        {kenshi::FnDoorLockButton, reinterpret_cast<void*>(&doorhooks::hk_lockButton), reinterpret_cast<void**>(&doorhooks::o_lockButton)},
        // ---- end lot A
        // ---- lot C: ranged
        {kenshi::FnGunShoot, reinterpret_cast<void*>(&ranged::hk_gunShoot), reinterpret_cast<void**>(&ranged::o_gunShoot)},
        {kenshi::FnProjectileGet, reinterpret_cast<void*>(&ranged::hk_projectileGet), reinterpret_cast<void**>(&ranged::o_projectileGet)},
        // ---- lot E: buildings
        {kenshi::FnCreateFromPreviews, reinterpret_cast<void*>(&hk_createFromPreviews), reinterpret_cast<void**>(&o_createFromPreviews)},
        {kenshi::FnCreateBuilding, reinterpret_cast<void*>(&hk_createBuilding), reinterpret_cast<void**>(&o_createBuilding)},
        {kenshi::FnBuyMeCallback, reinterpret_cast<void*>(&hk_buyMe), reinterpret_cast<void**>(&o_buyMe)},
        {kenshi::FnConfirmDismantle, reinterpret_cast<void*>(&hk_confirmDismantle), reinterpret_cast<void**>(&o_confirmDismantle)},
        {kenshi::FnAddConstructionProgress, reinterpret_cast<void*>(&hk_addConstruction), reinterpret_cast<void**>(&o_addConstruction)},
        {kenshi::FnAddDismantleProgress, reinterpret_cast<void*>(&hk_addDismantle), reinterpret_cast<void**>(&o_addDismantle)},
        {kenshi::FnTogglePauseConstruction, reinterpret_cast<void*>(&hk_togglePause), reinterpret_cast<void**>(&o_togglePause)},
        {kenshi::FnWorldDestroy, reinterpret_cast<void*>(&hk_worldDestroy), reinterpret_cast<void**>(&o_worldDestroy)},
        {kenshi::FnSaveManagerSave, reinterpret_cast<void*>(&hk_saveManagerSave), reinterpret_cast<void**>(&o_saveManagerSave)},
        // ---- map markers: the squad bar's portraits
        {kenshi::FnPortraitCellUpdate, reinterpret_cast<void*>(&mapmarks::hk_portraitUpdate), reinterpret_cast<void**>(&mapmarks::o_portraitUpdate)},
        {kenshi::FnPortraitCellDtor, reinterpret_cast<void*>(&mapmarks::hk_portraitDtor), reinterpret_cast<void**>(&mapmarks::o_portraitDtor)},
        // ---- map markers: the game's names above the heads, in the players' colours
        {kenshi::FnNameTagUpdate, reinterpret_cast<void*>(&mapmarks::hk_nameTagUpdate), reinterpret_cast<void**>(&mapmarks::o_nameTagUpdate)},
        // ---- workshop: research, crafting benches, power
        {kenshi::FnResearchStart, reinterpret_cast<void*>(&workshophooks::hk_start), reinterpret_cast<void**>(&workshophooks::o_start)},
        {kenshi::FnResearchStop, reinterpret_cast<void*>(&workshophooks::hk_stop), reinterpret_cast<void**>(&workshophooks::o_stop)},
        {kenshi::FnResearchPayCosts, reinterpret_cast<void*>(&workshophooks::hk_pay), reinterpret_cast<void**>(&workshophooks::o_pay)},
        {kenshi::FnResearchProgress, reinterpret_cast<void*>(&workshophooks::hk_progress), reinterpret_cast<void**>(&workshophooks::o_progress)},
        {kenshi::FnLearnResearch, reinterpret_cast<void*>(&workshophooks::hk_learn), reinterpret_cast<void**>(&workshophooks::o_learn)},
        {kenshi::FnCraftAdd, reinterpret_cast<void*>(&workshophooks::hk_addCraft), reinterpret_cast<void**>(&workshophooks::o_addCraft)},
        {kenshi::FnCraftRemove, reinterpret_cast<void*>(&workshophooks::hk_removeCraft), reinterpret_cast<void**>(&workshophooks::o_removeCraft)},
        {kenshi::FnCraftQueueAdd, reinterpret_cast<void*>(&workshophooks::hk_queueAdd), reinterpret_cast<void**>(&workshophooks::o_queueAdd)},
        {kenshi::FnCraftQueueRemove, reinterpret_cast<void*>(&workshophooks::hk_queueRemove), reinterpret_cast<void**>(&workshophooks::o_queueRemove)},
        {kenshi::FnCraftQueueRemoved, reinterpret_cast<void*>(&workshophooks::hk_queueRemoved), reinterpret_cast<void**>(&workshophooks::o_queueRemoved)},
        {kenshi::FnCraftQueueRepeat, reinterpret_cast<void*>(&workshophooks::hk_queueRepeat), reinterpret_cast<void**>(&workshophooks::o_queueRepeat)},
        {kenshi::FnUpdatePowerGrid, reinterpret_cast<void*>(&workshophooks::hk_grid), reinterpret_cast<void**>(&workshophooks::o_grid)},
        {kenshi::FnTogglePowerButton, reinterpret_cast<void*>(&workshophooks::hk_power), reinterpret_cast<void**>(&workshophooks::o_power)},
        {kenshi::FnToggleBattButton, reinterpret_cast<void*>(&workshophooks::hk_batt), reinterpret_cast<void**>(&workshophooks::o_batt)},
        // ---- animal shops and prospecting
        {kenshi::FnAnimalTradeCtor, reinterpret_cast<void*>(&shophooks::hk_animalCtor), reinterpret_cast<void**>(&shophooks::o_animalCtor)},
        {kenshi::FnAnimalTradeConfirm, reinterpret_cast<void*>(&shophooks::hk_animalConfirm), reinterpret_cast<void**>(&shophooks::o_animalConfirm)},
        {kenshi::FnCharTradeWindowShow, reinterpret_cast<void*>(&shophooks::hk_tradeWindowShow), reinterpret_cast<void**>(&shophooks::o_tradeWindowShow)},
        {kenshi::FnProspectButton, reinterpret_cast<void*>(&shophooks::hk_prospectButton), reinterpret_cast<void**>(&shophooks::o_prospectButton)},
        // ---- 0.3.5 lot 5: slave shops, progress bars
        {kenshi::FnSlaveBuyCtor, reinterpret_cast<void*>(&shophooks::hk_slaveBuyCtor), reinterpret_cast<void**>(&shophooks::o_slaveBuyCtor)},
        {kenshi::FnSlaveSellCtor, reinterpret_cast<void*>(&shophooks::hk_slaveSellCtor), reinterpret_cast<void**>(&shophooks::o_slaveSellCtor)},
        {kenshi::FnSlaveBuyConfirm, reinterpret_cast<void*>(&shophooks::hk_slaveBuyConfirm), reinterpret_cast<void**>(&shophooks::o_slaveBuyConfirm)},
        {kenshi::FnSlaveSellConfirm, reinterpret_cast<void*>(&shophooks::hk_slaveSellConfirm), reinterpret_cast<void**>(&shophooks::o_slaveSellConfirm)},
        {kenshi::FnProgressTaskAdd, reinterpret_cast<void*>(&actionhooks::hk_progressAdd), reinterpret_cast<void**>(&actionhooks::o_progressAdd)},
        {kenshi::FnProgressTaskSet, reinterpret_cast<void*>(&actionhooks::hk_progressSet), reinterpret_cast<void**>(&actionhooks::o_progressSet)},
        // ---- crash report
        {kenshi::FnWriteCrashDump, reinterpret_cast<void*>(&hk_writeCrashDump), reinterpret_cast<void**>(&o_writeCrashDump)},
        // ---- 0.3.5 night-posture: beds and stealth of host-driven copies
        {kenshi::FnSetInBed, reinterpret_cast<void*>(&hk_setInBed), reinterpret_cast<void**>(&o_setInBed)},
        {kenshi::FnSetStealthMode, reinterpret_cast<void*>(&hk_setStealthMode), reinterpret_cast<void**>(&o_setStealth)},
    };
    const MH_STATUS init = MH_Initialize();
    if (init != MH_OK && init != MH_ERROR_ALREADY_INITIALIZED) {
        if (err) *err = std::string("MinHook init failed: ") + MH_StatusToString(init);
        return false;
    }
    for (const auto& d : defs) {
        void* target = kenshi::FnAddr(d.fn);
        const MH_STATUS st = MH_CreateHook(target, d.detour, d.original);
        if (st != MH_OK) {
            if (err) *err = std::string("cannot hook ") + kenshi::kFunctions[d.fn].name + ": " + MH_StatusToString(st);
            RemoveHooks();
            return false;
        }
        g_installed.push_back(target);
    }
    if (HMODULE steamApi = GetModuleHandleW(L"steam_api64.dll")) {
        if (void* f = reinterpret_cast<void*>(GetProcAddress(steamApi, "SteamAPI_Shutdown"))) {
            if (MH_CreateHook(f, reinterpret_cast<void*>(&hk_steamShutdown), reinterpret_cast<void**>(&o_steamShutdown)) == MH_OK) g_installed.push_back(f);
            else Log("exit: SteamAPI_Shutdown could not be hooked: the mod's threads are not stopped before Steam unloads");
        }
    }
    // Enable all at once: MinHook suspends other threads while patching.
    const MH_STATUS en = MH_EnableHook(MH_ALL_HOOKS);
    if (en != MH_OK) {
        if (err) *err = std::string("cannot enable hooks: ") + MH_StatusToString(en);
        RemoveHooks();
        return false;
    }
    PatchUpgradeSlots(true);
    {
        std::string detail;
        if (kenshi::PatchLimbZoneNullChecks(&detail))
            Log("severed limbs: the zone walk skips a zone with no content (crash 0xCDA22): %s", detail.c_str());
        else
            Log("severed limbs: zone walk left as it is (%s)", detail.c_str());
    }
    return true;
}

void RemoveHooks() {
    PatchUpgradeSlots(false);
    MH_DisableHook(MH_ALL_HOOKS);
    for (void* t : g_installed) MH_RemoveHook(t);
    g_installed.clear();
    g_tick = nullptr;
}

// 0.3.8: a vtable slot holding the game's upgrade entry or ours in its place (see PatchUpgradeSlots)
// 0.3.10: or a class's own (farm, wall)
bool IsBaseUpgradeEntry(const void* fn, int variant) {
    const uintptr_t f = reinterpret_cast<uintptr_t>(fn);
    if (f == reinterpret_cast<uintptr_t>(variant == 2 ? &hk_upgradeB : &hk_upgradeA)) return true;
    return f >= kenshi::Addr(0) && IsKnownUpgrade(f - kenshi::Addr(0), variant == 2 ? 2 : 1);
}

void* GameUpgradeEntry(const void* building, int variant) { return reinterpret_cast<void*>(OriginalUpgrade(building, variant == 2 ? 2 : 1)); }

} // namespace kcp
