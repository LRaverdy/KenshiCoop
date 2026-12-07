// IWorld implementation backed by the running Kenshi game, plus the state the hooks consult.
#pragma once
#include <atomic>
#include <iosfwd>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "kc/loot.h"
#include "kc/session.h"
#include "kc/streaming.h"
#include "kc/world_identity.h"
#include "kenshi.h"
#include "util.h"

namespace kcp {

using kc::HandleHash;

// Immutable view published by the game thread each frame and read by hooks that may run on other
// game threads (AI updates).
struct HookView {
    bool active = false;   // a session is running
    bool client = false;   // we are a client: the host simulates everything
    std::unordered_set<const void*> squadForeign;  // squad members this machine may not command
    std::unordered_set<kc::Handle, HandleHash> controllable;  // handles this machine may command
    std::unordered_set<kc::Handle, HandleHash> shared;        // nobody's characters: their AI settings are anyone's
    std::unordered_set<const void*> replicated;    // client: characters driven by the host's state
    // client (0.3.7): positions of our own characters and the radius (squared) in which a host character is forced into the game's
    // full update (hk_charUpdateView); radius 0: everywhere
    std::vector<kc::Vec3> ownPositions;
    float fullRadius2 = 0;
    std::unordered_set<kc::Handle, HandleHash> dropSources;   // client: local handles of the inventories a drop can be asked from
    std::unordered_map<const void*, kc::Vec3> facing;   // client: CharMovement -> where the host's character faces
    std::unordered_map<const void*, std::pair<void*, kc::Quat>> orient;   // client: CharMovement -> (its character, the host's rotation)
    struct AnimTarget {
        std::vector<kc::AnimEntry> anims;
        float masterTime = 0, masterSpeed = 0;
        double sampledAt = 0;   // NowSeconds() when the host sampled them
    };
    std::unordered_map<const void*, std::shared_ptr<const AnimTarget>> anims;   // client: AnimationClass -> host's animations
    float gameSpeed = 1.0f;
    // host (0.3.1): characters near a client player's own characters: their damage numbers are made
    // even when the host's camera does not see them (hk_addWound)
    std::shared_ptr<const std::unordered_set<const void*>> remoteNear;
    // host (0.3.2): the player owning each squad character (Session::ownerOf), for the conversation
    // hooks: a second character of the same player is refused silently (ConversationAllowed)
    std::unordered_map<const void*, uint8_t> squadOwner;
    // host (0.3.6): movement -> speed cap for the characters held to a group's slowest walking speed,
    // written by hk_moveUpdate just before each movement update (the game resets the cap in between)
    std::unordered_map<const void*, float> speedCap;
    // client (3b): host characters present here that the host no longer streams to us (dormant, far
    // from our characters): hk_charUpdateView leaves them to the game's far update
    std::shared_ptr<const std::unordered_set<const void*>> farAway;
    // client (0.3.5, A_FAIRE 16/10 point 8): host-driven characters the host has sneaking right now
    // (hk_setStealthMode keeps our copies' stealth state on the host's)
    std::unordered_set<const void*> sneaking;
};

class KenshiWorld final : public kc::IWorld {
public:
    explicit KenshiWorld(const Config& cfg);

    void BeginFrame(bool live);   // refresh caches (game thread, once per tick)
    void EndFrame();              // enforce host time on clients, publish the hook view (live ticks)

    // IWorld
    bool Ready() override;
    uint32_t WorldGeneration() override { return generation_; }
    uint64_t Fingerprint() override;
    uint64_t GameBuild() override { return build_; }
    uint64_t ModsHash() override;
    void PlayerCharacters(std::vector<kc::Handle>& out) override;
    void NearbyCharacters(const std::vector<kc::Vec3>& centers, float radius, std::vector<kc::Handle>& out) override;
    bool Exists(const kc::Handle& h) override;
    bool Read(const kc::Handle& h, kc::EntityState& out) override;
    bool ReadVitals(const kc::Handle& h, kc::EntityVitals& out) override;
    bool ReadSpawnInfo(const kc::Handle& h, kc::SpawnInfo& out) override;
    uint64_t Identity(const kc::Handle& h) override { return reinterpret_cast<uint64_t>(Find(h)); }
    void Rehandle(const kc::Handle& from, const kc::Handle& to) override;
    bool ReadCombat(const kc::Handle& h, kc::Handle& target) override;
    void ApplyCombat(const kc::Handle& h, bool fight, const kc::Handle& target) override;
    bool Spawn(const kc::Handle& h, const kc::SpawnInfo& info, const kc::EntityState& at) override;
    void Despawn(const kc::Handle& h) override;
    void Reconcile(const std::vector<kc::Handle>& known, const std::vector<kc::MissingChar>& missing, double now,
                   std::vector<kc::Handle>& adopted) override;
    void Apply(const kc::Handle& h, const kc::EntityState& target, const kc::EntityState& latest) override;
    void ApplyVitals(const kc::Handle& h, const kc::EntityVitals& v) override;
    void SetRemoteInterest(const std::vector<kc::Handle>& handles) override;   // 0.3.1
    void ResyncCharacter(const kc::Handle& h) override;                        // 0.3.1
    void SetFarCharacters(const std::vector<kc::Handle>& handles) override;    // 3b
    void HoldStill(const kc::Handle& h, const kc::EntityState& at) override;   // 0.3.4: dormant copies frozen
    // tests ("dormant"): dormant copies frozen here since the start: stopped walking, put back
    std::atomic<long long> dormantHalts{0}, dormantPutBack{0}, dormantFollowed{0};   // followed: a low-rate copy moved to the host's new position
    // 0.3.5 (night-stream): left where our game keeps them after the put-backs; walked off their anchor
    std::atomic<long long> dormantAnchored{0}, dormantMoved{0};
    // 0.3.5 (night-stream): our game's own members for the host's squads, refused / made all the same;
    // strangers removed from a squad holding our copies, kept (no standing copy left in it), copies lost after
    std::atomic<long long> extrasRefused{0}, extrasNotRefusable{0}, extrasRemoved{0}, extrasKept{0}, extrasCopiesLost{0};
    // tests ("copyfix", 0.3.4): copies put on the host's floor, host walkers seen getting nowhere
    std::atomic<long long> floorPlacements{0}, stalledWalkers{0};
    // tests ("posturecheck", 0.3.4): copies the host has standing whose body here lies, sits in a bed or
    // a cage, or hangs on nobody's shoulder (keys in `keys`); none should stay so
    int PostureMismatches(std::string& keys);
    // Client (GameWorld::destroy hook, any thread): the local game dropped that character with its
    // zone (justUnloaded) or destroyed it; told when a stand-in of ours is found gone.
    void NoteCharacterDestroyed(void* chr, bool justUnloaded, const char* info);
    bool ReadProgress(const kc::Handle& h, std::vector<float>& stats, uint16_t& modes, uint8_t& style) override;
    bool ReadCarry(const kc::Handle& h, kc::Handle& carried) override;
    void ApplyCarry(const kc::Handle& h, bool carry, const kc::Handle& carried) override;
    // Host: put every character of a player next to that point (unsticks them; spread: side by side,
    // else exactly there). A body lying on the ground too (stood up, moved, laid down again). Returns how many.
    int TeleportCharacters(const std::vector<kc::Handle>& who, const kc::Vec3& to, bool spread = true);
    void ApplyProgress(const kc::Handle& h, const std::vector<float>& stats, uint16_t modes, uint8_t style) override;
    bool ReadMoney(int32_t& money) override { return kenshi::ReadPlayerMoney(money); }
    bool ReadJobs(const kc::Handle& h, std::vector<int32_t>& jobs) override;      // fix G5
    void ApplyJobs(const kc::Handle& h, const std::vector<int32_t>& jobs) override;
    bool ReadTool(const kc::Handle& h, std::string& sid) override;
    void ApplyTool(const kc::Handle& h, const std::string& sid) override;
    bool ReadFloor(const kc::Handle& h, uint8_t& group) override;   // fix G6
    void ApplyFloor(const kc::Handle& h, uint8_t group) override;
    void ReadSquads(std::vector<WorldSquad>& out) override;
    bool FindContainer(const std::string& sid, const kc::Vec3& pos, kc::Handle& out) override;
    bool ContainerKind(const kc::Handle& container, std::string& sid) override;
    float DistanceTo(const kc::Handle& who, const kc::Vec3& pos) override;
    int TheftCheck(const kc::Handle& thief, const kc::Handle& container, const kc::ItemState& item) override;
    void TakeContainerRequests(std::vector<ContainerRequest>& out) override;
    bool OpenContainerWindow(const kc::Handle& looter, const kc::Handle& container) override;
    bool ContainerWindowOpen() override { return kenshi::OpenInventoryWindows() > 0; }
    void CloseContainerWindows() override { kenshi::CloseInventoryWindows(); }
    void QueueContainerRequest(kenshi::Character* looter, void* container);   // hooks: a right click on a container
    // hooks (0.3.5): a building's inventory panel opened by a click: its items asked of the host, nobody walks
    void QueueContainerPeek(kenshi::Character* looter, void* building);
    void TakeContainerPeeks(std::vector<ContainerRequest>& out) override;
    void TakeTradeRequests(std::vector<TradeRequest>& out) override;
    bool ShopCounters(const kc::Handle& trader, std::vector<ShopCounter>& out) override;
    bool MoneyOf(const kc::Handle& who, int32_t& money) override;
    bool WornBackpack(const kc::Handle& wearer, kc::Handle& bag, std::string& sid) override;
    bool TravellingCounters(const kc::Handle& trader, std::vector<kc::Handle>& wearers) override;
    bool IsAnimal(const kc::Handle& h) override;
    bool ReadBodySize(const kc::Handle& h, kc::loot::BodySize& out) override;
    bool JoinSquadOf(const kc::Handle& who, const kc::Handle& leader) override;
    bool PayTrade(const kc::Handle& buyer, const kc::Handle& trader, int32_t price) override;
    void RefreshTradeWindow(const kc::Handle& trader) override;
    bool OpenTradeWindow(const kc::Handle& looter, const kc::Handle& trader, const std::vector<kc::Handle>& counters) override;
    bool TradeWindowBusy() override { return kenshi::MouseHoldsItem(); }
    int TradeWindowStock() override;
    void SetMoneyOf(const kc::Handle& who, int32_t money) override;
    std::string CharacterNameOf(const kc::Handle& h) override;
    // ---- lot B: factions (plugin/factions.cpp)
    bool ReadFactions(kc::FactionsMsg& out) override;
    size_t ApplyFactions(const kc::FactionsMsg& m) override;
    bool ReadBounties(const kc::Handle& h, kc::CharBounties& out) override;
    size_t ApplyBounties(const kc::Handle& h, const kc::CharBounties& b) override;
    // ---- diplomacy (plugin/factions.cpp): relations between factions, unique characters, towns
    bool ReadDiplomacy(kc::DiplomacyState& out) override;
    size_t ApplyFactionPairs(const std::vector<kc::FactionPairRelation>& pairs) override;
    size_t ApplyUniques(const std::vector<kc::UniqueState>& uniques) override;
    size_t ApplyTowns(const std::vector<kc::TownState>& towns) override;
    // tests (debug commands): one faction toward another, set both ways; a unique character's state; a
    // town's owner (the host's game, as the game itself would change them)
    bool SetFactionPair(const std::string& fromSid, const std::string& toSid, const kc::RelationState& rel);
    bool SetUniqueState(const std::string& sid, uint8_t state, bool byPlayer);
    bool SetTownOwner(const std::string& townSid, const std::string& factionSid);
    std::string TownPositions();   // tests ("towns"): "ok <n> sid|name|x,y,z|owner ..."
    // ---- workshop: research, crafting benches, machines, power (plugin/workshop.cpp)
    bool ReadResearch(kc::ResearchState& out) override;
    bool ExecuteResearchRequest(const kc::ResearchRequest& r, const kc::Handle& actor, std::string& refusedFr) override;
    size_t ApplyResearch(const kc::ResearchState& s) override;
    void ReadMachines(const std::vector<kc::Vec3>& centers, float radius, std::vector<WorldMachine>& out, std::vector<kc::TownPower>& towns) override;
    bool ExecuteMachineRequest(const kc::MachineRequest& r, const kc::Handle& actor, std::string& refusedFr) override;
    bool ApplyMachine(const kc::MachineState& s, const std::vector<kc::Handle>& operators, const kc::Handle& local) override;
    // host: a machine a client's character was just sent to work that has no work for it now (crops
    // growing, nothing queued) or no free place: what to tell the player (French), else empty
    bool FillMachineFacts(void* building, kenshi::Character* actor, kc::WorkOrderFacts& f);
    bool ApplyTownPower(const kc::TownPower& t) override;
    bool ApplyFarmInputs(const kc::FarmInput& f, const kc::Handle& local) override;   // 0.3.5: a farm's water
    void TakeWorkshopAsks(std::vector<LocalResearchAsk>& research, std::vector<LocalMachineAsk>& machines) override;
    // hooks (client): a research window button, a blueprint read, a crafting window / building panel
    // button the local player used (never run here); host: a crafting order the game made (what the
    // window asked for); is this town's power the host's (its own grid update is then skipped)
    void QueueResearchAsk(kc::ResearchAction a, void* gameData);
    void QueueBlueprintAsk(void* item);
    void QueueMachineAsk(void* building, kc::MachineAction a, void* base, void* material, int index, bool value);
    void NoteCraftAdded(void* craftingItem, void* base, void* material);
    bool TownPowerFromHost(void* town);
    // tests: a machine of ours near that point, by name part ("sid@x,y,z" key; null: none); its state here
    void* NearestMachine(const kc::Vec3& from, const std::string& part, float radius);
    bool ReadMachineState(void* building, kc::MachineState& out, std::vector<kc::Handle>* operators);
    // ---- lot A: doors and locks (plugin/doors.cpp)
    void ReadDoors(const std::vector<kc::Vec3>& centers, float radius, std::vector<kc::DoorState>& out) override;
    bool ContainerLocked(const kc::Handle& container) override;
    bool ExecuteDoorRequest(const kc::DoorRequest& r) override;
    bool ApplyDoor(const kc::DoorState& d) override;
    size_t DoorsGivenUp() const {   // client: doors left alone until the host's changes (doors.cpp)
        size_t n = 0;
        for (const auto& [k, t] : doorTries_) n += t.tries >= 3 ? 1 : 0;
        return n;
    }
    void TakeDoorRequests(std::vector<kc::DoorRequest>& out) override;
    void QueueDoorRequest(void* door, kc::DoorAction action);   // hooks (client): a door button the player clicked
    void* FindDoor(const std::string& sid, const kc::Vec3& pos);   // the same door here (kind and place)
    // ---- end lot A
    // ---- lot D: prisons (plugin/prisons.cpp)
    bool ReadCaptive(const kc::Handle& h, kc::CaptiveState& out) override;
    // ---- map markers (plugin/map.cpp): hostile squads near the players (host)
    void ReadMapThreats(const std::vector<kc::Vec3>& centers, float radius, std::vector<kc::MapThreat>& out) override;
    void ApplyCaptive(const kc::Handle& h, const kc::CaptiveState& s) override;
    bool EnsureFree(const kc::Handle& h) override;   // 0.3.4: free on the host: out of any bed or cage here
    int captiveFreed = 0;                            // tests: copies EnsureFree took out of a bed or cage
    bool CaptiveHold(const kc::Handle& h, kenshi::Character* c);   // client: the host keeps it in a cage here
    // Hooks (host): the game asked for a trade window for another player's character (any thread);
    // the host's own trade window (to show it again when another player changed the stock).
    void QueueTradeRequest(const kc::Handle& looter, const kc::Handle& trader);
    void NoteHostTradeWindow(const kc::Handle& looter, const kc::Handle& trader);
    // ---- lot E: buildings (plugin/buildings.cpp)
    void TakeLocalPlacements(std::vector<LocalPlacement>& out) override;
    bool ExecutePlacement(const kc::BuildPlace& p, kc::Handle& created, kc::Vec3& worldPos) override;
    bool CheckPlacement(const kc::BuildPlace& p, std::string& why, std::string& whyFr) override;
    // tests: the ground there (UtilityT::getTerrainHeight, -99 when unknown) and build mode's
    // reference height (getTerrainWithWaterHeight); false when no game is loaded
    static bool GroundAt(float x, float z, float& ground, float& withWater);
    bool FindBuilding(const std::string& sid, const kc::Vec3& pos, kc::Handle& out) override;
    bool BuildingIdentity(const kc::Handle& h, std::string& sid, kc::Vec3& pos) override;
    bool ReadBuildState(const kc::Handle& h, float& progress, uint8_t& flags) override;
    void ApplyBuildState(const kc::Handle& h, float progress, uint8_t flags) override;
    bool ReadBuildMaterials(const kc::Handle& h, std::vector<float>& delivered) override;
    void ApplyBuildMaterials(const kc::Handle& h, const std::vector<float>& delivered) override;
    void ConstructionSitesNear(const std::vector<kc::Vec3>& centers, float radius, std::vector<kc::Handle>& out) override;
    void TrackBuilding(const kc::Handle& h) override;
    void TakeBuildingRemovals(std::vector<kc::Handle>& out) override;
    bool RemoveBuilding(const kc::Handle& h) override;
    // ---- player statistics (0.3.5, plugin/player_stats_ui.cpp): KenshiCoop_stats\<save>.txt next to
    // the game. <save>: the save this world was loaded from (SaveManager's last request when the world
    // became ready), then the name the host saves it under (hk_saveManagerSave: the stats follow the
    // world into its new save). A new game never saved: "nouvelle partie".
    bool LoadPlayerStats(std::string& text) override;
    bool SavePlayerStats(const std::string& text) override;
    void NoteHostSave(const std::string& name);        // the host's game saves under that name (not an autosave)
    std::wstring PlayerStatsPath() const;               // the file the stats go to now
    const std::string& StatsWorldName() const { return statsWorld_; }
    void TakeLocalBuildActions(std::vector<kc::BuildAction>& out) override;
    bool ExecuteBuildAction(const kc::BuildAction& a, std::string& refused) override;
    // What RootObjectFactory::createBuilding gets in build mode.
    struct BuildArgs {
        void* data = nullptr;
        kc::Vec3 pos;
        kc::Quat rot;
        void* town = nullptr;
        void* callback = nullptr;
        void* layout = nullptr;
        void* indoors = nullptr;
        int floor = 0;
        bool outside = false;
    };
    // Hooks: build mode placed something here (client: nothing was built; host: `created`); a
    // purchase / dismantling confirmed in the game's window (client: asked of the host); the host's
    // own purchase went through; the game destroyed an object for good.
    void NoteBuildCapture(const BuildArgs& a, void* created);
    bool NoteLocalBuildAction(void* building, kc::BuildActionKind kind, int answer);   // false: not queued
    void NoteHostBought(void* building);
    void NoteObjectDestroyed(void* obj);
    // tests: a placement as build mode would make it (client: asked of the host; host: built and
    // announced); the building of that kind and place, or the nearest whose name contains `part`
    bool DebugPlace(const kc::BuildPlace& p);
    void* BuildingAt(const std::string& sid, const kc::Vec3& pos);
    static bool IsPlayerBuilding(void* b);
    static bool IsBuildingForSale(void* b);   // tests: Building::isForSale
    static bool ReadBuildStateOf(void* building, float& progress, uint8_t& flags);   // false: not a building
    bool SpawnFinishedBuilding(const std::string& sid, const kc::Vec3& at);   // tests (buildspawn)
    std::string BuildingPhysics(const std::string& part, const kc::Vec3& from, bool fix);   // tests (buildphys)
    void* NearestBuilding(const kc::Vec3& from, const std::string& part, float radius, int want);   // want: 0 any, 1 for sale, 2 ours, 3 ours unfinished
    void TakeEditedCharacters(std::vector<kc::Handle>& out) override;
    bool ReadAppearance(const kc::Handle& h, kc::AppearanceMsg& out) override;
    void ApplyAppearance(const kc::Handle& h, const kc::AppearanceMsg& m) override;
    bool OpenCharacterEditor(const kc::Handle& h) override;
    bool CharacterEditorOpen() override { return kenshi::CharacterEditorOpen(); }
    void TakeSyncStats(float& maxErr, uint16_t& farOff) override;
    std::string TemplateName(const std::string& sid) override;
    void NoteEdited(kenshi::Character* c);   // hooks: the character editor was confirmed for it
    void ApplySquads(const std::vector<WorldSquad>& squads) override;
    void ApplyMoney(int32_t money) override { kenshi::WritePlayerMoney(money); }
    bool Order(const kc::Handle& h, const kc::Command& c) override;
    std::string TakeOrderRefusal(kc::ResultReason& reason) override {
        reason = orderRefusal_.empty() ? kc::ResultReason::None : orderRefusalReason_;
        return std::exchange(orderRefusal_, std::string{});
    }
    std::string TakeOrderNote() override { return std::exchange(orderNote_, std::string{}); }
    void OrderRejected(const kc::Handle& h, const kc::Command& c) override;
    // host: what a client order's subject is (kc::TargetFlags); orders refused for their target
    uint32_t TargetFlagsOf(kenshi::Character* actor, void* subject, bool named);
    int targetRefusals() const { return targetRefusals_; }
    void HaltCharacter(const kc::Handle& h) override;
    void TakeLocalOrders(std::vector<std::pair<kc::Handle, kc::Command>>& out) override;
    bool ReadInventory(const kc::Handle& h, std::vector<kc::ItemState>& out) override;
    bool ExecuteInvOp(const kc::Handle& from, const kc::Handle& to, const kc::InvOp& op) override;
    bool ExecuteInvSwap(const kc::Handle& from, const kc::Handle& to, const kc::InvOp& a, const kc::InvOp& b) override;
    bool ApplyInventory(const kc::Handle& h, const std::vector<kc::ItemState>& items) override;
    // Inventory safety (v0.3.2, the backpack crashes of 11 October): kenshi::CheckInventories on the
    // player's characters (all: every active character) and their backpacks. invcheck command.
    int CheckInventories(bool all, bool repair, std::vector<std::string>& lines, int& inventories, int& items);
    void SetInvCheckEachOp(bool on) { invCheckEachOp_ = on; }   // check both inventories after every replayed move
    bool invCheckEachOp() const { return invCheckEachOp_; }
    int invRepairs() const { return invRepairs_; }
    void ReadWeather(std::vector<kc::RegionWeather>& out) override;
    void ApplyWeather(const std::vector<kc::RegionWeather>& regions) override;
    void ReadEffects(kc::EffectsMsg& out, bool full) override;
    void TakeAnimEvents(std::vector<std::pair<kc::Handle, kc::AnimEvent>>& out, bool state) override;
    bool ReadAnimFrame(const kc::Handle& h, kc::AnimFrame& out) override;
    void ApplyAnimFrame(const kc::Handle& h, const kc::AnimFrame& f, double ageSeconds) override;
    void TakeGroundEvents(std::vector<kc::GroundEvent>& out) override;
    void ApplyGround(const kc::GroundEvent& e) override;
    void NoteGround(kc::GroundEvent e);   // host: a hook saw an item dropped / picked up (any thread)
    void NoteItemDropped(void* item);     // host: a drop hook put this item into the world (any thread)
    // Client (game thread, EndFrame): a copy we made of a host item, with the same thing from our own
    // save lying on the same spot (its zone loaded after the host's drop arrived): ours goes.
    void GroundReconcile();
    struct GroundStats {   // tests (plugin/ground.cpp)
        uint64_t hookDrops = 0, scanDrops = 0, scanGone = 0, scanChanged = 0, repeatsSkipped = 0, scanMoved = 0, scanRolling = 0;   // host
        uint64_t created = 0, matched = 0, repeats = 0, merged = 0, removed = 0;                    // client
    };
    GroundStats GroundCounters();
    kc::Handle GroundCopyOf(const kc::Handle& hostItem) const {   // tests (client)
        auto it = groundAlias_.find(hostItem);
        return it != groundAlias_.end() ? it->second : hostItem;
    }
    void ApplyAnim(const kc::Handle& h, const kc::AnimEvent& e) override;
    // Host: an animation hook saw one of our characters start/stop something (any game thread).
    void NoteAnim(kenshi::Character* c, kc::AnimEvent e);
    void ApplyEffects(const kc::EffectsMsg& m) override;
    kc::TimeState GetTime() override;
    // Called by the WeatherRegion::updateBT hook (background thread).
    void WeatherRegionTick(void* region, bool afterUpdate);
    size_t ExpireAllWeather();   // tests: every known region rolls a new weather
    std::string EffectsReport();  // tests: live weather effects per region
    size_t AnimTargetCount() const { return animTargets_.size(); }
    size_t LiveEffects();         // weather effects the clients have (host) / placed for the host (client)
    std::string WeatherGroups();  // tests: each region's weather, effect groups and possible weathers
    size_t HurryEffects();        // tests: host groups place their next effect now
    void ForceWeather(const std::string& regionSid, const std::string& seasonSid, const std::string& weatherSid);   // tests (host)
    void SetTime(const kc::TimeState& t) override;
    bool SetGameHours(double hours) override;
    void HoldForJoin(bool hold) override;
    bool EnsurePlayerCharacter(const std::string& playerName, uint64_t steamId, kc::Handle& out, bool& created) override;
    bool LoadRoster(std::string& text) override;         // night-join: KenshiCoop-players.txt
    bool SaveRoster(const std::string& text) override;
    bool BeginWorldExport(std::string* err) override;
    kc::ExportStatus PollWorldExport(std::vector<kc::WorldFile>& files, std::string* err) override;
    bool BeginWorldImport(const std::vector<kc::WorldFile>& files, std::string* err) override;
    void SetRole(bool client, bool active) override;
    void SetControllable(const std::vector<kc::Handle>& handles) override;
    bool InPlayerFactionHere(const kc::Handle& h) override;                                // 0.3.2
    void SetHostKnows(std::function<bool(const kc::Handle&)> knows) override { hostKnows_ = std::move(knows); }   // 0.3.2
    void SetSquadOwners(const std::vector<std::pair<kc::Handle, uint8_t>>& owners) override;   // 0.3.2
    bool RemoveStrayCharacter(const kc::Handle& h) override;                               // 0.3.2
    // ---- squad window and AI settings (plugin/squads.cpp)
    void ReadSquadViews(std::vector<SquadView>& out) override;
    bool SquadMove(const kc::Handle& who, const kc::Handle& squad, int index, bool swap, const std::string& name, kc::Handle& created) override;
    bool SquadCreate(const std::string& name, kc::Handle& created) override;
    bool SquadRename(const kc::Handle& squad, const std::string& name) override;
    bool SquadOrder(const kc::Handle& squad, int index) override;
    bool SquadRemove(const kc::Handle& squad) override;
    bool RenameCharacter(const kc::Handle& h, const std::string& name) override;
    void ReadLocalSquads(std::vector<SquadView>& out) override;
    void ApplySquadViews(const std::vector<SquadView>& host) override;
    void RemoveLocalSquad(uint64_t key) override;
    void ApplyCharacterName(const kc::Handle& h, const std::string& name) override;
    bool ReadCharacterName(const kc::Handle& h, std::string& out) override;
    void TakeLocalSquadRequests(std::vector<LocalSquadRequest>& out) override;
    void SetShared(const std::vector<kc::Handle>& handles) override;
    bool OrderShared(const kc::Handle& h, const kc::Command& c) override;
    bool ReadJobList(const kc::Handle& h, std::vector<kc::JobEntry>& jobs) override;
    void ApplyJobList(const kc::Handle& h, const std::vector<kc::JobEntry>& jobs) override;
    // Animal shops (plugin/shops.cpp)
    void TakeAnimalOffers(std::vector<AnimalOffer>& out) override;
    bool SellAnimals(uint64_t key, const std::vector<kc::Handle>& animals, int32_t& price, std::string& why) override;
    void DropAnimalOffer(uint64_t key) override;
    bool OpenAnimalShop(const kc::Handle& seller, const kc::Handle& buyer, const std::vector<kc::Handle>& animals, int32_t basePrice) override;
    void TakeAnimalChoices(std::vector<AnimalChoice>& out) override;
    // 0.3.5 lot 5: slave shops (plugin/shops.cpp); action progress, disguise (plugin/actions.cpp)
    void TakeSlaveOffers(std::vector<SlaveOffer>& out) override;
    bool TradeSlaves(uint64_t key, const std::vector<kc::Handle>& slaves, int32_t& price, std::string& why) override;
    void DropSlaveOffer(uint64_t key) override;
    bool OpenSlaveShop(uint8_t kind, const kc::Handle& seller, const kc::Handle& buyer, const std::vector<kc::Handle>& slaves,
                       const std::vector<int32_t>& prices, int32_t basePrice) override;
    void TakeSlaveChoices(std::vector<SlaveChoice>& out) override;
    void TakeActionProgress(std::vector<ActionProgress>& out) override;
    bool ShowActionProgress(const kc::Handle& who, float progress) override;
    bool ReadDisguise(const kc::Handle& h, kc::DisguiseInfo& out) override;
    bool ApplyDisguise(const kc::Handle& h, const kc::DisguiseInfo& d) override;
    // Host: a client's item move just ran on these inventories (their characters' disguise worked out again).
    void AfterClientItemMove(const kc::Handle& a, const kc::Handle& b);
    // Called from hooks (client): a portrait dropped in the squad window, asked of the host.
    void QueueSquadRequest(kenshi::Character* actor, void* targetSquad, int index);
    kc::Handle HostSquadId(void* localSquad) const;   // client: the host squad ours is matched to (invalid: none)

    void SetGameBuild(uint64_t b) { build_ = b; }
    kenshi::Character* Find(const kc::Handle& h);   // squad first, then any live character
    kenshi::Character* FindSquad(const kc::Handle& h) const;
    void LocalRehandled(const kc::Handle& before, const kc::Handle& after);
    // client: the character that had the handle `stale` here and now has another one (the local
    // game moved it to another squad on its own: a death puts it in the dead squad)
    bool FindMoved(const kc::Handle& stale, kc::Handle& now);
    // client: the host handle a local stand-in replaces (or `local` itself)
    kc::Handle HostHandleOf(const kc::Handle& local) const {
        for (const auto& [host, l] : alias_) if (l == local) return host;
        return local;
    }
    // client (0.3.4, tests): is that local character the copy of a host character (false: a character
    // only this game has, which the host cannot talk to nor order about)
    bool HostHasCopyOf(const kc::Handle& local) const { return HostKnows(HostHandleOf(local)); }
    size_t CharacterCount() const { return squad_.size(); }
    // tests (0.3.2, "squadcheck"): host characters linked to a local character whose own handle is
    // another host character (Stone taken for the copy of another one): always 0
    size_t AliasConflicts() const {
        size_t n = 0;
        for (const auto& [host, local] : alias_) n += local != host && HostKnows(local);
        return n;
    }
    kc::Handle traceHandle;   // tests: log what Apply does to this character for traceFrames frames
    int traceFrames = 0;

    // Called from hooks (game thread).
    void QueueLocalOrder(const kc::Handle& h, const kc::Command& c);
    // client: a permanent job our copy took at once (the host's game gives it too): kept by
    // ApplyJobs for a few seconds, until the host's job list has it
    void NoteLocalJob(const kc::Handle& h, int task);
    // client (0.3.4): a squad bar toggle set on our copy at once: ApplyProgress keeps it a few seconds
    void PredictMode(const kc::Handle& h, uint16_t bit, bool on);
    // client (0.3.4): a job removed or moved in our Tâches panel: the host's job lists wait a moment
    void NoteJobEdit(const kc::Handle& h);
    // host: a body being teleported (admin TP): the game must not lay it down again before it got there
    bool HoldsUpright(const void* chr) const {
        for (const auto& r : reRagdoll_)
            if (r.body && r.chr == chr && r.stage != ReRagdoll::Settle) return true;
        return false;
    }
    void UpdatePendingPickups();   // host: characters walking to an item a client asked them to take
    bool NoteUiPause(void* building);   // 0.3.14: a PAUSE CONSTRUCTION click on a site of ours: client = asked of the host (true: not run here)
    bool NoteUiUpgrade(void* building, int variant);   // 0.3.7: a UPGRADE click on a building (the delegate thunks): client = asked of the host (true: not run here); host = replayed by every client
    void UpdateGroupSpeed();       // host (0.3.6): "run at the same pace" for the characters of each player that the game's own group does not cover
    bool HostBodyPos(const kc::Handle& local, kc::Vec3& out) const;   // client: the host's position of that character (last state)
    void UpdatePendingTalks();     // host: a client's character next to the NPC it was told to talk to, no conversation yet
    std::string PickedItemWhere(kenshi::Character* c, const kc::Handle& itemHandle);
    void TakeLocalDrops(std::vector<std::pair<kc::Handle, kc::ItemState>>& out) override;
    void SetDropSources(const std::vector<kc::Handle>& handles) override;
    // Conversations (hooks, any thread for NoteSay; the game thread for the window ones). The window
    // ones return true when the conversation is another player's (the host's window stays shut).
    void NoteSay(void* dialogue, const std::string& text);
    bool NoteDialogWindow(void* dialogue, bool open);
    bool NoteDialogText(void* dialogue);
    void TakeDialogEvents(std::vector<WorldDialog>& out) override;
    void ApplySay(const kc::Handle& speaker, const std::string& text, bool shout) override;
    void DialogAnswer(uint32_t dialogId, int index) override;
    void EndDialog(uint32_t dialogId) override;
    bool TalkingWith(const kc::Handle& npc, kc::Handle& other) override;
    bool SetBuildingOurs(void* building, bool ours);   // client: the host's owner of a machine (Building::setFaction)
    void EndConversationOf(const kc::Handle& npc) override;
    // Host (recruit hook, game thread): `c` is the NPC of a conversation shown on a client's screen;
    // `pc`: the player's character in it.
    bool RemoteRecruitOf(void* c, kc::Handle& pc);
    void NoteRecruit(const kc::Handle& before, uint64_t identity, const kc::Handle& pc, bool editor);
    void TakeRecruits(std::vector<WorldRecruit>& out) override;
    bool AdoptRecruit(const kc::Handle& h) override;
    // Host, any thread (Dialogue::startConversation / startPlayerConversation): false when `dialogue`
    // starting a conversation with `target` would take an NPC out of another player's conversation
    // (one conversation at a time per NPC); the character asking is told "occupé".
    bool ConversationAllowed(void* dialogue, void* target);
    // Client (0.3.4, hooks: the cursor over a character): a right click on `target` that gave no order
    // at all. Logged with what we know of it; a standing NPC gets the talk order anyway (the host decides).
    void ClickGaveNoOrder(kenshi::Character* target, bool otherMode);
    // Client (0.3.4, hooks: RouteOrder): a talk order the selection could not give (logged, rate-limited).
    void TalkNotSent(void* target, const char* why);
    // Host (0.3.4): the NPC a client's talk order means, of that kind near where the client saw it.
    kenshi::Character* NpcByKindAndPlace(const std::string& sid, const kc::Vec3& at, kenshi::Character* actor);
    int talkClicksSent = 0, talkClicksLogged = 0;   // tests (0.3.4, "talkclick")
    int dialogLinesHeld = 0;                         // tests (0.3.4, "npctalk"): lines kept waiting for a player's answer
    static bool SameOwner(const void* a, const void* b);   // host (0.3.2): two squad characters of one player
    // Host (tests): conversations shown on clients' screens, and talks refused because the NPC was busy.
    struct RemoteDialogInfo { uint32_t id; std::string pc, other; kc::Handle otherH; };
    std::vector<RemoteDialogInfo> RemoteDialogList();
    // Host (tests): the NPC of the last conversation shown on a client's screen (it has something to
    // say: `talkto` / `npcevent ... dlg` pick it).
    kc::Handle LastDialogNpc();
    int dialogsBusyRefused = 0, dialogsSwept = 0, hostDialogUnpaused = 0;
    std::atomic<bool> dialogUnpausePending{false};
    std::atomic<bool> buildUnpausePending{false};    // 0.3.9: the same for the host's build mode (togglePause(false))   // 0.3.8: the unpause is done by EndFrame, not inside the window's creation
    int hostBuildUnpaused = 0;   // host: build mode opened in co-op, its pause lifted (hooks.cpp hk_buildActivate)
    int saysApplied = 0;          // tests (client): speech bubbles replayed
    // tests ("floaters"): damage numbers. Host: made by addWound and sent (floatersMade), made off its
    // camera for a character near a client player (woundsForcedInView, hk_addWound). Client: shown here.
    std::atomic<int> floatersMade{0}, woundsForcedInView{0}, floatersShown{0};
    // tests ("inview"): character updates switched to the in-view (full) path by hk_charUpdateView
    std::atomic<long long> charsForcedInView{0};
    // tests ("standins", "sync perf" line), client (3b): updates of host characters left to the game's
    // far update because the host no longer streams them to us (hk_charUpdateView)
    std::atomic<long long> charsLeftFar{0};
    size_t FarCharacterCount() const { return farSet_ ? farSet_->size() : 0; }
    bool farLeaveEnabled = true;   // tests ("farleave 0": the 0.3.1 behaviour, every host character in full update, to compare)
    // Host (3f, tests "movestats" and the "far movement" line): movement updates of characters near a
    // client player's own (HookView::remoteNear), by kind: the full one (navmesh walls), the game's
    // cut-down one because out of view or because the step was too long (>= 0.5 s of game time), and
    // steps split by hk_moveUpdate so that they stay on the full path. Any thread (atomics).
    std::atomic<long long> moveNearFull{0}, moveNearOutOfView{0}, moveNearLongStep{0}, moveNearSplit{0};
    std::atomic<int> moveNearMaxStepMs{0};
    std::string lastSay;
    // Client: the player dropped it from that character or that building's inventory (any thread).
    void QueueLocalDrop(void* holder, void* item);
    // Client: an item released over the world from an inventory window (Inventory::dropItem). Asked
    // of the host when that inventory is one it can be asked from (HookView::dropSources), the item
    // leaving our inventory as the game would have it; refused otherwise, with a toast: the item
    // stays (or is put back) where it was, nothing is dropped here. Never the game's own drop.
    void ClientInventoryDrop(void* inv, void* holder, void* item);
    // Client: may a drop from this holder be asked of the host? (game thread, the published view)
    static bool DropSourceAllowed(const HookView& v, void* holder);
    // Client: the local player wants `looter` (one of its characters) to loot `target`, a knocked-out
    // or dead character. It walks there through the host; the loot window opens once it is close.
    // team (0.3.5): a team mate (another player's character, standing): its inventory window, rule A decides
    void RequestLoot(const kc::Handle& looter, kenshi::Character* target, bool team = false);
    size_t PendingLootCount() const { return pendingLoot_.size(); }
    int lootOpened = 0, lootDropped = 0;   // client loot orders: windows opened, orders that expired or lost their body (debug: lootstats)
    void Toast(const std::string& msg);
    std::vector<std::string> TakeToasts();
    std::vector<std::string> RecentToasts();   // tests (debug "toastlast"): the last ones asked for, shown or not yet

    // ---- lot C: ranged combat (plugin/ranged.cpp)
    void TakeShots(std::vector<WorldShot>& out) override;
    bool ReplayShot(const WorldShot& s) override;
    bool ReadRangedAim(const kc::Handle& h, WorldAim& out) override;
    void ApplyRangedAim(const kc::Handle& h, bool ranged, const WorldAim& a) override;
    void ReadTurrets(const std::vector<kc::Vec3>& centers, float radius, std::vector<kc::TurretAim>& out) override;
    void ApplyTurret(const kc::TurretAim& t) override;
    // Host (shoot hook, any thread): a projectile the game just fired.
    void NoteShot(void* gun, kenshi::Character* me, void* target, int stat, const float* aimPos, void* projectile);
    void* FindTurret(const std::string& sid, const kc::Vec3& pos);   // the local turret of that kind at that place
    struct RangedCounters { uint64_t noted = 0, replayed = 0, noGun = 0, noTurret = 0, oriented = 0; };
    RangedCounters rangedCounters;                                     // tests
private:
    std::mutex shotsMutex_;
    std::vector<WorldShot> shotsOut_;                                  // host, under shotsMutex_
    std::unordered_map<std::string, std::vector<std::pair<int, unsigned long long>>> localJobs_;   // client: key -> (task, kept until GetTickCount64)
    std::unordered_set<std::string> jobKeptTold_;   // 0.3.13: client: "job kept as the host's" said once per character and task
    kc::ModePredictions modePredict_;                                  // client: toggles set here, not yet the host's (by KeyOf)
    std::unordered_map<std::string, double> jobEdits_;                 // client: KeyOf -> host job lists not applied before (NowSeconds)
    bool JobEditPending(const kc::Handle& h);
    std::string CharKey(const kc::Handle& h);   // the character's address (any of its handles), else KeyOf
    std::unordered_map<std::string, kc::Handle> turretCache_;          // client: "sid@x,z" -> local turret
public:
    static std::shared_ptr<const HookView> View() { return view_.load(std::memory_order_acquire); }
    // Cheap check for very hot hooks (AI and damage run for every character every frame).
    static bool ClientActive() { return clientActive_.load(std::memory_order_relaxed); }

private:
    Config cfg_;
    uint64_t build_ = 0;
    std::unordered_map<kc::Handle, kenshi::Character*, HandleHash> squad_;      // this frame's squad
    std::unordered_map<kc::Handle, kenshi::Character*, HandleHash> resolved_;   // this frame's lookups
    std::unordered_set<kc::Handle, HandleHash> controllable_;
    std::unordered_set<kc::Handle, HandleHash> shared_;              // nobody's characters (session)
    std::unordered_map<uint64_t, kc::Handle> squadIds_;             // client: our Platoon (its handle, packed) -> the host squad
    std::unordered_set<uint64_t> squadAwaiting_;                    // client: our new squads a portrait was dropped on
    std::vector<LocalSquadRequest> squadReqs_;                      // client: from the squad window, for the session
    bool sharedOrder_ = false;                                      // host: Order runs a settings order on a nobody's character
    // client: host handle -> handle of the local stand-in we created for it
    std::unordered_map<kc::Handle, kc::Handle, HandleHash> alias_;
    // client (0.3.2): is that handle a host character the session follows (Session::SetHostKnows)
    std::function<bool(const kc::Handle&)> hostKnows_;
    bool HostKnows(const kc::Handle& h) const { return hostKnows_ && hostKnows_(h); }
    std::unordered_map<kc::Handle, uint8_t, HandleHash> squadOwners_;   // host (0.3.2): squad character -> owner (SetSquadOwners)
    kc::LogLimiter followLog_{4, 10.0};   // client (0.3.2): "followed" / "not followed" lines of Exists
    std::unordered_set<std::string> factoryFaulted_;   // client: templates whose factory call faulted (not recreated again)
    // client (0.3.1): templates the factory refused (unique characters already in this world...):
    // tried again after 30 s, 1, 2, 4... min (at most 10 min), not every 2 to 15 s
    kc::Backoff<std::string> factoryRefused_{30.0, 600.0};
    kc::LogLimiter goneLog_{6, 10.0};                    // client: "stand-in ... is gone here" lines
    std::mutex destroyedMutex_;
    std::unordered_map<kc::Handle, std::string, HandleHash> destroyed_;   // client: why the game removed a character (under destroyedMutex_)
    std::unordered_set<kc::Handle, HandleHash> resyncSnap_;               // client: put exactly on the host's spot at the next Apply
    std::shared_ptr<const std::unordered_set<const void*>> remoteNear_;   // host: see HookView::remoteNear
    std::shared_ptr<const std::unordered_set<const void*>> farSet_;       // client: see HookView::farAway
    bool farTalk_ = false;   // kenshi::SetFarTalk applied (while hosting)
    bool groupSpeedSeen_ = false;
    std::unordered_map<const void*, float> groupCaps_;   // movement -> cap, published to the hooks
    std::unordered_set<kenshi::Character*> speedCapped_;   // host (0.3.6): characters whose speed cap UpdateGroupSpeed set
    bool researchNoRestart_ = false;   // kenshi::SetResearchRefreshNoRestart applied (client)
    std::unordered_set<kc::Handle, kc::HandleHash> sitesSeenOpen_;   // host 0.3.9: buildings seen unfinished in this world
    std::unordered_set<kc::Handle, kc::HandleHash> navRefreshed_;   // finished buildings whose navigation mesh was regenerated (buildings.cpp)
    // Characters the game destroyed or unloaded with their zone since the last frame (any thread,
    // under destroyedMutex_): every state of ours that holds their address is dropped before it is
    // used again (PurgeDestroyed, game thread). A client's camera jumping away unloads a whole crowd of
    // stand-ins at once; the animation mirror kept their addresses for up to a second and wrote into
    // their freed animation objects (rob's two crashes, a few seconds after such a burst).
    std::vector<const void*> destroyedPtrs_;
    void PurgeDestroyed();
public:
    uint64_t purgedPointers = 0;   // tests: addresses of destroyed characters dropped from our state
private:
    std::unordered_map<kc::Handle, double, HandleHash> strangerSince_;   // client: local-only NPCs, first seen
    struct FloorTry { uint8_t group = 0; double at = 0; int tries = 0; bool told = false; };
    std::unordered_map<kc::Handle, FloorTry, HandleHash> floorTry_;   // client: floor placements tried (fix G7)
    std::unordered_map<kc::Handle, double, HandleHash> floorCheckAt_; // client: last floor check of a copy (0.3.4)
    std::unordered_map<kc::Handle, kc::motion::Headway, HandleHash> headway_;   // client: host walkers that get nowhere (0.3.4)
    std::unordered_map<kc::Handle, kc::Vec3, HandleHash> lastDest_;   // client: destination last issued
    std::unordered_map<kc::Handle, double, HandleHash> postureSince_; // client: when host/local posture started to differ
    std::unordered_map<kc::Handle, double, HandleHash> postureFixed_; // client: last forced posture change
    std::unordered_map<kc::Handle, kc::EntityState, HandleHash> lastTarget_;   // client: where the host has it
    struct FallPrep { double start, lastMove; bool nodePlaced = false; };
    std::unordered_map<kc::Handle, FallPrep, HandleHash> fallPrep_;   // client: moving into place before a fall
    std::unordered_map<kc::Handle, double, HandleHash> fellAt_;      // client: when we made it fall
    // client: what the posture code did to each body (falls, bodies stood up to fall closer to the
    // host's), limited per body and minute, never reset by a change of posture (kc::motion)
    std::unordered_map<kc::Handle, kc::motion::PostureBook, HandleHash> postureBook_;
    std::unordered_set<kc::Handle, HandleHash> hostKnockedOut_;      // client: unconscious in the host's vitals
    // client (0.3.5): the host's captivity that holds a body's pose, kc::motion::HostPoseBits (1 caged or in
    // a bed, 2 shackled); a slave or a prisoner walking free is not in it
    std::unordered_map<kc::Handle, uint8_t, HandleHash> hostCaptive_;
    std::unordered_set<kc::Handle, HandleHash> hostCaptivityKnown_;   // client (0.3.5): the host told us its captivity (captive or free)
    std::unordered_map<kc::Handle, double, HandleHash> destCheckAt_; // client: last check that our copy walks to the host's destination
    double frameAt_ = 0, frameDt_ = 1.0 / 60.0;                     // real time between two frames (position pull)
    // inventory safety: the per-operation check (tests), the periodic sweep and what it repaired
    bool invCheckEachOp_ = false;
    double invSweepAt_ = 0;
    std::vector<std::string> invSweepLast_;   // the previous sweep's problems: only what stays broken is repaired
    std::unordered_set<std::string> invSweepLogged_;   // problems it could not repair, logged once
    int invRepairs_ = 0;
    void InventorySweep(double now);
    void CheckAfterOp(const char* what, void* a, void* b);
    kc::motion::PoseHold PostureHeld(const kc::Handle& h, kenshi::Character* c);   // 0.3.5: what holds its pose (None: nothing)
    std::unordered_map<kc::Handle, kc::Vec3, HandleHash> fallFrom_;  // client: where our copy stood when we made it fall
    std::unordered_map<kc::Handle, kc::Vec3, HandleHash> fallShift_; // client: where its body then lay, relative to that (x, z)
    // client (0.3.4): the height of the floor our carrier stood on when it put this body down (the
    // body is stood there before it falls, never at the host's shoulder-height reading: FallSpot)
    std::unordered_map<kc::Handle, float, HandleHash> putDownFloor_;
    std::unordered_map<kc::Handle, double, HandleHash> fallMissTold_;   // client: last "not put on its fall spot" line per body
    std::unordered_multimap<uint32_t, kc::Handle> bySerial_;          // this frame's characters by handle serial (FindMoved)
    bool bySerialBuilt_ = false;
    std::unordered_set<kc::Handle, HandleHash> carriedHere_;
    // client (0.3.4): who carries each body here (the host's handle of the carrier), to let go of a
    // body nobody here carries any more (left "carried": never stood up, never moved)
    std::unordered_map<kc::Handle, kc::Handle, HandleHash> carrierOf_;
    std::unordered_map<kc::Handle, double, HandleHash> carryCheckAt_;
    bool StillCarried(const kc::Handle& h, kenshi::Character* body);
    // client (0.3.4, A_FAIRE 12/10 point 12): copies the host has standing that stay down here after
    // being stood up: since when, how many stand-ups, last time told
    struct StandTry { double since = 0; int tries = 0; double toldAt = -1e9; };
    std::unordered_map<kc::Handle, StandTry, HandleHash> standTry_;
    std::unordered_map<kc::Handle, double, HandleHash> freeToldAt_;    // client: EnsureFree's "stays in its bed" line, per body
    // client (0.3.4): a body put down here that still plays the "being carried" animation (drawn on a
    // shoulder nobody has): checked every 2 s, switched off after 2 s
    struct CarryAnimCheck { double at = 0, since = -1; };
    std::unordered_map<kc::Handle, CarryAnimCheck, HandleHash> carryAnim_;
    void CheckStaleCarryAnim(const kc::Handle& h, kenshi::Character* c, double now);
    kc::LogLimiter freeLog_{6, 10.0};                                   // client: EnsureFree's lines
    kc::LogLimiter dormantLog_{4, 10.0};                                // client: HoldStill's lines
    std::unordered_map<kc::Handle, kc::CharBounties, HandleHash> hostBounties_;   // client: the host's, shown, not written
    struct HandTool { std::string sid; void* item = nullptr; kenshi::Character* who = nullptr; };
    std::unordered_map<kc::Handle, HandTool, HandleHash> handTools_;   // client: tools we put in hands   // client: host characters someone carries here
    std::unordered_set<const void*> applied_;                        // client: characters Apply drove this frame
    std::unordered_map<const void*, double> replicatedAt_;           // client: when Apply last drove each one
    bool ReadyToFall(const kc::Handle& h, kenshi::Character* c, const kc::EntityState& at, double now);
    kc::EntityState FallSpot(const kc::Handle& h, const kc::EntityState& host) const;
    std::mutex ordersMutex_;
    std::string orderRefusal_;
    std::string orderNote_;                                         // host: what the player is told with the order's result
    kc::ResultReason orderRefusalReason_ = kc::ResultReason::None;
    int targetRefusals_ = 0;   // host: why the last client order was refused for safety (French)
    std::vector<std::pair<kc::Handle, kc::Command>> orders_;
    struct PendingLoot {
        kc::Handle looter, target;
        kc::loot::BodySize body;   // the body's size: how close the looter must get (kc::loot::Reach)
        std::string race;
        kc::loot::OrderClock clock;   // expiry (paused time not counted), walked, stopped
        bool team = false;            // 0.3.5: a team mate standing (another player's character): its inventory, not a body
    };
    std::vector<ContainerRequest> containerPeeks_;   // client (0.3.5): building panels opened by a click
    std::vector<PendingLoot> pendingLoot_;   // client, game thread only
    void UpdatePendingLoot();
    std::vector<kenshi::Character*> scratch_;
    bool active_ = false, client_ = false;
    bool live_ = false;
    bool wasReady_ = false;
    void* lastPlayer_ = nullptr;
    kc::WorldIdentity identity_;               // same world after a gap, or a new one (see kc/world_identity.h)
    std::unordered_set<kc::Handle, HandleHash> spawned_;   // client: local handles of the stand-ins Spawn made (not adopted ones)
    void RenameSpawned(const kc::Handle& before, const kc::Handle& after);
    void ResetWorldBound();
    uint32_t generation_ = 0;
    std::string statsWorld_;                   // player statistics: the save name their file follows
    std::set<std::wstring> statsBackedUp_;     // files already copied to .bak this run
    bool holding_ = false, pausedByHold_ = false;
    bool exporting_ = false;
    std::string exportFolder_;
    uint64_t exportLastSize_ = 0;      // the save is complete once its size stops changing
    double exportStableSince_ = 0;
    bool haveHostTime_ = false;
    kc::TimeState hostTime_;
    std::mutex weatherMutex_;   // weather is advanced by a game background thread
    std::unordered_map<void*, kc::RegionWeather> seenRegions_;          // host: last state of each region
    std::unordered_map<std::string, kc::RegionWeather> hostWeather_;    // client: what the host has
    // Weather effects (weather thread and session thread, under weatherMutex_).
    void HostEffectsTick(void* region, const std::string& regionSid);
    void ClientEffectsTick(void* region, const std::string& regionSid);
    struct HostFx {
        uint32_t id;
        void* group;
        kc::EffectKind kind;
        bool sent;           // near a player: the clients have it
        bool done;           // fading out (its time is up, or the game stopped it): over for the clients
        double movedAt;      // wandering: state last sent
        kc::Vec3 turnTo;     //            heading sent with it
    };
    std::unordered_map<void*, std::unordered_map<void*, HostFx>> hostFx_;   // host: region -> handler -> effect
    std::unordered_map<uint32_t, kc::WeatherEffect> fxLive_;                // host: every effect the clients have
    std::vector<kc::Vec3> fxCenters_;                                       // host: where the players' characters are
    double fxCentersAt_ = -1e9;
    struct FxStats {
        uint64_t placed = 0, failed = 0, noGroup = 0, over = 0, stopped = 0;
        uint64_t corrections = 0;            // wandering states applied
        double correctionSum = 0, correctionMax = 0;   // how far our copy was from the host's state then
    } fxStats_;
    kc::EffectsMsg fxOut_;                                                  // host: not handed to the session yet
    uint32_t nextFxId_ = 1;
    struct ClientFx {
        void* group;
        void* handler;
        std::string regionSid;
        kc::EffectKind kind;
        double placedAt;
        float life;          // when placed
        kc::WeatherEffect last;   // the host's latest state of it
    };
    void FxLog(uint32_t id, const char* what, const ClientFx* c);
public:
    void NoteEffectStop(void* handler, uintptr_t callerRva);   // diagnostics (any thread)
    bool TakeEffectsRebuild(void* region);   // client: the host switched this region's weather (weather thread)
private:   // first few lifecycle events (tests)
    uint32_t fxLogged_ = 0;
    struct PendingFx { kc::WeatherEffect e; double since; };
    std::unordered_map<uint32_t, ClientFx> clientFx_;                       // client: host id -> our copy
    std::unordered_map<std::string, std::vector<PendingFx>> fxSpawn_;       // client: region -> to place
    std::unordered_set<uint32_t> fxPending_, fxHandled_;                    // client: waiting / placed once
    std::unordered_map<uint32_t, kc::EffectState> fxMove_;                  // client: newest state per effect
    std::unordered_set<uint32_t> fxEnd_;                                    // client: to stop
    std::unordered_set<uint32_t> fxLiveIds_;                                // client: host's last complete set
    uint64_t fxFullGen_ = 0;
    std::unordered_map<std::string, uint64_t> fxFullDone_;                  // client: region -> set applied
    std::unordered_map<void*, std::unordered_set<void*>> fxStopped_;        // client: region -> handlers we stopped
    std::unordered_set<void*> fxRebuild_;                                   // client: regions whose weather we switched
    std::unordered_map<std::string, std::pair<std::string, std::string>> forcedWeather_;   // tests: region -> season, weather
    std::mutex animMutex_;
    std::vector<std::pair<kenshi::Character*, kc::AnimEvent>> animOut_;   // host: not taken by the session yet
    std::unordered_map<kenshi::Character*, uint32_t> animLast_;            // host: last event reported per character
    std::vector<kc::Vec3> animCenters_;                                     // host: players' characters, for relevance
    double animCentersAt_ = -1e9;
    std::unordered_map<kenshi::Character*, std::shared_ptr<const HookView::AnimTarget>> animTargets_;   // client
    std::unordered_map<std::string, double> animCreateTried_;
    std::unordered_map<kenshi::Character*, void*> lastFloater_;
    std::mutex groundMutex_;
    std::vector<kc::GroundEvent> groundOut_;                                // host: not sent yet
    std::unordered_map<kc::Handle, kc::Handle, kc::HandleHash> groundAlias_;   // client: host item -> our copy
    std::vector<std::pair<void*, kc::ItemState>> localDrops_;   // client, under groundMutex_
    std::vector<kc::Handle> dropSources_;                       // client: from the session (its handles), published in the view
    double dropRefusedToastAt_ = -1e9;
    // Host: every item lying near a player's character, as last seen (plugin/ground.cpp). An item
    // that turns up where a character already stood watching (not one carried into view by a walk or
    // a zone loading) was dropped by some path no hook saw: it is announced; one that leaves the
    // ground there was taken; a stack that changes is announced again.
    // pos: where it was announced (announced) or last seen; last: where the previous scan saw it (0.3.4:
    // a rolling item is announced again only once it lies still)
    struct GroundTrack { kc::ItemState st; kc::Vec3 pos; kc::Vec3 last; bool announced = false; double seen = 0; };
    std::unordered_map<kc::Handle, GroundTrack, kc::HandleHash> groundTrack_;   // under groundMutex_
    std::vector<kc::Vec3> groundWatch_;                                         // game thread
    std::unordered_map<const void*, std::pair<kc::Vec3, double>> groundCentre_; // character -> position, settled since
    double groundScanAt_ = 0, groundSince_ = 0, groundReconcileAt_ = 0;
    std::unordered_set<kc::Handle, kc::HandleHash> groundMade_;                 // client: copies we created
    GroundStats groundStats_;                                                   // under groundMutex_
    void GroundScan(double now);                                                // host, game thread
    void GroundOutLocked(kc::GroundEvent e);                                    // under groundMutex_
    void ResetGround();                                                         // world (re)loaded, role changed
    std::vector<kenshi::Character*> edited_;   // characters whose looks the editor just changed
    std::vector<ContainerRequest> containerReqs_;   // client: right clicks on containers, for the host
    // ---- lot A: doors
    std::mutex doorMutex_;
    std::vector<kc::DoorRequest> doorReqs_;                          // client, under doorMutex_
    std::unordered_map<std::string, kc::Handle> doorCache_;         // kind and place -> our handle of it
    struct DoorTry { kc::DoorState host; int tries = 0; };
    std::unordered_map<std::string, DoorTry> doorTries_;            // client: doors our game would not turn the host's way (doors.cpp)
    // ---- end lot A
    // ---- lot D: prisons
    std::unordered_set<kc::Handle, kc::HandleHash> captiveHold_;      // client: caged on the host (no position corrections)
    std::unordered_set<kc::Handle, kc::HandleHash> captiveMissing_;   // client: cage not found here (logged once)
    std::mutex tradeMutex_;
    std::vector<TradeRequest> tradeReqs_;            // host, under tradeMutex_
    kc::Handle hostTradeLooter_, hostTradeTrader_;   // host: our own last trade window (under tradeMutex_)
    // ---- lot E: buildings (under buildMutex_)
    // ---- workshop (plugin/workshop.cpp)
    std::mutex workshopMutex_;
    std::vector<LocalResearchAsk> researchAsks_;          // client, under workshopMutex_
    std::vector<LocalMachineAsk> machineAsks_;            // client, under workshopMutex_
    std::unordered_map<const void*, std::pair<std::string, std::string>> craftMeta_;   // host: CraftingItem -> what the window asked (base, material)
    std::unordered_set<const void*> hostPoweredTowns_;    // client: towns whose power is the host's
    std::mutex buildMutex_;
    std::vector<LocalPlacement> localPlacements_;
    std::vector<kc::BuildAction> localBuildActions_;
    std::unordered_map<const void*, kc::Handle> trackedBuildings_;   // host: followed buildings
    std::vector<kc::Handle> removedBuildings_;                      // host: destroyed since the last call
    bool DescribeBuildArgs(const BuildArgs& a, kc::BuildPlace& out);
    void* InventoryHolder(const kc::Handle& h);       // a character, or a container
    double pauseSeenAt_ = -1;   // client: when the host's pause arrived (we pause a little later)
    // night-join (16/10 point 1): the character editor opened on a client whose game was paused (a
    // player waiting in the join queue: the host holds the world) set up no scene: the player saw the
    // editor's empty stage ("a desert"): a paused game skipped the body rebuild the stage waits for
    // (17/10, read in the disassembly). Let through until the stage is built (UpdateEditorStage).
    struct EditorWatch { kc::Handle h; kc::Vec3 pos; double at = -1; int tries = 0; } editorWatch_;
    void UpdateEditorStage(double now);
public:
    bool editorStaged = false;  // tests: the last editor opened here built its stage
private:
    std::unordered_map<kc::Handle, double, kc::HandleHash> taskDropAt_;   // client: when its local tasks were last dropped
    std::unordered_map<kc::Handle, kc::DormantHold, kc::HandleHash> dormantHold_;   // client (0.3.5): HoldStill's book per copy
    struct ExtraCheck { double at; std::string name; std::vector<kc::Handle> copies; };
    std::vector<ExtraCheck> extraChecks_;   // client (0.3.5): copies that shared a squad with a stranger just removed
    float syncMaxErr_ = 0;      // client: largest correction since the last report
public:
    uint64_t masterCorrections = 0, masterChecks = 0;   // tests: animation clock corrections on clients (fighting and fallen characters not counted)
    uint64_t stuckFixes = 0, farSnaps = 0;               // tests (client): characters freed from a wall / far walkers put back on the host's path
private:
    struct Stuck { double since = 0; float bestErr = 0; };
    std::unordered_map<kc::Handle, Stuck, kc::HandleHash> stuck_;          // client: no progress toward the host's position since
    std::unordered_map<kc::Handle, double, kc::HandleHash> farSnapAt_;     // client: last time a far walker was put back
    float NearestSquadDistance(const kc::Vec3& p);                         // client: how far from our squad (far: the game moves it rarely)
    // fix G7: a teleported character, checked and retried; a body lying on the ground is stood up,
    // teleported on a later frame, laid down there and checked once lying
    struct ReRagdoll {
        enum Stage { Stand, Check, Settle };
        kc::Handle h;
        double at;
        kc::Vec3 to;
        kc::Quat rot;
        bool body;
        int tries;
        const void* chr;
        Stage stage = Check;
        bool noRelay = false;   // it took its old place back once when laid down: left for the game to lay down
        bool restopped = false; // 0.3.4: found walking at the check after the teleport: stopped once more
        bool nodeTold = false;  // 0.3.4: where its body's scene node was, logged once
    };
    std::vector<ReRagdoll> reRagdoll_;                                     // host: teleported bodies to lay down again
    void UpdateReRagdolls();
    void UpdateFloorFocus();      // client: the floor view follows one of our characters
    double nextFocusCheck_ = 0;
    bool focusPlaced_ = false;    // client: the loaded world's tracked character replaced by one of ours (once per load)
    kc::Handle loadFocus_;        // the one the loaded world tracked (the host's character from the save; invalid: none)
    int focusRetakes_ = 0;        // times it was found on loadFocus_ again and taken back (at most a few)
    void UpdateRoof(kenshi::Character* c);
    void UpdateHostRoof();   // host: the same for its own followed / selected character
    double nextHostRoofCheck_ = 0;   // client: floors above our followed character hidden (world.cpp)
    void* roofBuilding_ = nullptr;
    kc::Handle roofHandle_;
    int roofFloor_ = 0;
    std::unordered_map<kc::Handle, float, kc::HandleHash> syncErr_;   // client: last error per standing character
    // 0.3.4: the Tâches panel rebuilt when the shown character's job list changes from elsewhere
    void UpdateJobsPanel();
    const void* panelShown_ = nullptr;   // the character the panel was last seen for
    bool panelJobsOn_ = false;           // its JOBS toggle then
    bool panelPending_ = false;          // a JOBS toggle changed: rebuild once the mouse button is up
    int panelTries_ = 0;                 // rebuilds that left the same list stale (3: given up until it changes)
    uint64_t panelKey_ = 0;              // that list (character, jobs, rows)
    double panelLogAt_ = -1e9;           // the last log line (one every 2 s at most)
    int panelUnlogged_ = 0;              // rebuilds since
    double nextPauseTry_ = 0;
    bool pauseRefusedLogged_ = false;
    std::mutex dialogMutex_;
    std::vector<WorldDialog> dialogEvents_;                 // host, under dialogMutex_
    // host: Dialogue* shown to another player -> its id, the player's character and who it talks with
    struct RemoteDialog {
        uint32_t id = 0;
        kenshi::Character* pc = nullptr;
        kenshi::Character* other = nullptr;
        // where both stood at the last sweep, and how far apart when it was first seen (a conversation
        // can start from afar: a shout, a forced event); a teleport is a jump, not a distance
        bool placed = false;
        kc::Vec3 pcAt, otherAt;
        float startDist = 0;
        // 0.3.4 (fix): a fight going on when it was first placed, and sweeps in a row with a fight
        // that began after (kc::talk::CountFightSweeps)
        bool fightAtStart = false;
        int fightSweeps = 0;
        kc::Handle pcH, otherH;
        // 0.3.4: the player's window (Open sent), when it opened, the answers it shows now and since
        // when they wait, and whether the player answered at all (UpdateRemoteDialogs)
        bool opened = false;
        double openedAt = 0, waitingSince = 0;
        size_t replies = 0;
        bool answered = false, holdLogged = false, holdReleased = false;
        std::string otherName, lastText;
    };
    std::unordered_map<void*, RemoteDialog> remoteDialogs_;
    void UpdateRemoteDialogs();   // host, game thread (0.3.4): lines waiting for a player's answer kept up
    kc::LogLimiter quickCloseLog_{4, 30.0};                  // host (0.3.4): a conversation closed by the game before any answer
    // client (0.3.4): a right click on an NPC that gave no order
    kc::LogLimiter talkClickLog_{4, 10.0};
    std::unordered_map<kc::Handle, double, kc::HandleHash> talkClickSentAt_;
    kc::Handle lastDialogNpc_;   // (under dialogMutex_) LastDialogNpc
    std::vector<WorldRecruit> recruits_;                   // host, under dialogMutex_: recruitments in a client's conversation
    uint32_t nextDialogId_ = 1;
    double nextDialogSweep_ = 0;
    std::unordered_map<const void*, double> busyToldAt_;   // host: character -> last "occupé" (rate limit)
    kc::LogLimiter busyLog_{4, 10.0};                        // host (0.3.2): "conversation refused" lines (under dialogMutex_)
    kc::LogLimiter sameOwnerTalkLog_{2, 30.0};               // host (0.3.2): second character of one player's selection (under dialogMutex_)
public:
    int dialogsSameOwnerRefused = 0;   // host (0.3.2, tests "dialogs"): refused silently, the same player's other character
private:
    // host (game thread): conversations whose game side ended without a Close (a fight, a teleport, a
    // knock out, a character gone) are ended and closed
    void SweepDialogs();
    RemoteDialog& Remember(void* dialogue, kenshi::Character* pc, kenshi::Character* other);
    // the other player's character in it (and who it talks with), or false
    bool RemoteDialogParties(void* dialogue, kenshi::Character*& pc, kenshi::Character*& other);
    // gameOrder: the game's own pick up order was given (we only watch it, and walk the character
    // there ourselves if it has not moved by checkAt); startDist: its distance to the item then
    struct PendingPickup { kc::Handle item; double until; bool gameOrder = false; double checkAt = 0; float startDist = 0; bool pauseLogged = false; };
    double lastPickupTick_ = 0;   // host: last UpdatePendingPickups (paused time is not counted)
    std::unordered_map<kc::Handle, PendingPickup, kc::HandleHash> pickups_;   // host: character -> item it goes to take             // client: last damage number shown on each               // client: "<char>|<anim>" -> last attempt
    struct PendingTalk {
        kc::Handle npc;
        double until = 0, nearSince = 0;
    };
    std::unordered_map<kc::Handle, PendingTalk, kc::HandleHash> pendingTalks_;   // host: client's character -> NPC it walks to talk to
    std::mutex toastMutex_;
    std::vector<std::string> toasts_;
    std::vector<std::string> recentToasts_;   // tests: the last 8 (under toastMutex_)

    // ---- 0.3.5 night-posture (A_FAIRE 16/10 points 7, 8, 10, 12)
public:
    int LeaveMachinesOf(kenshi::Character* c);   // host: off every machine / dummy / chair that lists it as operator (workshop.cpp)
    static inline std::atomic<uint64_t> bedsRefused{0};      // client: local bed entries of host-driven copies refused (hk_setInBed)
    static inline std::atomic<uint64_t> stealthImposed{0};   // client: local stealth states replaced by the host's (hk_setStealthMode)
    uint64_t ordersCleared = 0;                               // client: copies whose leftover orders were cleared (tests)
private:
    std::unordered_set<kc::Handle, HandleHash> hostSneaking_;                  // client: the host's character sneaks (Progress kModeSneaking)
    std::unordered_map<kc::Handle, double, HandleHash> stayDownToldAt_;        // client: last "stays down here while the host's stands" line
    struct OrderDrop { int rethinks = 0, clears = 0; double clearedAt = -1e9; bool told = false; };
    std::unordered_map<kc::Handle, OrderDrop, HandleHash> orderDrop_;          // client: leftover tasks and orders of a copy (save)
    std::unordered_map<kc::Handle, double, HandleHash> traceClearedAt_;        // client: captivity leftovers cleared (EnsureFree)
    std::unordered_set<kc::Handle, HandleHash> statsToldBad_;                   // host 0.3.9: "skill block not readable" said once per character
    std::unordered_map<kc::Handle, double, HandleHash> sneakToldAt_;           // host: "stealth order on but not sneaking" line
    void NoteStealthOrder(const kc::Handle& h, kenshi::Character* c, uint16_t modes);   // host: diagnostics of point 8
    void ClearCaptivityTraces(const kc::Handle& h, kenshi::Character* c);              // client: free on the host, marks here cleared (prisons.cpp)
    void DropLeftoverTasks(const kc::Handle& h, kenshi::Character* c, double now);     // client: tasks and orders a copy brought from the save

    static inline std::atomic<std::shared_ptr<const HookView>> view_{std::make_shared<const HookView>()};
    static inline std::atomic<bool> clientActive_{false};
};

KenshiWorld* TheWorld();   // set by the plugin entry point
// Test commands of the workshop (research, crafting benches, machines, power): plugin/workshop.cpp.
std::string WorkshopCommand(kc::Session& s, KenshiWorld& w, std::istringstream& in, const std::string& cmd, bool& handled);

} // namespace kcp
