// Kenshi 1.0.68 (Steam, x64) memory layout and functions used by KenshiCoop.
//
// Every address here was located by static analysis of kenshi_x64.exe (SHA-256 below):
// RTTI vtables, string cross-references, and KenshiLib's 1.0.65 layout translated through 693
// vtable anchors. Each hooked/called function also carries its first prologue bytes, which are
// re-checked at startup; on any mismatch the plugin stays disabled instead of risking a crash.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "kc/loot.h"
#include "kc/protocol.h"

namespace kenshi {

// SHA-256 of the supported kenshi_x64.exe ("Kenshi 1.0.68 - x64 (Newland)", Steam).
inline constexpr char kSupportedExeSha256[] = "A596AB4E407C67B58599C54FFB32DC1BF2B64510CDEBD3FA9359EF05A576AEB1";

// ---------------------------------------------------------------- RVAs
namespace rva {
inline constexpr uintptr_t GameWorldInstance = 0x2134110;   // global `GameWorld ou` object
inline constexpr uintptr_t HandleTable = 0x2133f90;         // first arg of the hand resolver
inline constexpr uintptr_t GameClockOwner = 0x21303d0;      // pointer; +0xA0 = in-game hours (double)
inline constexpr uintptr_t SaveUsesUserPath = 0x2133573;    // bool: SaveManager uses userSavePath, else localSavePath
inline constexpr uintptr_t TradeGui = 0x21337B0;            // the GUI object showTradeWindow() is called on
inline constexpr uintptr_t WeatherSystem = 0x2128190;       // pointer; +0 = WeatherRegion* where the camera is
inline constexpr uintptr_t TradePartnersHead = 0x2132BE8;   // std::map<InventoryGUI*, InventoryTradeData> of the open trade windows: head node
inline constexpr uintptr_t TradePartnersSize = 0x2132BF0;   //                                                                   size
inline constexpr uintptr_t MouseInventory = 0x2132B58;      // pointer to the item being dragged (+0x30 Item*)
inline constexpr uintptr_t GameNew = 0xED6504;              // the game's operator new (its CRT's)
inline constexpr uintptr_t GameDelete = 0xED64FE;           // the game's operator delete
inline constexpr uintptr_t VtShopTrader = 0x1736D48;        // ShopTrader (RTTI checked): the merchant side of a trade window
inline constexpr uintptr_t VtInventoryTraderGUI = 0x1707618; // InventoryTraderGUI (RTTI checked): that side's window
inline constexpr uintptr_t VtLektor = 0x168BAF0;            // lektor<RootObject*> (the game's small vector)
// ---- diplomacy
inline constexpr uintptr_t UniqueNPCManager = 0x212EB00;    // pointer to UniqueNPCManager (made by its getter 0x354560): boost::unordered_map<GameData*, UniqueCharacterState>
inline constexpr uintptr_t TownList = 0x2134100;            // pointer to TownList (+0x50 lektor<TownBase*>)
// ---- host multipliers
inline constexpr uintptr_t GlobalConstants = 0x2133DD0;     // static `GlobalConstants con` (KenshiLib 0x2130CE0 + 0x30F0), setup 0x86B2B0
inline constexpr uintptr_t GC_healRate = 0x6C, GC_healRateResting = 0x70, GC_expGain = 0x138;

inline constexpr uintptr_t VtCharacter = 0x16f9eb8;
inline constexpr uintptr_t VtCharacterHuman = 0x16f2848;
inline constexpr uintptr_t VtCharacterAnimal = 0x16f2208;
inline constexpr uintptr_t VtGameWorld = 0x1722608;
inline constexpr uintptr_t VtPlayerInterface = 0x171a2b8;
inline constexpr uintptr_t VtCharMovement = 0x16fcc88;
inline constexpr uintptr_t VtAI = 0x16fa3e8;
inline constexpr uintptr_t VtCombatClass = 0x16f6698;
inline constexpr uintptr_t VtCombatClassAI = 0x16f67b8;
inline constexpr uintptr_t VtHand = 0x16852d0;
inline constexpr uintptr_t VtEffectGroupPoint = 0x168be10;        // point effects: lightning, static points
inline constexpr uintptr_t VtEffectGroupWandering = 0x168be58;    // wandering storms and gas clouds
inline constexpr uintptr_t VtEffectHandlerPoint = 0x168c0a8;
inline constexpr uintptr_t VtEffectHandlerWandering = 0x168c128;
// ---- map markers
inline constexpr uintptr_t ManagementScreenSingleton = 0x212F4F8;   // ManagementScreen* (the map, squads, research... window)
inline constexpr uintptr_t VtManagementScreen = 0x16dcdf0;
inline constexpr uintptr_t MarkerColourEnemy = 0x212F558;           // MapScreen::MarkerColourEnemy (what getMarkerColor returns for an enemy)
inline constexpr uintptr_t VtPortraitCell = 0x16d26f8;              // PortraitMainCellView
inline constexpr uintptr_t VtCharacterNameTag = 0x1703950;          // CharacterNameTag (the name above a squad character's head)
} // namespace rva

struct FunctionSig {
    const char* name;
    uintptr_t rva;
    uint8_t prologue[12];
};

// Functions we hook or call. Index into this table with the Fn enum.
enum Fn : int {
    FnMainLoop,                 // void GameWorld::mainLoop_GPUSensitiveStuff(float)
    FnPlayerMove,               // void PlayerInterface::playerMove(const Vector3&, Building*)
    FnAddOrderSelected,         // void PlayerInterface::addOrderSelectedCharacters(Building*, TaskType, RootObject*, bool, bool, const Vector3&)
    FnNewPlayerTaskSelected,    // void PlayerInterface::newPlayerTaskSelectedCharacters(TaskType, const hand&, Building*, const Vector3&, bool)
    FnSetOrderSelected,         // void PlayerInterface::setOrderSelectedCharacters(StandingOrder)
    FnStopCharactersMovement,   // void PlayerInterface::stopCharactersMovement()
    FnPlayerMoveOrderDefault,   // void Character::playerMoveOrderDefault(Building*, RootObject*, const Vector3&)
    FnAIUpdate4Frame,           // void AI::update4Frame(float)
    FnAIPeriodicUpdate,         // void AI::periodicUpdate(float)
    FnSetFrameSpeedMultiplier,  // void GameWorld::setFrameSpeedMultiplier(float)
    FnUserPause,                // void GameWorld::userPause(bool)
    FnHandleResolve,            // RootObject* resolve(HandleTable*, const hand*, bool)
    FnTogglePause,              // void GameWorld::togglePause(bool)
    FnSetGameSpeedUi,           // void GameWorld::<speed buttons' setter>(float speed, bool sound)   (0x787E40: also shows the speed buttons)
    FnCharMovementUpdate,       // void CharMovement::update(float)   (vtable +0x58: path, turning)
    FnMedApplyDamage,           // void MedicalSystem::applyDamage(HealthPartStatus*, const Damages&, bool loadingSavestate, bool canSever, const Vector3& force)
    FnMedKnockout,              // void MedicalSystem::knockout(float skill01)
    FnDeclareDead,              // void Character::declareDead()
    FnSaveManagerGet,           // static SaveManager* SaveManager::getSingleton()
    FnSaveManagerSave,          // void SaveManager::save(const std::string& name, bool autosave)   (deferred)
    FnSaveManagerLoad,          // void SaveManager::load(const std::string& name)                  (deferred)
    FnCreateRandomCharacter,    // RootObject* RootObjectFactory::createRandomCharacter(Faction*, Vector3, RootObjectContainer*, GameData*, Building*, float age)
    FnWorldDestroy,             // bool GameWorld::destroy(RootObject*, bool justUnloaded, const char* debugInfo)
    FnEndCombatMode,            // void Character::endCombatMode()
    FnRagdollMode,              // void Character::ragdollMode(bool on, RagdollPart::Enum part)
    FnRegionUpdateBT,           // void WeatherRegion::updateBT()          (background thread: advances weather)
    FnSeasonGetNewWeather,      // void Season::getNewWeather()            (random pick of the next weather)
    FnInstanceSetupWeather,     // void WeatherInstance::setupWeather(Weather*)
    FnCreateItem,               // Item* RootObjectFactory::createItem(GameData*, const hand&, GameData* company, GameData* material, int level, Faction*)
    FnShowTradeWindow,          // void ForgottenGUI::showTradeWindow(const hand& a, const hand& b, TradeWindowType)   (deferred)
    FnIsRagdoll,                // bool Character::isRagdoll() const   (lying in ragdoll, or carried)
    FnRecruit,                  // bool PlayerInterface::recruit(Character*, bool editor)
    FnAddTaskNearest,           // void PlayerInterface::addTaskNearestSelectedCharacter(Building*, TaskType, RootObject*, bool shift, const Vector3&, bool noAnimals)
    FnAddJobSelected,           // void PlayerInterface::addJobSelectedCharacters(TaskType, RootObject*, bool shift, bool add, const Vector3&)
    FnEffectHandlerCtor,        // EffectHandler::EffectHandler(GameData* effect, AreaBiomeGroup*, const Vector3& pos)
    FnEffectAffectObjects,      // void EffectHandler::affectObjects()   (a weather effect hurts the characters it reaches)
    FnEffectStop,               // void EffectHandler::stop()            (fades out; removed once faded)
    FnRegionUpdateEffects,      // void WeatherRegion::updateWeatherEffects()   (replaces the effect groups after a weather change)
    FnAnimStartCombat,          // void AnimationClass::startCombatAnimation(CombatTechniqueData*, float speed, std::string extra)
    FnAnimRunCombat,            // void AnimationClass::runCombatAnimation(CombatTechniqueData*, float speed, std::string extra)
    FnAnimEndCombat,            // void AnimationClass::endCombatAnimation()
    FnAnimPlayAction,           // void AnimationClass::playAction(AnimationData*, float speedMult, float initialWeight, bool isStumble)
    FnAnimStopAction,           // bool AnimationClass::stopAction()
    FnAnimStopActionNamed,      // bool AnimationClass::stopAction(const std::string& name)
    FnAnimStartStumble,         // void AnimationClass::startStumble(AnimationData*)
    FnAnimEndStumble,           // void AnimationClass::endStumble()
    FnAnimSetCombatMode,        // void AnimationClass::setCombatMode(bool)
    FnAnimSetCarryMode,         // void AnimationClass::setCarryMode(bool carried, bool left, bool right)
    FnDrawWeapon,               // bool CharacterHuman::drawWeapon(Item*, std::string lastSection)
    FnSheatheWeapon,            // void CharacterHuman::sheatheWeapon()
    FnAnimGuardLegs,            // void AnimationClass::setCombatModeLegsIdle(bool)
    FnAnimGuardUpper,           // void AnimationClass::setCombatModeUpperIdle(bool)
    FnSingleAnimUpdate,         // void AnimationClassBase::SingleAnimation::update(float masterTime, float frameTime, bool sounds)
    FnRunAnimationLayer,        // void AnimationClass::runAnimation(AnimationData*, float speed, AnimationLayerEnum, float blend)
    FnSectionCanItemGoHere,     // bool InventorySection::canItemGoHere(Item*, int x, int y)
    FnSectionValidPosition,     // bool InventorySection::getValidInventoryPosition(Item*, int& x, int& y)
    FnSectionFootprintTaken,    // bool InventorySection::existsItemInFootprint(Item*, int x, int y)
    FnPickupItem,               // void PlayerInterface::pickupItem(Item*)   (the player's "pick up" order)
    FnGiveItem,                 // bool Character::giveItem(Item*, bool dropOnFail, bool destroyOnFail)   (pickups go through it)
    FnDropItemHuman,            // void CharacterHuman::dropItem(RootObject*)
    FnCreateScreenLabel,        // ScreenLabel* ForgottenGUI::createScreenLabel(const std::string&, const Colour&, LabelSize, RisingSpeed)
    FnLabelSetTracking,         // void ScreenLabel::setTracking(const hand&, const Vector3& offset)
    FnLabelSetColor,            // void ScreenLabel::setColor(const Colour&)
    FnReassessCollapse,         // void MedicalSystem::reassessCollapseMode(bool medic, bool agony)   (decides a collapse)
    FnAnimationSelection,       // void AnimationClass::animationSelection(float time)   (picks what to play each frame)
    FnTrackAnimationMovement,   // void CharMovement::trackAnimationMovement(bool)   (animations move the character)
    FnCombatMovementUpdate,     // void CharMovement::combatMovementUpdate(float, const Vector3& pos, const Vector3& dir, bool moving, Vector3& repulsion, Vector3& facingOut, bool defensive, swordStateEnum, float raceSpeedMult)
    FnIncreaseStat,             // void increaseStat(float& stat, float amount, float upperLimit)   (every experience gain ends here)
    FnObjectSelected,           // void PlayerInterface::objectSelected(RootObject*, bool select)
    FnUnselectAll,              // void PlayerInterface::unselectAll()
    FnDialogueSay,              // void Dialogue::say(const std::string& text, DialogLineData* line)   (every speech bubble)
    FnDialogueSetInDialog,      // void Dialogue::setInDialog(bool on)   (shows / hides the conversation window)
    FnDialogueSetResponses,     // void Dialogue::setResponesGUI()   (the answers into the window)
    FnDialogueSetReplyText,     // void Dialogue::setConversationReplyGUI()   (what the other one says into the window)
    FnDialogueReplyClicked,     // void Dialogue::replyClicked(int)
    FnDialogueSendEvent,        // bool Dialogue::sendEvent(Character*, EventTriggerEnum)
    FnDialogueSendEventOverride,// bool Dialogue::sendEventOverride(Character*, EventTriggerEnum, bool)
    FnDialogueStartConversation,// bool Dialogue::startConversation(Character*, DialogLineData*, EventTriggerEnum, bool)
    FnDialogueStartPlayerConversation,// bool Dialogue::startPlayerConversation(Character*, DialogLineData*)
    FnDialogueDoActions,        // void Dialogue::_doActions(DialogLineData*)   (recruit, bounties, relations... of a line)
    FnTaskSystemUpdate,         // void AITaskSytem::update(Vector3 position, float time)   (runs the current task)
    FnSensoryDialogAssessment,  // void SensoryData::dialogAssessmentUpdate(float, bool)   (notices crimes, decides to talk)
    FnSensoryAssessCrimes,      // void SensoryData::assessCrimes(Character*)
    FnBlackboardUpdate,         // void Blackboard::update(float)   (squad AI)
    FnBlackboardPeriodic,       // void Blackboard::periodicUpdate(float)
    FnFactionWarPeriodic,       // void FactionWarMgr::periodicUpdate()   (raids, campaigns)
    FnUniqueSquadPeriodic,      // void FactionUniqueSquadManager::periodicUpdate(float)
    FnAffectRelationsAmount,    // void FactionRelations::affectRelations(Faction*, float amount, float mult)
    FnAffectRelationsEvent,     // void FactionRelations::affectRelations(Faction*, FactionEvent, float mult)
    FnSetRelation,              // void FactionRelations::setRelation(Faction*, float)
    FnSetCrime,                 // bool BountyManager::setCrime(CrimeEnum, Faction*, const hand&)
    FnAssignBounty,             // void BountyManager::assignBountyForCrimes(Faction*)
    FnFocusCamera,              // void PlayerInterface::focusCameraSelectedCharacter()
    FnSquadAddCharacterAt,      // void ActivePlatoon::addCharacterAt(RootObject*, int index)   (moves a character into a squad)
    FnCreateSquad,              // ActivePlatoon* PlayerInterface::createSquad()
    FnCloseCharacterEditor,     // void ForgottenGUI::closeCharacterEditor()   (only the editor's confirm button calls it)
    FnShowCharacterEditor,      // void ForgottenGUI::showCharacterEditor(lektor<Character*>, CharacterEditMode, const vector<GameDataReference>* races)
    FnSetAppearanceData,        // void Character::setAppearanceData(GameDataCopyStandalone*)
    FnMapBool, FnMapString, FnMapInt, FnMapFloat, FnMapVec3, FnMapQuat,   // GameData value maps: operator[](const std::string&) -> pair*
    FnStringAssign,             // std::string& std::string::assign(const std::string&, size_t pos, size_t n)
    FnCharAddOrder,             // void Character::addOrder(Building* dest, TaskType, RootObject* subject, bool shift, bool clear, const Vector3&)
    FnCharAddJob,               // void Character::addJob(TaskType, RootObject* subject, bool shift, bool add, const Vector3&)
    FnSetStandingOrder,         // void Character::setStandingOrder(StandingOrder, bool on)
    FnPickupCharacter,          // void Character::pickupObject(Character* who)   (puts a body on the shoulder)
    FnDropCarried,              // void Character::dropCarriedObject(bool ragdollHim, bool removeOnly)
    FnSetCurrentPlatoon,        // bool PlayerInterface::setCurrentPlatoon(Platoon*)   (the squad the squad bar shows)
    FnShowLoadWindow,           // void SaveManager::showLoad()   (the game's "Load" window)
    FnReThinkAIAction,          // void Character::reThinkCurrentAIAction()   (drops what it is doing, the game's own way)
    FnGetOwnerships,            // Ownerships* Character::getOwnerships()   (the player faction's for ours, the squad's for NPCs)
    FnInteriorShopFurniture,    // void BuildingInterior::<shop furniture>(lektor<Building*>&)   (what a merchant's trade window sells from)
    FnGetNpcTrader,             // static Character* InventoryGUI::getNPCTrader()   (the merchant of the open trade window)
    FnCharTakeMoney,            // bool Character::takeMoney(int)   (negative: gives)
    FnRClickAutoTrade,          // TradeResult* InventoryGUI::RClickAutoTrade(TradeResult*, const std::string& section, int x, int y, InventoryGUI* to, bool thievery, bool first)
    // ---- lot B: factions
    FnGetRelationData,          // RelationData* FactionRelations::getRelationData(Faction*)   (creates the entry if missing)
    FnBountyMapIndex,           // pair<Faction* const, Bounty>* BountyManager's unordered_map<Faction*, Bounty>::operator[](Faction* const&)   (creates)
    // ---- lot A: doors
    FnDoorOpen,                 // bool DoorStuff::openDoor()   (closed -> opening, plays the sound)
    FnDoorClose,                // bool DoorStuff::closeDoor()   (open -> closing; refused when broken)
    FnDoorLock,                 // void DoorStuff::lockDoor()   (locks it now if closed, else once closed)
    FnDoorUnlock,               // void DoorStuff::unlockDoor()
    FnDoorOpenButton,           // void DoorStuff::openButton(DataPanelLine*)   (the door panel's open/close button)
    FnDoorLockButton,           // void DoorStuff::lockButton(DataPanelLine*)   (the door panel's lock toggle)
    // ---- end lot A
    // ---- lot D: prisons
    FnSetPrisonMode,            // void Character::setPrisonMode(bool on, UseableStuff* cage)   (in / out of a cage or prison)
    FnSetChainedMode,           // void Character::setChainedMode(bool on, const hand& owner)   (shackles on / off; may create the shackles)
    FnSetSlaveState,            // void StateBroadcastData::setSlaveState(SlaveStateEnum)   (enslaved, escaping, ex-slave)
    // ---- lot C: ranged
    FnGunShoot,                 // void GunClass::shoot(Character* me, RootObject* target, StatsEnumerated stat, const Vector3& aimpos)   (fires one projectile)
    FnProjectileGet,            // Projectile* <projectile pool>::get(const std::string& mesh, const std::string& material)   (shoot's projectile)
    // ---- lot E: buildings
    FnCreateFromPreviews,       // void <PreviewGroup>::createBuildings()   (build mode: builds every placed preview of the group)
    FnCreateBuilding,           // Building* RootObjectFactory::createBuilding(GameData*, Vector3, TownBase*, Faction*, Quaternion, FactoryCallbackInterface*, Layout* furnitureOf, Building* doorOf, GameSaveState*, Building* indoorsOf, bool invisible, bool completed, bool isFoliage, int floor, bool outsideFurniture)
    FnBuyMeCallback,            // void Building::buyMeCallback(int answer)   (2: the player confirmed the purchase)
    FnConfirmDismantle,         // void Building::confirmDismantle(int answer)   (2: the player confirmed)
    FnAddConstructionProgress,  // void Building::addConstructionProgress(float amount)   (a worker builds)
    FnAddDismantleProgress,     // bool Building::addDismantleProgress(float amount)   (a worker dismantles)
    FnClearUsageNodes,          // void Building::clearUsageNodes()
    FnCalculateSaleValue,       // int Building::calculateSaleValue()   (price of a building for sale)
    // ---- admin console
    FnHealCompletely,           // void Character::healCompletely()   (every wound, blood, KO)
    FnShowInventoryBuilding,    // InventoryGUI* ForgottenGUI::showInventoryBuilding(const hand& owner)   (a building's own inventory panel)
    // ---- fix G5: a character's job list (the Tâches panel)
    FnCharRemovePermajob,       // void Character::removePermajob(int slot)   (the panel's cross on a job)
    FnCharMovePermajob,         // void Character::movePermajob(int from, int to)   (a job dragged in the panel)
    FnCharRemoveJob,            // void Character::removeJob(TaskType)   (every job of that kind)
    FnCharGetPermajob,          // TaskType Character::getPermajob(int slot) const
    FnCharPermajobCount,        // int Character::getPermajobCount() const
    FnCMSetPositionAndTeleport, // void CharMovement::_setPositionAndTeleport(const Vector3&, int floor)   (floor >= 0: floorGroup = floor + 9)
    // ---- placement validity: what build mode checks before it accepts a placement (plugin/buildings.cpp)
    FnTerrainHeight,            // float UtilityT::getTerrainHeight(float x, float z)   (the ground, water ignored; -99 where no terrain is known)
    FnTerrainWithWaterHeight,   // float UtilityT::getTerrainWithWaterHeight(float x, float z)   (max(ground, 100): build mode's heights are relative to it)
    FnIsIndoors,                // Building* UtilityT::isIndoors(const Vector3&)   (the building whose interior holds that point)
    FnGetNearestTown,           // Town* TownList::getNearestTown(const Vector3&, Faction* owner, Town* except, Faction* mine, TownType)
    FnWithinBordersRange,       // bool TownBase::withinBordersRange(const Vector3&, float mult) const
    FnGetNearestWithinItsRadius,// TownBase* TownList::getNearestWithinItsRadius(const Vector3&, bool skipPlayerTowns) const
    // ---- diplomacy
    FnUniqueMapIndex,           // pair<GameData* const, UniqueCharacterState>* UniqueNPCManager's unordered_map<GameData*, UniqueCharacterState>::operator[](GameData* const&)   (creates)
    FnTownSetOverride,          // void TownBase::setOverride(GameData* override)   (+0x338, type, public, no-foliage range, and the override's faction)
    FnTownSetFaction,           // void TownBase::setFaction(Faction*, bool)   (vt 0xA0: moves the town to that faction's town list)
    // ---- map markers (plugin/map.cpp)
    FnMapWorldToCoords,         // TPoint<int> MapScreen::worldToMapCoords(const Vector3&)   (ret via hidden ptr; the map screen's projection)
    FnMapMarkerColor,           // static const MyGUI::Colour& MapScreen::getMarkerColor(RootObjectBase*)   (ally / neutral / enemy / player dot)
    FnWarCurrentCampaign,       // CampaignInstance* FactionWarMgr::getCurrentCampaign(Platoon*)   (the raid or attack wave a squad belongs to, or null)
    FnPortraitCellUpdate,       // void PortraitMainCellView::update(const IBDrawItemInfo&, PortraitData*)   (a squad bar portrait is (re)drawn)
    FnPortraitCellDtor,         // PortraitMainCellView::~PortraitMainCellView()
    FnMainBarUpdateCurrent,     // void MainBarGUI::updateCurrentPlatoon()   (the shown squad's tab: one PortraitData per member, set into its ItemBox)
    // ---- ground drops
    FnInventoryDropItem,        // void Inventory::dropItem(Item*)   (inventory window drag to the world: callbackObject->dropItem, then removeItemDontDestroy)
    FnDropItemAnimal,           // void CharacterAnimal::dropItem(RootObject*)   (pack animals)
    // ---- crash report
    FnWriteCrashDump,           // void writeCrashDump(EXCEPTION_POINTERS*, const char* name)   (the game's crash reporter, called from the
                                //   catch(...) around its main loop: crashDump*.dmp and "Kenshi has crashed"; no unhandled-exception filter sees that crash)
    // ---- conversations
    FnDialogueEndDialogue,      // void Dialogue::endDialogue(bool definitelyTheEnd)   (ends the conversation; off the main thread: queued DT_END_DIALOG)
    // ---- workshop: research, crafting benches, machines, power (plugin/workshop.cpp)
    FnResearchStart,            // bool Research::startResearch(GameData*)   (level check, payCosts, then queued; the research window's only caller)
    FnResearchStop,             // void Research::stopResearch(GameData*)   (out of the queue, back in the available list; nothing refunded)
    FnResearchComplete,         // void Research::completeResearch(GameData*)   (finished set, upgrades, blueprints, enabled buildings and crafts)
    FnResearchPayCosts,         // bool Research::payCosts(GameData*)   (consumes the artifacts / books; called by startResearch only)
    FnResearchProgress,         // void Research::progressResearch(float)   (the researchers' work on the first queued tech)
    FnResearchIsInQueue,        // bool Research::isInQueue(GameData*)
    FnLearnResearch,            // bool Item::learnResearch()   (a blueprint read from the inventory: completeResearch of its tech)
    FnCraftAdd,                 // CraftingItem* CraftingBuilding::_addCraft(GameData* base, GameData* material, float progress, YesNoMaybe crit)
    FnCraftRemove,              // void CraftingBuilding::_removeCraft(int index)
    FnCraftQueueAdd,            // void CraftingQueue::addCraftButton(MyGUI::Widget*)   (our name: the crafting window's add, reads "id"/"id2", calls _addCraft)
    FnCraftQueueRemove,         // void CraftingQueue::removeCraftButton(MyGUI::Widget*)   (our name: the X of an order, reads "index", calls _removeCraft)
    FnCraftQueueRemoved,        // void CraftingQueue::craftRemoved(int, const CraftItemViewData&)   (our name: an order dragged out of the list)
    FnCraftQueueRepeat,         // void CraftingQueue::repeatButton(MyGUI::Widget*)   (our name: toggles CraftingBuilding +0x4CC)
    FnStopOperating,            // void UseableStuff::stopOperating(const hand&)   (erases it from the operator set +0x3D0)
    FnOperatorSetInsert,        // pair* std::set<hand>::insert(pair* ret, const hand&, bool)   (the operator set's insert, as tryOperate calls it)
    FnUpdatePowerGrid,          // void Town::updatePowerGrid()   (Town vt 0x2B8: generators, batteries and consumers of a town, totals at +0x470)
    FnTogglePowerButton,        // void UseableStuff::togglePowerButton(DataPanelLine*)   (the building panel's power switch)
    FnToggleBattButton,         // void UseableStuff::toggleBattButton(DataPanelLine*)   (the building panel's battery switch, +0x3B4)
    FnRefreshResearchList,      // void ManagementScreen::refreshResearchList()
    FnResearchCheckRequirements, // bool Research::checkRequirements(GameData*, bool twoLevels, bool checkCost)   (tests: what can be researched now)
    // ---- squad window (plugin/squads.cpp)
    FnSquadSwapCharacters,      // void ActivePlatoon::swapCharacters(int indexA, int indexB)   (a portrait dropped on another of its squad; index 0 leads)
    FnChangePlatoonIndex,       // void Faction::changePlatoonIndex(Platoon*, int index)   (a squad dragged in the squad window: the squads' order)
    FnDestroyPlatoon,           // void Faction::destroyPlatoon(Platoon*)   (the squad window's cross on an empty squad)
    FnSquadSetName,             // void ActivePlatoon::setName(const std::string&)   (writes Platoon::name)
    FnCharGetPermajobData,      // const Tasker* Character::getPermajobData(int slot) const   (a job's subject hand +0x10, location +0x58)
    // ---- game clock (ClockSync snaps)
    FnClockSetHourOfDay,        // void GameClock::setHourOfDay(float hours 0..24)   (our name: the object at rva::GameClockOwner; a new game calls it with 0 then sets day 1)
    // ---- per-player streaming (0.3.1)
    FnMedAddWound,              // ? MedicalSystem::addWound(this, bool, int, ptr, 4 stack args)   (makes the damage number, only if the character is in the camera's view: CH_inView)
    FnCharUpdateView,           // uint8 Character::updateView()   (our name, 0x5C9F60: sets CH_inView +0x1A9 every frame from the camera; player-faction characters always in view)
    FnSetInBed,                 // void Character::setInBed(bool on, UseableStuff* bed)   (our name, 0x32E2F0: inSomething 1, inWhat = the bed's hand, the bed's vt 0x4F8 takes it in; setBedMode-like)
    // ---- inventories (v0.3.2: backpack corruption)
    FnItemIsStackable,          // int Item::isStackable(InventorySection*) const   (the most of that item one cell holds: 1 for weapons, armour, backpacks; else game data "stackable", with the section's stacking bonus)
    FnSectionRemoveItem,        // bool InventorySection::removeItem(Item*)   (out of its cells, then its parent inventory's list (+0xC8, vt 0x50 -> _removeFromList))
    // ---- 0.3.2: build mode and the camera's tracked character
    FnBuildModeInstance,        // PlayerBuildMode* <getInstance>()   (our name, 0x296D10: made on first use, kept at 0x212DE48; the B key (0x7884D9) and the main bar's button use it)
    FnBuildModeActivate,        // void PlayerBuildMode::activate(bool levelEditor)   (our name, 0x4E65E0: GameWorld::togglePause(true) first, then the BuildModeWindow at +0x28)
    FnBuildModeDeactivate,      // void PlayerBuildMode::deactivate()   (our name, 0x4D1870: deletes the window +0x28, then togglePause(false))
    FnBuildModeIsActive,        // bool PlayerBuildMode::isActive() const   (our name, 0x4D1860: +0x28 != null)
    FnStopTrackCharacter,       // void PlayerInterface::stopTrackCharacter()   (0x7F2780: +0x270 = none, +0x290 = -1, Camera::stopFollowing; called by CameraClass::move and teleport)
    // ---- farms (plugin/workshop.cpp, 0.3.2)
    FnFarmDestroyAPlant,        // bool FarmBuilding::destroyAPlant()   (the plant at +0x528 harvested: age -10, hidden, +0x528 one more; what the farmer's harvest calls)
    FnFarmReset,                // void FarmBuilding::resetFarm()   (replants: new young ages, +0x528 harvested, +0x51C died, +0x520 cleared back to 0)
    // ---- animal shops (plugin/shops.cpp): the dialogue's CHOOSE_ANIMALS_BUYING (action 0x30 of Dialogue::_doActions)
    FnAnimalTradeCtor,          // AnimalTradingHandler* <ctor>(this, Character* seller, Character* buyer, lektor<Character*>* animals, int basePrice)   (our name, 0x6A9440)
    FnAnimalTradeConfirm,       // bool <AnimalTradingHandler>::confirm()   (vt 0, 0x6AAC20: recruits the ticked animals, takes the cats)
    FnCharTradeHandlerDtor,     // CharacterTradingHandler::~CharacterTradingHandler()   (non-deleting; the window frees it with the CRT's delete)
    FnCharTradeWindowCtor,      // CharacterTradingWindow::CharacterTradingWindow(CharacterTradingHandler*)   (deletes the previous Instance)
    FnCharTradeWindowShow,      // void CharacterTradingWindow::show(bool)   (false: close(), which frees the handler and the window)
    FnCharTradeConfirmButton,   // void CharacterTradingWindow::confirmButton(MyGUI::Widget*)   (handler->confirm(); true: handler freed, window closed)
    // ---- prospecting (plugin/shops.cpp)
    FnProspectButton,           // void OrdersPanel::prospectingButton(MyGUI::Widget*)   (toggles the window; else addOrder(150) on the chosen character)
    FnProspectSingleton,        // static ProspectingWindow* ProspectingWindow::getSingleton()
    FnProspectShow,             // void ProspectingWindow::showT(const Vector3& pos, float skill, const std::string& name)   (what task 150 calls once done)
    FnCameraTarget,             // Vector3* GameWorld::<camera target>(Vector3* out)   (our name, 0x785F90: PlayerInterface+0x30 camera's node position)
    FnNearestSelected,          // Character* PlayerInterface::<selected character nearest>(const Vector3&)   (our name, 0x7F4BA0)
    // ---- 0.3.4: a client's right click on a character, and the game's "can talk" check
    FnCharacterCursor,          // void PlayerInterface::<character under the cursor>(Character*)   (our name, 0x7FB410: the cursor over a character; with +0x2F3, right click this frame, it gives the order: talk, attack, loot...)
    FnCharacterCanTalk,         // bool Character::<can be talked to>()   (our name, 0x67AC00: its Dialogue, +0x280, has a "talk to me" line for the nearest selected character)
    // ---- 0.3.4: admin teleport ends the walk and the orders (A_FAIRE 12/10 point 10)
    FnAiTasksClear,             // void AITaskSystem::<clear tasks>()   (our name, 0x5074A0: deletes every queued order (+0x80, count +0x78); what PlayerInterface::stopCharactersMovement (0x7F6470) calls on Character+0x650 -> +0x20 after CharMovement::halt; permanent jobs untouched)
    // ---- 0.3.4: player colours on the game's own names above the heads (plugin/map.cpp)
    FnNameTagUpdate,            // void CharacterNameTag::<update>()   (our name, 0x6E8100: vtable slot 1, every frame for each name tag: places it, and when +0x18 is set gives NameText its colour and caption)
    // ---- 0.3.4: admin teleport of a knocked-out body (its body's scene node anchor)
    FnAnimSetPosition,          // void AnimationClass::<set position and direction>(const Vector3& pos, const Vector3& dir)   (our name, 0x5B18F0: +0x258 = pos lowered by +0x2C8 - +0x2CC, the anchor the animation update 0x5B5590 puts the scene node back on; called by CharMovement's update 0x65FFA0; a zero dir leaves the orientation)
    // ---- 0.3.4: the Tâches panel rebuilt when a job list changes from elsewhere (kenshi::RefreshJobsPanel)
    FnGuiRefreshJobs,           // void ForgottenGUI::<refresh jobs panel>()   (our name, 0x6E2050 on TheGui 0x21337B0: MainBarGUI (+0x10)'s job list rebuilt for the GUI's hand +0x2C0, the character shown; what newPlayerTaskSelectedCharacters calls at its end)
    // ---- 0.3.5 night-posture: a copy sneaks when the host's does (A_FAIRE 16/10 point 8)
    FnSetStealthMode,           // void Character::setStealthMode(int)   (our name, 0x5C7E20, vt 0x370; writes +0xE0, 1 = sneaking; Character::update 0x5D00B0 calls it every frame)
    // ---- 0.3.5 (night-stream): squads of the host's characters filled by a client's own game
    FnFactoryCreate,            // RootObject* RootObjectFactory::create(GameData*, const Vector3*, bool, a5, const Quaternion*, a7, RootObjectContainer* owner (an ActivePlatoon for a squad member), record, bool, a11, float)   (12 arguments, docs/MOTEUR.md)
    FnSetSquadLeader,           // void ActivePlatoon::setSquadLeader(Character*)   (writes +0xA0 and the leader's hand in Platoon +0x130)
    // ---- 0.3.5 lot 4 (night-items): loot window to the ground, worn clothes rebuilt on clients
    FnMouseDropToWorld,         // void ItemOnMouse::<drop to world>()   (our name, 0x7136A0: the item on the mouse released over no window; dropped through Inventory::dropItem only if the source window's InventoryTradeData +9 is set, else back to its source)
    FnSectionIsItemTypeAllowed, // bool InventorySection::isItemTypeAllowed(Item*)   (0x74BC30: the section's whitelist, the owner's race filter, armour-only, the item's slot type; what canItemGoHere asks after +0xD0)
    // ---- 0.3.5 lot 5 (night-actions): slave shops (dialogue actions 0x2A buy / 0x29 sell), progress bars, disguise
    FnSlaveBuyCtor,             // SlaveBuyingHandler* <ctor>(this, Character* seller, Character* buyer, lektor<Character*>* slaves, int basePrice)   (our name, 0x6A7970, vtable 0x16FFA60)
    FnSlaveSellCtor,            // SlaveSellingHandler* <ctor>(this, Character* slaver, Character* seller, lektor<Character*>* chars, int basePrice)   (our name, 0x6A6F50, vtable 0x16FF920)
    FnSlaveBuyConfirm,          // bool <SlaveBuyingHandler>::confirm()   (vt 0, 0x6ADD20: frees the ticked slaves, they follow the buyer and talk; takes the cats)
    FnSlaveSellConfirm,         // bool <SlaveSellingHandler>::confirm()   (vt 0, 0x6A7740: the ticked characters chained as the slaver's slaves; the cats paid)
    FnProgressTaskAdd,          // void ProgressBarTask::<add progress>(Character* who, float amount)   (our name, 0x336E60: +0x80 += amount, then its bar +0x78)
    FnProgressTaskSet,          // void ProgressBarTask::<set progress>(Character* who, float value)   (our name, 0x3375D0: +0x80 = value, then its bar +0x78)
    FnFloatBarCreate,           // FloatingProgressBar* ForgottenGUI::<new floating progress bar>()   (our name, 0x73FAB0: 0x58 bytes, registered in the GUI's floating list)
    FnFloatBarSetProgress,      // void FloatingProgressBar::<set progress>(float 0..1)   (our name, 0x6E3530: +0x48 = clamp(1000 x value))
    FnFloatBarDestroy,          // void ForgottenGUI::<delete floating thing>(FloatingThing*)   (our name, 0x6E9F10: queued, deleted by the GUI's update)
    FnAiDisguiseUpdate,         // void AI::<disguise and stealth update>(float)   (vt 0x48, 0x5A51E0: StateBroadcastData +0x100 / +0x108 from the worn uniform)
    // ---- 23/10: a client's right click on a building
    FnBuildingCursor,           // bool PlayerInterface::<building under the cursor>(Building*, const Vector3&, bool)   (our name, 0x7FC6E0: the cursor over a building; with +0x2F3, right click this frame, it gives the order: loot 26, operate, build...)
    FnGroupSpeed,               // float <movement group>::slowestWalkingSpeed(bool)   (our name, 0x7F5740: "run at the same pace" = the smallest +0xB4 of the group's members; a member whose movement is gone is a null read at 0x14B286, the crash of 23/10 and 26/10)
    FnUpgradeThunkA,            // void <delegate thunk>(Building*, Widget*)   (our name, 0x313D50: `mov rax,[rcx]; jmp [rax+258h]`, what a MyGUI delegate on a virtual member calls: for a Building, its upgrade (0x2A49E0))
    FnUpgradeThunkB,            // the same <delegate thunk> for vtable slot 0x260 (0x313D90, a Building's second upgrade function 0x2A4DB0)
    // ---- 0.3.14: a site's PAUSE CONSTRUCTION button
    FnTogglePauseConstruction,  // void Building::<togglePauseConstruction>(Widget*)   (our name, 0x546F40, vt 0x2A8 of every building class: a click sound, then ConstructionState +1 = !paused)
    // ---- 0.3.15: food shared between the players' squads
    FnCharacterPlatoon,         // ActivePlatoon* Character::<its squad>()   (our name, 0x791B10: +0x658, else from its faction; the food sharing loop 0x5D2B19-0x5D2BD9 reads its members +0x58/+0x60)
    // ---- 0.3.15: a knocked-out character the mod stands up gets its body back (it stayed where it lay)
    FnMoveCreatePhysics,        // void CharMovement::<create its Havok character>()   (our name, 0x661F90: out at once when +0x330; makes +0x320 only when null; the game's get-up calls it at 0x33CB6A)
    FnCount
};
extern const FunctionSig kFunctions[FnCount];

// ---------------------------------------------------------------- field offsets
namespace off {
// GameWorld
inline constexpr uintptr_t GW_frameSpeedMult = 0x700;  // float
inline constexpr uintptr_t GW_player = 0x580;          // PlayerInterface*
inline constexpr uintptr_t GW_paused = 0x8B9;          // bool
inline constexpr uintptr_t GW_charUpdateList = 0x750;  // boost::unordered_set<Character*>: every active character
inline constexpr uintptr_t GW_deathParade = 0x708;     // boost::unordered_map<hand, Character*>: dead bodies
inline constexpr uintptr_t HandMapNode_mapped = 0x30;  // boost unordered_map<hand, T*> node: mapped pointer
inline constexpr uintptr_t GW_gamedataBySid = 0xF0;    // GameDataManager(+0x20)::gamedataSID: boost::unordered_map<std::string, GameData*>
inline constexpr uintptr_t GW_factory = 0x4A0;         // RootObjectFactory*
inline constexpr uintptr_t GW_factionMgr = 0x4A8;      // FactionManager*: +0 lektor<Faction*> participants
inline constexpr uintptr_t MapNode_key = 0x10;         // boost unordered_map<std::string, T*> node: key string
inline constexpr uintptr_t MapNode_mapped = 0x38;      //                                          mapped pointer
inline constexpr uintptr_t GD_name = 0x28;             // GameData: std::string
inline constexpr uintptr_t GD_type = 0x50;             // GameData: itemType
inline constexpr uintptr_t GD_stringID = 0x58;         // GameData: std::string
inline constexpr uintptr_t FAC_data = 0x240;           // Faction: GameData*
inline constexpr uintptr_t Clock_hours = 0xA0;         // double, in the object at rva::GameClockOwner
// What +0xA0 is recomputed from every frame (0x66FF60): day * 24 + the sky clock's hour of day.
inline constexpr uintptr_t Clock_day = 0x08;           // int32: whole days (a new game starts on day 1)
inline constexpr uintptr_t Clock_sky = 0x20;           // pointer: the sky clock
inline constexpr uintptr_t Sky_hourOfDay = 0x1C;       // float 0..24 in the sky clock

// PlayerInterface
inline constexpr uintptr_t PI_selectedCharacters = 0x208;  // boost::unordered_set<hand>
inline constexpr uintptr_t PI_playerCharacters = 0x2B0;    // lektor<Character*>
// The floor view follows a focus character, not the selection: PlayerInterface's update (0x801630)
// reads its floor (vt 0x60, RootObject+0xA4) each frame and, when it differs from +0x290, shows that
// floor (+0x1E4, what setViewFloor 0x7F3530 / the floor buttons write). Only 0x7F5400 sets the focus
// (double-tap on a squad key, a portrait, the end of the character editor); it also retargets the
// camera, which keeps its own copy of the hand (Camera+0x28, Camera::setTarget 0x6AE520).
inline constexpr uintptr_t PI_viewFloor = 0x1E4;      // int 0..3: the floor shown
inline constexpr uintptr_t PI_focusHand = 0x270;      // hand: the character the floor view follows (type 0xB: none)
inline constexpr uintptr_t PI_focusFloor = 0x290;     // int: that character's floor as last seen by 0x801630
inline constexpr uintptr_t RO_currentFloor = 0xA4;    // int: RootObject::getCurrentFloor (0xD1F80), set every frame from CharMovement

// boost::unordered_set (relative to the set)
inline constexpr uintptr_t US_bucketCount = 0x18;
inline constexpr uintptr_t US_size = 0x20;
inline constexpr uintptr_t US_buckets = 0x38;
inline constexpr uintptr_t USNode_next = 0x0;
inline constexpr uintptr_t USNode_value = 0x10;

// lektor<T> (Kenshi's vector)
inline constexpr uintptr_t LK_count = 0x8;   // uint32
inline constexpr uintptr_t LK_data = 0x10;   // T*

// hand (0x20 bytes)
inline constexpr uintptr_t H_type = 0x8;
inline constexpr uintptr_t H_container = 0xC;
inline constexpr uintptr_t H_containerSerial = 0x10;
inline constexpr uintptr_t H_index = 0x14;
inline constexpr uintptr_t H_serial = 0x18;
inline constexpr size_t HandSize = 0x20;

// RootObjectBase / RootObject / Character
inline constexpr uintptr_t RO_owner = 0x10;       // Faction*
inline constexpr uintptr_t RO_name = 0x18;        // std::string (display name)
inline constexpr uintptr_t RO_data = 0x40;        // GameData* (template)
inline constexpr uintptr_t RO_handle = 0x58;      // hand
inline constexpr uintptr_t RO_rot = 0xB0;         // Ogre::Quaternion (w,x,y,z)
inline constexpr uintptr_t CH_movement = 0x640;   // CharMovement*
inline constexpr uintptr_t CH_ai = 0x650;         // AI*
inline constexpr uintptr_t CH_medical = 0x458;    // MedicalSystem (inline)
inline constexpr uintptr_t CH_body = 0x648;       // CharBody*: +0x8 CombatClass*
inline constexpr uintptr_t CH_race = 0x2E0;       // RaceData* (Character vt 0xD0 returns it; same for humans and animals)
inline constexpr uintptr_t RACE_data = 0x40;      // RaceData: GameData* of the race (item type 7)
inline constexpr uintptr_t BODY_combat = 0x8;
// CombatClass
inline constexpr uintptr_t CC_active = 0x130;       // bool combatModeActive
inline constexpr uintptr_t CC_target = 0x298;       // hand: attack target

// MedicalSystem
inline constexpr uintptr_t MS_hunger = 0x60;         // float (MedicalSystem::isReallyHungry reads it)
inline constexpr uintptr_t MS_blood = 0x70;          // float
inline constexpr uintptr_t MS_koTimer = 0xA0;        // float
inline constexpr uintptr_t MS_me = 0xE0;             // Character*
inline constexpr uintptr_t MS_unconscious = 0x161;  // bool
inline constexpr uintptr_t MS_dead = 0x164;          // bool
inline constexpr uintptr_t MS_anatomy = 0x190;       // lektor<HealthPartStatus*>
// SaveManager
inline constexpr uintptr_t SM_localSavePath = 0x50;  // std::string (VS2010 layout)
inline constexpr uintptr_t SM_userSavePath = 0x78;   // std::string
inline constexpr uintptr_t SM_signal = 0xA0;         // int: pending save/load operation, 0 = idle
inline constexpr uintptr_t SM_name = 0xB0;           // std::string: name of the last save/load request (load 0x47B5BF, save 0x47B978); 0.3.5
inline constexpr uintptr_t SM_location = 0xD8;       // std::string: folder of the last save/load request
// HealthPartStatus
inline constexpr uintptr_t HP_flesh = 0x40;
inline constexpr uintptr_t HP_stun = 0x44;
inline constexpr uintptr_t HP_bandage = 0x48;

// CharMovement
inline constexpr uintptr_t CM_currentlyMoving = 0x24;  // bool
inline constexpr uintptr_t CM_currentSpeed = 0xB8;     // float
inline constexpr uintptr_t CM_destination = 0xDC;      // Ogre::Vector3
// 3f [D]: CharMovement::update (0x65FFA0) runs HavokCharacter::update (0x147FD0: path, the navmesh's
// edges as walls) through 0x660A3D only when the character is in view (+0x1A9) AND the step is
// under 0.5 s of game time (0x660A47, float at 0x167E8D8); otherwise the cut-down
// HavokCharacter::moveAlongPath (0x148AC0)
inline constexpr uintptr_t CM_havok = 0x320;           // HavokCharacter*
inline constexpr uintptr_t CM_character = 0x3A8;       // Character* (its owner)
inline constexpr float kFullMoveMaxStep = 0.5f;        // the 0x660A47 limit (seconds of game time)
// HavokCharacter (KenshiLib RVAs + 0x780 in 0x66xxxx): +0x14 navmesh face key, -1 off the navmesh
// (isOnNavmesh 0x6646B0); +0x88 state (getState 0x664690); +0x90 path state (getPathState 0x6646A0)
inline constexpr uintptr_t HC_faceKey = 0x14, HC_state = 0x88, HC_pathState = 0x90;

// AI
inline constexpr uintptr_t AI_me = 0x2F8;  // Character*
} // namespace off

// vtable slots (byte offsets)
namespace slot {
inline constexpr uintptr_t RO_getPosition = 0x40;                 // Vector3 getPosition()  (ret via hidden ptr)
inline constexpr uintptr_t RO_isUnconcious = 0x30;                // bool isUnconcious() const
inline constexpr uintptr_t RO_setName = 0x10;                     // void setName(const std::string&)
// 0x390 is the size scale and 0x398 the age (1.0 both on a CharacterHuman; a CharacterAnimal:
// lerp(+0x6F0, +0x6F4, age) and its +0x700). Until 0.3.1 the scale was read as the age.
inline constexpr uintptr_t CH_getScale = 0x390;                   // float getScale() const
inline constexpr uintptr_t CH_getAge = 0x398;                     // float getAge() const (the factory's `age` argument)
inline constexpr uintptr_t CM_setDestination = 0x90;              // void setDestination(const Vector3&, UpdatePriority, bool)
inline constexpr uintptr_t CM_halt = 0x98;                        // void halt()
inline constexpr uintptr_t CM_setPositionDirectionAndTeleport = 0xC0;  // (const Vector3&, const Quaternion&) - halts first
inline constexpr uintptr_t CH_setProneState = 0x370;   // void setProneState(ProneState): 0 = normal (standing)
inline constexpr uintptr_t CC_initCombatMode = 0x10;   // bool initCombatMode(const hand& subject, int end, bool focused): end 0 = engage
inline constexpr uintptr_t CM_setPositionSimple = 0xC8;  // (const Vector3&): moves body + physics capsule, keeps walking
} // namespace slot

inline constexpr uint32_t kItemTypeCharacter = 1;
inline constexpr uint32_t kItemTypeAnimalCharacter = 0x5B;
enum UpdatePriority : int { LOW_PRIORITY = 0, MED_PRIORITY = 1, HIGH_PRIORITY = 2 };

// ---------------------------------------------------------------- runtime access
// All accessors are exception-safe (SEH) and validate object types by vtable before use.
// They must only be called from the game thread (inside the main loop hook).

bool Init(std::string* err);   // resolves module base, verifies prologues
uintptr_t Base();
uintptr_t Addr(uintptr_t rva);
uintptr_t VtableRva(const void* obj);   // logs: an object's vtable as an RVA of kenshi_x64.exe
bool InGameImage(const void* p);   // inside kenshi_x64.exe's image (its code, vtables and globals)
void* FnAddr(Fn f);

struct Character;  // opaque game objects
struct PlayerInterface;
struct GameWorld;
struct AI;

GameWorld* World();
PlayerInterface* Player();             // null when no game is loaded
bool IsCharacter(const void* obj);

void PlayerCharacters(std::vector<Character*>& out);
void ActiveCharacters(std::vector<Character*>& out);
void DeadBodies(std::vector<Character*>& out);   // corpses: they leave the active list when they die   // every character the game is updating
Character* Resolve(const kc::Handle& h);               // game handle -> live character (or null)
bool HandleFromHand(const void* hand, kc::Handle& out); // reads a game `hand` object
bool ObjectHandle(const void* rootObject, kc::Handle& out);   // any RootObject (character, item, building)
void* ResolveObject(const kc::Handle& h);                    // any RootObject, or null
void MakeHand(const kc::Handle& h, void* out);               // writes a game `hand` (off::HandSize bytes)
// Opens the game's loot window between two characters (what reaching a body with a loot order does).
bool OpenLootWindow(Character* looter, void* target);   // a character or a container
bool CloseInventoryWindows();                           // every inventory window of the game
int OpenInventoryWindows();                             // how many are open
// Theft from a container by `thief`: 0 not theft (ours, nobody's, a faction that is not a real one),
// 1 theft unseen (the crime is set, the item now belongs to us), 2 caught (the owners react; the move
// must not happen).
int StealCheck(Character* thief, void* container, void* item);
void* FindItemIn(void* container, const kc::ItemState& s);   // the stack in its inventory
// Trade with merchants. A merchant with a home sells from its shop's counters (furniture of its home
// building); its trade window shows them merged.
bool ShopCounters(Character* trader, std::vector<void*>& out);
// A merchant without a home building (a travelling trader, a caravan): the game then sells from the
// backpacks of its squad, which the mod does not sync as trade counters (the trade is refused).
bool HasHomeBuilding(Character* trader);
// Makes `trader`'s trade window sell from these counters (local objects): 0 it already does, 1 its
// home was set to the building they belong to (a client's stand-in merchant has none), -1 cannot.
int GiveShopHome(Character* trader, const std::vector<void*>& counters);
// The character the floor view follows (PlayerInterface+0x270), and pointing it at another one
// without moving the camera (a client keeps the save's focus: the host's character).
bool FloorFocus(kc::Handle& out);
bool SetFloorFocus(Character* c);
bool IsAnimal(const void* obj);   // a CharacterAnimal (pack beast, dog, goat... leviathan)
// A character's body size: its race's footprint and hull (game data) and its scale. Falls back on
// the known races (kc::loot::CreatureRaces) by race sid, then on a human's size. race: the race's
// game data name ("Leviathan"), for the logs.
bool ReadBodySize(Character* c, kc::loot::BodySize& out, std::string* race = nullptr);
float CharacterScale(Character* c);   // vt 0x390 (1 when unknown)
void* WornBackpack(Character* c);   // the backpack it wears (an Item with an inventory), or null
bool HasInventory(const void* obj);
std::string FirstSectionName(void* holder);   // its inventory's first section (a backpack has one)   // a character, container or item with an inventory (RootObject::getInventory)
std::vector<std::string> SectionNames(void* holder);   // every section name of its inventory (a machine: input, output...)
// A merchant without a home building: the members of its squad (itself included) whose worn backpack
// its trade window sells from.
bool TravellingWearers(Character* trader, std::vector<Character*>& out);
bool MoneyOf(Character* c, int32_t& out);           // the player faction's cats for ours, a merchant's own
bool SetMoneyOf(Character* c, int32_t money);
bool TakeMoney(Character* c, int32_t amount);       // Character::takeMoney (negative gives; false: cannot pay)
bool OpenTradeWindow(Character* looter, Character* trader);   // the game's trade window (for cats)
Character* NpcTrader();                              // the merchant of the trade window open here, or null
bool MouseHoldsItem();                               // an item is being dragged in an inventory window
int BuildingFunctionOf(void* building);              // BuildingFunction (9 BF_SHOP...), -1 unknown
// An open inventory window (trade, loot) is about `obj` (its character or object): it must close
// before `obj` goes away (the window keeps a raw pointer to it).
bool InventoryWindowShows(const void* obj);
// 0.3.4: the open trade window sells for `from` (a client's stand-in merchant the host's real
// character is replacing): every pointer the window holds to it now names `to` (ShopTrader+0xC0, the
// merchant's hand in the trade partner map). Returns 1 done, 0 no trade window shows `from`, -1 not
// possible (nothing changed: the caller closes the window). See docs/MOTEUR.md, section 7.
int RetargetTradeWindow(Character* from, Character* to, std::string* why = nullptr);
bool ReadOperatorCount(void* useable, uint64_t& n);  // characters using a bed, a chair, a machine (UseableStuff operator set size)
// ---- lot A: doors and locks (plugin/doors.cpp). A door (DoorStuff) or any building with a lock
// (DoorLock: chests, cages...). Read: false when it is neither. Apply: the host's state, the game's
// way for opening and closing (callers hold a HostCallScope on clients).
bool ReadDoor(void* obj, kc::DoorState& out);        // sid and pos not filled
bool ApplyDoorState(void* obj, const kc::DoorState& d);
bool DoorLocked(void* obj);                          // a lock that holds (locked, level > 0, not broken)
bool PressDoorButton(void* door, kc::DoorAction action);   // the door panel's button, through our hooks
// ---- end lot A
// tests: the items of the open trade window's merchant side (or the player side), and a right click
// on one of them (one unit goes to the other side, bought or sold the game's own way)
struct WindowItem { std::string section; int x = 0, y = 0; kc::ItemState state; };
bool TradeWindowItems(bool merchantSide, std::vector<WindowItem>& out);
int TradeRightClick(bool merchantSide, const WindowItem& item);   // TradeResult (0 ok), -1 failed
// tests: the order a right-click on `subject` gives to the nearest selected character
bool CallAddTaskNearest(int task, Character* subject);
bool CallAddTaskNearestObject(int task, void* subject, const kc::Vec3& at);   // tests: the same on any object
bool CallNewPlayerTaskOn(int task, void* subject, const kc::Vec3& at, void* building = nullptr);   // tests: newPlayerTaskSelectedCharacters on that object
bool ReadInSomething(Character* c, int& v);   // 0 nothing, 1 in bed, 2 in a cage
void* FurnitureParent(void* furniture);       // the building a piece of furniture belongs to (or null)
// A new member of the player's squad, of the same kind as `model`, named `name` (15 chars max).
Character* CreateRecruit(Character* model, const std::string& name, const kc::Vec3& pos, std::string* err);
// PlayerInterface::recruit(c, editor = false): an existing character joins the player faction (a
// client's copy of a recruit the host's game made). False when the call faulted.
bool RecruitCharacter(Character* c);
bool CharacterName(const Character* c, std::string& out);
std::string ClassRvas(const Character* c);   // tests: "<character vtable>/<movement vtable>" as RVAs
void SelectedHandles(std::vector<kc::Handle>& out);
bool GetHandle(const Character* c, kc::Handle& out);
bool GetPosition(Character* c, kc::Vec3& out);
bool GetRotation(const Character* c, kc::Quat& out);
bool GetMovement(const Character* c, kc::Vec3& dest, bool& moving, float& speed);
bool IsDown(Character* c);
Character* AICharacter(const AI* ai);
Character* MedicalCharacter(const void* medical);
bool ReadVitals(Character* c, kc::EntityVitals& out);
// Skill levels (kc::kStatCount floats, in kStatOffsets order) and the player faction's money.
bool ReadStats(Character* c, std::vector<float>& out);
constexpr float kStatUnknown = -1.0e6f;   // 0.3.9: a skill field the host could not read (WriteStats skips it)
// 0.3.9: the game's own skill values go slightly below 0 (Engineering -0.53, Weaponsmithing -1.58 seen 31/10):
// those are real values (read and written as they are here; on the wire ProgressWireStat keeps every
// level within 0..1000, which a 0.3.8 client needs); only a value outside this range is odd
constexpr float kStatMin = -100.0f, kStatMax = 1000.0f;
inline bool StatValueOk(float v) { return v == v && v >= kStatMin && v <= kStatMax; }   // (NaN fails v == v; +-inf fail the range)
bool ReadStatsLenient(Character* c, std::vector<float>& out, int& badField, float& badValue);   // every field; an odd one as kStatUnknown
bool StatsBlockOk(Character* c);   // the character has its CharStats (CharStats::me == c)
bool WriteStats(Character* c, const std::vector<float>& stats);
bool ReadPlayerMoney(int32_t& out);
bool WritePlayerMoney(int32_t money);
// The game's global constants the host multipliers scale (GlobalConstants, a static object
// filled from the game data by GlobalConstants::setup at load): game thread only.
struct GameRates {
    float heal = 0;          // "heal rate mult" (+0x6C)
    float healResting = 0;   // "resting heal rate mult" (+0x70), in a bed or bedroll
    double xp = 0;           // "exp gain multiplier" (+0x138, a double)
};
void ReadGameRates(GameRates& out);
void WriteGameRates(const GameRates& r);
bool IsStatOfCharacter(const void* statField);
bool GainExperience(Character* c, size_t statIndex, float amount);
bool ReadStat(Character* c, size_t statIndex, float& out);    // one skill level
bool WriteStat(Character* c, size_t statIndex, float value);
bool HealCompletely(Character* c);                 // every wound healed, blood back, awake
// The tool its current job (Task_OperateMachine: mining, farming...) put in its hands, or null.
void* JobTool(Character* c);
// Put a new item of that template in its hands the way that job does ("hands" attachment), or take
// it out and destroy it (sid empty). Returns the item now held (or null).
void* SetHandTool(Character* c, void* current, const std::string& sid);
// God mode (host): these characters take no damage and are never knocked out.
void SetGodMode(Character* c, bool on);
void ForgetGodModes();   // a new world: the characters it named are gone
// Admin panel: exactly these characters are in god mode now (re-resolved every tick: zone changes,
// rejoins); how many are.
void SetGodModes(const std::vector<Character*>& chars);
size_t GodModeCount();
// Admin god mode: the character's blood never below `peak` (its highest since god mode began; < 0:
// not known yet, set now). True when blood was put back. Hits on a god character's body are refused
// (hk_medDamage), but blood still ran out slowly in a fight (the admin test: 75.8 -> 75.2).
bool HoldBlood(Character* c, float& peak);
// ---- fix G6: the floor a character is on (CharMovement::floorGroup; 9 = ground floor)
bool ReadFloorGroup(const Character* c, int32_t& group);
bool WriteFloorGroup(Character* c, int32_t group);
// The game's own way to put a character on a floor group (>= 9): _setPositionAndTeleport(here, group - 9).
bool PlaceOnFloor(Character* c, int32_t group);
// The same at a given position (0.3.4: a copy put on the host's floor where the host's character stands).
bool PlaceOnFloorAt(Character* c, const kc::Vec3& pos, int32_t group);
bool GodMode(const void* c);   // tests: increaseStat on that stat
bool CallSay(Character* c, const std::string& text);
bool FocusCamera(Character* c);   // tests: the camera goes to that character
// Carrying a body on the shoulder.
bool ReadCarried(Character* c, kc::Handle& carried);   // false: carries nothing
bool CarryCharacter(Character* carrier, Character* who);
// ragdoll=false: the body is let go without starting its ragdoll (a client moves it where the host's
// fell first, then makes it fall: see KenshiWorld::ReadyToFall).
bool DropCarried(Character* carrier, bool ragdoll = true);
// Standing orders (the squad bar's toggles) and fight style of one character.
uint16_t ReadModes(Character* c, uint8_t& style);
void SetStandingOrder(Character* c, int order, bool on);   // through the game's own function
bool GetStandingOrder(Character* c, int order);
// Objects near a point (any RootObject of the zone grid, characters excluded); what an object is.
void ObjectsNear(const kc::Vec3& pos, float radius, std::vector<void*>& out);
bool ObjectPosition(void* obj, kc::Vec3& out);
bool ObjectTemplate(const void* obj, std::string& sid);
bool TemplateDisplayName(const std::string& sid, std::string& out);   // the name players see
// Squads (ActivePlatoon) of the player faction.
void* SquadOf(Character* c);                                   // Character::platoon
int SquadMemberIndex(Character* c);                            // its place in its squad
bool SquadName(void* squad, std::string& out);
void SetSquadName(void* squad, const std::string& name);
void SquadMembers(void* squad, std::vector<Character*>& out);   // the player characters in it
bool MoveToSquad(void* squad, Character* c, int index);          // what dropping a portrait on a squad does
void* NewSquad();                                              // what the "new squad" button does
// The player faction's squads in the faction's order (the squad window's), empty ones too, the dead
// squad left out; a squad's handle (its Platoon's); the squad window's swap, reorder and cross.
void PlayerSquads(std::vector<void*>& out);
// The game's squad of the player's dead (the game's own hand test, its name as a fallback): the mod
// never moves anyone into it or out of it, never renames, reorders or removes it.
bool IsDeadSquad(void* squad);
// The character is in a squad of the player faction (the dead squad included): it may have a
// portrait in the squad bar, so the mod never deletes it (GameWorld::destroy).
bool InPlayerSquad(Character* c);
// The squad bar's tabs checked against the game's portraits: every item of every tab must hold a
// PortraitData the PortraitManager has (else the next rebuild of the tabs reads freed memory:
// kenshi_x64+0x412D96). repair: the items of a bad tab are taken out (the game refills the shown
// squad's tab at once, another one when shown). False: the bar or the manager could not be read.
struct SquadBarReport {
    int tabs = 0, items = 0, staleTabs = 0, badTabs = 0, badItems = 0, repairedTabs = 0;
    std::string firstBad;   // the first bad item, for the log
};
bool CheckSquadBar(SquadBarReport& out, bool repair);
// One of the PortraitManager's PortraitData (compares the pointer only, never reads it; true when the
// manager cannot be read).
bool IsGamePortrait(const void* portraitData);
inline constexpr uint32_t kSquadIdType = 0x5153;            // the type of a squad id (not a game handle type)
bool SquadHandle(void* squad, kc::Handle& out);            // its id: from the Platoon's address
bool SwapInSquad(void* squad, int a, int b);
bool SetSquadOrder(void* squad, int factionIndex);
int SquadFactionIndex(void* squad);                           // its place in the faction's list (-1: none)
bool DestroySquad(void* squad);
int SquadSize(void* squad);                                    // members of any kind (ActivePlatoon count)
bool SetCharacterName(Character* c, const std::string& name);   // the character window's rename
// A job of the Tâches panel: what it is about and where (false: no such slot); give a permanent job.
bool PermajobTarget(Character* c, int slot, kc::Handle& subject, kc::Vec3& location);
bool AddPermajob(Character* c, int task, void* subject, const kc::Vec3& location);
void* ShownSquad();                                            // the squad the squad bar shows
void ShowSquad(void* squad);                                   // show that one
// Appearance: the character's appearance GameData, read whole / written back (then the game
// rebuilds the body), plus its name. And the game's character editor, opened on one character.
bool ReadAppearance(Character* c, kc::AppearanceMsg& out);
bool WriteAppearance(Character* c, const kc::AppearanceMsg& m);
bool OpenCharacterEditor(Character* c);
void EditorCharacters(std::vector<Character*>& out);           // who the open editor works on
bool CharacterEditorOpen();
void* BodyOf(Character* c);               // Character+0x648, its CharBody (what a timed task's progress names)
bool EditorStageReady();                  // the open editor has built its stage (CharacterEditor+0x278 set)
bool InCharacterEditor(Character* c);     // one of the open editor's characters (it owns them: on its stage)
bool SetEditorPausedAnim(bool on);        // paused, the player's characters still rebuild their bodies for an editor (0x5C7B5E)
bool SetResearchRefreshNoRestart(bool on);   // client: the research list's requirement check never restarts (0x49A5B0, freeze)
bool SetClientStorageClicks(bool on);        // client: a right click on a storage always gives the game's order 26 (0x7FCEB3, 0x7FCEE5)
// 0.3.4: a lektor<Character*> passed by value to the editor (showCharacterEditor) that will not be
// opened: its storage freed as the callee would (the game's delete). Returns how many it held.
uint32_t DropCharacterList(void* lektor);
bool CallStartPlayerConversation(Character* npc, Character* pc);   // tests: npc talks to pc (its default conversation)                // tests: Dialogue::say through the hooks   // the float lies inside a live character's CharStats
// Conversations (Dialogue, Character+0x280).
void* CharacterDialogue(Character* c);
Character* DialogueOwner(const void* dialogue);          // Dialogue::me, when it points back
Character* DialogueTarget(const void* dialogue);         // who it talks with (conversationTarget)
bool DialogueShouting(const void* dialogue);
void SetDialogueShouting(void* dialogue, bool shout);
// What the other one says now and the answers the player can pick (what the window would show).
bool ReadDialogueWindowText(const void* dialogue, std::string& text, std::vector<std::string>& replies);
bool DialogueEnded(const void* dialogue);                // Dialogue::_hasEnded (+0x148), set by endDialogue
bool CallEndDialogue(void* dialogue);                    // Dialogue::endDialogue(true) (main thread)
// 0.3.4: Dialogue::update (0x685090) counts down the line timers (+0x230 the line said: 2 s + 0.12 s a
// character, set by say; +0x234 a dialogue action's pause) while a speech label exists (+0x228) and
// the game is not paused; when both ran out it ends the conversation or moves it on by itself. In
// single player the conversation window pauses the game: never while it is open.
struct DialogueTimers { bool label = false; float line = 0, pause = 0; bool current = false, next = false; };
bool ReadDialogueTimers(const void* dialogue, DialogueTimers& out);
// Keeps the line timer at `atLeast` seconds or more (the conversation waits); false when unreadable.
bool HoldDialogueLine(void* dialogue, float atLeast);
// 0.3.4: the cursor over a character (PlayerInterface): right click this frame (+0x2F3), left click
// (+0x2F1), another mode that blocks the click's orders (+0x268). False when unreadable.
bool ReadCursorClick(const void* pi, bool& right, bool& left, bool& otherMode);
// The game's own check before a "talk" order (Character::<can be talked to>): 1 yes, 0 no, -1 the call failed.
int CallCanTalk(Character* c);
// tests (0.3.4, "talkclick"): a right click on that character, as the mouse gives it (the cursor
// function on the frame of a right click, through our hooks). False when it could not be called.
bool CallCharacterRightClick(Character* target);
bool CallBuildingRightClick(void* building);   // tests (0.3.6): a right click on a building through the game's own cursor function (our hook, the ownership check, the Shift state)
// tests: `npc` sends that dialogue event to `pc` (EventTriggerEnum: 1 talk to me, 3 "I see a
// neutral squad", the guards' check...), forced past the repeat timers
bool CallDialogueEvent(Character* npc, Character* pc, int ev);
// A std::string the game can read (const&) for as long as `s` lives; 0x28 bytes.
void GameStringView(const std::string& s, void* out);
// Orders: make `actors` the whole selection (exactly them: nothing else), run `fn`, then restore the
// player's selection, squad bar, details panel and main hand, all within the call. False (and `fn`
// not run) when the selection could not be made exactly that: the game's unselectAll keeps the
// main selected character, and an order given then would go to it too.
bool WithSelection(const std::vector<Character*>& actors, const std::function<void()>& fn, std::string* why);
bool WithSelection(Character* only, const std::function<void()>& fn);
// Make `actors` the whole selection (no restore): false, with the reason, when something else stays
// selected or an actor cannot be selected.
bool SelectExactly(const std::vector<Character*>& actors, std::string* why);
int SelectionRestoreFailures();   // times the player's selection could not be put back exactly
// The game's "Shift is held" flag (0x2133449), which newPlayerTaskSelectedCharacters reads to make a
// right click's order a permanent job (solo: Shift + right click on a machine). ShiftFlagFound: the
// game's code reads it where 1.0.68 does (else ShiftHeld is false and ScopedShift does nothing).
bool ShiftFlagFound();
bool ShiftHeld();
// The flag set to `on` for the scope (the host runs a client's order with the client's Shift, not
// with the host player's own key), then put back.
class ScopedShift {
public:
    explicit ScopedShift(bool on);
    ~ScopedShift();
    ScopedShift(const ScopedShift&) = delete;
    ScopedShift& operator=(const ScopedShift&) = delete;
private:
    uint8_t saved_ = 0;
    bool active_ = false;
};
// Run `fn`, then put the player's selection, squad bar and details panel back as they were (fn may
// select characters: a squad created or joined).
void KeepSelection(const std::function<void()>& fn);
void UnselectObject(void* obj);   // PlayerInterface::objectSelected(obj, false)
// The job list of a character (the Tâches panel: follow, operate a machine...), by kind, in order.
int PermajobCount(Character* c);
int PermajobType(Character* c, int slot);              // TaskType, -1: none
bool RemovePermajob(Character* c, int slot);            // a broken slot (below) is taken out without the game's delete
// 0.3.10: a job slot whose object is not a live game object (its vtable outside the game's image: freed)
bool PermajobBroken(Character* c, int slot);
bool DropBrokenPermajob(Character* c, int slot);         // taken out of the list, never deleted (leaked)
int DropBrokenPermajobs(Character* c);                   // every broken one; how many
void ClearPermajobTail(Character* c);                     // 0.3.13: the slot after the last job nulled (the game leaves the deleted job's pointer there)
bool MovePermajob(Character* c, int from, int to);
bool RemoveJobKind(Character* c, int task);            // every job of that kind
// The Tâches panel (the job list under the squad bar) against the list of the character it shows
// (the GUI's hand 0x2133A70): stale when a job was added, removed or moved without the game
// rebuilding it (our calls of addJob / removePermajob / movePermajob never do). Game thread only.
struct JobsPanelView {
    bool panel = false;           // the squad bar's job list exists
    Character* shown = nullptr;   // the character it is for (null: none, or not a character)
    int rows = -1;                // rows it shows
    int jobs = 0;                 // jobs that character has
    bool jobsOn = false;          // its JOBS toggle
    bool stale = false;           // rows differ from its jobs (count, order, which job, enabled)
};
bool ReadJobsPanel(JobsPanelView& out);
// The game's own rebuild (0x6E2050 on the GUI, as after a Shift + right click): the job list and the
// bar's toggle buttons of the character shown. False without a squad bar. Game thread only.
bool RefreshJobsPanel();
bool SetHunger(Character* c, float value);   // tests (0.3.15): MedicalSystem +0x60
bool IsDead(Character* c);
bool IsUnconscious(Character* c);
void SetUnconscious(Character* c, bool on);   // the medical state only (no fall, no timer)
bool IsRagdoll(Character* c);   // the body is physically on the ground (or carried)

bool GetGameHours(double& out);
// Set the game clock (total hours) the game's own way: day, then setHourOfDay. Game thread only.
bool SetGameHours(double hours);
// Save management (deferred operations, executed by the game a frame later).
bool SaveManagerBusy();                                     // a save/load is pending or running
bool LastSaveName(std::string& out);                       // the save named by the last save/load request (SaveManager +0xB0)
bool ShowLoadWindow();                                      // opens the game's "Load" window
size_t LocalTaskCount(Character* c);                        // tasks waiting in its own task system
bool DropLocalTasks(Character* c);                          // it drops them (Character::reThinkCurrentAIAction)
// 0.3.5 night-posture
size_t LocalOrderCount(Character* c);                       // orders in its AITaskSystem (+0x80, count +0x78): a training, a bed...
bool ClearOrders(Character* c);                             // the game's stop button without the halt (AITaskSystem clear 0x5074A0)
int StealthState(Character* c);                             // Character+0xE0 (vt 0x368): 1 sneaking; -1 unreadable
int AnimStealthFlag(Character* c);                          // AnimationClass+0x248 (stealth standing order on the animations); -1 unreadable
void CountScreenLabels(int& nameTags, int& progressBars, int& progressShown);   // the game's labels over the world (tests)
bool RequestSave(const std::string& name, std::string* folderOut);   // folder = where it will be written
bool RequestLoad(const std::string& name);
bool SaveFolder(std::string& out);                          // where this machine's saves live
bool LastSaveLocation(std::string& out);                    // folder of the last save/load request (bug reports: the world's name)

// Character creation / removal (game thread, live world only).
bool ReadSpawnSource(Character* c, kc::SpawnInfo& out);    // template + faction string ids, name, age
void ResetLookupCaches();                                  // call when a new world loads
Character* CreateCharacter(const kc::SpawnInfo& info, const kc::Vec3& pos, std::string* err);
bool DestroyObject(void* obj);

// Inventories (read side).
bool ReadInventory(const void* obj, std::vector<kc::ItemState>& out);   // canonical order (character or container)
// Replace the whole content with these items, laid out like a save load does.
bool RebuildInventory(void* obj, const std::vector<kc::ItemState>& items, std::string* err);
// Host: replay a client's item movement (from -> to, or a drop to the ground).
// Two whole stacks trading places between `from` and `to` (a: from -> to, onto b's slot; b: to ->
// from). Nothing moves on failure.
bool SwapInventoryItems(void* from, void* to, const kc::InvOp& a, const kc::InvOp& b, std::string* err = nullptr);
bool MoveInventoryItem(void* from, void* to, const kc::InvOp& op, std::string* err);

// Melee combat.
bool ReadCombat(Character* c, kc::Handle& target);          // true when in combat mode with a target
bool StartCombat(Character* c, const kc::Handle& target);   // engage (local handle of the target)
bool EndCombat(Character* c);

// Getting knocked down / getting up (the AI normally drives the getting up).
bool SetRagdoll(Character* c, bool on);

// Weather (WeatherRegion objects are reached through the hooked WeatherRegion::updateBT).
bool ReadRegionWeather(void* region, kc::RegionWeather& out);
bool WriteRegionWeather(void* region, const kc::RegionWeather& w);   // returns false if ids are unknown here
bool ExpireRegionWeather(void* region);   // the game rolls a new weather on its next update (tests)

// Weather effects. A weather region owns effect groups (one per effect of its current weather);
// a point or wandering group spawns effect handlers at random places and times, each one a
// lightning bolt, a dust storm, a gas cloud... All of this runs on the weather thread.
struct EffectGroupInfo {
    void* group = nullptr;
    kc::EffectKind kind = kc::EffectKind::Point;
    std::string effectSid;
    uint8_t ordinal = 0;              // among the region's groups of that kind showing that effect
    std::vector<void*> handlers;      // live effects, oldest first
};
bool ReadEffectGroups(void* region, std::vector<EffectGroupInfo>& out);   // point and wandering groups only
bool ReadEffect(void* handler, kc::EffectKind kind, kc::WeatherEffect& e);  // fills pos and the state fields
void BlockEffectSpawns(void* group);   // the group places nothing on its next update
// Has the group spawn one effect now, at e.pos, with e's random values. Returns the new handler.
void* SpawnEffect(void* group, const kc::WeatherEffect& e);
bool WriteEffectState(void* handler, const kc::EffectState& s);   // wandering effects
bool StopEffect(void* handler);        // fades out, then the game removes it
// Set only while SpawnEffect runs: the EffectHandler constructor hook builds the effect there.
const float* EffectSpawnPosition();
bool EffectShown(void* handler);
bool RegionRebuildingEffects(void* region);   // its weather just changed: its effect groups are replaced on this update         // the game currently renders it (near enough to the camera)
void HurryEffectSpawn(void* group);      // tests: the group places its next effect on its next update
// tests: "<weatherSid> '<name>' [<effectSid> '<name>' kind]..." for every weather of the region's season
std::string DescribeRegionWeathers(void* region);
void* CameraWeatherRegion();             // the weather region the camera is in
bool StandUp(Character* c);   // clears the unconscious flag, leaves ragdoll, normal posture

float GetFrameSpeed();
bool GetPaused();

// Game calls (game thread only). Return false if the call faulted or the object was invalid.
bool Teleport(Character* c, const kc::Vec3& pos, const kc::Quat& rot);
bool SetDestination(Character* c, const kc::Vec3& dest);
bool GetFacing(const Character* c, kc::Vec3& dir);   // CharMovement facing direction
bool FaceDirection(Character* c, const kc::Vec3& dir);   // the game turns the character that way
bool FaceMovement(void* movement, const kc::Vec3& dir);   // the same on a CharMovement (hooks)
bool WriteRotation(Character* c, const kc::Quat& q);    // RO_rot, the body's drawn rotation (hooks, after the movement update)
void* MovementOf(const Character* c);                    // CharMovement*
kc::Vec3 ForwardOf(const kc::Quat& q);                   // where a character with this rotation faces
bool ReadPace(const Character* c, uint8_t& gait, float& pace);         // speed order and desired speed
// 0.3.6 group speed ("run at the same pace", standing order 16 = gait 3): the movement's own group (+0x10, made by the game's
// selection move and unknown to orders replayed one character at a time), its walking speed (+0xB4) and speed cap (+0xBC)
bool ReadGroupSpeed(const Character* c, bool& groupOrder, bool& ownGroup, bool& moving, float& walk, float& cap);
bool WriteSpeedCap(Character* c, float cap);
bool WriteSpeedCapOf(void* movement, float cap);   // the same, from the movement object (hk_moveUpdate)

// Animations (AnimationClass, reached from the character; its owner is at a fixed offset).
Character* AnimOwner(const void* animationClass);
bool ReadStdString(const void* gameString, std::string& out);   // a std::string as Kenshi's compiler lays it out
void* AnimationOf(const Character* c);
// The body's scene node (AnimationClass +0xB0): a ragdoll starts where it is, and a CharMovement
// teleport does not move it (Character::setPosition does). Game thread only (Ogre scene graph).
bool BodyNodePosition(Character* c, kc::Vec3& out);
bool AnimRagdollMask(const Character* c, uint32_t& out);   // AnimationClass +0x2F8, parts in ragdoll
bool PlaceBodyNode(Character* c, const kc::Vec3& pos);
std::string TechniqueName(const void* technique);       // CombatTechniqueData: its animation
std::string AnimDataName(const void* animData);         // AnimationData: its data name
void* FindTechnique(const std::string& name);           // in the game's list of every technique
void* FindAnimData(const Character* c, const std::string& name);   // among the character's animations
struct AnimModes {
    std::string action;     // current action ("" none)
    bool combat = false, carried = false, carryLeft = false, carryRight = false;
    bool guardLegs = false, guardUpper = false;
};
bool ReadAnimModes(const Character* c, AnimModes& out);
std::string CurrentTechniqueName(const Character* c);   // the attack/block it is playing ("-" none)
// Every animation the character is playing right now, layer by layer (what is actually on screen).
struct PlayingAnim {
    uint8_t layer = 0;
    std::string anim;       // Ogre animation name
    std::string data;       // its AnimationData name ("" for combat techniques)
    float time = 0, time01 = 0, weight = 0, desired = 0, speed = 0;
    bool looped = false, fadingOut = false, synched = false;
    void* single = nullptr;
};
bool ReadPlayingAnims(const Character* c, std::vector<PlayingAnim>& out);
bool ReadAnimMaster(const Character* c, float& time, float& speed);   // AnimationClassBase master clock
bool WriteAnimMaster(void* animationClass, float time, float speed);
void* SingleAnimOwner(const void* single);           // its AnimationClass
bool SingleAnimName(const void* single, std::string& out);
void WriteSingleAnim(void* single, float time, float speed, float weight, float desired);
bool ReadSingleAnimTime(const void* single, float& time);
// The time to give an animation playing at `mine` so it matches `want` (looped ones by phase).
float SyncedAnimTime(const void* single, float mine, float want, bool looped, float gameSpeed = 1.0f);
bool ReadAnimMasterOf(const void* ac, float& time, float& speed);
bool CallRunAnimation(Character* c, void* animData, float speed, int layer, float blend);
std::string CurrentStumbleName(const Character* c);     // the stumble it is playing ("-" none)
bool WeaponInHands(const Character* c, std::string& itemSid, std::string& fromSection);   // false: hands empty
bool CallStartCombatAnim(void* fn, Character* c, void* technique, float speed);
bool CallAnimVoid(void* fn, Character* c);
bool CallPlayAction(Character* c, void* animData, float speedMult, float weight, bool stumble);
bool CallStopActionNamed(Character* c, const std::string& name);
bool CallStartStumble(Character* c, void* animData);
bool CallSetCombatMode(Character* c, bool on);
bool CallSetGuard(Character* c, bool legs, bool on);
// Damage numbers ("floaters"): the game shows them from MedicalSystem::addWound.
inline constexpr uintptr_t kAddWoundBegin = 0x6508D0, kAddWoundEnd = 0x651FF1;
// Character +0x1A9: near the camera and in its view (set every frame by 0x5C9F60 from the squared
// distance to the camera, 0x7F2A20, and frustum tests). addWound shows a damage number only when it is
// set (0x651DF5): the host's game makes none for characters its camera does not see (0.3.1).
inline constexpr uintptr_t CH_inView = 0x1A9;
// Character +0xE4: the world's update loop (GameWorld, 0x786EF0) runs Character::update (vtable +0xE0)
// every frame for those with it set; the others 6 per frame in turn, their time summed in +0xC0 and
// caught up at once (0x787053). Written by updateView 0x5C9F60 (with the floor visibility byte +0xE5).
// (combatMovementUpdate 0x2AF1E0 writes +0xE4 of its CharMovement, not this one: 3f, disassembly.)
inline constexpr uintptr_t CH_everyFrame = 0xE4;
bool InView(const Character* c);   // CH_inView as the game (and hk_charUpdateView) left it this frame
bool IndoorsOf(const Character* c, kc::Handle& building);   // the building it is inside (RootObject +0x80), type 0xB: none
bool SetBuildingFloorVisible(void* building, int floor, bool visible);   // Building::setFloorVisibility(int, bool)
// Dialogue::startPlayerConversation (0x684320) refuses a conversation when the player's character is
// more than 9216 units from the camera (0x6843CA: Vector3::distance to the camera node, > 0x1700514,
// ja 0x6843D1 -> return false). On the host a client player far from the host's camera could never
// talk to anyone (faraway test, 11 October: every talk order of both clients, the game's and the
// mod's start alike). On while hosting: that jump is replaced by a NOP; off: the game's bytes back.
// Main thread only. False if the bytes there are not the expected ones (another game version).
bool SetFarTalk(bool on);
// 0.3.9: the game's severed-limb zone walk skips a zone with no content (crash 0xCDA22). 0.3.12: its jumps
// are encoded from the game's own addresses and checked (detail: where the stubs are, or why refused).
bool PatchLimbZoneNullChecks(std::string* detail = nullptr);
// MedicalSystem::addWound skips its whole visual part (damage numbers included) when the wounded one
// is more than 4000 units from the camera (0x651348: squaredDistance > 16e6 at 0x16EAC6C, jbe
// 0x651359 -> 0x651F69). hk_addWound lifts it for the call, for characters near a client player's
// own (faraway test, 11 October: forced in view, no damage number made). Game thread only.
bool SetFarWoundVisuals(bool on);
// 3f (diagnostics): the movement state of a character, as CharMovement::update sees it, and the
// navmesh under a point. False when unreadable.
struct MoveProbe {
    bool inView = false, everyFrame = false, onNavmesh = false;
    int faceKey = -1, state = -1, pathState = -1;
};
bool ReadMoveProbe(const Character* c, MoveProbe& out);
Character* MovementOwner(const void* movement);           // CharMovement +0x3A8
int NavPositionValid(const kc::Vec3& p);                  // NavMesh::getPositionValid (0x3A2930): 1 / 0, -1 unreadable
Character* CharacterOfHand(const void* hand);
// Items on the ground
bool ItemOnGround(void* item);                             // in the world, not in an inventory
bool DescribeInventoryItem(void* item, kc::ItemState& s);   // what it is and where it sits in its inventory
bool DescribeGroundItem(void* item, kc::Handle& h, kc::ItemState& s, kc::Vec3& pos);
void* ResolveItem(const kc::Handle& h);                    // the item with that handle here, if any
void* CreateGroundItem(const kc::ItemState& s, const kc::Vec3& pos, kc::Handle& localHandle, std::string* why);
bool DestroyItem(void* item);
void GroundItemsNear(const kc::Vec3& pos, float radius, std::vector<void*>& out);
// Any item lying in the world, out of every inventory, even one the game keeps in an item group or
// as a non-physical prop (shop goods, town clutter): what a player can still pick up or steal.
bool ItemLoose(void* item);
// Loose and really out there: active in the world (+0x190) or kept in an item group (shop goods, town
// clutter). An item the game just made (a merchant's restock, a new NPC's gear) is loose too until its
// first inventory takes it, but neither: its giveItem is no pickup.
bool ItemPlacedInWorld(void* item);
void LooseItemsNear(const kc::Vec3& pos, float radius, std::vector<void*>& out);
// An item object (Item and its 13 subclasses: weapons, armour, money, backpacks, limbs...) put in
// the world by Item::activate and lying there: out of every inventory, active (+0x190), not in an item
// group. Unlike ItemOnGround it does not wait for the physics body, which the game may create frames
// after the drop (Item vt 0x220 builds it only once the item's zone/visual is ready).
bool IsItemObject(const void* obj);
bool ItemInWorld(void* item);
void WorldItemsNear(const kc::Vec3& pos, float radius, std::vector<void*>& out);
void* InventoryCallback(void* inventory);      // Inventory +0x80: the object whose dropItem the inventory calls
std::string DescribeSections(void* holder, void* item);   // tests: "name:WxH:enabled:allowed" per section
bool GiveNewItemInto(void* holder, const std::string& sid, int32_t qty, const std::string& section, std::string* why);   // tests: new items into that section, destroyed if refused   // tests: "name:WxH:enabled:allowed" per section
void* InventoryOfHolder(void* holder);         // a character's or a building's inventory
// What an inventory window does when an item held by the mouse is released over the world:
// Inventory::dropItem on the window's inventory (vt 0x38).
bool InventoryDrop(void* inventory, void* item);
bool InventoryRemove(void* inventory, void* item);   // Inventory::removeItemDontDestroy(item, all, true): what dropItem does after the drop
// Client: a drop refused here: the item stays in that inventory. Still listed: nothing to do; taken out
// already (held by the mouse): put back where it was (its section and cell), else anywhere in the bag
// ("main"). Never the game's addItem, which destroys what it cannot store. False: not put back.
// 0.3.5 (lot 4, point 17): an item on the mouse has lost its section name (the mouse keeps it,
// ItemOnMouse +0x40): read from there; then any section of that inventory, then the game's addItem told
// neither to drop nor to destroy (16 October: "COULD NOT PUT THE ITEM BACK" from a pack bull's backpack,
// which has no "main").
bool KeepInInventory(void* inventory, void* item);
// 0.3.5 (lot 4, point 14): an item released over the world by the mouse (ItemOnMouse::<drop to world>,
// 0x7136A0). The game drops it only when the source window's trade data says that side may drop
// (InventoryTradeData +9, set by addTradePartner 0x70F2A0 for a side of the player faction): the body's
// side of a loot window never may, and the item went back to it silently. What the mouse holds: the
// item, the source window's inventory, its callback object, and that flag (null: no trade data).
struct MouseDrop { void* item = nullptr; void* inventory = nullptr; void* holder = nullptr; uint8_t* mayDrop = nullptr; void* gui = nullptr; };
bool ReadMouseDrop(void* itemOnMouse, MouseDrop& out);
uint8_t* TradeDataDropFlag(void* gui);   // that window's +9 flag again (the map may have changed)
std::string DebugMouseDrop(void* holder, void* item);   // tests: a drag from its open window released over the world
bool DebugShowBuildingPanel(void* building);             // tests: its inventory panel, as a click opens it
bool InventoryHolds(void* holder, void* item);       // that item object is in the holder's inventory (worn or not)
// Host: an item of a building's inventory (a chest) dropped by a character standing by it: out of
// the chest, then that character's dropItem (what the game's Building::dropItem does with its user).
bool DropFromHolder(void* holder, void* item, Character* dropper);
// The inventory that really holds an item the holder's inventory shows: the owner of the section it
// lies in (InventorySection +0xC8: a worn backpack's section belongs to the backpack's own inventory),
// else the holder's when only listed there. Removing or destroying an item through any other
// inventory leaves it listed where it is (host crashes of 11 October). Null: not there.
void* OwningInventory(void* holder, void* item);
Character* BackpackWearer(void* bag);   // the character wearing that backpack (ContainerItem +0x230), or null
// tests (host): a new backpack (game data type 0x2E; name part optional) put in that character's
// backpack slot, as the inventory window does. Its template id, or empty (and *why). Already wearing
// one: that one's id.
std::string WearNewBackpack(Character* c, const std::string& part, std::string* why);
std::string BackpackStackInfo(Character* c);   // its worn backpack: sid, then each section's stacking bonus and what its first item stacks to (debug)
// Safety check (debug command `invcheck`, the per-operation check, the periodic sweep): the inventories
// of these holders, of the backpacks the characters wear and of any section they show, each list
// against its sections: a freed item still listed (invalid vtable), an item listed but in no section,
// in two sections or listed by two inventories, an item in a section but out of the list or marked out
// of every inventory. One line per problem in `lines` (200 at most); returns how many. repair: takes
// out what can go without touching a freed item (list entries by pointer, live items out of a section).
int CheckInventories(const std::vector<void*>& holders, bool repair, std::vector<std::string>& lines, int* inventories = nullptr,
                     int* items = nullptr);
// tests: an item of that kind in that holder's inventory: "weapon", "armour", "item" (anything
// else), or a template id / name part. Unequipped ones first; nullptr when none.
void* FindItemOfKind(void* holder, const std::string& kind);
// The player's own "pick up" order (PlayerInterface::pickupItem) given to that character alone: it
// walks there and the game takes the item, as a theft when it belongs to someone.
bool OrderPickupItem(Character* c, void* item);
void AllObjectsNear(const kc::Vec3& pos, float radius, std::vector<void*>& out);   // items lying within radius
void* FirstLooseItem(Character* c);                        // tests: an unequipped item it carries
bool CallDropItem(Character* c, void* item);               // tests: the character drops it (the game's own drop)
bool CallGiveItem(Character* c, void* item);               // tests: the character takes it
bool GiveNewItem(Character* c, const std::string& sid, int32_t qty, std::string* why);   // tests: a new item (factory) into its inventory
void* ShowFloater(Character* c, const std::string& text, const float colour[4], int size, int speed);   // returns the label
bool SetLabelColor(void* label, const float colour[4]);
bool CallSetCarryMode(Character* c, bool carried, bool left, bool right);
std::string ItemTemplate(const void* item);                                        // its game data id
bool CallDrawWeapon(Character* c, const std::string& itemSid, const std::string& section);   // the matching item it carries
bool CallSheathe(Character* c);
std::string DrawnFrom(const Character* c);   // section the weapon in its hands came from ("-": hands empty)
bool WritePace(Character* c, uint8_t gait, float pace);
bool SetPositionSimple(Character* c, const kc::Vec3& pos);
bool IsMoving(const Character* c);
bool Halt(Character* c);
// The game's "stop" for one character (what PlayerInterface::stopCharactersMovement does to each
// selected one): halt the walk, then clear its queued orders (AITaskSystem). Permanent jobs stay.
bool StopCharacter(Character* c);
bool CallSetFrameSpeed(float speed);
bool CallSetGameSpeedUi(float speed);   // as the speed buttons and keys do (no sound): the buttons show it too
bool CallUserPause(bool paused);
bool CallTogglePause(bool paused);
bool BuildModeActive();               // the player's build mode is open (PlayerBuildMode::isActive)
bool SetBuildMode(bool on);           // open / close it as the B key does (activate(false) / deactivate); main thread only
bool StopTrackCharacter();            // what moving the camera does: PlayerInterface::stopTrackCharacter
// Writes host health into the local copy (does not trigger death/knockout by itself).
bool WriteVitals(Character* c, const kc::EntityVitals& v);
// The irreversible transitions; callers must hold a HostCallScope on clients.
bool CallDeclareDead(Character* c);
bool CallKnockout(Character* c);
// knockout() plus the unconscious state and the fall (knockout() alone only arms a timer)
bool ForceKnockout(Character* c, float seconds);

// ---- lot D: prisons
// What holds a character captive. Character: +0x2F8 inSomething (2 = IN_PRISON), +0x300 inWhat
// (hand of the cage), +0x320 isChained, +0x328 slaveOwner (hand); StateBroadcastData (*+0x1A0):
// +0 slave state, +0xE0 isSlaveOf (Faction*), +0xE8 isEscapedPrisoner, +0xE9 isKidnapped;
// BountyManager (+0xF0): +0x98 prison sentence began (TimeOfDay, 8 bytes), +0xA0 hours to serve.
struct Captivity {
    int inSomething = 0;        // 0 nothing, 1 bed, 2 cage / prison
    void* cage = nullptr;       // the furniture it is in (cage, prison or bed), when any
    bool chained = false;
    kc::Handle slaveOwner;      // invalid: none
    int slaveState = 0;         // SlaveStateEnum
    void* slaveOf = nullptr;    // Faction*
    bool escaped = false, kidnapped = false;
    uint64_t sentenceBegan = 0;
    float sentence = 0;
};
bool ReadCaptivity(Character* c, Captivity& out);
// Clients: the flags, owner, faction and sentence (never the cage itself: SetPrisonMode does that).
bool WriteCaptivity(Character* c, const Captivity& s);
bool SetPrisonMode(Character* c, bool on, void* cage);   // Character::setPrisonMode (puts it in the cage / takes it out)
bool SetInBed(Character* c, bool on, void* bed);         // Character::setInBed (0x32E2F0: in / out of a bed, the game's own way)
inline constexpr int kBuildingFunctionBed = 6;            // BF_BED
bool CallSetChainedMode(Character* c, bool on);          // the game's own shackling (tests, host)
bool CallSetSlaveState(Character* c, int state);         // StateBroadcastData::setSlaveState (tests, host)
std::string FactionSidOf(void* faction);                 // a faction's game data id ("" none)
void* FactionBySid(const std::string& sid);
void* NearestCage(const kc::Vec3& at, float radius);     // furniture with function BF_CAGE (8) around a point
// ---- lot C: ranged combat (plugin/ranged.cpp)
namespace rva {
inline constexpr uintptr_t VtTurretBuilding = 0x16d3f78;
inline constexpr uintptr_t VtGunClassTurret = 0x16d5258;
inline constexpr uintptr_t VtGunClassPersonal = 0x16d5138;
} // namespace rva
// A character's ranged combat (Character+0x2F0 RangedCombatClass): its weapon (null: none set up),
// whether it is in ranged combat, its state, the point it aims at and its target.
void* CharacterGun(Character* c);
struct RangedView {
    bool combat = false;
    uint8_t state = 0;
    kc::Vec3 aimPos;
    kc::Handle target;
};
bool ReadRanged(Character* c, RangedView& out);
bool WriteRanged(Character* c, const RangedView& v, bool writeTarget);   // clients: the host's aim
// Turrets: what a gun belongs to (null: a personal weapon), a turret's gun, its aim point.
bool IsTurret(const void* building);
void* GunTurret(void* gun);
void* TurretGun(void* turret);
bool TurretAimPoint(void* turret, kc::Vec3& out);
bool AimTurret(void* turret, const kc::Vec3& target);   // through its gun (GunClassTurret::aimAt)
// A projectile's orientation (its flight path), through Ogre's Node.
bool ProjectileOrientation(void* projectile, kc::Quat& out);
bool SetProjectileOrientation(void* projectile, const kc::Quat& q);
// Fires the gun as the game does (GunClass::shoot through its hook); the projectile it made, if any.
bool FireGun(void* gun, Character* me, Character* target, int stat, const kc::Vec3& aimPos, void*& projectile);
// ---- lot E: buildings (plugin/buildings.cpp uses these)
bool ReadRaw(const void* obj, uintptr_t offset, void* out, size_t n);   // SEH-guarded
bool WriteRaw(void* obj, uintptr_t offset, const void* in, size_t n);
void* GameDataBySid(const std::string& sid);
bool GameDataSidOf(const void* gd, std::string& out);
// A GameData's own value (read only: a missing key stays missing). False when it has none.
bool GameDataBoolField(const void* gd, const std::string& key, bool& out);
bool GameDataIntField(const void* gd, const std::string& key, int& out);
bool GameDataFloatField(const void* gd, const std::string& key, float& out);
// building templates (itemType BUILDING) whose players' name contains `part` ("sid name" each)
void BuildingTemplates(const std::string& part, std::vector<std::pair<std::string, std::string>>& out, size_t max);
void GameDataOfType(int type, std::vector<void*>& out, size_t max);   // every game data record of that itemType (21: research), by sid
void ItemTemplates(const std::string& part, std::vector<std::pair<std::string, std::string>>& out, size_t max);   // every non-building template by sid/name part
bool DestroyAnyObject(void* obj);   // GameWorld::destroy for good (any RootObject)
// The admin item spawner: every template the item factory makes into something lying on the ground
// (weapons, crossbows, armour, items, backpacks, maps, robotic limbs: kc::admin::SpawnableType),
// with what the game data says of it, sorted by name. Weapons no manufacturer makes (an animal's
// "weapon") are left out.
struct SpawnTemplate {
    std::string sid, name;
    int type = -1;          // itemType
    int function = 0;       // ITEM "item function"
    bool artifact = false;  // ITEM "artifact"
    int stack = 1;          // ITEM "stackable": the most one stack holds (1 for weapons, armour...)
};
// A weapon manufacturer (itemType WEAPON_MANUFACTURER): the weapons it makes and its weapon models
// (the material createItem takes; their reference value: how good, higher is better).
struct WeaponMaker {
    std::string sid, name;
    std::vector<std::string> weapons;                       // weapon template sids
    std::vector<std::pair<std::string, std::string>> models; // sid, name; best first
};
void SpawnCatalog(std::vector<SpawnTemplate>& items, std::vector<WeaponMaker>& makers);

// ---- animal shops (plugin/shops.cpp). The dialogue's "animals for sale" builds an
// AnimalTradingHandler (seller, buyer, one entry per animal: its hand, price, ticked) and shows it in
// the CharacterTradingWindow (one at a time: CharacterTradingWindow::Instance).
struct ShopEntry {
    kc::Handle animal;
    int32_t price = 0;
    bool ticked = false;
};
// The game's own animal window between these characters (what the dialogue action does): the handler
// made with the game's allocator and constructor, the window made and shown. Goes through the hooks
// (on the host, a buyer of another player's: hidden and offered to that player instead).
bool OpenAnimalShopWindow(Character* seller, Character* buyer, const std::vector<Character*>& animals, int32_t basePrice, void** handlerOut);
bool AnimalShopEntries(const void* handler, std::vector<ShopEntry>& out);
bool AnimalShopParties(const void* handler, Character*& seller, Character*& buyer);
bool TickAnimalEntry(void* handler, size_t index, bool on);
bool CallAnimalConfirm(void* handler, bool& sold);     // the handler's confirm (through the hook)
bool FreeAnimalHandler(void* handler);                  // its destructor and the CRT's delete, as the window does
void* TradingWindow();                                  // CharacterTradingWindow::Instance (null: none)
void* TradingWindowHandler(const void* window);         // its handler (+0xD0)
bool DetachTradingWindowHandler(void* window);          // the window forgets its handler (it no longer frees it)
bool TradingWindowVisible(const void* window);
bool HideTradingWindow(void* window);                   // its widget hidden (nothing freed, the game not unpaused)
bool PressTradingConfirm(void* window);                 // tests: the window's confirm button
// 0.3.5 lot 5: the same window made with any of its handlers' constructors (FnAnimalTradeCtor,
// FnSlaveBuyCtor, FnSlaveSellCtor), each entry's price set to the one given for its character (when
// `prices` is given, in the order of `chars`); the slave handlers' confirm (through the hooks).
bool OpenCharTradeWindow(Fn ctor, Character* seller, Character* buyer, const std::vector<Character*>& chars, int32_t basePrice,
                         const std::vector<int32_t>* prices, void** handlerOut);
bool CallSlaveConfirm(void* handler, bool sell, bool& done);
// ---- 0.3.5 lot 5 (plugin/actions.cpp): progress bars, disguise, jobs removed
// The game's floating progress bar (ProgressBarTask draws one above a player character doing a timed
// task): made, moved, set (0..1), deleted (queued: the GUI deletes it on its next update).
void* NewFloatingBar();
bool SetFloatingBar(void* bar, const kc::Vec3& pos, float progress);
void DeleteFloatingBar(void* bar);
// A character's disguise as its StateBroadcastData holds it (+0x100 uniform level, +0x108 faction it
// passes for, +0x110 seconds left of "disguise blown").
bool ReadDisguiseState(Character* c, float& level, void*& faction, float& blown);
bool WriteDisguiseState(Character* c, float level, void* faction, float blown);
bool RecomputeDisguise(Character* c);                   // AI vt 0x48 (0x5A51E0), what AI::periodicUpdate runs
// The character's current order (AITaskSystem +0x80, first): its kind and subject (false: none).
bool CurrentOrder(Character* c, int& type, kc::Handle& subject);
// A job of its list (Character::getPermajobData): its subject (false: none).
bool PermajobSubject(Character* c, int slot, kc::Handle& subject);
// ---- prospecting (plugin/shops.cpp)
Character* ProspectingCharacter();                      // the selected character the PROSPECT button acts on (the nearest to the camera)
bool ProspectingWindowVisible();
// The prospecting window for that character's place, its science skill and name (what task 150 shows).
bool ShowProspectingWindow(Character* c);
bool ProspectingState(bool& visible, kc::Vec3& pos, float& skill, std::string& name);   // tests: what it shows
bool PressProspectButton();                             // tests: the orders bar's PROSPECT button, through the hook

// ---- 0.3.5 (night-stream, A_FAIRE 16/10 point 12): a client's own NPCs in the host's squads
bool IsActivePlatoon(const void* p);                    // its vtable is ActivePlatoon's (0x16E2E08)
bool IsPlayerSquad(void* squad);                        // an ActivePlatoon of the player faction (InPlayerSquad's test)
void SquadAllMembers(void* squad, std::vector<Character*>& out);   // every member, any faction (ActivePlatoon +0x50)
Character* SquadLeader(void* squad);                    // ActivePlatoon +0xA0
bool SetSquadLeader(void* squad, Character* c);         // ActivePlatoon::setSquadLeader
// RootObjectFactory::create, called from that return address (rva): one of the three ActivePlatoon
// member spawns that ignore its result (0x36B207, 0x36F565, 0x36F88E, each checked to follow a call
// to create's thunk), where a null result is safe. The fourth (0x36BEF1) uses it at once: never null.
bool FactoryCreateResultUnused(uintptr_t returnRva);
std::string GameDataName(const void* gd);               // GameData +0x28 (empty: none)

} // namespace kenshi
