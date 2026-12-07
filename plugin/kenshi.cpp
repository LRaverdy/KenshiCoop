#include "kenshi.h"

#include <mutex>
#include <unordered_set>

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <tuple>
#include <unordered_map>

#include "kc/admin.h"

namespace kenshi {

const FunctionSig kFunctions[FnCount] = {
    {"GameWorld::mainLoop_GPUSensitiveStuff", 0x788A00, {0x48, 0x8B, 0xC4, 0x56, 0x57, 0x41, 0x54, 0x48, 0x83, 0xEC, 0x70, 0x48}},
    {"PlayerInterface::playerMove", 0x7FA850, {0x40, 0x57, 0x41, 0x55, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x50, 0x48, 0x83}},
    {"PlayerInterface::addOrderSelectedCharacters", 0x7F9E20, {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x48, 0x08, 0x55, 0x41, 0x56, 0x48, 0x8D}},
    {"PlayerInterface::newPlayerTaskSelectedCharacters", 0x7FA650, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x56, 0x57}},
    {"PlayerInterface::setOrderSelectedCharacters", 0x7F3880, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48}},
    {"PlayerInterface::stopCharactersMovement", 0x7F6470, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83, 0xB9, 0x28, 0x02, 0x00}},
    {"Character::playerMoveOrderDefault", 0x5D22B0, {0x48, 0x89, 0x6C, 0x24, 0x20, 0x56, 0x41, 0x54, 0x41, 0x56, 0x48, 0x83}},
    {"AI::update4Frame", 0x5965B0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x83, 0x79, 0x10, 0x00, 0x0F}},
    {"AI::periodicUpdate", 0x5112B0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}},
    {"GameWorld::setFrameSpeedMultiplier", 0x787CB0, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48}},
    {"GameWorld::userPause", 0x787FB0, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x48, 0x89}},
    {"HandleTable::resolve", 0x2676E0, {0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B}},
    {"GameWorld::togglePause", 0x787D40, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48}},
    // the speed buttons' and keys' setter: setFrameSpeedMultiplier + togglePause(speed == 0) + the speed
    // buttons shown (0x724880) + a sound when the bool is set (body read: 0x787E40-0x787F89)
    {"GameWorld::setGameSpeed (UI)", 0x787E40, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x56, 0x57}},
    // CharMovement vtable +0x58 (0x16FCCE0): the per-frame movement update (path, turning, floor)
    {"CharMovement::update", 0x65FFA0, {0x48, 0x8B, 0xC4, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56}},
    {"MedicalSystem::applyDamage", 0x64F300, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}},
    {"MedicalSystem::knockout", 0x644980, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x40, 0xF3, 0x0F, 0x10, 0x05, 0xA6, 0xF4}},
    {"Character::declareDead", 0x7A6200, {0x48, 0x8B, 0xC4, 0x55, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x48}},
    {"SaveManager::getSingleton", 0x37DD00, {0x48, 0x83, 0xEC, 0x38, 0x48, 0xC7, 0x44, 0x24, 0x20, 0xFE, 0xFF, 0xFF}},
    {"SaveManager::save", 0x47B920, {0x40, 0x57, 0x48, 0x81, 0xEC, 0x00, 0x01, 0x00, 0x00, 0x48, 0xC7, 0x44}},
    {"SaveManager::load", 0x47B480, {0x4C, 0x8B, 0xDC, 0x57, 0x48, 0x81, 0xEC, 0x70, 0x01, 0x00, 0x00, 0x48}},
    {"RootObjectFactory::createRandomCharacter", 0x5836E0, {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41}},
    {"GameWorld::destroy(RootObject*)", 0x799AF0, {0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57}},
    {"Character::endCombatMode", 0x5C91C0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8D, 0x05, 0x03, 0xC1, 0x0B}},
    {"Character::ragdollMode", 0x5CBD60, {0x45, 0x85, 0xC0, 0x0F, 0x84, 0x13, 0x02, 0x00, 0x00, 0x44, 0x89, 0x44}},
    {"WeatherRegion::updateBT", 0x9DDE50, {0x40, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83, 0x79, 0x38, 0x00, 0x48}},
    {"Season::getNewWeather", 0x9DD980, {0x48, 0x8B, 0xC4, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41}},
    {"WeatherInstance::setupWeather", 0x9DCF60, {0x4C, 0x8B, 0xDC, 0x57, 0x48, 0x81, 0xEC, 0x90, 0x00, 0x00, 0x00, 0x48}},
    {"RootObjectFactory::createItem", 0x580750, {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41}},
    {"ForgottenGUI::showTradeWindow", 0x791830, {0x44, 0x89, 0x49, 0x58, 0x8B, 0x42, 0x08, 0x89, 0x41, 0x68, 0x8B, 0x42}},
    {"Character::isRagdoll", 0x7D1440, {0x48, 0x83, 0xEC, 0x28, 0x80, 0xB9, 0xD4, 0x03, 0x00, 0x00, 0x00, 0x74}},
    {"PlayerInterface::recruit", 0x692820, {0x4C, 0x8B, 0xDC, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57}},
    {"PlayerInterface::addTaskNearestSelectedCharacter", 0x7FAE70, {0x40, 0x53, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57, 0x48, 0x81, 0xEC, 0xC8}},
    {"PlayerInterface::addJobSelectedCharacters", 0x7F5A90, {0x40, 0x53, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x48, 0x8B}},
    {"EffectHandler::EffectHandler", 0x1034F0, {0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x48, 0x83, 0xEC, 0x70}},
    {"EffectHandler::affectObjects", 0x1020E0, {0x48, 0x8B, 0xC4, 0x57, 0x41, 0x54, 0x41, 0x55, 0x48, 0x81, 0xEC, 0x90}},
    {"EffectHandler::stop", 0x100B00, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0xC7, 0x41, 0x58}},
    {"WeatherRegion::updateWeatherEffects", 0x9DCAF0, {0x48, 0x89, 0x4C, 0x24, 0x08, 0x53, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41}},
    {"AnimationClass::startCombatAnimation", 0x5B7800, {0x40, 0x53, 0x55, 0x57, 0x41, 0x54, 0x48, 0x81, 0xEC, 0xC8, 0x00, 0x00}},
    {"AnimationClass::runCombatAnimation", 0x5B7600, {0x40, 0x53, 0x55, 0x57, 0x41, 0x54, 0x48, 0x81, 0xEC, 0xC8, 0x00, 0x00}},
    {"AnimationClass::endCombatAnimation", 0x5B3C60, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83, 0xB9, 0xA8, 0x00, 0x00}},
    {"AnimationClass::playAction(AnimationData*)", 0x51EAB0, {0x48, 0x85, 0xD2, 0x0F, 0x84, 0xBA, 0x01, 0x00, 0x00, 0x48, 0x89, 0x5C}},
    {"AnimationClass::stopAction()", 0x51DFA0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x60, 0x48, 0xC7, 0x44, 0x24, 0x20, 0xFE}},
    {"AnimationClass::stopAction(name)", 0x51E0E0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B}},
    {"AnimationClass::startStumble", 0x520490, {0x48, 0x85, 0xD2, 0x74, 0x62, 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48}},
    {"AnimationClass::endStumble", 0x51E840, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x81, 0x28, 0x02, 0x00}},
    {"AnimationClass::setCombatMode", 0x51CC30, {0x84, 0xD2, 0x75, 0x0C, 0x83, 0xB9, 0x44, 0x02, 0x00, 0x00, 0x00, 0x0F}},
    {"AnimationClass::setCarryMode", 0x51C8D0, {0xC7, 0x81, 0x40, 0x02, 0x00, 0x00, 0x00, 0x00, 0x80, 0xBF, 0x44, 0x88}},
    {"CharacterHuman::drawWeapon", 0x5DBF80, {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x48}},
    {"CharacterHuman::sheatheWeapon", 0x5CC820, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x60, 0x48, 0xC7, 0x44, 0x24, 0x20, 0xFE}},
    {"AnimationClass::setCombatModeLegsIdle", 0x51C920, {0x38, 0x91, 0x4C, 0x02, 0x00, 0x00, 0x88, 0x91, 0x4C, 0x02, 0x00, 0x00}},
    {"AnimationClass::setCombatModeUpperIdle", 0x51C940, {0x38, 0x91, 0x4D, 0x02, 0x00, 0x00, 0x88, 0x91, 0x4D, 0x02, 0x00, 0x00}},
    {"SingleAnimation::update", 0x5B1700, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x50, 0x0F, 0x29}},
    {"AnimationClass::runAnimation(AnimationData*, layer)", 0x5B7AC0, {0x48, 0x89, 0x6C, 0x24, 0x20, 0x56, 0x48, 0x83, 0xEC, 0x70, 0x48, 0x83}},
    {"InventorySection::canItemGoHere", 0x74BE40, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}},
    {"InventorySection::getValidInventoryPosition", 0x74BEC0, {0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x20}},
    {"InventorySection::existsItemInFootprint", 0x7466F0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}},
    {"PlayerInterface::pickupItem", 0x7FB3A0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8B}},
    {"Character::giveItem", 0x5CB400, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}},
    {"CharacterHuman::dropItem", 0x5CA740, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48}},
    {"ForgottenGUI::createScreenLabel", 0x73FAF0, {0x40, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x48, 0xC7, 0x44, 0x24, 0x30, 0xFE}},
    {"ScreenLabel::setTracking", 0x6E25F0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x8B, 0x42, 0x08, 0x48, 0x8B, 0xD9}},
    {"ScreenLabel::setColor", 0x6E2670, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48}},
    {"MedicalSystem::reassessCollapseMode", 0x649320, {0x48, 0x8B, 0xC4, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57}},
    {"AnimationClass::animationSelection", 0x520500, {0x48, 0x89, 0x5C, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20, 0x41, 0x54}},
    {"CharMovement::trackAnimationMovement", 0x65E240, {0x48, 0x83, 0xEC, 0x28, 0x38, 0x91, 0x7C, 0x03, 0x00, 0x00, 0x74, 0x17}},
    {"CharMovement::combatMovementUpdate", 0x2AF1E0, {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10, 0x48}},
    {"increaseStat", 0x8C5DF0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0xF3, 0x0F, 0x10, 0x05, 0x0A, 0x65}},
    {"PlayerInterface::objectSelected", 0x7F7F20, {0x48, 0x85, 0xD2, 0x0F, 0x84, 0xD6, 0x04, 0x00, 0x00, 0x53, 0x57, 0x41}},
    {"PlayerInterface::unselectAll", 0x7F8DA0, {0x40, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x83, 0xB9, 0xA0, 0x02, 0x00}},
    {"Dialogue::say", 0x67FD80, {0x40, 0x53, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x48}},
    {"Dialogue::setInDialog", 0x6746A0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B}},
    {"Dialogue::setResponesGUI", 0x674070, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x8B, 0x0D}},
    {"Dialogue::setConversationReplyGUI", 0x674170, {0x40, 0x57, 0x48, 0x83, 0xEC, 0x60, 0x48, 0xC7, 0x44, 0x24, 0x28, 0xFE}},
    {"Dialogue::replyClicked", 0x683DF0, {0x48, 0x8B, 0xC4, 0x56, 0x57, 0x41, 0x54, 0x48, 0x83, 0xEC, 0x60, 0x48}},
    {"Dialogue::sendEvent", 0x684990, {0x44, 0x89, 0x44, 0x24, 0x18, 0x53, 0x55, 0x57, 0x41, 0x55, 0x48, 0x83}},
    {"Dialogue::sendEventOverride", 0x685660, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}},
    {"Dialogue::startConversation", 0x683F90, {0x40, 0x56, 0x57, 0x41, 0x54, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x38, 0x45}},
    {"Dialogue::startPlayerConversation", 0x684320, {0x48, 0x8B, 0xC4, 0x57, 0x41, 0x54, 0x41, 0x55, 0x48, 0x83, 0xEC, 0x70}},
    {"Dialogue::_doActions", 0x680560, {0x48, 0x8B, 0xC4, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56}},
    {"AITaskSytem::update", 0x50D920, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x80, 0xB9, 0x6D, 0x02, 0x00, 0x00}},
    {"SensoryData::dialogAssessmentUpdate", 0x85A5F0, {0x48, 0x89, 0x5C, 0x24, 0x18, 0x48, 0x89, 0x6C, 0x24, 0x20, 0x57, 0x48}},
    {"SensoryData::assessCrimes", 0x854D10, {0x40, 0x53, 0x55, 0x56, 0x41, 0x55, 0x48, 0x83, 0xEC, 0x28, 0x4C, 0x8D}},
    {"Blackboard::update", 0x26A320, {0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57}},
    {"Blackboard::periodicUpdate", 0x2732B0, {0x40, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x0F, 0x29, 0x74, 0x24, 0x20, 0x48}},
    {"FactionWarMgr::periodicUpdate", 0x9CB310, {0x48, 0x8B, 0xC4, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57}},
    {"FactionUniqueSquadManager::periodicUpdate", 0x2DD680, {0x48, 0x83, 0xEC, 0x18, 0x48, 0xC7, 0x04, 0x24, 0xFE, 0xFF, 0xFF, 0xFF}},
    {"FactionRelations::affectRelations(amount)", 0x6B2EA0, {0x48, 0x85, 0xD2, 0x0F, 0x84, 0xDF, 0x00, 0x00, 0x00, 0x48, 0x89, 0x5C}},
    {"FactionRelations::affectRelations(event)", 0x6B2D20, {0x48, 0x85, 0xD2, 0x0F, 0x84, 0x2E, 0x01, 0x00, 0x00, 0x48, 0x89, 0x5C}},
    {"FactionRelations::setRelation", 0x6B4D80, {0x48, 0x89, 0x54, 0x24, 0x10, 0x48, 0x83, 0xEC, 0x38, 0x48, 0x8D, 0x54}},
    {"BountyManager::setCrime", 0x852C80, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}},
    {"BountyManager::assignBountyForCrimes", 0x853EC0, {0x40, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xF9, 0xE8, 0x4B, 0xA9}},
    {"PlayerInterface::focusCameraSelectedCharacter", 0x7F37F0, {0x48, 0x89, 0x5C, 0x24, 0x20, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B}},
    {"ActivePlatoon::addCharacterAt", 0x796620, {0x48, 0x85, 0xD2, 0x0F, 0x84, 0x1C, 0x04, 0x00, 0x00, 0x48, 0x8B, 0xC4}},
    {"PlayerInterface::createSquad", 0x7F4910, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0x05, 0x73, 0xFD, 0x93}},
    {"ForgottenGUI::closeCharacterEditor", 0x6E22B0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x8B, 0x89}},
    {"ForgottenGUI::showCharacterEditor", 0x6E32F0, {0x48, 0x89, 0x54, 0x24, 0x10, 0x56, 0x57, 0x41, 0x54, 0x48, 0x83, 0xEC}},
    {"Character::setAppearanceData", 0x5B9E90, {0x48, 0x8B, 0xC4, 0x55, 0x57, 0x41, 0x54, 0x48, 0x8D, 0x68, 0xA1, 0x48}},
    {"GameData bool map []", 0x6C7C0, {0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x48, 0x81, 0xEC, 0x90}},
    {"GameData string map []", 0x6D190, {0x48, 0x8B, 0xC4, 0x56, 0x57, 0x41, 0x54, 0x48, 0x81, 0xEC, 0x90, 0x00}},
    {"GameData int map []", 0x6CF30, {0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x48, 0x81, 0xEC, 0x90}},
    {"GameData float map []", 0xB0AB0, {0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x48, 0x81, 0xEC, 0x90}},
    {"GameData vec3 map []", 0xB0D40, {0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x48, 0x81, 0xEC, 0x90}},
    {"GameData quat map []", 0x2E6110, {0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x48, 0x81, 0xEC, 0x90}},
    {"std::string::assign", 0x69BC0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}},
    {"Character::addOrder", 0x5D20D0, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x41}},
    {"Character::addJob", 0x5C8DA0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}},
    {"Character::setStandingOrder", 0x5CAA50, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48}},
    {"Character::pickupObject", 0x5CFF90, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x80, 0xB9}},
    {"Character::dropCarriedObject", 0x5CE1E0, {0x48, 0x8B, 0xC4, 0x57, 0x41, 0x54, 0x41, 0x55, 0x48, 0x83, 0xEC, 0x70}},
    {"PlayerInterface::setCurrentPlatoon", 0x7F2800, {0x48, 0x83, 0xEC, 0x28, 0x48, 0x39, 0x91, 0xA8, 0x02, 0x00, 0x00, 0x74}},
    {"SaveManager::showLoad", 0x4824C0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0xC7, 0x44, 0x24, 0x20, 0xFE}},
    {"Character::reThinkCurrentAIAction", 0x5C8330, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x81, 0x48, 0x06, 0x00}},
    {"Character::getOwnerships", 0x7956A0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0xC7, 0x44, 0x24, 0x20, 0xFE}},
    {"BuildingInterior shop furniture", 0x54ACB0, {0x40, 0x53, 0x55, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83, 0xB9, 0x08}},
    {"InventoryGUI::getNPCTrader", 0x70E2D0, {0x48, 0x83, 0xEC, 0x28, 0x48, 0x83, 0x3D, 0x14, 0x49, 0xA2, 0x01, 0x02}},
    {"Character::takeMoney", 0x7965F0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x8B, 0xDA, 0xE8, 0xB6, 0x56, 0x8B}},
    {"InventoryGUI::RClickAutoTrade", 0x713D20, {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41}},
    // ---- lot B: factions
    {"FactionRelations::getRelationData", 0x6B4C60, {0x48, 0x89, 0x54, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x4C, 0x8B}},
    {"BountyManager bounties operator[]", 0x5E7EE0, {0x40, 0x56, 0x57, 0x41, 0x54, 0x48, 0x83, 0xEC, 0x40, 0x48, 0xC7, 0x44}},
    // ---- lot A: doors
    {"DoorStuff::openDoor", 0x297040, {0x48, 0x83, 0xEC, 0x48, 0x83, 0xB9, 0x80, 0x03, 0x00, 0x00, 0x00, 0x75}},
    {"DoorStuff::closeDoor", 0x298C50, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8B, 0x01, 0x48, 0x8B, 0xD9}},
    {"DoorStuff::lockDoor", 0x2969F0, {0x83, 0xB9, 0x80, 0x03, 0x00, 0x00, 0x00, 0x75, 0x1C, 0xF3, 0x0F, 0x10}},
    {"DoorStuff::unlockDoor", 0x56A3D0, {0x48, 0x8B, 0x81, 0x70, 0x03, 0x00, 0x00, 0xC6, 0x40, 0x20, 0x00, 0xE9}},
    {"DoorStuff::openButton", 0x546FB0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x33, 0xC0, 0x48, 0x8B, 0xD9, 0x48}},
    {"DoorStuff::lockButton", 0x547060, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x80, 0xB9}},
    // ---- end lot A
    // ---- lot D: prisons
    {"Character::setPrisonMode", 0x330600, {0x48, 0x8B, 0xC4, 0x55, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x48}},
    {"Character::setChainedMode", 0x32E590, {0x40, 0x55, 0x56, 0x57, 0x48, 0x81, 0xEC, 0xB0, 0x00, 0x00, 0x00, 0x48}},
    {"StateBroadcastData::setSlaveState", 0x5A4940, {0x48, 0x8B, 0xC4, 0x57, 0x48, 0x81, 0xEC, 0xA0, 0x02, 0x00, 0x00, 0x48}},
    // ---- lot C: ranged
    {"GunClass::shoot", 0x43A730, {0x48, 0x8B, 0xC4, 0x57, 0x41, 0x54, 0x41, 0x55, 0x48, 0x81, 0xEC, 0xB0}},
    {"projectile pool get", 0x43A2F0, {0x4C, 0x8B, 0xDC, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x48}},
    // ---- lot E: buildings
    {"<PreviewGroup>::createBuildings", 0x4D72A0, {0x48, 0x8B, 0xC4, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57}},
    {"RootObjectFactory::createBuilding", 0x57CC70, {0x48, 0x8B, 0xC4, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56}},
    {"Building::buyMeCallback", 0x7AD6C0, {0x83, 0xFA, 0x02, 0x0F, 0x85, 0x8A, 0x07, 0x00, 0x00, 0x48, 0x8B, 0xC4}},
    {"Building::confirmDismantle", 0x54FEA0, {0x83, 0xFA, 0x02, 0x0F, 0x85, 0x73, 0x01, 0x00, 0x00, 0x57, 0x48, 0x83}},
    {"Building::addConstructionProgress", 0x5595A0, {0x48, 0x8B, 0xC4, 0x55, 0x41, 0x54, 0x41, 0x55, 0x48, 0x8D, 0xA8, 0xE8}},
    {"Building::addDismantleProgress", 0x2A2860, {0x48, 0x8B, 0xC4, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57}},
    {"Building::clearUsageNodes", 0x54C4D0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}},
    {"Building::calculateSaleValue", 0x7AD300, {0x40, 0x53, 0x48, 0x81, 0xEC, 0x80, 0x00, 0x00, 0x00, 0x48, 0xC7, 0x44}},
    // ---- admin console
    {"Character::healCompletely", 0x6464C0, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48}},
    {"ForgottenGUI::showInventoryBuilding", 0x6E6640, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x48, 0x89}},
    // ---- fix G5
    {"Character::removePermajob", 0x5C9000, {0x48, 0x8B, 0x89, 0x50, 0x06, 0x00, 0x00, 0x48, 0x8B, 0x49, 0x20, 0xE9}},
    {"Character::movePermajob", 0x5C8FC0, {0x48, 0x8B, 0x89, 0x50, 0x06, 0x00, 0x00, 0x48, 0x8B, 0x49, 0x20, 0xE9}},
    {"Character::removeJob", 0x5C8EB0, {0x48, 0x8B, 0x89, 0x50, 0x06, 0x00, 0x00, 0x48, 0x8B, 0x49, 0x20, 0xE9}},
    {"Character::getPermajob", 0x5C8EF0, {0x48, 0x8B, 0x81, 0x50, 0x06, 0x00, 0x00, 0x48, 0x8B, 0x48, 0x20, 0xE9}},
    {"Character::getPermajobCount", 0x5C8F30, {0x48, 0x8B, 0x81, 0x50, 0x06, 0x00, 0x00, 0x48, 0x8B, 0x48, 0x20, 0xE9}},
    {"CharMovement::_setPositionAndTeleport", 0x65E940, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48}},
    // ---- placement validity (each one is called by PreviewBuilding's checks: see docs/MOTEUR.md section 10)
    {"UtilityT::getTerrainHeight", 0x9B3710, {0x45, 0x33, 0xC0, 0xE9, 0xE8, 0xE0, 0x66, 0xFF, 0xCC, 0xCC, 0xCC, 0xCC}},
    {"UtilityT::getTerrainWithWaterHeight", 0x9B3720, {0x48, 0x83, 0xEC, 0x38, 0x0F, 0x29, 0x74, 0x24, 0x20, 0xF3, 0x0F, 0x10}},
    {"UtilityT::isIndoors", 0x9B2BA0, {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x57, 0x48, 0x81, 0xEC, 0x20}},
    {"TownList::getNearestTown", 0x927F10, {0x48, 0x8B, 0xC4, 0x4C, 0x89, 0x48, 0x20, 0x48, 0x89, 0x50, 0x10, 0x55}},
    {"TownBase::withinBordersRange", 0x926D50, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x83, 0xB9}},
    {"TownList::getNearestWithinItsRadius", 0x928890, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55}},
    // ---- diplomacy
    {"UniqueNPCManager map operator[] (UniqueMapIndex)", 0x349950, {0x40, 0x57, 0x41, 0x54, 0x41, 0x55, 0x48, 0x83, 0xEC, 0x40, 0x48, 0xC7}},
    {"TownBase::setOverride", 0x9FE7A0, {0x40, 0x55, 0x56, 0x57, 0x48, 0x8B, 0xEC, 0x48, 0x83, 0xEC, 0x60, 0x48}},
    {"TownBase::setFaction", 0x9287D0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B}},
    // ---- map markers
    {"MapScreen::worldToMapCoords", 0x48C3E0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B}},
    {"MapScreen::getMarkerColor", 0x48F320, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x85, 0xC9}},
    {"FactionWarMgr::getCurrentCampaign", 0x283500, {0x40, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x4C, 0x8B, 0x41, 0x30, 0x48, 0x8B}},
    {"PortraitMainCellView::update", 0x415150, {0x48, 0x8B, 0xC4, 0x56, 0x57, 0x41, 0x54, 0x48, 0x83, 0xEC, 0x70, 0x48}},
    {"PortraitMainCellView::~PortraitMainCellView", 0x426450, {0x48, 0x89, 0x4C, 0x24, 0x08, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0xC7}},
    {"MainBarGUI::updateCurrentPlatoon", 0x415880, {0x48, 0x89, 0x4C, 0x24, 0x08, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41}},
    // ---- ground drops
    {"Inventory::dropItem", 0x745D90, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83}},
    {"CharacterAnimal::dropItem", 0x5CA4A0, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48}},
    // ---- crash report (main loop's catch(...) funclets 0x1373AB0 / 0x1373A20 call it)
    {"writeCrashDump", 0x744D20, {0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x48, 0x8D, 0xAC, 0x24}},
    // ---- conversations (KenshiLib 1.0.65 0x6740B0 + 0x780, like setInDialog / replyClicked; body read: DT_END_DIALOG off the
    //      main thread, else _hasEnded = 1 and setInDialog(false) at 0x674B46)
    {"Dialogue::endDialogue", 0x674830, {0x40, 0x53, 0x56, 0x41, 0x54, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0xF1}},
    // ---- workshop (located by their strings: "Research complete: {1}", "Used artifacts for '{1}' research.",
    //      "Failed to learn from blueprint...", "_removeCraft"; and by their callers, see docs/MOTEUR.md)
    {"Research::startResearch", 0x8348A0, {0x4C, 0x8B, 0xDC, 0x56, 0x57, 0x41, 0x54, 0x48, 0x81, 0xEC, 0x90, 0x00}},
    {"Research::stopResearch", 0x830DE0, {0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57}},
    {"Research::completeResearch", 0x834550, {0x48, 0x8B, 0xC4, 0x55, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x48}},
    {"Research::payCosts", 0x8343C0, {0x40, 0x55, 0x56, 0x57, 0x48, 0x81, 0xEC, 0x80, 0x02, 0x00, 0x00, 0x48}},
    {"Research::progressResearch", 0x836B70, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x70, 0x48, 0x8B, 0xD9, 0x8B, 0x89, 0x74}},
    {"Research::isInQueue", 0x82EAA0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}},
    {"Item::learnResearch", 0x2B65D0, {0x40, 0x55, 0x48, 0x8D, 0x6C, 0x24, 0xA9, 0x48, 0x81, 0xEC, 0x00, 0x01}},
    {"CraftingBuilding::_addCraft", 0x2B5CA0, {0x48, 0x8B, 0xC4, 0x53, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41}},
    {"CraftingBuilding::_removeCraft", 0x2B6A20, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x81, 0xEC, 0x80, 0x00, 0x00}},
    {"CraftingQueue::addCraftButton", 0x2B9770, {0x4C, 0x8B, 0xDC, 0x55, 0x56, 0x57, 0x48, 0x81, 0xEC, 0xB0, 0x00, 0x00}},
    {"CraftingQueue::removeCraftButton", 0x2B9940, {0x4C, 0x8B, 0xDC, 0x57, 0x48, 0x81, 0xEC, 0x80, 0x00, 0x00, 0x00, 0x48}},
    {"CraftingQueue::craftRemoved", 0x2B9A50, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x83, 0x79}},
    {"CraftingQueue::repeatButton", 0x2B5000, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x83, 0x79, 0x68, 0x00, 0x48, 0x8D}},
    {"UseableStuff::stopOperating", 0x2ACA90, {0x48, 0x81, 0xC1, 0xD0, 0x03, 0x00, 0x00, 0xE9, 0x73, 0xBA, 0xD8, 0xFF}},
    {"std::set<hand>::insert", 0xF7D90, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x48, 0x89}},
    {"Town::updatePowerGrid", 0x92CD60, {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x18, 0x55, 0x56, 0x57, 0x41, 0x55}},
    {"UseableStuff::togglePowerButton", 0x297A60, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x80, 0xB9, 0xB5, 0x03, 0x00, 0x00}},
    {"UseableStuff::toggleBattButton", 0x297AE0, {0x48, 0x83, 0xEC, 0x48, 0x80, 0xB9, 0xB4, 0x03, 0x00, 0x00, 0x00, 0x0F}},
    {"ManagementScreen::refreshResearchList", 0x49A4C0, {0x48, 0x8B, 0xC4, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57}},
    {"Research::checkRequirements", 0x832FA0, {0x40, 0x55, 0x56, 0x57, 0x48, 0x8D, 0x6C, 0x24, 0xB9, 0x48, 0x81, 0xEC}},
    // ---- squad window
    {"ActivePlatoon::swapCharacters", 0x792E60, {0x41, 0x3B, 0xD0, 0x0F, 0x84, 0x18, 0x01, 0x00, 0x00, 0x44, 0x89, 0x44}},
    {"Faction::changePlatoonIndex", 0x7F3440, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x4C, 0x8B}},
    {"Faction::destroyPlatoon", 0x6BA9D0, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x48, 0x89}},
    {"ActivePlatoon::setName", 0x4BE480, {0x48, 0x8B, 0x49, 0x78, 0x49, 0x83, 0xC9, 0xFF, 0x45, 0x33, 0xC0, 0x48}},
    {"Character::getPermajobData", 0x5C8F10, {0x48, 0x8B, 0x81, 0x50, 0x06, 0x00, 0x00, 0x48, 0x8B, 0x48, 0x20, 0xE9}},
    // ---- game clock
    {"GameClock::setHourOfDay", 0x66CF30, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x0F, 0x2E, 0x0D, 0x8F, 0xB4, 0x01}},
    // ---- per-player streaming (0.3.1)
    {"MedicalSystem::addWound", 0x6508D0, {0x48, 0x8B, 0xC4, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56}},
    {"Character::updateView", 0x5C9F60, {0x40, 0x53, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x68, 0x44, 0x0F, 0xB6, 0xB1}},
    {"Character::setInBed", 0x32E2F0, {0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48}},
    // ---- inventories
    {"Item::isStackable", 0x75E090, {0x40, 0x57, 0x48, 0x83, 0xEC, 0x60, 0x48, 0xC7, 0x44, 0x24, 0x20, 0xFE}},
    {"InventorySection::removeItem", 0x749A20, {0x48, 0x89, 0x5C, 0x24, 0x20, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B}},
    // ---- 0.3.2: build mode and the camera's tracked character
    {"PlayerBuildMode::getInstance", 0x296D10, {0x48, 0x83, 0xEC, 0x38, 0x48, 0xC7, 0x44, 0x24, 0x20, 0xFE, 0xFF, 0xFF}},
    {"PlayerBuildMode::activate", 0x4E65E0, {0x40, 0x57, 0x48, 0x83, 0xEC, 0x50, 0x48, 0xC7, 0x44, 0x24, 0x40, 0xFE}},
    {"PlayerBuildMode::deactivate", 0x4D1870, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x33, 0xD2, 0x48, 0x8B, 0xD9, 0x48}},
    {"PlayerBuildMode::isActive", 0x4D1860, {0x33, 0xC0, 0x48, 0x39, 0x41, 0x28, 0x0F, 0x95, 0xC0, 0xC3, 0xCC, 0xCC}},
    {"PlayerInterface::stopTrackCharacter", 0x7F2780, {0x8B, 0x05, 0x7A, 0x7E, 0x64, 0x01, 0x89, 0x81, 0x78, 0x02, 0x00, 0x00}},
    {"FarmBuilding::destroyAPlant", 0xE4800, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x63, 0x81, 0x28, 0x05, 0x00}},
    {"FarmBuilding::resetFarm", 0xE48E0, {0x48, 0x89, 0x7C, 0x24, 0x20, 0x41, 0x54, 0x48, 0x83, 0xEC, 0x30, 0x45}},
    // ---- animal shops
    {"AnimalTradingHandler::AnimalTradingHandler", 0x6A9440, {0x48, 0x8B, 0xC4, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41}},
    {"AnimalTradingHandler::confirm", 0x6AAC20, {0x48, 0x8B, 0xC4, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57}},
    {"CharacterTradingHandler::~CharacterTradingHandler", 0x6A69D0, {0x48, 0x89, 0x4C, 0x24, 0x08, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0xC7}},
    {"CharacterTradingWindow::CharacterTradingWindow", 0x72A880, {0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57}},
    {"CharacterTradingWindow::show", 0x7223A0, {0x84, 0xD2, 0x74, 0x0D, 0x48, 0x8B, 0x49, 0x38, 0xB2, 0x01, 0x48, 0x8B}},
    {"CharacterTradingWindow::confirmButton", 0x7267D0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x8B, 0x89}},
    // ---- prospecting
    {"OrdersPanel::prospectingButton", 0x721800, {0x40, 0x57, 0x48, 0x83, 0xEC, 0x60, 0x48, 0xC7, 0x44, 0x24, 0x40, 0xFE}},
    {"ProspectingWindow::getSingleton", 0x338400, {0x48, 0x83, 0xEC, 0x38, 0x48, 0xC7, 0x44, 0x24, 0x20, 0xFE, 0xFF, 0xFF}},
    {"ProspectingWindow::showT", 0x48E9E0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x81, 0xEC, 0x90, 0x00, 0x00}},
    {"GameWorld::<camera target>", 0x785F90, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x89, 0x80, 0x05, 0x00}},
    {"PlayerInterface::<selected nearest>", 0x7F4BA0, {0x40, 0x53, 0x55, 0x41, 0x54, 0x48, 0x83, 0xEC, 0x40, 0x33, 0xED, 0x0F}},
    // ---- 0.3.4: a client's click on a character
    {"PlayerInterface::<character under the cursor>", 0x7FB410, {0x40, 0x55, 0x53, 0x41, 0x54, 0x48, 0x8D, 0x6C, 0x24, 0xB9, 0x48, 0x81}},
    {"Character::<can be talked to>", 0x67AC00, {0x48, 0x8B, 0x89, 0x80, 0x02, 0x00, 0x00, 0xE9, 0x7A, 0x8B, 0x9A, 0xFF}},
    // ---- 0.3.4: admin teleport
    {"AITaskSystem::<clear tasks>", 0x5074A0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x83, 0xC1}},
    // ---- 0.3.4: names above the heads in the players' colours
    {"CharacterNameTag::<update>", 0x6E8100, {0x48, 0x8B, 0xC4, 0x55, 0x48, 0x8D, 0x68, 0xD8, 0x48, 0x81, 0xEC, 0x20}},
    // ---- 0.3.4: admin teleport of a knocked-out body
    {"AnimationClass::<set position and direction>", 0x5B18F0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48}},
    // ---- 0.3.4: the Tâches panel rebuilt when a job list changes from elsewhere
    {"ForgottenGUI::<refresh jobs panel>", 0x6E2050, {0x48, 0x8D, 0x91, 0xC0, 0x02, 0x00, 0x00, 0x48, 0x8B, 0x49, 0x10, 0xE9}},
    // ---- 0.3.5 night-posture: stealth state of a character
    {"Character::setStealthMode", 0x5C7E20, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48}},
    // ---- 0.3.5 (night-stream): squads of the host's characters filled by a client's own game
    {"RootObjectFactory::create", 0x583400, {0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57}},
    {"ActivePlatoon::setSquadLeader", 0x7917A0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B}},
    // ---- 0.3.5 lot 4 (read by disassembly, 17 October 2026, docs/MOTEUR.md "Fenêtre de pillage vers le sol")
    {"ItemOnMouse::<drop to world>", 0x7136A0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x83, 0x79, 0x30, 0x00, 0x48}},
    {"InventorySection::isItemTypeAllowed", 0x74BC30, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48}},
    // ---- 0.3.5 lot 5 (night-actions): slave shops, action progress bars, disguise (plugin/shops.cpp, plugin/actions.cpp)
    {"<SlaveBuyingHandler>::<ctor>", 0x6A7970, {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41}},
    {"<SlaveSellingHandler>::<ctor>", 0x6A6F50, {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41}},
    {"<SlaveBuyingHandler>::confirm", 0x6ADD20, {0x48, 0x8B, 0xC4, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57}},
    {"<SlaveSellingHandler>::confirm", 0x6A7740, {0x4C, 0x8B, 0xDC, 0x57, 0x41, 0x54, 0x41, 0x55, 0x48, 0x81, 0xEC, 0x80}},
    {"ProgressBarTask::<add progress>", 0x336E60, {0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x30, 0xF3, 0x0F}},
    {"ProgressBarTask::<set progress>", 0x3375D0, {0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x30, 0xF3, 0x0F}},
    {"ForgottenGUI::<new floating progress bar>", 0x73FAB0, {0x48, 0x83, 0xEC, 0x38, 0x48, 0xC7, 0x44, 0x24, 0x20, 0xFE, 0xFF, 0xFF}},
    {"FloatingProgressBar::<set progress>", 0x6E3530, {0x48, 0x89, 0x5C, 0x24, 0x20, 0x57, 0x48, 0x83, 0xEC, 0x20, 0xF3, 0x0F}},
    {"ForgottenGUI::<delete floating thing>", 0x6E9F10, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48}},
    {"AI::<disguise and stealth update>", 0x5A51E0, {0x40, 0x53, 0x55, 0x56, 0x57, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x60, 0x48}},
    // ---- 23/10: a client's right click on a building
    {"PlayerInterface::<building under the cursor>", 0x7FC6E0, {0x48, 0x8B, 0xC4, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56}},
    {"<movement group>::slowestWalkingSpeed", 0x7F5740, {0x48, 0x89, 0x54, 0x24, 0x10, 0x53, 0x55, 0x41, 0x55, 0x48, 0x83, 0xEC}},
    {"<delegate thunk, vtable slot 0x258>", 0x313D50, {0x48, 0x8B, 0x01, 0xFF, 0xA0, 0x58, 0x02, 0x00, 0x00, 0xCC, 0xCC, 0xCC}},
    {"<delegate thunk, vtable slot 0x260>", 0x313D90, {0x48, 0x8B, 0x01, 0xFF, 0xA0, 0x60, 0x02, 0x00, 0x00, 0xCC, 0xCC, 0xCC}},
    // ---- 0.3.14: a site's PAUSE CONSTRUCTION button
    {"Building::<togglePauseConstruction>", 0x546F40, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x33, 0xC0}},
    // ---- 0.3.15: food shared between the players' squads
    {"Character::<its squad>", 0x791B10, {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x81, 0x58, 0x06, 0x00, 0x00, 0x48}},
    // ---- 0.3.15: a client's knocked-out character gets up
    {"CharMovement::<create its Havok character>", 0x661F90, {0x48, 0x8B, 0xC4, 0x55, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x48}},
};

namespace {

uintptr_t g_base = 0;

// ---- SEH-guarded primitives. These functions hold no C++ objects with destructors (required
// for __try) and are the only places that touch raw game memory.

bool SafeCopy(void* dst, const void* src, size_t n) {
    __try {
        std::memcpy(dst, src, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <class T>
bool Rd(const void* p, uintptr_t offset, T& out) {
    if (!p) return false;
    return SafeCopy(&out, reinterpret_cast<const uint8_t*>(p) + offset, sizeof(T));
}

uintptr_t Vtable(const void* obj) {
    uintptr_t vt = 0;
    return Rd(obj, 0, vt) ? vt : 0;
}

using VirtGetVec3 = void* (*)(void* self, float* ret);
bool CallGetVec3(void* fn, void* self, float* ret) {
    __try {
        reinterpret_cast<VirtGetVec3>(fn)(self, ret);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

using VirtBool = bool (*)(void* self);
bool CallBool(void* fn, void* self, bool& out) {
    __try {
        out = reinterpret_cast<VirtBool>(fn)(self);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

using VirtTeleport = void (*)(void* self, const float* pos, const float* quat);
bool CallTeleport(void* fn, void* self, const float* pos, const float* quat) {
    __try {
        reinterpret_cast<VirtTeleport>(fn)(self, pos, quat);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

using VirtSetDest = void (*)(void* self, const float* pos, int priority, bool notVertical);
bool CallSetDest(void* fn, void* self, const float* pos, int prio) {
    __try {
        reinterpret_cast<VirtSetDest>(fn)(self, pos, prio, false);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

using VirtVoid = void (*)(void* self);
bool CallVoid(void* fn, void* self) {
    __try {
        reinterpret_cast<VirtVoid>(fn)(self);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

using FnFloat = void (*)(void* self, float v);
bool CallFloat(void* fn, void* self, float v) {
    __try {
        reinterpret_cast<FnFloat>(fn)(self, v);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

using FnBoolArg = void (*)(void* self, bool v);
bool CallBoolArg(void* fn, void* self, bool v) {
    __try {
        reinterpret_cast<FnBoolArg>(fn)(self, v);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

using FnResolve = void* (*)(void* table, const void* hand, bool flag);
void* CallResolve(void* fn, void* table, const void* hand) {
    __try {
        return reinterpret_cast<FnResolve>(fn)(table, hand, true);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

using FnMedFloat = void (*)(void* med, float v);
bool CallMedFloat(void* fn, void* med, float v) {
    __try {
        reinterpret_cast<FnMedFloat>(fn)(med, v);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <class T>
bool Wr(void* p, uintptr_t offset, const T& v) {
    if (!p) return false;
    return SafeCopy(reinterpret_cast<uint8_t*>(p) + offset, &v, sizeof(T));
}

// Reads a boost::unordered_set of pointers (Kenshi's layout: see off::US_*).
void ReadPointerSet(const void* set, std::vector<void*>& out, size_t cap) {
    uint64_t size = 0, bucketCount = 0;
    void** buckets = nullptr;
    if (!Rd(set, off::US_size, size) || size == 0 || size > cap) return;
    if (!Rd(set, off::US_bucketCount, bucketCount) || !Rd(set, off::US_buckets, buckets) || !buckets || bucketCount > (1u << 24)) return;
    void* node = nullptr;
    if (!Rd(buckets, bucketCount * sizeof(void*), node)) return;
    for (uint64_t i = 0; node && i < size; ++i) {
        void* v = nullptr;
        if (!Rd(node, off::USNode_value, v)) return;
        out.push_back(v);
        if (!Rd(node, off::USNode_next, node)) return;
    }
}

// std::string as compiled by Visual Studio 2010 (Kenshi's compiler): 40 bytes,
// { char buf[16] | char* ptr; size_t size; size_t capacity; allocator (1 byte, padded) }.
// Strings shorter than 16 chars live inline, so building one never allocates, and the game
// never has to free memory owned by a different C runtime.
struct GameString {
    alignas(8) uint8_t raw[0x28] = {};
};
static_assert(sizeof(GameString) == 0x28, "VS2010 std::string is 40 bytes");
bool MakeGameString(const std::string& s, GameString& out) {
    if (s.size() > 15) return false;
    std::memset(out.raw, 0, sizeof(out.raw));
    std::memcpy(out.raw, s.data(), s.size());
    const uint64_t size = s.size(), cap = 15;
    std::memcpy(out.raw + 0x10, &size, 8);
    std::memcpy(out.raw + 0x18, &cap, 8);
    return true;
}
bool ReadGameString(const void* p, std::string& out) {
    uint64_t size = 0, cap = 0;
    if (!Rd(p, 0x10, size) || !Rd(p, 0x18, cap) || size > cap || cap > 4096) return false;
    const void* chars = p;
    if (cap >= 16 && !Rd(p, 0, chars)) return false;
    out.resize(size_t(size));
    return size == 0 || SafeCopy(out.data(), chars, size_t(size));
}

using FnThisPtr = void* (*)(void*);
void* CallNoArgPtrOn(void* fn, void* self) {
    __try {
        return reinterpret_cast<FnThisPtr>(fn)(self);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
using FnNoArgPtr = void* (*)();
void* CallNoArgPtr(void* fn) {
    __try {
        return reinterpret_cast<FnNoArgPtr>(fn)();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
using FnStrBool = void (*)(void* self, const void* str, bool b);
bool CallStrBool(void* fn, void* self, const void* str, bool b) {
    __try {
        reinterpret_cast<FnStrBool>(fn)(self, str, b);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
using FnStr = void (*)(void* self, const void* str);
bool CallStr(void* fn, void* self, const void* str) {
    __try {
        reinterpret_cast<FnStr>(fn)(self, str);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

using FnPtrArg2 = void (*)(void* self, void* arg);
bool CallPtrArg2(void* fn, void* self, void* arg) {
    __try {
        reinterpret_cast<FnPtrArg2>(fn)(self, arg);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void* VSlot(const void* obj, uintptr_t slotOffset) {
    const uintptr_t vt = Vtable(obj);
    if (!vt) return nullptr;
    void* fn = nullptr;
    return Rd(reinterpret_cast<void*>(vt), slotOffset, fn) ? fn : nullptr;
}

bool Finite(const kc::Vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

void* Medical(const Character* c) {
    return IsCharacter(c) ? reinterpret_cast<uint8_t*>(const_cast<Character*>(c)) + off::CH_medical : nullptr;
}

void* Movement(const Character* c) {
    void* m = nullptr;
    if (!IsCharacter(c) || !Rd(c, off::CH_movement, m) || !m) return nullptr;
    return Vtable(m) == Addr(rva::VtCharMovement) ? m : nullptr;
}

bool ReadHandle(const void* p, kc::Handle& h) {
    uint8_t raw[off::HandSize];
    if (!SafeCopy(raw, p, sizeof(raw))) return false;
    std::memcpy(&h.type, raw + off::H_type, 4);
    std::memcpy(&h.container, raw + off::H_container, 4);
    std::memcpy(&h.containerSerial, raw + off::H_containerSerial, 4);
    std::memcpy(&h.index, raw + off::H_index, 4);
    std::memcpy(&h.serial, raw + off::H_serial, 4);
    return true;
}

} // namespace

bool Init(std::string* err) {
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if (!g_base) { if (err) *err = "cannot find kenshi_x64.exe module"; return false; }
    for (const auto& f : kFunctions) {
        uint8_t live[sizeof(f.prologue)];
        if (!SafeCopy(live, reinterpret_cast<void*>(g_base + f.rva), sizeof(live)) ||
            std::memcmp(live, f.prologue, sizeof(live)) != 0) {
            if (err) *err = std::string("unexpected code at ") + f.name + " (game updated or another mod patched it)";
            return false;
        }
    }
    return true;
}

uintptr_t Base() { return g_base; }
uintptr_t Addr(uintptr_t r) { return g_base + r; }
bool InGameImage(const void* p) {
    static const uintptr_t size = [] {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(g_base);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(g_base + dos->e_lfanew);
        return uintptr_t(nt->OptionalHeader.SizeOfImage);
    }();
    const auto a = reinterpret_cast<uintptr_t>(p);
    return g_base && a >= g_base && a < g_base + size;
}
void* FnAddr(Fn f) { return reinterpret_cast<void*>(g_base + kFunctions[f].rva); }

GameWorld* World() {
    auto* w = reinterpret_cast<GameWorld*>(Addr(rva::GameWorldInstance));
    return Vtable(w) == Addr(rva::VtGameWorld) ? w : nullptr;
}

PlayerInterface* Player() {
    GameWorld* w = World();
    void* p = nullptr;
    if (!w || !Rd(w, off::GW_player, p) || !p) return nullptr;
    return Vtable(p) == Addr(rva::VtPlayerInterface) ? static_cast<PlayerInterface*>(p) : nullptr;
}

bool IsCharacter(const void* obj) {
    if (!obj) return false;
    const uintptr_t vt = Vtable(obj);
    return vt && (vt == Addr(rva::VtCharacterHuman) || vt == Addr(rva::VtCharacter) || vt == Addr(rva::VtCharacterAnimal));
}

void PlayerCharacters(std::vector<Character*>& out) {
    out.clear();
    PlayerInterface* pi = Player();
    if (!pi) return;
    const auto* lk = reinterpret_cast<const uint8_t*>(pi) + off::PI_playerCharacters;
    uint32_t count = 0;
    Character** data = nullptr;
    if (!Rd(lk, off::LK_count, count) || !Rd(lk, off::LK_data, data) || !data || count > 4096) return;
    for (uint32_t i = 0; i < count; ++i) {
        Character* c = nullptr;
        if (Rd(data, i * sizeof(void*), c) && IsCharacter(c)) out.push_back(c);
    }
}

void SelectedHandles(std::vector<kc::Handle>& out) {
    out.clear();
    PlayerInterface* pi = Player();
    if (!pi) return;
    const auto* set = reinterpret_cast<const uint8_t*>(pi) + off::PI_selectedCharacters;
    uint64_t size = 0, bucketCount = 0;
    void** buckets = nullptr;
    if (!Rd(set, off::US_size, size) || size == 0 || size > 4096) return;
    if (!Rd(set, off::US_bucketCount, bucketCount) || !Rd(set, off::US_buckets, buckets) || !buckets || bucketCount > (1u << 24)) return;
    void* node = nullptr;
    if (!Rd(buckets, bucketCount * sizeof(void*), node)) return;
    for (uint64_t i = 0; node && i < size; ++i) {
        kc::Handle h;
        if (!ReadHandle(reinterpret_cast<uint8_t*>(node) + off::USNode_value, h)) return;
        out.push_back(h);
        if (!Rd(node, off::USNode_next, node)) return;
    }
}

void ActiveCharacters(std::vector<Character*>& out) {
    out.clear();
    GameWorld* w = World();
    if (!w) return;
    std::vector<void*> raw;
    ReadPointerSet(reinterpret_cast<const uint8_t*>(w) + off::GW_charUpdateList, raw, 65536);
    for (void* p : raw) if (IsCharacter(p)) out.push_back(static_cast<Character*>(p));
}

bool ObjectHandle(const void* rootObject, kc::Handle& out) {
    return rootObject && ReadHandle(reinterpret_cast<const uint8_t*>(rootObject) + off::RO_handle, out) && out.valid();
}

void* ResolveObject(const kc::Handle& h) {
    if (!h.valid()) return nullptr;
    if (Character* c = Resolve(h)) return c;
    return ResolveItem(h);
}

void MakeHand(const kc::Handle& h, void* out) {
    auto* hand = static_cast<uint8_t*>(out);
    std::memset(hand, 0, off::HandSize);
    const uintptr_t vt = Addr(rva::VtHand);
    std::memcpy(hand, &vt, 8);
    std::memcpy(hand + off::H_type, &h.type, 4);
    std::memcpy(hand + off::H_container, &h.container, 4);
    std::memcpy(hand + off::H_containerSerial, &h.containerSerial, 4);
    std::memcpy(hand + off::H_index, &h.index, 4);
    std::memcpy(hand + off::H_serial, &h.serial, 4);
}

bool HandleFromHand(const void* hand, kc::Handle& out) {
    return hand && ReadHandle(hand, out) && out.valid();
}

namespace {
constexpr int kTradeLooting = 2;   // TradeWindowType::TW_LOOTING
using FnShowTrade = void (*)(void* gui, const void* a, const void* b, int type);
bool CallShowTrade(void* fn, void* gui, const void* a, const void* b, int type) {
    __try {
        reinterpret_cast<FnShowTrade>(fn)(gui, a, b, type);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
} // namespace

bool OpenLootWindow(Character* looter, void* target) {
    if (!IsCharacter(looter) || !target) return false;
    // The game stores the request; its GUI opens the window on its next update.
    const auto* a = reinterpret_cast<const uint8_t*>(looter) + off::RO_handle;
    const auto* b = reinterpret_cast<const uint8_t*>(target) + off::RO_handle;
    return CallShowTrade(FnAddr(FnShowTradeWindow), reinterpret_cast<void*>(Addr(rva::TradeGui)), a, b, kTradeLooting);
}

void DeadBodies(std::vector<Character*>& out) {
    out.clear();
    GameWorld* w = World();
    if (!w) return;
    const auto* map = reinterpret_cast<const uint8_t*>(w) + off::GW_deathParade;
    uint64_t size = 0, bucketCount = 0;
    void** buckets = nullptr;
    if (!Rd(map, off::US_size, size) || size == 0 || size > 65536) return;
    if (!Rd(map, off::US_bucketCount, bucketCount) || !Rd(map, off::US_buckets, buckets) || !buckets || bucketCount > (1u << 24)) return;
    void* node = nullptr;
    if (!Rd(buckets, bucketCount * sizeof(void*), node)) return;
    for (uint64_t i = 0; node && i < size; ++i) {
        void* c = nullptr;
        if (Rd(node, off::HandMapNode_mapped, c) && IsCharacter(c)) out.push_back(static_cast<Character*>(c));
        if (!Rd(node, off::USNode_next, node)) break;
    }
}

Character* Resolve(const kc::Handle& h) {
    // Build a real `hand` (its vtable pointer is copied from a live one) and ask the game.
    static uintptr_t handVtable = 0;
    if (!handVtable) {
        std::vector<Character*> squad;
        PlayerCharacters(squad);
        if (squad.empty() || !Rd(squad.front(), off::RO_handle, handVtable) || !handVtable) return nullptr;
    }
    alignas(8) uint8_t raw[off::HandSize] = {};
    std::memcpy(raw, &handVtable, 8);
    std::memcpy(raw + off::H_type, &h.type, 4);
    std::memcpy(raw + off::H_container, &h.container, 4);
    std::memcpy(raw + off::H_containerSerial, &h.containerSerial, 4);
    std::memcpy(raw + off::H_index, &h.index, 4);
    std::memcpy(raw + off::H_serial, &h.serial, 4);
    void* obj = CallResolve(FnAddr(FnHandleResolve), reinterpret_cast<void*>(Addr(rva::HandleTable)), raw);
    if (!IsCharacter(obj)) return nullptr;
    kc::Handle check;   // the resolver must hand back exactly that object
    return GetHandle(static_cast<Character*>(obj), check) && check == h ? static_cast<Character*>(obj) : nullptr;
}

bool GetHandle(const Character* c, kc::Handle& out) {
    return IsCharacter(c) && ReadHandle(reinterpret_cast<const uint8_t*>(c) + off::RO_handle, out);
}

namespace {
bool FloorVisSeh(uintptr_t fn, void* b, int floor, bool vis) {
    __try { reinterpret_cast<void (*)(void*, int, bool)>(fn)(b, floor, vis); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

bool SetBuildingFloorVisible(void* building, int floor, bool visible) {   // Building::setFloorVisibility (KenshiLib 0x547B60, +0x780 here)
    return building && FloorVisSeh(Addr(0x5482E0), building, floor, visible);
}

bool IndoorsOf(const Character* c, kc::Handle& building) {   // RootObject::isInsideBuilding (+0x80, a hand)
    constexpr uintptr_t RO_isInsideBuilding = 0x80;
    return IsCharacter(c) && ReadHandle(reinterpret_cast<const uint8_t*>(c) + RO_isInsideBuilding, building);
}

bool InView(const Character* c) {
    uint8_t v = 0;
    return IsCharacter(c) && Rd(c, CH_inView, v) && v != 0;
}

bool ReadMoveProbe(const Character* c, MoveProbe& out) {
    out = MoveProbe{};
    uint8_t view = 0, every = 0;
    if (!IsCharacter(c) || !Rd(c, CH_inView, view) || !Rd(c, CH_everyFrame, every)) return false;
    out.inView = view != 0;
    out.everyFrame = every != 0;
    void* m = Movement(c);
    void* havok = nullptr;
    if (!m || !Rd(m, off::CM_havok, havok) || !havok) return true;
    int32_t key = -1, state = -1, path = -1;
    if (Rd(havok, off::HC_faceKey, key)) {
        out.faceKey = key;
        out.onNavmesh = key != -1;
    }
    if (Rd(havok, off::HC_state, state)) out.state = state;
    if (Rd(havok, off::HC_pathState, path)) out.pathState = path;
    return true;
}

Character* MovementOwner(const void* movement) {
    Character* c = nullptr;
    return movement && Rd(movement, off::CM_character, c) && IsCharacter(c) ? c : nullptr;
}

namespace {
constexpr uintptr_t kNavMeshPtr = 0x21345C0;     // NavMesh* (GameWorld::navmesh, as buildings.cpp)
constexpr uintptr_t kNavPositionValid = 0x3A2930;   // bool NavMesh::getPositionValid(const Vector3&) (KenshiLib 0x3A2410)
using FnNavValid = bool (*)(void* nav, const float* p);
int NavValidSeh(void* nav, const float* p) {
    __try { return reinterpret_cast<FnNavValid>(Addr(kNavPositionValid))(nav, p) ? 1 : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
} // namespace

int NavPositionValid(const kc::Vec3& p) {
    void* nav = nullptr;
    if (!Finite(p) || !Rd(reinterpret_cast<void*>(Addr(kNavMeshPtr)), 0, nav) || !nav) return -1;
    const float v[3] = {p.x, p.y, p.z};
    return NavValidSeh(nav, v);
}

bool SetFarTalk(bool on) {
    static int state = -1;   // -1 unknown, 0 game's bytes, 1 patched, 2 unexpected bytes (left alone)
    if (state == 2) return false;
    if (state == int(on)) return true;
    static constexpr uint8_t kGame[6] = {0x0F, 0x87, 0xFE, 0x00, 0x00, 0x00};   // ja 0x6844D5 (return false)
    static constexpr uint8_t kNop[6] = {0x66, 0x0F, 0x1F, 0x44, 0x00, 0x00};
    auto* at = reinterpret_cast<uint8_t*>(g_base + 0x6843D1);
    if (state == -1 && std::memcmp(at, kGame, 6) != 0 && std::memcmp(at, kNop, 6) != 0) {
        state = 2;
        return false;
    }
    DWORD old = 0;
    if (!VirtualProtect(at, 6, PAGE_EXECUTE_READWRITE, &old)) return false;
    std::memcpy(at, on ? kNop : kGame, 6);
    VirtualProtect(at, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, 6);
    state = int(on);
    return true;
}

bool SetFarWoundVisuals(bool on) {
    static int state = -1;   // as in SetFarTalk
    if (state == 2) return false;
    if (state == int(on)) return true;
    static constexpr uint8_t kGame[6] = {0x0F, 0x86, 0x0A, 0x0C, 0x00, 0x00};   // jbe 0x651F69
    static constexpr uint8_t kNop[6] = {0x66, 0x0F, 0x1F, 0x44, 0x00, 0x00};
    auto* at = reinterpret_cast<uint8_t*>(g_base + 0x651359);
    if (state == -1 && std::memcmp(at, kGame, 6) != 0 && std::memcmp(at, kNop, 6) != 0) {
        state = 2;
        return false;
    }
    DWORD old = 0;
    if (!VirtualProtect(at, 6, PAGE_EXECUTE_READWRITE, &old)) return false;
    std::memcpy(at, on ? kNop : kGame, 6);
    VirtualProtect(at, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, 6);
    state = int(on);
    return true;
}

// 0.3.9 (audit 30/10, crash kenshi_x64+0xCDA22 reading [0+0x128]: host 26/10 22:32, plopette 30/10 23:13):
// a severed limb's remove-from-zones (0xCD870, SeveredLimbItem vtable +0x208, reached from
// GameWorld::destroy when a zone unloads) walks every zone of the zone manager and reads each one's
// ZoneMapContent with no null check (twice: the removal loop, then the "still in zone" check). A zone
// with no content at that moment crashed the game. Both loads go through a small stub that skips such a
// zone (the loop's own increment), as the game does for a zone without the limb.
namespace {
void* AllocNear(uintptr_t target, size_t size) {   // within rel32 reach of the game's code
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t gran = si.dwAllocationGranularity;
    for (uintptr_t at = (target & ~(gran - 1)) - gran; at > gran && target - at < 0x70000000ull; at -= gran) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (!VirtualQuery(reinterpret_cast<void*>(at), &mbi, sizeof(mbi))) break;
        if (mbi.State != MEM_FREE) continue;
        if (void* p = VirtualAlloc(reinterpret_cast<void*>(at), size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)) return p;
    }
    return nullptr;
}
// A `jmp rel32` (E9) that will execute at address `where`, to `to`, written into `buf` (which may be a
// local buffer copied to `where` later). False when `to` is out of rel32 reach.
// 0.3.12 (06/11 session, every "unknown module" crash of the evening): the 0.3.9 version took the
// displacement from the buffer's own address, a local array on the stack, then copied the bytes onto the
// game's code: the game jumped to (site + stub - stack buffer), a wild address, every time a severed limb
// left the zones (picked up, a client's copy destroyed, a zone with a limb unloaded). All six crash
// addresses of the evening end in 0xE: the 8-aligned stack buffer, the 64 KB-aligned cave.
bool PutJmp(uint8_t* buf, uintptr_t where, uintptr_t to) {
    const intptr_t rel = intptr_t(to) - intptr_t(where + 5);
    if (rel < intptr_t(INT32_MIN) || rel > intptr_t(INT32_MAX)) return false;
    const int32_t r = int32_t(rel);
    buf[0] = 0xE9;
    std::memcpy(buf + 1, &r, 4);
    return true;
}
// Where the `jmp rel32` at `at` goes (0 when it is not one).
uintptr_t JmpTarget(const uint8_t* at) {
    if (at[0] != 0xE9) return 0;
    int32_t r = 0;
    std::memcpy(&r, at + 1, 4);
    return reinterpret_cast<uintptr_t>(at) + 5 + intptr_t(r);
}
} // namespace

bool PatchLimbZoneNullChecks(std::string* detail) {
    static int state = -1;   // 1 patched, 0 refused
    static std::string said;
    if (state >= 0) {
        if (detail) *detail = said;
        return state == 1;
    }
    state = 0;
    auto refuse = [&](const char* why) {
        said = why;
        if (detail) *detail = said;
        return false;
    };
    // Each site: mov <reg>,[rax]; movsxd r9,dword ptr [rbp-0x80] (then cmp r9d,0Bh), and its loop's increment.
    // 0.3.13 (audit 07/11): a third walk, the "limb still in a zone" recount (0xCE070, reached only when the
    // removal left the limb in a zone), reads the content into rsi at 0xCE087 with no null check either.
    struct Site {
        uintptr_t at, increment;
        bool setEbx;
        uint8_t load[3], test[3];   // mov reg,[rax] / test reg,reg
        uint8_t inc[6];             // the increment's first bytes (inc r..d; add r..,8)
    };
    // the first loop's increment expects ebx = 0x9E3779C4 (set by its own skip path, 0xCDAB1); the loop tails
    // 0xCDAB6 and 0xCDE8D reload rsi from [rsp+38h] and r12d = 0x9E3779B9 themselves; the third loop's
    // (0xCE263: inc r14d; add r13,8) needs only r13, r14d, r15 and [rsp+50h], which no stub touches
    static constexpr Site kSites[3] = {
        {0xCD956, 0xCDAB6, true, {0x48, 0x8B, 0x38}, {0x48, 0x85, 0xFF}, {0x41, 0xFF, 0xC5, 0x49, 0x83, 0xC6}},
        {0xCDD36, 0xCDE8D, false, {0x48, 0x8B, 0x38}, {0x48, 0x85, 0xFF}, {0x41, 0xFF, 0xC5, 0x49, 0x83, 0xC6}},
        {0xCE087, 0xCE263, false, {0x48, 0x8B, 0x30}, {0x48, 0x85, 0xF6}, {0x41, 0xFF, 0xC6, 0x49, 0x83, 0xC5}},
    };
    constexpr int kN = 3;
    static constexpr uint8_t kMovsxd[4] = {0x4C, 0x63, 0x4D, 0x80};
    auto siteBytes = [](const Site& st, uint8_t out[7]) {
        std::memcpy(out, st.load, 3);
        std::memcpy(out + 3, kMovsxd, 4);
    };
    for (const auto& st : kSites) {
        uint8_t want[7];
        siteBytes(st, want);
        if (std::memcmp(reinterpret_cast<void*>(g_base + st.at), want, 7) != 0 || std::memcmp(reinterpret_cast<void*>(g_base + st.increment), st.inc, 6) != 0)
            return refuse("the game's code is not as expected");
    }
    auto* cave = static_cast<uint8_t*>(AllocNear(g_base + 0xCD000, 0x1000));
    if (!cave) return refuse("no memory within reach of the game's code");
    // 1. every stub in the cave, and every site's new bytes, every jump checked in reach, before any byte of
    // the game's code changes
    uint8_t* c = cave;
    uint8_t patches[kN][7] = {};
    uint8_t* stubs[kN] = {};
    for (int i = 0; i < kN; ++i) {
        const Site& st = kSites[i];
        stubs[i] = c;
        std::memcpy(c, st.load, 3);              // mov reg,[rax]
        std::memcpy(c + 3, st.test, 3);          // test reg,reg
        c[6] = 0x74;                             // jz skip (past the 5-byte jmp below)
        c[7] = 0x09;
        std::memcpy(c + 8, kMovsxd, 4);          // movsxd r9,[rbp-0x80]
        c += 12;
        if (!PutJmp(c, reinterpret_cast<uintptr_t>(c), g_base + st.at + 7)) {   // back after the two instructions
            VirtualFree(cave, 0, MEM_RELEASE);
            return refuse("the way back is out of reach");
        }
        c += 5;
        if (st.setEbx) {                         // skip:
            const uint8_t ebx[] = {0xBB, 0xC4, 0x79, 0x37, 0x9E};   // mov ebx,9E3779C4h
            std::memcpy(c, ebx, sizeof(ebx));
            c += sizeof(ebx);
        }
        if (!PutJmp(c, reinterpret_cast<uintptr_t>(c), g_base + st.increment)) {   // the loop's next zone
            VirtualFree(cave, 0, MEM_RELEASE);
            return refuse("the loop's increment is out of reach");
        }
        c += 5;
        c = reinterpret_cast<uint8_t*>((reinterpret_cast<uintptr_t>(c) + 15) & ~uintptr_t(15));
        // the site's jmp, its displacement from the site's own address (where it runs)
        if (!PutJmp(patches[i], g_base + st.at, reinterpret_cast<uintptr_t>(stubs[i]))) {
            VirtualFree(cave, 0, MEM_RELEASE);
            return refuse("the stub is out of reach of the game's code");
        }
        patches[i][5] = patches[i][6] = 0x90;
    }
    // every jump decoded back to where it must go before the game's code is touched
    for (int i = 0; i < kN; ++i) {
        const uint8_t* st = stubs[i];
        const uintptr_t back = JmpTarget(st + 12);
        const uintptr_t next = JmpTarget(st + 17 + (kSites[i].setEbx ? 5 : 0));
        if (back != g_base + kSites[i].at + 7 || next != g_base + kSites[i].increment) {
            VirtualFree(cave, 0, MEM_RELEASE);
            return refuse("a stub's jumps do not decode right");
        }
    }
    // 0.3.13 (audit 07/11): unwind information for the stubs. They run inside 0xCD870's frame, fully built: a
    // fault there (a bad zone pointer) must unwind through that frame to the callers' handlers (CallDestroy's
    // __except) instead of escaping with an unwalkable stack. 0xCD870's own unwind codes are copied (its handlers
    // left out, prolog size 0: every code applies) and registered for the cave.
    std::string unwindNote = "no unwind info";
    PRUNTIME_FUNCTION caveFn = nullptr;
    {
        DWORD64 imageBase = 0;
        PRUNTIME_FUNCTION rf = RtlLookupFunctionEntry(g_base + kSites[0].at, &imageBase, nullptr);
        const uint8_t* ui = rf ? reinterpret_cast<const uint8_t*>(imageBase + rf->UnwindData) : nullptr;
        if (ui && (ui[0] & 7) == 1 && !((ui[0] >> 3) & 4)) {   // version 1, not chained
            const uint8_t codes = ui[2];
            const size_t slots = (size_t(codes) + 1) & ~size_t(1);   // the array is padded to an even count
            uint8_t* u = reinterpret_cast<uint8_t*>((reinterpret_cast<uintptr_t>(c) + 3) & ~uintptr_t(3));
            uint8_t* fnAt = reinterpret_cast<uint8_t*>((reinterpret_cast<uintptr_t>(u + 4 + slots * 2) + 3) & ~uintptr_t(3));
            if (fnAt + sizeof(RUNTIME_FUNCTION) <= cave + 0x1000) {
                u[0] = 1;            // version 1, flags 0
                u[1] = 0;            // prolog size 0
                u[2] = codes;
                u[3] = ui[3];        // frame register and offset
                std::memcpy(u + 4, ui + 4, slots * 2);
                caveFn = reinterpret_cast<PRUNTIME_FUNCTION>(fnAt);
                caveFn->BeginAddress = 0;
                caveFn->EndAddress = DWORD(c - cave);
                caveFn->UnwindData = DWORD(u - cave);
            }
        }
    }
    DWORD old = 0;
    VirtualProtect(cave, 0x1000, PAGE_EXECUTE_READ, &old);
    FlushInstructionCache(GetCurrentProcess(), cave, 0x1000);
    if (caveFn && RtlAddFunctionTable(caveFn, 1, reinterpret_cast<DWORD64>(cave))) unwindNote = "unwind info registered";
    // 2. the sites: each written, read back, decoded: its jmp must land on its stub, or every site gets the
    // game's own bytes back (all or nothing)
    auto restore = [&](int upTo) {
        for (int j = 0; j <= upTo; ++j) {
            auto* at = reinterpret_cast<uint8_t*>(g_base + kSites[j].at);
            uint8_t orig[7];
            siteBytes(kSites[j], orig);
            DWORD o = 0;
            if (!VirtualProtect(at, 7, PAGE_EXECUTE_READWRITE, &o)) continue;
            std::memcpy(at, orig, 7);
            VirtualProtect(at, 7, o, &o);
            FlushInstructionCache(GetCurrentProcess(), at, 7);
        }
    };
    for (int i = 0; i < kN; ++i) {
        auto* at = reinterpret_cast<uint8_t*>(g_base + kSites[i].at);
        if (!VirtualProtect(at, 7, PAGE_EXECUTE_READWRITE, &old)) {
            restore(i - 1);
            return refuse("cannot write the game's code: the game's bytes put back");
        }
        std::memcpy(at, patches[i], 7);
        const bool right = JmpTarget(at) == reinterpret_cast<uintptr_t>(stubs[i]);
        VirtualProtect(at, 7, old, &old);
        FlushInstructionCache(GetCurrentProcess(), at, 7);
        if (!right) {
            restore(i);
            return refuse("a site's jump did not land on its stub: the game's bytes put back");
        }
    }
    char b[320];
    snprintf(b, sizeof(b), "3 stubs at %p, jumps checked, %s (sites 0x%llX, 0x%llX, 0x%llX)", static_cast<void*>(stubs[0]), unwindNote.c_str(),
             static_cast<unsigned long long>(g_base + kSites[0].at), static_cast<unsigned long long>(g_base + kSites[1].at),
             static_cast<unsigned long long>(g_base + kSites[2].at));
    said = b;
    if (detail) *detail = said;
    state = 1;
    return true;
}

// 17/10 (A_FAIRE 16/10 point 1, docs/MOTEUR.md "Éditeur et pause"): the character editor builds its
// stage (0x5F03C0, from CharacterEditor::update 0x5F16A0) once every character's body is rebuilt, and
// that rebuild runs from the character's animation update. Paused, the game's update (0x5C7B20) skips
// it for the player's characters while an editor is open (jne at 0x5C7B5E): a client paused by the
// host's hold never got its stage (camera under the ground, empty editor). Let through (nop) while an
// editor waits for its stage; the game's bytes again once it is built (the editor pauses by itself).
bool SetEditorPausedAnim(bool on) {
    static int state = -1;   // as in SetFarTalk
    if (state == 2) return false;
    if (state == int(on)) return true;
    static constexpr uint8_t kGame[2] = {0x75, 0x10};   // jne 0x5C7B70 (skip the animation update)
    static constexpr uint8_t kNop[2] = {0x90, 0x90};
    auto* at = reinterpret_cast<uint8_t*>(g_base + 0x5C7B5E);
    if (state == -1 && std::memcmp(at, kGame, 2) != 0 && std::memcmp(at, kNop, 2) != 0) {
        state = 2;
        return false;
    }
    DWORD old = 0;
    if (!VirtualProtect(at, 2, PAGE_EXECUTE_READWRITE, &old)) return false;
    std::memcpy(at, on ? kNop : kGame, 2);
    VirtualProtect(at, 2, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, 2);
    state = int(on);
    return true;
}

// 23/10 (plopette's freeze, docs/MOTEUR.md "Recherche"): ManagementScreen::refreshResearchList drops
// queued techs whose requirements fail (0x49A544-0x49A5C6): after each stopResearch it starts again
// (xor edi,edi at 0x49A5B0, then inc: index 1). A client swallows that stop (the queue is the host's,
// workshophooks::hk_stop), so a failing tech at index 1 or more stayed there and the loop never ended:
// the game froze for good. Nop'd on a client: the loop goes on to the next tech and ends.
bool SetResearchRefreshNoRestart(bool on) {
    static int state = -1;   // as in SetFarTalk
    if (state == 2) return false;
    if (state == int(on)) return true;
    static constexpr uint8_t kGame[2] = {0x33, 0xFF};   // xor edi,edi (back to the first tech)
    static constexpr uint8_t kNop[2] = {0x66, 0x90};
    auto* at = reinterpret_cast<uint8_t*>(g_base + 0x49A5B0);
    if (state == -1 && std::memcmp(at, kGame, 2) != 0 && std::memcmp(at, kNop, 2) != 0) {
        state = 2;
        return false;
    }
    DWORD old = 0;
    if (!VirtualProtect(at, 2, PAGE_EXECUTE_READWRITE, &old)) return false;
    std::memcpy(at, on ? kNop : kGame, 2);
    VirtualProtect(at, 2, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, 2);
    state = int(on);
    return true;
}

// 23/10 (rob1 on Stock Cuivre, plopette on a chest: no storage job, no look, not one order): a right click
// on a storage building (PlayerInterface 0x7FC6E0, branch 0x7FCE98) gives no order when the building is
// not the player faction's (0x546DD0: its faction +0x250) and its inventory is empty (0x7469B0). A
// client's copy holds nothing (the items are the host's) and need not be the player's here: the click
// ended at 0x7FD07B. On a client both ownership checks of that branch (calls at 0x7FCEB3 and 0x7FCEE5)
// answer yes (mov al,1): the click is the game's "loot" order 26 with Shift (addTaskNearestSelectedCharacter),
// which the client's hooks send to the host; the host's game decides with its own building.
bool SetClientStorageClicks(bool on) {
    static int state = -1;   // as in SetFarTalk
    if (state == 2) return false;
    if (state == int(on)) return true;
    static constexpr uintptr_t kAt[2] = {0x7FCEB3, 0x7FCEE5};
    static constexpr uint8_t kGame[2][5] = {{0xE8, 0x97, 0x6A, 0x85, 0xFF}, {0xE8, 0x65, 0x6A, 0x85, 0xFF}};   // call 0x5394F (0x546DD0)
    static constexpr uint8_t kYes[5] = {0xB0, 0x01, 0x0F, 0x1F, 0x00};   // mov al,1; nop
    for (int i = 0; i < 2 && state == -1; ++i) {
        const auto* at = reinterpret_cast<const uint8_t*>(g_base + kAt[i]);
        if (std::memcmp(at, kGame[i], 5) != 0 && std::memcmp(at, kYes, 5) != 0) {
            state = 2;
            return false;
        }
    }
    for (int i = 0; i < 2; ++i) {
        auto* at = reinterpret_cast<uint8_t*>(g_base + kAt[i]);
        DWORD old = 0;
        if (!VirtualProtect(at, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
        std::memcpy(at, on ? kYes : kGame[i], 5);
        VirtualProtect(at, 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), at, 5);
    }
    state = int(on);
    return true;
}

bool GetPosition(Character* c, kc::Vec3& out) {
    if (!IsCharacter(c)) return false;
    void* fn = VSlot(c, slot::RO_getPosition);
    float v[3] = {};
    if (!fn || !CallGetVec3(fn, c, v)) return false;
    out = {v[0], v[1], v[2]};
    return Finite(out);
}

bool GetRotation(const Character* c, kc::Quat& out) {
    float q[4];
    if (!IsCharacter(c) || !Rd(c, off::RO_rot, q)) return false;
    out = {q[0], q[1], q[2], q[3]};
    return std::isfinite(q[0]) && std::isfinite(q[1]) && std::isfinite(q[2]) && std::isfinite(q[3]);
}

bool WriteRotation(Character* c, const kc::Quat& q) {
    if (!IsCharacter(c) || !std::isfinite(q.w) || !std::isfinite(q.x) || !std::isfinite(q.y) || !std::isfinite(q.z)) return false;
    const float n = q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z;
    if (n < 0.5f || n > 1.5f) return false;
    const float v[4] = {q.w, q.x, q.y, q.z};
    return Wr(c, off::RO_rot, v);
}

bool GetMovement(const Character* c, kc::Vec3& dest, bool& moving, float& speed) {
    void* m = Movement(c);
    float d[3];
    if (!m || !Rd(m, off::CM_destination, d) || !Rd(m, off::CM_currentlyMoving, moving) || !Rd(m, off::CM_currentSpeed, speed)) return false;
    dest = {d[0], d[1], d[2]};
    return Finite(dest) && std::isfinite(speed);
}

bool IsDown(Character* c) {
    void* fn = VSlot(c, slot::RO_isUnconcious);
    bool v = false;
    return IsCharacter(c) && fn && CallBool(fn, c, v) && v;
}

Character* AICharacter(const AI* ai) {
    Character* c = nullptr;
    if (!ai || Vtable(ai) != Addr(rva::VtAI) || !Rd(ai, off::AI_me, c)) return nullptr;
    return IsCharacter(c) ? c : nullptr;
}

Character* MedicalCharacter(const void* medical) {
    Character* c = nullptr;
    if (!medical || !Rd(medical, off::MS_me, c) || !IsCharacter(c)) return nullptr;
    return Medical(c) == medical ? c : nullptr;
}

bool ReadVitals(Character* c, kc::EntityVitals& out) {
    void* m = Medical(c);
    if (!m) return false;
    bool unc = false, dead = false;
    if (!Rd(m, off::MS_blood, out.blood) || !Rd(m, off::MS_koTimer, out.koTimer) || !Rd(m, off::MS_hunger, out.hunger) ||
        !Rd(m, off::MS_unconscious, unc) || !Rd(m, off::MS_dead, dead))
        return false;
    if (!std::isfinite(out.blood) || !std::isfinite(out.koTimer) || !std::isfinite(out.hunger)) return false;
    out.flags = uint8_t((unc ? kc::kVitUnconscious : 0) | (dead ? kc::kVitDead : 0));
    out.parts.clear();
    const auto* lk = reinterpret_cast<const uint8_t*>(m) + off::MS_anatomy;
    uint32_t count = 0;
    void** data = nullptr;
    if (!Rd(lk, off::LK_count, count) || !Rd(lk, off::LK_data, data) || !data || count > kc::kMaxBodyParts) return true;
    for (uint32_t i = 0; i < count; ++i) {
        void* part = nullptr;
        kc::PartVitals pv;
        if (!Rd(data, i * sizeof(void*), part) || !part || !Rd(part, off::HP_flesh, pv.flesh) ||
            !Rd(part, off::HP_stun, pv.stun) || !Rd(part, off::HP_bandage, pv.bandage) ||
            !std::isfinite(pv.flesh) || !std::isfinite(pv.stun) || !std::isfinite(pv.bandage)) {
            out.parts.clear();
            return true;
        }
        out.parts.push_back(pv);
    }
    return true;
}

namespace {
constexpr uintptr_t CH_stats = 0x450;   // CharStats* (Character::getStats)
// CharStats fields of every StatsEnumerated with one of its own (from getStatRef's jump table):
// strength, melee attack, labouring, science, engineering, robotics, weapon smithing, armour smithing,
// medic, thieving, turrets, farming, cooking, stealth, athletics, dexterity, melee defence,
// toughness, assassination, swimming, perception, katanas, sabres, hackers, heavy weapons, blunt,
// martial arts, dodge, polearms, crossbows, friendly fire, lockpicking, bow smithing, mass combat.
constexpr uintptr_t kStatOffsets[kc::kStatCount] = {
    0x80, 0x120, 0xE4, 0xE0, 0xCC, 0xDC, 0xD0, 0xD4, 0x98, 0xAC, 0x114, 0xE8, 0xEC, 0xA4, 0x94, 0x88, 0x124,
    0x90, 0xB8, 0xA8, 0x8C, 0xF8, 0xFC, 0x100, 0x108, 0x104, 0x10C, 0xF0, 0x118, 0x110, 0xF4, 0xB0, 0xD8, 0x9C};
constexpr uintptr_t GW_playerPtr = 0x580, PI_faction = 0x2A0, FA_ownerships = 0x80, OW_money = 0x88;

void* StatsOf(Character* c) {
    void* s = nullptr;
    if (!IsCharacter(c) || !Rd(c, CH_stats, s) || !s) return nullptr;
    Character* me = nullptr;
    return Rd(s, 0x10, me) && me == c ? s : nullptr;   // CharStats::me
}
void* PlayerOwnerships() {
    PlayerInterface* pi = Player();
    void* f = nullptr;
    void* o = nullptr;
    if (!pi || !Rd(pi, PI_faction, f) || !f || !Rd(f, FA_ownerships, o)) return nullptr;
    return o;
}
} // namespace

bool ReadStats(Character* c, std::vector<float>& out) {
    out.clear();
    void* s = StatsOf(c);
    if (!s) return false;
    out.resize(kc::kStatCount);
    for (size_t i = 0; i < kc::kStatCount; ++i)
        if (!Rd(s, kStatOffsets[i], out[i]) || !StatValueOk(out[i])) {
            out.clear();
            return false;
        }
    return true;
}

// 0.3.9: one odd field no longer loses the whole character (Oron, rob1's second character: no skill
// level ever sent, 26-30/10): that field goes as kStatUnknown, which WriteStats leaves alone.
bool StatsBlockOk(Character* c) { return StatsOf(c) != nullptr; }

bool ReadStatsLenient(Character* c, std::vector<float>& out, int& badField, float& badValue) {
    out.clear();
    badField = -1;
    void* s = StatsOf(c);
    if (!s) return false;
    out.resize(kc::kStatCount);
    for (size_t i = 0; i < kc::kStatCount; ++i) {
        float v = kStatUnknown;
        if (!Rd(s, kStatOffsets[i], v) || !StatValueOk(v)) {
            if (badField < 0) { badField = int(i); badValue = v; }
            v = kStatUnknown;
        }
        out[i] = v;
    }
    return true;
}

bool WriteStats(Character* c, const std::vector<float>& stats) {
    void* s = StatsOf(c);
    if (!s || stats.size() != kc::kStatCount) return false;
    for (size_t i = 0; i < kc::kStatCount; ++i) {
        // 0.3.9: values off the network checked as ReadStats checks them (kStatUnknown: not read on the host)
        if (!StatValueOk(stats[i])) continue;
        float cur = 0;
        if (Rd(s, kStatOffsets[i], cur) && cur != stats[i]) Wr(s, kStatOffsets[i], stats[i]);
    }
    return true;
}

bool ReadPlayerMoney(int32_t& out) {
    void* o = PlayerOwnerships();
    return o && Rd(o, OW_money, out);
}

bool WritePlayerMoney(int32_t money) {
    void* o = PlayerOwnerships();
    int32_t cur = 0;
    if (!o || !Rd(o, OW_money, cur)) return false;
    if (cur != money) Wr(o, OW_money, money);
    return true;
}

// GlobalConstants lives in the exe's .data: always mapped, plain loads and stores (game thread).
// Readers: HealthPartStatus update 0x64F815/0x64F971/0x64FAA8 (heal), 0x64FA13/0x652676 (resting);
// CharStats experience 0x8C5E80..0x8C69B7 (amount * exp gain, then increaseStat).
void ReadGameRates(GameRates& out) {
    const uintptr_t gc = Addr(rva::GlobalConstants);
    out.heal = *reinterpret_cast<const volatile float*>(gc + rva::GC_healRate);
    out.healResting = *reinterpret_cast<const volatile float*>(gc + rva::GC_healRateResting);
    out.xp = *reinterpret_cast<const volatile double*>(gc + rva::GC_expGain);
}

void WriteGameRates(const GameRates& r) {
    const uintptr_t gc = Addr(rva::GlobalConstants);
    *reinterpret_cast<volatile float*>(gc + rva::GC_healRate) = r.heal;
    *reinterpret_cast<volatile float*>(gc + rva::GC_healRateResting) = r.healResting;
    *reinterpret_cast<volatile double*>(gc + rva::GC_expGain) = r.xp;
}

bool ReadStat(Character* c, size_t statIndex, float& out) {
    void* s = StatsOf(c);
    return s && statIndex < kc::kStatCount && Rd(s, kStatOffsets[statIndex], out) && std::isfinite(out);
}

bool WriteStat(Character* c, size_t statIndex, float value) {
    void* s = StatsOf(c);
    if (!s || statIndex >= kc::kStatCount || !StatValueOk(value)) return false;
    Wr(s, kStatOffsets[statIndex], value);
    return true;
}

// 0.3.9 (audit 30/10): game calls that had no SEH of their own
namespace {
bool IncreaseStatSeh(void* fn, float* field, float amount) {
    __try { reinterpret_cast<void (*)(float*, float, float)>(fn)(field, amount, 100.0f); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool SaySeh(void* fn, void* d, const void* gs) {
    __try { reinterpret_cast<void (*)(void*, const void*, void*)>(fn)(d, gs, nullptr); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool PtrCallSeh(void* fn, void* p) {
    __try { reinterpret_cast<void (*)(void*)>(fn)(p); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool GiveItemSeh(void* fn, void* c, void* item, bool& given) {
    __try { given = reinterpret_cast<bool (*)(void*, void*, bool, bool)>(fn)(c, item, false, false); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool UnselectSeh(void* fn, void* pi, void* obj) {
    __try { reinterpret_cast<void (*)(void*, void*, bool)>(fn)(pi, obj, false); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

bool GainExperience(Character* c, size_t statIndex, float amount) {
    void* s = StatsOf(c);
    if (!s || statIndex >= kc::kStatCount) return false;
    auto* field = reinterpret_cast<float*>(reinterpret_cast<uint8_t*>(s) + kStatOffsets[statIndex]);
    return std::isfinite(amount) && IncreaseStatSeh(FnAddr(FnIncreaseStat), field, amount);
}

bool CallSay(Character* c, const std::string& text) {
    void* d = CharacterDialogue(c);
    if (!d) return false;
    alignas(8) uint8_t gs[0x28];
    GameStringView(text, gs);
    return SaySeh(FnAddr(FnDialogueSay), d, gs);
}

namespace {
using FnSendEvent = bool (*)(void*, void*, int);
constexpr int kEvPlayerTalkToMe = 1;   // EventTriggerEnum::EV_PLAYER_TALK_TO_ME
bool StartConvSeh(void* fn, void* d, void* pc, bool& result) {
    __try {
        result = reinterpret_cast<FnSendEvent>(fn)(d, pc, kEvPlayerTalkToMe);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
} // namespace

bool CallStartPlayerConversation(Character* npc, Character* pc) {
    void* d = CharacterDialogue(npc);
    bool result = false;
    return d && IsCharacter(pc) && StartConvSeh(FnAddr(FnDialogueSendEvent), d, pc, result) && result;
}

namespace {
bool SendEventOverrideSeh(void* d, void* pc, int ev, bool& result) {
    __try {
        result = reinterpret_cast<bool (*)(void*, void*, int, bool)>(FnAddr(FnDialogueSendEventOverride))(d, pc, ev, true);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool EndDialogueSeh(void* d) {
    __try {
        reinterpret_cast<void (*)(void*, bool)>(FnAddr(FnDialogueEndDialogue))(d, true);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
} // namespace

bool CallDialogueEvent(Character* npc, Character* pc, int ev) {
    void* d = CharacterDialogue(npc);
    bool result = false;
    return d && IsCharacter(pc) && ev > 0 && SendEventOverrideSeh(d, pc, ev, result) && result;
}

namespace {
bool PickupItemSeh(void* pi, void* item) {
    __try { reinterpret_cast<void (*)(void*, void*)>(FnAddr(FnPickupItem))(pi, item); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

bool OrderPickupItem(Character* c, void* item) {
    PlayerInterface* pi = Player();
    if (!pi || !IsCharacter(c) || !ItemLoose(item)) return false;
    bool ok = false;
    WithSelection(c, [&] { ok = PickupItemSeh(pi, item); });
    return ok;
}

bool FocusCamera(Character* c) {
    PlayerInterface* pi = Player();
    if (!pi || !IsCharacter(c)) return false;
    return WithSelection(c, [&] { PtrCallSeh(FnAddr(FnFocusCamera), pi); });
}

namespace {
constexpr uintptr_t CH_platoon = 0x658, CH_squadMemberId = 0x418;   // ActivePlatoon*, int
constexpr uintptr_t AP_platoon = 0x78;                               // ActivePlatoon -> Platoon (named RootObject)
using FnAddAt = void (*)(void*, void*, int);
using FnNewSquad = void* (*)(void*);
using FnSetName = void (*)(void*, const void*);
bool AddAtSeh(void* fn, void* sq, void* c, int index) {
    __try { reinterpret_cast<FnAddAt>(fn)(sq, c, index); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void* NewSquadSeh(void* fn, void* pi) {
    __try { return reinterpret_cast<FnNewSquad>(fn)(pi); } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
bool SetNameSeh(void* fn, void* sq, const void* gs) {
    __try { reinterpret_cast<FnSetName>(fn)(sq, gs); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

void* SquadOf(Character* c) {
    void* sq = nullptr;
    return IsCharacter(c) && Rd(c, CH_platoon, sq) ? sq : nullptr;
}

int SquadMemberIndex(Character* c) {
    int i = 0;
    return IsCharacter(c) && Rd(c, CH_squadMemberId, i) ? i : 0;
}

bool SquadName(void* squad, std::string& out) {
    void* p = nullptr;
    return squad && Rd(squad, AP_platoon, p) && p && ReadGameString(reinterpret_cast<uint8_t*>(p) + off::RO_name, out);
}

void SetSquadName(void* squad, const std::string& name) {
    std::string cur;
    if (!squad || (SquadName(squad, cur) && cur == name)) return;
    alignas(8) uint8_t gs[0x28];
    GameStringView(name, gs);
    SetNameSeh(FnAddr(FnSquadSetName), squad, gs);
}

void SquadMembers(void* squad, std::vector<Character*>& out) {
    out.clear();
    std::vector<Character*> all;
    PlayerCharacters(all);
    for (Character* c : all) if (SquadOf(c) == squad) out.push_back(c);
    std::sort(out.begin(), out.end(), [](Character* a, Character* b) { return SquadMemberIndex(a) < SquadMemberIndex(b); });
}

bool MoveToSquad(void* squad, Character* c, int index) {
    // never a dead character, never into or out of the dead squad: the game alone moves the dead
    // there, and a dead character in a regular squad gets a portrait in the squad bar
    if (!squad || !IsCharacter(c) || IsDead(c) || IsDeadSquad(squad) || IsDeadSquad(SquadOf(c))) return false;
    return AddAtSeh(FnAddr(FnSquadAddCharacterAt), squad, c, index);
}

void* ShownSquad() {
    PlayerInterface* pi = Player();
    void* platoon = nullptr;
    if (!pi || !Rd(pi, 0x2A8, platoon) || !platoon) return nullptr;
    void* active = nullptr;
    return Rd(platoon, 0x1D8, active) ? active : nullptr;   // Platoon::activePlatoon
}

void ShowSquad(void* squad) {
    PlayerInterface* pi = Player();
    void* platoon = nullptr;
    if (!pi || !squad || !Rd(squad, AP_platoon, platoon) || !platoon) return;
    using FnShow = bool (*)(void*, void*);
    __try { reinterpret_cast<FnShow>(FnAddr(FnSetCurrentPlatoon))(pi, platoon); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

void* NewSquad() {
    PlayerInterface* pi = Player();
    return pi ? NewSquadSeh(FnAddr(FnCreateSquad), pi) : nullptr;
}

namespace { void* FindGameData(const std::string& sid); }   // below

namespace {
// Character -> AnimationClass (+0x448) -> AppearanceBase (+0xE8) -> appearance GameData (+0x148)
constexpr uintptr_t CH_anim = 0x448, ANIM_appearance = 0xE8, APP_data = 0x148;
// GameData value maps (boost unordered_map<std::string, T>): nodes hold the key at +0x10 and the
// value at +0x38; operator[] returns the pair (key, value): value at +0x28.
constexpr uintptr_t GDM_bool = 0xF8, GDM_string = 0x138, GDM_int = 0x178, GDM_float = 0x1B8, GDM_vec = 0x238, GDM_quat = 0x278, GDM_refs = 0x2B8;
constexpr uintptr_t kPairValue = 0x28, kNodeValue = 0x38;
constexpr size_t kRefSize = 0x40;            // GameDataReference: values, sid string (+0x10), GameData* (+0x38)
constexpr uintptr_t kTheGui = 0x21337B0, GUI_editor = 0x1C0;
constexpr uintptr_t ED_charsData = 0x260, ED_charsCount = 0x268;
constexpr uintptr_t kLektorCharVt = 0x16EFE88;
constexpr int kEditDebug = 2;                // CharacterEditMode: race and gender can change, nothing randomised
constexpr int kItemTypeRace = 7;

void* AppearanceData(Character* c) {
    void* anim = nullptr;
    void* app = nullptr;
    void* gd = nullptr;
    if (!IsCharacter(c) || !Rd(c, CH_anim, anim) || !anim || !Rd(anim, ANIM_appearance, app) || !app || !Rd(app, APP_data, gd)) return nullptr;
    return gd;
}

template <typename F>
void ForEachNode(const void* gd, uintptr_t map, F&& f) {
    const auto* m = reinterpret_cast<const uint8_t*>(gd) + map;
    uint64_t size = 0, bucketCount = 0;
    void** buckets = nullptr;
    if (!Rd(m, off::US_size, size) || size == 0 || size > 4096 || !Rd(m, off::US_bucketCount, bucketCount) || !Rd(m, off::US_buckets, buckets) || !buckets)
        return;
    void* node = nullptr;
    if (!Rd(buckets, bucketCount * sizeof(void*), node)) return;
    std::string key;
    for (uint64_t i = 0; node && i < size; ++i) {
        if (ReadGameString(reinterpret_cast<uint8_t*>(node) + off::MapNode_key, key)) f(key, reinterpret_cast<uint8_t*>(node) + kNodeValue);
        if (!Rd(node, off::USNode_next, node)) break;
    }
}

using FnMapIndex = uint8_t* (*)(void* map, const void* key);
uint8_t* MapSlotSeh(void* fn, void* map, const void* key) {
    __try { return reinterpret_cast<FnMapIndex>(fn)(map, key); } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
// The value slot for that key (inserted by the game's own operator[] when missing).
uint8_t* ValueSlot(void* gd, uintptr_t map, Fn fn, const std::string& key) {
    alignas(8) uint8_t gs[0x28];
    GameStringView(key, gs);
    uint8_t* pair = MapSlotSeh(FnAddr(fn), reinterpret_cast<uint8_t*>(gd) + map, gs);
    return pair ? pair + kPairValue : nullptr;
}
using FnAssign = void* (*)(void* dst, const void* src, size_t pos, size_t n);
bool AssignSeh(void* dst, const void* src) {
    __try { reinterpret_cast<FnAssign>(FnAddr(FnStringAssign))(dst, src, 0, size_t(-1)); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool AssignGameString(void* dst, const std::string& value) {
    std::string cur;
    if (ReadGameString(dst, cur) && cur == value) return true;
    alignas(8) uint8_t gs[0x28];
    GameStringView(value, gs);
    return AssignSeh(dst, gs);
}
using FnSetAppearance = void (*)(void* c, void* gd);
bool SetAppearanceSeh(void* c, void* gd) {
    __try { reinterpret_cast<FnSetAppearance>(FnAddr(FnSetAppearanceData))(c, gd); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
struct CharLektor {
    uintptr_t vt;
    uint32_t count, capacity;
    void** data;
};
using FnShowEditor = void (*)(void* gui, CharLektor* chars, int mode, const void* races);
bool ShowEditorSeh(CharLektor* lk) {
    __try { reinterpret_cast<FnShowEditor>(FnAddr(FnShowCharacterEditor))(reinterpret_cast<void*>(Addr(kTheGui)), lk, kEditDebug, nullptr); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
using FnGameNew = void* (*)(size_t);
} // namespace

bool GameDataBoolField(const void* gd, const std::string& key, bool& out) {
    bool found = false;
    if (gd) ForEachNode(gd, GDM_bool, [&](const std::string& k, const uint8_t* v) { if (!found && k == key) { out = *v != 0; found = true; } });
    return found;
}

bool GameDataIntField(const void* gd, const std::string& key, int& out) {
    bool found = false;
    if (gd) ForEachNode(gd, GDM_int, [&](const std::string& k, const uint8_t* v) { if (!found && k == key) found = Rd(v, 0, out); });
    return found;
}

bool GameDataFloatField(const void* gd, const std::string& key, float& out) {
    bool found = false;
    if (gd) ForEachNode(gd, GDM_float, [&](const std::string& k, const uint8_t* v) { if (!found && k == key) found = Rd(v, 0, out); });
    return found && std::isfinite(out);
}

bool ReadAppearance(Character* c, kc::AppearanceMsg& out) {
    out = kc::AppearanceMsg{};
    void* gd = AppearanceData(c);
    if (!gd) return false;
    CharacterName(c, out.name);
    using T = kc::AppearanceType;
    ForEachNode(gd, GDM_bool, [&](const std::string& k, const uint8_t* v) { kc::AppearanceField f; f.type = T::Bool; f.key = k; f.b = *v != 0; out.fields.push_back(f); });
    ForEachNode(gd, GDM_int, [&](const std::string& k, const uint8_t* v) { kc::AppearanceField f; f.type = T::Int; f.key = k; Rd(v, 0, f.i); out.fields.push_back(f); });
    ForEachNode(gd, GDM_float, [&](const std::string& k, const uint8_t* v) { kc::AppearanceField f; f.type = T::Float; f.key = k; Rd(v, 0, f.f[0]); out.fields.push_back(f); });
    ForEachNode(gd, GDM_string, [&](const std::string& k, const uint8_t* v) { kc::AppearanceField f; f.type = T::String; f.key = k; ReadGameString(v, f.s); out.fields.push_back(f); });
    ForEachNode(gd, GDM_vec, [&](const std::string& k, const uint8_t* v) { kc::AppearanceField f; f.type = T::Vec3; f.key = k; SafeCopy(f.f, v, 12); out.fields.push_back(f); });
    ForEachNode(gd, GDM_quat, [&](const std::string& k, const uint8_t* v) { kc::AppearanceField f; f.type = T::Quat; f.key = k; SafeCopy(f.f, v, 16); out.fields.push_back(f); });
    ForEachNode(gd, GDM_refs, [&](const std::string& k, const uint8_t* v) {
        kc::AppearanceField f;
        f.type = T::Refs;
        f.key = k;
        const uint8_t* b = nullptr;
        const uint8_t* e = nullptr;
        if (Rd(v, 0, b) && Rd(v, 8, e) && b && e >= b && size_t(e - b) / kRefSize <= 64)
            for (const uint8_t* r = b; r < e; r += kRefSize) { std::string sid; if (ReadGameString(r + 0x10, sid)) f.refs.push_back(sid); }
        out.fields.push_back(f);
    });
    for (auto& f : out.fields) for (float& x : f.f) if (!std::isfinite(x)) x = 0;
    if (out.fields.size() > kc::kMaxAppearanceFields) out.fields.resize(kc::kMaxAppearanceFields);
    return true;
}

bool WriteAppearance(Character* c, const kc::AppearanceMsg& m) {
    void* gd = AppearanceData(c);
    if (!gd) return false;
    using T = kc::AppearanceType;
    int written = 0;
    // 0.3.13 (audit 07/11): only keys the character's appearance data already has are written (the game's
    // operator[] used to insert any key a client sent, up to 1024 per message, into the shared GameData)
    std::unordered_set<std::string> have[6];
    const uintptr_t maps[6] = {GDM_bool, GDM_int, GDM_float, GDM_string, GDM_vec, GDM_quat};
    for (int i = 0; i < 6; ++i) ForEachNode(gd, maps[i], [&](const std::string& k, const uint8_t*) { have[i].insert(k); });
    auto known = [&](T t, const std::string& k) {
        const int i = t == T::Bool ? 0 : t == T::Int ? 1 : t == T::Float ? 2 : t == T::String ? 3 : t == T::Vec3 ? 4 : t == T::Quat ? 5 : -1;
        return i >= 0 && have[i].count(k) > 0;
    };
    for (const auto& f : m.fields) {
        uint8_t* v = nullptr;
        if (f.type != T::Refs && !known(f.type, f.key)) continue;
        switch (f.type) {
        case T::Bool: if ((v = ValueSlot(gd, GDM_bool, FnMapBool, f.key))) { const uint8_t b = f.key == "in editor" ? 0 : f.b; Wr(v, 0, b); } break;
        case T::Int: if ((v = ValueSlot(gd, GDM_int, FnMapInt, f.key))) Wr(v, 0, f.i); break;
        case T::Float: if ((v = ValueSlot(gd, GDM_float, FnMapFloat, f.key))) Wr(v, 0, f.f[0]); break;
        case T::String: if ((v = ValueSlot(gd, GDM_string, FnMapString, f.key))) AssignGameString(v, f.s); break;
        case T::Vec3: if ((v = ValueSlot(gd, GDM_vec, FnMapVec3, f.key))) { for (int k = 0; k < 3; ++k) Wr(v, size_t(k) * 4, f.f[k]); } break;
        case T::Quat: if ((v = ValueSlot(gd, GDM_quat, FnMapQuat, f.key))) { for (int k = 0; k < 4; ++k) Wr(v, size_t(k) * 4, f.f[k]); } break;
        case T::Refs: {
            // only an existing list of the same length is rewritten (the race: one entry)
            ForEachNode(gd, GDM_refs, [&](const std::string& k, const uint8_t* lst) {
                if (k != f.key) return;
                uint8_t* b = nullptr;
                uint8_t* e = nullptr;
                if (!Rd(lst, 0, b) || !Rd(lst, 8, e) || !b || size_t(e - b) / kRefSize != f.refs.size()) return;
                for (size_t i = 0; i < f.refs.size(); ++i) {
                    uint8_t* r = b + i * kRefSize;
                    void* target = FindGameData(f.refs[i]);
                    if (!target) continue;
                    // 0.3.13 (audit): a reference keeps its kind (the race stays a race: never an item or a building)
                    void* was = nullptr;
                    int tWas = -1, tNew = -2;
                    if (!Rd(r, 0x38, was) || !was || !Rd(was, off::GD_type, tWas) || !Rd(target, off::GD_type, tNew) || tWas != tNew) continue;
                    AssignGameString(r + 0x10, f.refs[i]);
                    Wr(r, 0x38, target);
                }
                v = b;
            });
            break;
        }
        }
        written += v != nullptr;
    }
    if (!m.name.empty()) {
        std::string cur;
        if (!CharacterName(c, cur) || cur != m.name)
            if (void* fn = VSlot(c, slot::RO_setName)) { alignas(8) uint8_t gs[0x28]; GameStringView(m.name, gs); CallStrBool(fn, c, gs, false); }
    }
    // same data object: the game sees what changed (race, gender) and rebuilds the body
    return written > 0 && SetAppearanceSeh(c, gd);
}

bool OpenCharacterEditor(Character* c) {
    if (!IsCharacter(c)) return false;
    void** data = static_cast<void**>(reinterpret_cast<FnGameNew>(Addr(0xED6504))(sizeof(void*)));
    if (!data) return false;
    data[0] = c;
    // by value: the callee owns this copy and frees its storage with the game's delete
    CharLektor lk{Addr(kLektorCharVt), 1, 1, data};
    return ShowEditorSeh(&lk);
}

namespace {
void DeleteListSeh(void* p) {
    __try { reinterpret_cast<void (*)(void*)>(Addr(rva::GameDelete))(p); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
} // namespace

uint32_t DropCharacterList(void* lektor) {
    auto* lk = static_cast<CharLektor*>(lektor);
    uint32_t n = 0;
    void** data = nullptr;
    if (!lk || !Rd(lk, offsetof(CharLektor, count), n) || !Rd(lk, offsetof(CharLektor, data), data)) return 0;
    if (data) DeleteListSeh(data);
    lk->data = nullptr;
    lk->count = lk->capacity = 0;
    return n;
}

void* BodyOf(Character* c) {
    void* body = nullptr;
    return IsCharacter(c) && Rd(c, off::CH_body, body) ? body : nullptr;
}

uintptr_t VtableRva(const void* obj) {
    const uintptr_t vt = Vtable(obj);
    return vt >= Addr(0) ? vt - Addr(0) : vt;
}

bool CharacterEditorOpen() {
    void* ed = nullptr;
    return Rd(reinterpret_cast<void*>(Addr(kTheGui)), GUI_editor, ed) && ed;
}

bool EditorStageReady() {
    void* ed = nullptr;
    void* selected = nullptr;   // CharacterEditor+0x278: set by the stage setup (0x5EFD60), 0 until then
    return Rd(reinterpret_cast<void*>(Addr(kTheGui)), GUI_editor, ed) && ed && Rd(ed, 0x278, selected) && selected;
}

bool InCharacterEditor(Character* c) {
    std::vector<Character*> chars;
    EditorCharacters(chars);
    return std::find(chars.begin(), chars.end(), c) != chars.end();
}

void EditorCharacters(std::vector<Character*>& out) {
    out.clear();
    void* ed = nullptr;
    void** data = nullptr;
    uint32_t count = 0;
    if (!Rd(reinterpret_cast<void*>(Addr(kTheGui)), GUI_editor, ed) || !ed || !Rd(ed, ED_charsData, data) || !Rd(ed, ED_charsCount, count) || !data ||
        count > 64)
        return;
    for (uint32_t i = 0; i < count; ++i) {
        void* c = nullptr;
        if (Rd(data, i * sizeof(void*), c) && IsCharacter(c)) out.push_back(static_cast<Character*>(c));
    }
}

namespace {
constexpr uintptr_t CH_stealth = 0xD4;                 // bool, set by the STEALTH_ON / OFF orders
constexpr uintptr_t ST_defensive = 0x128, ST_ranged = 0x129, ST_taunt = 0x12A, ST_hold = 0x12B, ST_passive = 0x12C;   // CharStats
constexpr uintptr_t AI_fightStyle = 0x2B8;             // int: 0 attack, 1 defend, 2 evade
using FnStanding = void (*)(void*, int, bool);
bool StandingSeh(void* c, int order, bool on) {
    __try { reinterpret_cast<FnStanding>(FnAddr(FnSetStandingOrder))(c, order, on); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

namespace {
constexpr uintptr_t CH_isCarrying = 0x348, CH_carrying = 0x380;   // bool, hand
using FnPick = void (*)(void*, void*);
using FnDrop = void (*)(void*, bool, bool);
bool PickSeh(void* c, void* who) {
    __try { reinterpret_cast<FnPick>(FnAddr(FnPickupCharacter))(c, who); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool DropSeh(void* c, bool ragdoll) {
    __try { reinterpret_cast<FnDrop>(FnAddr(FnDropCarried))(c, ragdoll, false); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

bool ReadCarried(Character* c, kc::Handle& carried) {
    uint8_t on = 0;
    return IsCharacter(c) && Rd(c, CH_isCarrying, on) && on && ReadHandle(reinterpret_cast<uint8_t*>(c) + CH_carrying, carried) && carried.valid();
}

// pickupObject (0x5CFF90) silently refuses a body whose ragdoll flag (+0x3d4) is set, and its attach
// step (0x5CED90) sets that flag again on the carried body. A client keeps knocked-out bodies in
// ragdoll (posture sync), so the ragdoll goes first. True only when the body really is on the shoulder.
bool CarryCharacter(Character* carrier, Character* who) {
    if (!IsCharacter(carrier) || !IsCharacter(who)) return false;
    if (IsRagdoll(who)) SetRagdoll(who, false);
    kc::Handle got;
    return PickSeh(carrier, who) && ReadCarried(carrier, got) && Resolve(got) == who;
}

bool DropCarried(Character* carrier, bool ragdoll) {
    return IsCharacter(carrier) && DropSeh(carrier, ragdoll);
}

uint16_t ReadModes(Character* c, uint8_t& style) {
    style = 0;
    if (!IsCharacter(c)) return 0;
    uint16_t m = 0;
    uint8_t b = 0;
    if (Rd(c, CH_stealth, b) && b) m |= kc::kModeStealth;
    if (void* st = StatsOf(c)) {
        if (Rd(st, ST_defensive, b) && b) m |= kc::kModeDefensive;
        if (Rd(st, ST_ranged, b) && b) m |= kc::kModeRanged;
        if (Rd(st, ST_taunt, b) && b) m |= kc::kModeTaunt;
        if (Rd(st, ST_hold, b) && b) m |= kc::kModeHold;
        if (Rd(st, ST_passive, b) && b) m |= kc::kModePassive;
    }
    if (GetStandingOrder(c, 15)) m |= kc::kModeChase;
    void* ai = nullptr;
    int fs = 0;
    if (Rd(c, off::CH_ai, ai) && ai && Rd(ai, AI_fightStyle, fs) && fs >= 0 && fs <= 2) style = uint8_t(fs);
    return m;
}

bool GetStandingOrder(Character* c, int order) {
    if (!IsCharacter(c)) return false;
    uint8_t b = 0;
    void* st = StatsOf(c);
    switch (order) {
    case 3: return Rd(c, CH_stealth, b) && b;   // STEALTH_ON
    case 11: return st && Rd(st, ST_defensive, b) && b;
    case 17: return st && Rd(st, ST_ranged, b) && b;
    case 14: return st && Rd(st, ST_taunt, b) && b;
    case 12: return st && Rd(st, ST_hold, b) && b;
    case 13: return st && Rd(st, ST_passive, b) && b;
    case 15: {   // CHASE: AI -> +0x20 -> +0x35
        void* ai = nullptr;
        void* x = nullptr;
        return Rd(c, off::CH_ai, ai) && ai && Rd(ai, 0x20, x) && x && Rd(x, 0x35, b) && b;
    }
    default: return false;
    }
}

void SetStandingOrder(Character* c, int order, bool on) {
    if (IsCharacter(c)) StandingSeh(c, order, on);
}

void ObjectsNear(const kc::Vec3& pos, float radius, std::vector<void*>& out) {
    out.clear();
    std::vector<void*> all;
    AllObjectsNear(pos, radius, all);
    for (void* o : all) if (!IsCharacter(o)) out.push_back(o);
}

bool ObjectPosition(void* obj, kc::Vec3& out) {
    void* fn = obj ? VSlot(obj, slot::RO_getPosition) : nullptr;
    float v[3] = {};
    if (!fn || !CallGetVec3(fn, obj, v)) return false;
    out = {v[0], v[1], v[2]};
    return Finite(out);
}

bool TemplateDisplayName(const std::string& sid, std::string& out) {
    void* gd = FindGameData(sid);
    return gd && ReadGameString(reinterpret_cast<uint8_t*>(gd) + 0x28, out) && !out.empty();   // GameData::name
}

bool ObjectTemplate(const void* obj, std::string& sid) {
    void* gd = nullptr;
    return obj && Rd(obj, off::RO_data, gd) && gd && ReadGameString(reinterpret_cast<uint8_t*>(gd) + off::GD_stringID, sid) && !sid.empty();
}

bool IsStatOfCharacter(const void* statField) {
    // the stat functions get `this` + offset: walk back to a CharStats whose `me` points back at it
    const auto p = reinterpret_cast<uintptr_t>(statField);
    for (uintptr_t off : kStatOffsets) {
        Character* me = nullptr;
        void* back = nullptr;
        const auto s = reinterpret_cast<void*>(p - off);
        if (Rd(s, 0x10, me) && IsCharacter(me) && Rd(me, CH_stats, back) && back == s) return true;
    }
    return false;
}

namespace {
// A platoon the player still has (the squad of one of the player's characters). The squad bar's
// platoon saved before a call that moves characters (MoveToSquad, an order) may be deleted with its
// last member by then: showing it again would build the squad bar from freed memory.
bool PlayerHasPlatoon(void* platoon) {
    if (!platoon) return false;
    std::vector<Character*> all;
    PlayerCharacters(all);
    for (Character* c : all) {
        void* sq = SquadOf(c);
        void* p = nullptr;
        if (sq && Rd(sq, AP_platoon, p) && p == platoon) return true;
    }
    return false;
}
int g_selectionRestoreFailures = 0;   // the player's selection could not be put back exactly
void ShowPlatoonSeh(void* pi, void* platoon) {
    using FnShow = bool (*)(void*, void*);
    __try { reinterpret_cast<FnShow>(FnAddr(FnSetCurrentPlatoon))(pi, platoon); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
} // namespace

// ---- the selection the game's "order the selected characters" functions act on
// Evidence (1.0.68 disassembly): PlayerInterface::unselectAll (0x7F8DA0) does NOT leave the
// selection empty: it reselects the "main" selected character (the global hand 0x21345D0, or the
// first one of the selection when the details panel's hand is not in it), and
// objectSelected(obj, false) (0x7F7F20) refuses to take out the last selected character. The game
// never empties the selection itself. "unselectAll + select the client's character" therefore left
// the host's main character selected too, and the order went to both (addOrder / newPlayerTask /
// addJob) or to the nearest of them (addTaskNearest: a bed, a conversation): the host's character
// went to sleep or talked instead of the client's. Only an empty host selection (right after
// loading, as in the test harness) was safe.
namespace {
constexpr uintptr_t PI_detailsHand = 0xF0, PI_currentPlatoon = 0x2A8;
constexpr uintptr_t kRvaMainSelectedHand = 0x21345D0;   // hand objectSelected writes, unselectAll resets
using FnSelSig = void (*)(void*, void*, bool);
using FnClearSig = void (*)(void*);
bool SelectSeh(void* pi, void* o, bool on) {
    __try { reinterpret_cast<FnSelSig>(FnAddr(FnObjectSelected))(pi, o, on); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool UnselectAllSeh(void* pi) {
    __try { reinterpret_cast<FnClearSig>(FnAddr(FnUnselectAll))(pi); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void* SelectableObject(const kc::Handle& h) {
    void* o = Resolve(h);
    return o ? o : ResolveItem(h);
}
bool Contains(const std::vector<kc::Handle>& v, const kc::Handle& h) { return std::find(v.begin(), v.end(), h) != v.end(); }
bool SameSelection(const std::vector<kc::Handle>& a, const std::vector<kc::Handle>& b) {
    if (a.size() != b.size()) return false;
    for (const auto& h : a) if (!Contains(b, h)) return false;
    return true;
}
uint8_t* MainSelectedHand() { return reinterpret_cast<uint8_t*>(Addr(kRvaMainSelectedHand)); }

// The game's "Shift is held" flag (v0.3.4): the key handler (0x82B111) sets it for LShift / RShift,
// 0x8130D2 clears it with Alt's; newPlayerTaskSelectedCharacters (0x7FA650) reads it to make the
// right click's order a permanent job (addJobSelectedCharacters with shift) instead of a one-time
// order. Checked against the instruction that reads it (0x7FA6A3: cmp byte ptr [rip+disp], 0) before
// any use: another build of the game leaves the flag alone.
constexpr uintptr_t kRvaShiftHeld = 0x2133449, kRvaShiftHeldReader = 0x7FA6A3;
uint8_t* ShiftHeldFlag() {
    static int ok = -1;
    if (ok < 0) {
        const auto* code = reinterpret_cast<const uint8_t*>(Addr(kRvaShiftHeldReader));
        int32_t disp = 0;
        std::memcpy(&disp, code + 2, 4);
        ok = code[0] == 0x80 && code[1] == 0x3D && code[6] == 0 && intptr_t(kRvaShiftHeldReader) + 7 + intptr_t(disp) == intptr_t(kRvaShiftHeld) ? 1 : 0;
    }
    return ok ? reinterpret_cast<uint8_t*>(Addr(kRvaShiftHeld)) : nullptr;
}

struct SavedSelection {
    std::vector<kc::Handle> sel;
    uint8_t details[off::HandSize] = {};
    uint8_t mainHand[off::HandSize] = {};
    void* platoon = nullptr;
};
void SaveSelection(PlayerInterface* pi, SavedSelection& s) {
    SelectedHandles(s.sel);
    SafeCopy(s.details, reinterpret_cast<uint8_t*>(pi) + PI_detailsHand, sizeof(s.details));
    SafeCopy(s.mainHand, MainSelectedHand(), sizeof(s.mainHand));
    Rd(pi, PI_currentPlatoon, s.platoon);
}
void WriteBytes(uint8_t* dst, const uint8_t* src, size_t n) {
    for (size_t k = 0; k < n; ++k) Wr(dst, k, src[k]);
}
// Takes every character out of the selection, the last one included: unselectAll reselects the
// object of the main hand when the details hand is in the selection, so the main hand is made null
// (what unselectAll itself writes: type 0xB, the rest 0) and the details hand names a selected one.
bool EmptySelection(PlayerInterface* pi) {
    UnselectAllSeh(pi);
    std::vector<kc::Handle> now;
    SelectedHandles(now);
    if (now.empty()) return true;
    alignas(8) uint8_t hand[off::HandSize];
    MakeHand(now.front(), hand);
    WriteBytes(reinterpret_cast<uint8_t*>(pi) + PI_detailsHand + 8, hand + 8, off::HandSize - 8);
    alignas(8) uint8_t nullHand[off::HandSize] = {};
    const uint32_t noType = 0xB;
    std::memcpy(nullHand + off::H_type, &noType, 4);
    WriteBytes(MainSelectedHand() + 8, nullHand + 8, off::HandSize - 8);
    UnselectAllSeh(pi);
    SelectedHandles(now);
    return now.empty();
}
// Puts the selection, the squad bar, the details panel and the main hand back as they were.
bool RestoreSelection(PlayerInterface* pi, const SavedSelection& s) {
    UnselectAllSeh(pi);   // keeps at most one: the main one, maybe a character the call selected
    for (const auto& h : s.sel)
        if (void* o = SelectableObject(h)) SelectSeh(pi, o, true);
    std::vector<kc::Handle> now;
    SelectedHandles(now);
    for (const auto& h : now)
        if (!Contains(s.sel, h))
            if (void* o = SelectableObject(h)) SelectSeh(pi, o, false);   // refused for the last one: see below
    if (s.sel.empty()) EmptySelection(pi);
    void* nowPlatoon = nullptr;
    // only a squad the player still has: the call may have deleted it with its last member, and
    // showing it would build the squad bar from freed memory
    if (s.platoon && Rd(pi, PI_currentPlatoon, nowPlatoon) && nowPlatoon != s.platoon && PlayerHasPlatoon(s.platoon))
        ShowPlatoonSeh(pi, s.platoon);
    WriteBytes(reinterpret_cast<uint8_t*>(pi) + PI_detailsHand, s.details, sizeof(s.details));
    WriteBytes(MainSelectedHand(), s.mainHand, sizeof(s.mainHand));
    SelectedHandles(now);
    return SameSelection(now, s.sel);
}
} // namespace

bool SelectExactly(const std::vector<Character*>& actors, std::string* why) {
    PlayerInterface* pi = Player();
    if (!pi || actors.empty()) { if (why) *why = !pi ? "no player interface" : "no actor"; return false; }
    std::vector<kc::Handle> want;
    for (Character* c : actors) {
        kc::Handle h;
        if (!IsCharacter(c) || !GetHandle(c, h)) { if (why) *why = "an actor is not a character"; return false; }
        if (!Contains(want, h)) want.push_back(h);
    }
    UnselectAllSeh(pi);   // leaves the main one selected (see above)
    for (Character* c : actors) SelectSeh(pi, c, true);
    std::vector<kc::Handle> now;
    SelectedHandles(now);
    for (const auto& h : now)
        if (!Contains(want, h))
            if (void* o = SelectableObject(h)) SelectSeh(pi, o, false);   // possible once an actor is selected
    SelectedHandles(now);
    if (SameSelection(now, want)) return true;
    if (why) {
        size_t actorsIn = 0;
        for (const auto& h : want) actorsIn += Contains(now, h) ? 1 : 0;
        char b[160];
        snprintf(b, sizeof(b), "the selection is %zu character(s), %zu of the %zu actor(s): an actor cannot be selected here", now.size(), actorsIn,
                 want.size());
        *why = b;
    }
    return false;
}

bool WithSelection(const std::vector<Character*>& actors, const std::function<void()>& fn, std::string* why) {
    PlayerInterface* pi = Player();
    if (!pi || actors.empty()) { if (why) *why = !pi ? "no player interface" : "no actor"; return false; }
    // everything selecting a character changes: the selection, the squad the squad bar shows, the
    // character whose details panel is open, the main hand; all of it comes back exactly as it was
    SavedSelection saved;
    SaveSelection(pi, saved);
    const bool exact = SelectExactly(actors, why);
    if (exact) fn();   // never with anything else selected: the order would go to it too
    const bool restored = RestoreSelection(pi, saved);
    if (!restored) {
        ++g_selectionRestoreFailures;
        if (why && exact) *why = "the order ran, but the player's selection could not be put back exactly";
    }
    return exact;
}

bool WithSelection(Character* only, const std::function<void()>& fn) {
    return WithSelection(std::vector<Character*>{only}, fn, nullptr);
}

int SelectionRestoreFailures() { return g_selectionRestoreFailures; }

bool ShiftFlagFound() { return ShiftHeldFlag() != nullptr; }
bool ShiftHeld() {
    const uint8_t* f = ShiftHeldFlag();
    return f && *f != 0;
}
ScopedShift::ScopedShift(bool on) {
    if (uint8_t* f = ShiftHeldFlag()) {
        saved_ = *f;
        active_ = true;
        *f = on ? 1 : 0;
    }
}
ScopedShift::~ScopedShift() {
    if (active_)
        if (uint8_t* f = ShiftHeldFlag()) *f = saved_;
}

namespace {
constexpr uintptr_t CH_dialogue = 0x280;    // Dialogue*
constexpr uintptr_t DL_hasEnded = 0x148, DL_shouting = 0x149, DL_me = 0x150, DL_target = 0x158;   // bool, bool, Character*, hand
constexpr uintptr_t DL_responses = 0x258, DL_npcReply = 0x278;               // vector<std::string>, std::string
constexpr size_t kGameStringSize = 0x28;
} // namespace

void* CharacterDialogue(Character* c) {
    void* d = nullptr;
    if (!IsCharacter(c) || !Rd(c, CH_dialogue, d) || !d) return nullptr;
    Character* me = nullptr;
    return Rd(d, DL_me, me) && me == c ? d : nullptr;
}

Character* DialogueOwner(const void* dialogue) {
    Character* me = nullptr;
    if (!dialogue || !Rd(dialogue, DL_me, me) || !IsCharacter(me)) return nullptr;
    void* back = nullptr;
    return Rd(me, CH_dialogue, back) && back == dialogue ? me : nullptr;
}

Character* DialogueTarget(const void* dialogue) {
    kc::Handle h;
    if (!dialogue || !ReadHandle(reinterpret_cast<const uint8_t*>(dialogue) + DL_target, h) || !h.valid()) return nullptr;
    return Resolve(h);
}

bool DialogueShouting(const void* dialogue) {
    bool v = false;
    return dialogue && Rd(dialogue, DL_shouting, v) && v;
}

void SetDialogueShouting(void* dialogue, bool shout) {
    if (dialogue) Wr(dialogue, DL_shouting, shout);
}

bool DialogueEnded(const void* dialogue) {
    bool v = false;
    return dialogue && Rd(dialogue, DL_hasEnded, v) && v;
}

bool CallEndDialogue(void* dialogue) {
    return DialogueOwner(dialogue) && EndDialogueSeh(dialogue);
}

namespace {
constexpr uintptr_t DL_lineCurrent = 0x190, DL_lineNext = 0x198, DL_label = 0x228, DL_lineTimer = 0x230, DL_pauseTimer = 0x234;
constexpr uintptr_t PI_leftClick = 0x2F1, PI_rightClick = 0x2F3, PI_otherMode = 0x268;
bool CanTalkSeh(void* fn, Character* c, bool& out) {
    __try {
        out = reinterpret_cast<bool (*)(Character*)>(fn)(c);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
} // namespace

bool ReadDialogueTimers(const void* dialogue, DialogueTimers& out) {
    out = DialogueTimers{};
    void* label = nullptr;
    void* cur = nullptr;
    void* next = nullptr;
    if (!dialogue || !Rd(dialogue, DL_label, label) || !Rd(dialogue, DL_lineTimer, out.line) || !Rd(dialogue, DL_pauseTimer, out.pause) ||
        !Rd(dialogue, DL_lineCurrent, cur) || !Rd(dialogue, DL_lineNext, next))
        return false;
    out.label = label != nullptr;
    out.current = cur != nullptr;
    out.next = next != nullptr;
    return true;
}

bool HoldDialogueLine(void* dialogue, float atLeast) {
    // only on a dialogue that is still its character's (DialogueOwner: Character+0x280 points back)
    float t = 0;
    if (!DialogueOwner(dialogue) || !Rd(dialogue, DL_lineTimer, t)) return false;
    if (std::isfinite(t) && t >= atLeast) return true;
    return Wr(dialogue, DL_lineTimer, atLeast);
}

bool ReadCursorClick(const void* pi, bool& right, bool& left, bool& otherMode) {
    uint8_t r = 0, l = 0, m = 0;
    if (!pi || !Rd(pi, PI_rightClick, r) || !Rd(pi, PI_leftClick, l) || !Rd(pi, PI_otherMode, m)) return false;
    right = r != 0;
    left = l != 0;
    otherMode = m != 0;
    return true;
}

namespace {
bool CursorSeh(void* fn, void* pi, Character* target) {
    __try {
        reinterpret_cast<void (*)(void*, Character*)>(fn)(pi, target);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
} // namespace

bool CallCharacterRightClick(Character* target) {
    PlayerInterface* pi = Player();
    uint8_t right = 0, left = 0;
    if (!pi || !IsCharacter(target) || !Rd(pi, PI_rightClick, right) || !Rd(pi, PI_leftClick, left)) return false;
    // the frame of a right click, as PlayerInterface::update sets it (0x8016D5), then back as it was
    Wr(pi, PI_rightClick, uint8_t(1));
    Wr(pi, PI_leftClick, uint8_t(0));
    const bool ok = CursorSeh(FnAddr(FnCharacterCursor), pi, target);   // through our hook (hk_charCursor)
    Wr(pi, PI_rightClick, right);
    Wr(pi, PI_leftClick, left);
    return ok;
}

namespace {
bool BuildingCursorSeh(void* fn, void* pi, void* building, const float* pos) {
    __try {
        reinterpret_cast<bool (*)(void*, void*, const float*, bool)>(fn)(pi, building, pos, false);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
} // namespace

bool CallBuildingRightClick(void* building) {
    PlayerInterface* pi = Player();
    uint8_t right = 0, left = 0;
    kc::Vec3 at;
    if (!pi || !building || IsCharacter(building) || !ObjectPosition(building, at) || !Rd(pi, PI_rightClick, right) || !Rd(pi, PI_leftClick, left))
        return false;
    const float pos[3] = {at.x, at.y, at.z};
    Wr(pi, PI_rightClick, uint8_t(1));   // the frame of a right click, as for a character
    Wr(pi, PI_leftClick, uint8_t(0));
    const bool ok = BuildingCursorSeh(FnAddr(FnBuildingCursor), pi, building, pos);   // through our hook (hk_buildingCursor)
    Wr(pi, PI_rightClick, right);
    Wr(pi, PI_leftClick, left);
    return ok;
}

int CallCanTalk(Character* c) {
    bool v = false;
    if (!IsCharacter(c) || !CanTalkSeh(FnAddr(FnCharacterCanTalk), c, v)) return -1;
    return v ? 1 : 0;
}

bool ReadDialogueWindowText(const void* dialogue, std::string& text, std::vector<std::string>& replies) {
    text.clear();
    replies.clear();
    if (!dialogue || !ReadGameString(reinterpret_cast<const uint8_t*>(dialogue) + DL_npcReply, text)) return false;
    const uint8_t* first = nullptr;
    const uint8_t* last = nullptr;
    const auto* v = reinterpret_cast<const uint8_t*>(dialogue) + DL_responses;
    if (!Rd(v, 0, first) || !Rd(v, 8, last) || !first || last < first) return true;
    const size_t n = size_t(last - first) / kGameStringSize;
    for (size_t i = 0; i < n && i < kc::kMaxDialogReplies; ++i) {
        std::string s;
        if (!ReadGameString(first + i * kGameStringSize, s)) break;
        replies.push_back(std::move(s));
    }
    return true;
}

void GameStringView(const std::string& s, void* out) {
    auto* raw = static_cast<uint8_t*>(out);
    std::memset(raw, 0, kGameStringSize);
    const uint64_t size = s.size();
    if (s.size() < 16) {
        std::memcpy(raw, s.data(), s.size());
        const uint64_t cap = 15;
        std::memcpy(raw + 0x18, &cap, 8);
    } else {
        const char* p = s.c_str();
        std::memcpy(raw, &p, 8);
        std::memcpy(raw + 0x18, &size, 8);
    }
    std::memcpy(raw + 0x10, &size, 8);
}

bool WriteVitals(Character* c, const kc::EntityVitals& v) {
    void* m = Medical(c);
    if (!m) return false;
    Wr(m, off::MS_blood, v.blood);
    Wr(m, off::MS_koTimer, v.koTimer);
    Wr(m, off::MS_hunger, v.hunger);
    // The local medical update may decide on its own that the character died or fainted (it sets
    // these before asking for the death, which clients refuse): the host's state wins. Falling and
    // dying themselves are replayed separately, so only the "it did not happen" side is written.
    const bool no = false;
    bool flag = false;
    if (!(v.flags & kc::kVitDead) && Rd(m, off::MS_dead, flag) && flag) Wr(m, off::MS_dead, no);
    if (!(v.flags & (kc::kVitDead | kc::kVitUnconscious)) && v.koTimer <= 0 && Rd(m, off::MS_unconscious, flag) && flag)
        Wr(m, off::MS_unconscious, no);
    const auto* lk = reinterpret_cast<const uint8_t*>(m) + off::MS_anatomy;
    uint32_t count = 0;
    void** data = nullptr;
    // same save + same race => same anatomy; anything else is left alone
    if (!Rd(lk, off::LK_count, count) || !Rd(lk, off::LK_data, data) || !data || count != v.parts.size()) return true;
    for (uint32_t i = 0; i < count; ++i) {
        void* part = nullptr;
        if (!Rd(data, i * sizeof(void*), part) || !part) continue;
        Wr(part, off::HP_flesh, v.parts[i].flesh);
        Wr(part, off::HP_stun, v.parts[i].stun);
        Wr(part, off::HP_bandage, v.parts[i].bandage);
    }
    return true;
}

bool SetHunger(Character* c, float value) {
    void* m = Medical(c);
    return m && std::isfinite(value) && Wr(m, off::MS_hunger, value);
}

bool IsDead(Character* c) {
    bool v = false;
    void* m = Medical(c);
    return m && Rd(m, off::MS_dead, v) && v;
}

bool IsUnconscious(Character* c) {
    bool v = false;
    void* m = Medical(c);
    return m && Rd(m, off::MS_unconscious, v) && v;
}

void SetUnconscious(Character* c, bool on) {
    if (void* m = Medical(c)) Wr(m, off::MS_unconscious, on);
}

bool IsRagdoll(Character* c) {
    bool v = false;
    return IsCharacter(c) && CallBool(FnAddr(FnIsRagdoll), c, v) && v;
}

bool CallDeclareDead(Character* c) {
    return IsCharacter(c) && CallVoid(FnAddr(FnDeclareDead), c);
}

bool CallKnockout(Character* c) {
    void* m = Medical(c);
    return m && CallMedFloat(FnAddr(FnMedKnockout), m, 0.0f);
}

bool ForceKnockout(Character* c, float seconds) {
    // knockout() only arms the timer (+0xA0): nothing makes the character unconscious until damage
    // or stun does, so a standing NPC kept standing with ko=3. The state and the fall themselves,
    // with a timer long enough for the medical update not to wake it at once.
    void* m = Medical(c);
    if (!m || !CallMedFloat(FnAddr(FnMedKnockout), m, 0.0f)) return false;
    float t = 0;
    if (!Rd(m, off::MS_koTimer, t) || !std::isfinite(t) || t < seconds) Wr(m, off::MS_koTimer, seconds);
    SetUnconscious(c, true);
    SetRagdoll(c, true);
    return IsUnconscious(c);
}

bool GetGameHours(double& out) {
    void* clock = nullptr;
    if (!Rd(reinterpret_cast<void*>(Addr(rva::GameClockOwner)), 0, clock) || !clock) return false;
    return Rd(clock, off::Clock_hours, out) && std::isfinite(out) && out >= 0;
}

// The hours (+0xA0) are recomputed every frame from the day (+0x08) and the sky clock's hour of day,
// so those two are what is set: the day as a new game sets it, the hour through the game's setter
// (it updates the sky and the hour/minute fields, then the hours themselves).
bool SetGameHours(double hours) {
    void* clock = nullptr;
    void* sky = nullptr;
    if (!std::isfinite(hours) || hours < 0 || hours > 24.0 * 1e6) return false;
    if (!Rd(reinterpret_cast<void*>(Addr(rva::GameClockOwner)), 0, clock) || !clock || !Rd(clock, off::Clock_sky, sky) || !sky) return false;
    int32_t day = int32_t(std::floor(hours / 24.0));
    float hourOfDay = float(hours - 24.0 * day);
    if (hourOfDay >= 24.0f) { ++day; hourOfDay = 0.0f; }   // rounding to float
    if (hourOfDay < 0.0f) hourOfDay = 0.0f;
    if (!Wr(clock, off::Clock_day, day)) return false;
    if (!CallMedFloat(FnAddr(FnClockSetHourOfDay), clock, hourOfDay)) return false;
    double now = 0;
    return GetGameHours(now) && std::fabs(now - hours) < 0.01;
}


namespace {
void* SaveManagerInstance() { return CallNoArgPtr(FnAddr(FnSaveManagerGet)); }
}

size_t LocalTaskCount(Character* c) {
    // Character -> AI (+0x650) -> AITaskSytem (+0x20) -> its actions (ActionDeque at +0x300, size at +0x28)
    void* ai = nullptr;
    void* ts = nullptr;
    uint64_t n = 0;
    if (!IsCharacter(c) || !Rd(c, off::CH_ai, ai) || !ai || !Rd(ai, 0x20, ts) || !ts || !Rd(ts, 0x300 + 0x28, n) || n > 1000) return 0;
    return size_t(n);
}

bool DropLocalTasks(Character* c) {
    return IsCharacter(c) && CallVoid(FnAddr(FnReThinkAIAction), c);
}

// ---- 0.3.5 night-posture (docs/MOTEUR.md, "Furtivité" and "Ordres d'un perso parti")
size_t LocalOrderCount(Character* c) {
    // Character -> AI (+0x650) -> AITaskSystem (+0x20) -> its orders (array +0x80, count +0x78)
    void* ai = nullptr;
    void* ts = nullptr;
    uint32_t n = 0;
    if (!IsCharacter(c) || !Rd(c, off::CH_ai, ai) || !ai || !Rd(ai, 0x20, ts) || !ts || !Rd(ts, 0x78, n) || n > 1000) return 0;
    return n;
}

int StealthState(Character* c) {
    int v = 0;   // Character+0xE0 (getStealthMode, vt 0x368): 0 not, 1 sneaking, 2-4 the game's other states
    return IsCharacter(c) && Rd(c, 0xE0, v) ? v : -1;
}

int AnimStealthFlag(Character* c) {
    void* ac = nullptr;   // AnimationClass+0x248: set by setStandingOrder 3/4 (0x51CC70)
    int v = 0;
    return IsCharacter(c) && Rd(c, 0x448, ac) && ac && Rd(ac, 0x248, v) ? v : -1;
}

void CountScreenLabels(int& nameTags, int& progressBars, int& progressShown) {
    nameTags = progressBars = progressShown = 0;
    // the game's list of labels drawn over the world (lektor<ScreenLabelInterface*>: count, array)
    uint32_t n = 0;
    void** arr = nullptr;
    if (!Rd(reinterpret_cast<void*>(Addr(0x2133A28)), 0, n) || !Rd(reinterpret_cast<void*>(Addr(0x2133A30)), 0, arr) || !arr || n > 100000) return;
    for (uint32_t i = 0; i < n; ++i) {
        void* l = nullptr;
        if (!Rd(arr, i * sizeof(void*), l) || !l) continue;
        const uintptr_t vt = Vtable(l);
        if (vt == Addr(0x1703950)) ++nameTags;
        else if (vt == Addr(0x1703DE0)) {   // a task's progress bar (training on a dummy...)
            ++progressBars;
            uint8_t shown = 0;
            if (Rd(l, 0x8, shown) && shown) ++progressShown;
        }
    }
}

bool ClearOrders(Character* c) {
    void* ai = nullptr;
    void* ts = nullptr;   // the game's stop button without the halt (AITaskSystem clear, 0x5074A0)
    return IsCharacter(c) && Rd(c, off::CH_ai, ai) && ai && Rd(ai, 0x20, ts) && ts && CallVoid(FnAddr(FnAiTasksClear), ts);
}

bool ShowLoadWindow() {
    void* sm = SaveManagerInstance();
    return sm && CallVoid(FnAddr(FnShowLoadWindow), sm);
}

bool SaveManagerBusy() {
    void* sm = SaveManagerInstance();
    int signal = 0;
    return !sm || !Rd(sm, off::SM_signal, signal) || signal != 0;
}

bool LastSaveName(std::string& out) {
    void* sm = SaveManagerInstance();
    return sm && ReadGameString(reinterpret_cast<uint8_t*>(sm) + off::SM_name, out) && !out.empty();
}

bool SaveFolder(std::string& out) {
    void* sm = SaveManagerInstance();
    bool user = false;
    if (!sm || !Rd(reinterpret_cast<void*>(Addr(rva::SaveUsesUserPath)), 0, user)) return false;
    return ReadGameString(reinterpret_cast<uint8_t*>(sm) + (user ? off::SM_userSavePath : off::SM_localSavePath), out) && !out.empty();
}

bool LastSaveLocation(std::string& out) {
    void* sm = SaveManagerInstance();
    return sm && ReadGameString(reinterpret_cast<uint8_t*>(sm) + off::SM_location, out) && !out.empty();
}

bool RequestSave(const std::string& name, std::string* folderOut) {
    void* sm = SaveManagerInstance();
    GameString gs;
    if (!sm || !MakeGameString(name, gs) || SaveManagerBusy()) return false;
    if (!CallStrBool(FnAddr(FnSaveManagerSave), sm, gs.raw, false)) return false;
    // save() silently refuses in some states (editor, another operation): it then leaves no request
    if (!SaveManagerBusy()) return false;
    return !folderOut || ReadGameString(reinterpret_cast<uint8_t*>(sm) + off::SM_location, *folderOut);
}

bool RequestLoad(const std::string& name) {
    void* sm = SaveManagerInstance();
    GameString gs;
    if (!sm || !MakeGameString(name, gs) || SaveManagerBusy()) return false;
    return CallStr(FnAddr(FnSaveManagerLoad), sm, gs.raw);
}

namespace {
std::unordered_map<std::string, void*> g_gameDataBySid;   // built once per world
bool g_gameDataBuilt = false;

using FnCreateChar = void* (*)(void* factory, void* faction, const float* pos, void* owner, void* data, void* home, float age);
void* CallCreateChar(void* fn, void* factory, void* faction, const float* pos, void* data, float age, unsigned long* fault) {
    __try {
        return reinterpret_cast<FnCreateChar>(fn)(factory, faction, pos, nullptr, data, nullptr, age);
    } __except (*fault = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
using FnDestroy = bool (*)(void* world, void* obj, bool justUnloaded, const char* info);
bool CallDestroy(void* fn, void* world, void* obj) {
    __try {
        return reinterpret_cast<FnDestroy>(fn)(world, obj, false, "KenshiCoop");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
using VirtFloatRet = float (*)(void* self);
bool CallFloatRet(void* fn, void* self, float& out) {
    __try {
        out = reinterpret_cast<VirtFloatRet>(fn)(self);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool GameDataSid(const void* gd, std::string& out) {
    return gd && ReadGameString(reinterpret_cast<const uint8_t*>(gd) + off::GD_stringID, out) && !out.empty();
}

void BuildGameDataIndex() {
    g_gameDataBuilt = true;
    g_gameDataBySid.clear();
    GameWorld* w = World();
    if (!w) return;
    const auto* map = reinterpret_cast<const uint8_t*>(w) + off::GW_gamedataBySid;
    uint64_t size = 0, bucketCount = 0;
    void** buckets = nullptr;
    if (!Rd(map, off::US_size, size) || size == 0 || size > 2000000) return;
    if (!Rd(map, off::US_bucketCount, bucketCount) || !Rd(map, off::US_buckets, buckets) || !buckets) return;
    void* node = nullptr;
    if (!Rd(buckets, bucketCount * sizeof(void*), node)) return;
    size_t bad = 0;
    std::string key, sid;
    for (uint64_t i = 0; node && i < size; ++i) {
        void* gd = nullptr;
        if (ReadGameString(reinterpret_cast<uint8_t*>(node) + off::MapNode_key, key) && Rd(node, off::MapNode_mapped, gd) && gd) {
            // the GameData must agree with its key: a cheap layout self-check
            if (GameDataSid(gd, sid) && sid == key) g_gameDataBySid.emplace(key, gd);
            else ++bad;
        }
        if (!Rd(node, off::USNode_next, node)) break;
    }
    if (bad > g_gameDataBySid.size() / 10) g_gameDataBySid.clear();   // layout not as expected: refuse to use it
}

void* FindGameData(const std::string& sid) {
    if (!g_gameDataBuilt) BuildGameDataIndex();
    auto it = g_gameDataBySid.find(sid);
    return it == g_gameDataBySid.end() ? nullptr : it->second;
}

void* FindFaction(const std::string& sid) {
    GameWorld* w = World();
    void* mgr = nullptr;
    if (!w || !Rd(w, off::GW_factionMgr, mgr) || !mgr) return nullptr;
    uint32_t count = 0;
    void** data = nullptr;
    if (!Rd(mgr, off::LK_count, count) || !Rd(mgr, off::LK_data, data) || !data || count > 10000) return nullptr;
    std::string s;
    for (uint32_t i = 0; i < count; ++i) {
        void* f = nullptr;
        void* gd = nullptr;
        if (Rd(data, i * sizeof(void*), f) && f && Rd(f, off::FAC_data, gd) && GameDataSid(gd, s) && s == sid) return f;
    }
    return nullptr;
}
} // namespace

size_t GameDataIndexSize() { return g_gameDataBySid.size(); }

void ResetLookupCaches() {
    g_gameDataBuilt = false;
    g_gameDataBySid.clear();
}

bool ReadSpawnSource(Character* c, kc::SpawnInfo& out) {
    if (!IsCharacter(c)) return false;
    void* gd = nullptr;
    void* faction = nullptr;
    void* fgd = nullptr;
    if (!Rd(c, off::RO_data, gd) || !GameDataSid(gd, out.templateSid)) return false;
    if (!Rd(c, off::RO_owner, faction) || !faction || !Rd(faction, off::FAC_data, fgd) || !GameDataSid(fgd, out.factionSid)) return false;
    if (!ReadGameString(reinterpret_cast<uint8_t*>(c) + off::RO_name, out.name)) out.name.clear();
    out.age = 0;
    if (void* fn = VSlot(c, slot::CH_getAge)) CallFloatRet(fn, c, out.age);   // the age (vt 0x398), not the scale (0x390)
    if (!std::isfinite(out.age)) out.age = 0;
    return out.templateSid.size() <= kc::kMaxSidLen && out.factionSid.size() <= kc::kMaxSidLen;
}

Character* CreateCharacter(const kc::SpawnInfo& info, const kc::Vec3& pos, std::string* err) {
    GameWorld* w = World();
    void* factory = nullptr;
    if (!w || !Rd(w, off::GW_factory, factory) || !factory) { if (err) *err = "no factory"; return nullptr; }
    void* gd = FindGameData(info.templateSid);
    if (!gd) { if (err) *err = "unknown template " + info.templateSid; return nullptr; }
    void* faction = FindFaction(info.factionSid);
    if (!faction) { if (err) *err = "unknown faction " + info.factionSid; return nullptr; }
    const float p[3] = {pos.x, pos.y, pos.z};
    unsigned long fault = 0;
    // A "unique" template (0.3.2): createRandomCharacter (0x5836E0) reads the template's bool
    // "unique" and, when the world's unique registry already has it, takes the template's
    // "unique replacement spawn" list instead, and returns null when that list is empty. Recruits
    // of Dialogue.mod ('hire engineer wall man', 'Sword for hire ex-slave') and named characters
    // ('Cat', 'Ruka') are unique, and the client's world loaded from the host's save has them
    // registered: 'factory did not return a character (template type 1 ...)', 11 October. A copy of
    // the host's character is not a second one of the world's own: the flag is cleared for the call
    // only (game thread, the same GameData value the factory reads), then put back.
    uint8_t* unique = nullptr;
    ForEachNode(gd, GDM_bool, [&](const std::string& k, const uint8_t* v) { if (!unique && k == "unique") unique = const_cast<uint8_t*>(v); });
    uint8_t wasUnique = 0;
    if (unique && Rd(unique, 0, wasUnique) && wasUnique) Wr(unique, 0, uint8_t(0));
    else unique = nullptr;
    void* obj = CallCreateChar(FnAddr(FnCreateRandomCharacter), factory, faction, p, gd, info.age, &fault);
    if (unique) Wr(unique, 0, wasUnique);
    if (fault && err) {
        // the factory faulted part way: a character it had begun may stay in the game's update lists
        // half set up (Character::update on one whose CharStats has no MedicalSystem yet crashes at
        // kenshi_x64+0x883B78); the caller stops recreating this template
        char buf[160];
        snprintf(buf, sizeof buf, "exception %08lx inside the game's character factory", fault);
        *err = buf;
        return nullptr;
    }
    if (!IsCharacter(obj)) {
        if (err) {
            int type = -1;
            Rd(gd, off::GD_type, type);
            std::string name;
            ReadGameString(reinterpret_cast<const uint8_t*>(gd) + off::GD_name, name);
            char buf[160];
            snprintf(buf, sizeof buf, "factory did not return a character (template type %d '%.60s', got %p vt+%llx)", type, name.c_str(), obj,
                     obj ? static_cast<unsigned long long>(Vtable(obj) - Addr(0)) : 0ull);
            *err = buf;
        }
        return nullptr;
    }
    // Same name as on the host when it fits an inline string (the game never frees it).
    GameString gs;
    if (!info.name.empty() && MakeGameString(info.name, gs))
        if (void* fn = VSlot(obj, slot::RO_setName)) CallStr(fn, obj, gs.raw);
    return static_cast<Character*>(obj);
}

namespace {
using FnRecruitSig = bool (*)(void* pi, void* c, bool editor);
bool CallRecruit(void* fn, void* pi, void* c) {
    __try {
        reinterpret_cast<FnRecruitSig>(fn)(pi, c, false);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
} // namespace

std::string ClassRvas(const Character* c) {
    void* m = nullptr;
    Rd(c, off::CH_movement, m);
    char buf[64];
    snprintf(buf, sizeof buf, "%llx/%llx", static_cast<unsigned long long>(Vtable(c) - g_base),
             static_cast<unsigned long long>(m ? Vtable(m) - g_base : 0));
    return buf;
}

namespace {
using FnAddTaskNearestSig = void (*)(void* pi, void* building, int task, void* subject, bool shift, const float* loc, bool noAnimals);
bool CallAddTaskNearestRaw(void* fn, void* pi, int task, void* subject, const float* loc) {
    __try {
        reinterpret_cast<FnAddTaskNearestSig>(fn)(pi, nullptr, task, subject, false, loc, false);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
} // namespace

bool CallAddTaskNearestObject(int task, void* subject, const kc::Vec3& at) {
    PlayerInterface* pi = Player();
    if (!pi || !subject) return false;
    const float loc[3] = {at.x, at.y, at.z};
    return CallAddTaskNearestRaw(FnAddr(FnAddTaskNearest), pi, task, subject, loc);
}

void* FurnitureParent(void* furniture) {
    if (!furniture || IsCharacter(furniture)) return nullptr;
    std::string sid;
    // Building::isFurnitureOf at +0x238: a pointer, or a hand to resolve
    void* parent = nullptr;
    if (Rd(furniture, 0x238, parent) && parent && parent != furniture && ObjectTemplate(parent, sid)) return parent;
    kc::Handle h;
    if (ReadHandle(reinterpret_cast<uint8_t*>(furniture) + 0x238, h) && h.valid()) {
        void* p = ResolveItem(h);
        if (p && p != furniture && ObjectTemplate(p, sid)) return p;
    }
    return nullptr;
}

namespace {
using FnNewTaskSig = void (*)(void* pi, int task, const void* targetHand, void* building, const float* clickPos, bool addDontClear);
bool NewTaskSeh(void* fn, void* pi, int task, const void* hand, void* building, const float* loc) {
    __try { reinterpret_cast<FnNewTaskSig>(fn)(pi, task, hand, building, loc, false); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

bool CallNewPlayerTaskOn(int task, void* subject, const kc::Vec3& at, void* building) {
    PlayerInterface* pi = Player();
    kc::Handle h;
    if (!pi || !ObjectHandle(subject, h)) return false;
    alignas(8) uint8_t hand[off::HandSize];
    MakeHand(h, hand);
    const float loc[3] = {at.x, at.y, at.z};
    return NewTaskSeh(FnAddr(FnNewPlayerTaskSelected), pi, task, hand, building, loc);
}

bool ReadInSomething(Character* c, int& v) {
    return IsCharacter(c) && Rd(c, 0x2F8, v);
}

bool CallAddTaskNearest(int task, Character* subject) {
    kc::Vec3 p;
    PlayerInterface* pi = Player();
    if (!pi || !GetPosition(subject, p)) return false;
    const float loc[3] = {p.x, p.y, p.z};
    return CallAddTaskNearestRaw(FnAddr(FnAddTaskNearest), pi, task, subject, loc);
}

bool CharacterName(const Character* c, std::string& out) {
    return IsCharacter(c) && ReadGameString(reinterpret_cast<const uint8_t*>(c) + off::RO_name, out);
}

Character* CreateRecruit(Character* model, const std::string& name, const kc::Vec3& pos, std::string* err) {
    kc::SpawnInfo info;
    if (!ReadSpawnSource(model, info)) { if (err) *err = "cannot read the squad's character template"; return nullptr; }
    info.name = name.substr(0, 15);
    Character* c = CreateCharacter(info, pos, err);
    if (!c) return nullptr;
    PlayerInterface* pi = Player();
    if (!pi || !CallRecruit(FnAddr(FnRecruit), pi, c)) { if (err) *err = "recruit() failed"; return nullptr; }
    return c;
}

bool RecruitCharacter(Character* c) {
    PlayerInterface* pi = Player();
    return pi && IsCharacter(c) && CallRecruit(FnAddr(FnRecruit), pi, c);
}

namespace {
void* CombatOf(const Character* c) {
    void* body = nullptr;
    void* combat = nullptr;
    if (!IsCharacter(c) || !Rd(c, off::CH_body, body) || !body || !Rd(body, off::BODY_combat, combat) || !combat) return nullptr;
    const uintptr_t vt = Vtable(combat);
    return (vt == Addr(rva::VtCombatClass) || vt == Addr(rva::VtCombatClassAI)) ? combat : nullptr;
}
using FnInitCombat = bool (*)(void* self, const void* hand, int end, bool focused);
bool CallInitCombat(void* fn, void* self, const void* hand, int end) {
    __try {
        reinterpret_cast<FnInitCombat>(fn)(self, hand, end, true);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
} // namespace

bool ReadCombat(Character* c, kc::Handle& target) {
    void* combat = CombatOf(c);
    bool active = false;
    if (!combat || !Rd(combat, off::CC_active, active) || !active) return false;
    return ReadHandle(reinterpret_cast<uint8_t*>(combat) + off::CC_target, target) && target.valid();
}

bool StartCombat(Character* c, const kc::Handle& target) {
    void* combat = CombatOf(c);
    if (!combat || !target.valid()) return false;
    alignas(8) uint8_t raw[off::HandSize] = {};
    const uintptr_t vt = Addr(rva::VtHand);
    std::memcpy(raw, &vt, 8);
    std::memcpy(raw + off::H_type, &target.type, 4);
    std::memcpy(raw + off::H_container, &target.container, 4);
    std::memcpy(raw + off::H_containerSerial, &target.containerSerial, 4);
    std::memcpy(raw + off::H_index, &target.index, 4);
    std::memcpy(raw + off::H_serial, &target.serial, 4);
    void* fn = VSlot(combat, slot::CC_initCombatMode);
    return fn && CallInitCombat(fn, combat, raw, 0);
}

bool EndCombat(Character* c) {
    return CombatOf(c) && CallVoid(FnAddr(FnEndCombatMode), c);
}

namespace {
using FnBoolInt = void (*)(void* self, bool b, int i);
bool CallBoolInt(void* fn, void* self, bool b, int i) {
    __try {
        reinterpret_cast<FnBoolInt>(fn)(self, b, i);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
using FnInt = void (*)(void* self, int i);
bool CallInt(void* fn, void* self, int i) {
    __try {
        reinterpret_cast<FnInt>(fn)(self, i);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
constexpr int kRagdollWhole = 1;
constexpr int kProneNormal = 0;
} // namespace

namespace {
// WeatherRegion
constexpr uintptr_t WR_biomeGroup = 0x0, WR_seasonsBegin = 0x8, WR_seasonsEnd = 0x10, WR_instance = 0x30, WR_season = 0x38,
                    WR_seasonIndex = 0x40, WR_seasonEnd = 0x44, WR_effectsDirty = 0x69, WR_newWeather = 0xB1;
constexpr uintptr_t ABG_data = 0x10;                                   // AreaBiomeGroup: GameData*
constexpr uintptr_t SEASON_data = 0x40, SEASON_weatherCount = 0x10, SEASON_weathers = 0x18;
constexpr uintptr_t WEATHER_data = 0x8;
// WeatherInstance
constexpr uintptr_t WI_weather = 0x8, WI_effectStrength = 0x10, WI_strength = 0x14, WI_windSpeed = 0x18, WI_windDir = 0x1C,
                    WI_buEnded = 0x28, WI_buStart = 0x2C, WI_buEnd = 0x30, WI_buSpeedStart = 0x34, WI_buSpeedEnd = 0x38,
                    WI_buAngleStart = 0x3C, WI_buAngleEnd = 0x40, WI_start = 0x44, WI_end = 0x48, WI_updWind = 0x4C, WI_time = 0x50;

bool SidAt(const void* obj, uintptr_t gdOffset, std::string& out) {
    void* gd = nullptr;
    return obj && Rd(obj, gdOffset, gd) && GameDataSid(gd, out);
}

using FnPtrArg = void (*)(void* self, void* arg);
bool CallPtrArg(void* fn, void* self, void* arg) {
    __try {
        reinterpret_cast<FnPtrArg>(fn)(self, arg);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
} // namespace

bool ReadRegionWeather(void* region, kc::RegionWeather& w) {
    void* biome = nullptr;
    void* season = nullptr;
    void* inst = nullptr;
    void* weather = nullptr;
    if (!region || !Rd(region, WR_biomeGroup, biome) || !SidAt(biome, ABG_data, w.regionSid)) return false;
    if (!Rd(region, WR_season, season) || !SidAt(season, SEASON_data, w.seasonSid)) return false;
    if (!Rd(region, WR_instance, inst) || !inst || !Rd(inst, WI_weather, weather) || !SidAt(weather, WEATHER_data, w.weatherSid)) return false;
    float dir[3];
    uint8_t ended = 0;
    bool ok = Rd(region, WR_seasonEnd, w.seasonEnd) && Rd(inst, WI_effectStrength, w.effectStrength) && Rd(inst, WI_strength, w.strength) &&
              Rd(inst, WI_windSpeed, w.windSpeed) && Rd(inst, WI_windDir, dir) && Rd(inst, WI_buEnded, ended) &&
              Rd(inst, WI_buStart, w.windBuildUpStart) && Rd(inst, WI_buEnd, w.windBuildUpEnd) && Rd(inst, WI_buSpeedStart, w.windBuildUpSpeedStart) &&
              Rd(inst, WI_buSpeedEnd, w.windBuildUpSpeedEnd) && Rd(inst, WI_buAngleStart, w.windBuildUpAngleStart) &&
              Rd(inst, WI_buAngleEnd, w.windBuildUpAngleEnd) && Rd(inst, WI_start, w.startMinutes) && Rd(inst, WI_end, w.endMinutes) &&
              Rd(inst, WI_updWind, w.updateWindMinutes) && Rd(inst, WI_time, w.time);
    w.windDir = {dir[0], dir[1], dir[2]};
    w.windBuildUpEnded = ended != 0;
    const float fl[] = {w.effectStrength, w.strength, w.windSpeed, dir[0], dir[1], dir[2], w.windBuildUpSpeedStart, w.windBuildUpSpeedEnd,
                        w.windBuildUpAngleStart, w.windBuildUpAngleEnd, w.time};
    for (float f : fl) ok = ok && std::isfinite(f);
    return ok;
}

bool WriteRegionWeather(void* region, const kc::RegionWeather& w) {
    void* inst = nullptr;
    void* curSeason = nullptr;
    void** seasonsBegin = nullptr;
    void** seasonsEnd = nullptr;
    if (!region || !Rd(region, WR_instance, inst) || !inst || !Rd(region, WR_seasonsBegin, seasonsBegin) || !Rd(region, WR_seasonsEnd, seasonsEnd))
        return false;
    // season: find it by id among the region's seasons
    std::string sid;
    if (!Rd(region, WR_season, curSeason) || !SidAt(curSeason, SEASON_data, sid) || sid != w.seasonSid) {
        const size_t n = size_t(seasonsEnd - seasonsBegin);
        if (n > 64) return false;
        bool found = false;
        for (size_t i = 0; i < n && !found; ++i) {
            void* s = nullptr;
            if (Rd(seasonsBegin, i * sizeof(void*), s) && SidAt(s, SEASON_data, sid) && sid == w.seasonSid) {
                Wr(region, WR_season, s);
                Wr(region, WR_seasonIndex, int32_t(i));
                curSeason = s;
                found = true;
            }
        }
        if (!found) return false;
    }
    Wr(region, WR_seasonEnd, w.seasonEnd);
    // weather type: find it in the season's list; switching it goes through the game's own setup
    void* curWeather = nullptr;
    if (!Rd(inst, WI_weather, curWeather) || !SidAt(curWeather, WEATHER_data, sid) || sid != w.weatherSid) {
        uint32_t count = 0;
        void** list = nullptr;
        if (!Rd(curSeason, SEASON_weatherCount, count) || !Rd(curSeason, SEASON_weathers, list) || !list || count > 256) return false;
        void* target = nullptr;
        for (uint32_t i = 0; i < count && !target; ++i) {
            void* wt = nullptr;
            if (Rd(list, i * sizeof(void*), wt) && SidAt(wt, WEATHER_data, sid) && sid == w.weatherSid) target = wt;
        }
        if (!target || !CallPtrArg(FnAddr(FnInstanceSetupWeather), inst, target)) return false;
        const uint8_t one = 1;
        Wr(region, WR_newWeather, one);     // the main-thread update replays the weather change effects
        Wr(region, WR_effectsDirty, one);
    }
    const float dir[3] = {w.windDir.x, w.windDir.y, w.windDir.z};
    const uint8_t ended = w.windBuildUpEnded ? 1 : 0;
    Wr(inst, WI_effectStrength, w.effectStrength); Wr(inst, WI_strength, w.strength); Wr(inst, WI_windSpeed, w.windSpeed);
    Wr(inst, WI_windDir, dir); Wr(inst, WI_buEnded, ended); Wr(inst, WI_buStart, w.windBuildUpStart); Wr(inst, WI_buEnd, w.windBuildUpEnd);
    Wr(inst, WI_buSpeedStart, w.windBuildUpSpeedStart); Wr(inst, WI_buSpeedEnd, w.windBuildUpSpeedEnd);
    Wr(inst, WI_buAngleStart, w.windBuildUpAngleStart); Wr(inst, WI_buAngleEnd, w.windBuildUpAngleEnd);
    Wr(inst, WI_start, w.startMinutes); Wr(inst, WI_end, w.endMinutes); Wr(inst, WI_updWind, w.updateWindMinutes); Wr(inst, WI_time, w.time);
    return true;
}

namespace {
constexpr uintptr_t CH_inventory = 0x2E8;           // Inventory*
constexpr uintptr_t INV_allItems = 0x10;            // lektor<Item*>
constexpr uintptr_t IT_manufacturer = 0xC0, IT_material = 0xC8, IT_pos = 0xDC, IT_section = 0xE8, IT_charges = 0x118,
                    IT_quality = 0x11C, IT_equipped = 0x129, IT_quantity = 0x12C;
using FnGetInv = void* (*)(const void*);
void* VirtualInventorySeh(void* fn, const void* obj) {
    __try { return reinterpret_cast<FnGetInv>(fn)(obj); } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
// A character's inventory, or a building's (containers: getInventory, vtable +0x160).
void* InventoryOf(const void* obj) {
    void* inv = nullptr;
    if (!obj) return nullptr;
    if (IsCharacter(obj)) return Rd(obj, CH_inventory, inv) ? inv : nullptr;
    void* fn = VSlot(obj, 0x160);
    return fn ? VirtualInventorySeh(fn, obj) : nullptr;
}
} // namespace

namespace {
constexpr uintptr_t INV_sections = 0x28;            // boost::unordered_map<std::string, InventorySection*>
constexpr uintptr_t SEC_width = 0x30, SEC_height = 0x34, SEC_enabled = 0xD0;
constexpr uintptr_t IT_inInventory = 0xD8, IT_width = 0x130, IT_height = 0x134;
constexpr uintptr_t ITEM_getLevel = 0x2B8;           // InventoryItemBase vtable: int getLevel() const
constexpr uintptr_t INVV_addItem = 0x10, INVV_removeDontDestroy = 0x28, INVV_removeAutoDestroy = 0x30, INVV_drop = 0x38;
constexpr uintptr_t SECV_addAt = 0x18;               // InventorySection: void _addItem(Item*, int x, int y)

using FnAddItem = bool (*)(void* inv, void* item, int qty, bool dropOnFail, bool destroyOnFail);
using FnRemoveReturns = void* (*)(void* inv, void* item, int qty, bool returnCopyIfSomeLeft);
using FnRemoveDestroy = bool (*)(void* inv, void* item, int qty);
using FnItemInt = int (*)(void* item);
using FnSecAddAt = void (*)(void* sec, void* item, int x, int y);
using FnCreateItemSig = void* (*)(void* factory, void* gd, const void* hand, void* company, void* material, int level, void* uniform);

bool CallAddItem(void* fn, void* inv, void* item, int qty) {
    __try { return reinterpret_cast<FnAddItem>(fn)(inv, item, qty, false, true); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void* CallRemoveReturns(void* fn, void* inv, void* item, int qty) {
    __try { return reinterpret_cast<FnRemoveReturns>(fn)(inv, item, qty, true); } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
bool CallRemoveDestroy(void* fn, void* inv, void* item, int qty) {
    __try { return reinterpret_cast<FnRemoveDestroy>(fn)(inv, item, qty); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool CallItemInt(void* fn, void* item, int& out) {
    __try { out = reinterpret_cast<FnItemInt>(fn)(item); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool CallSecAddAt(void* fn, void* sec, void* item, int x, int y) {
    __try { reinterpret_cast<FnSecAddAt>(fn)(sec, item, x, y); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void* CallCreateItem(void* fn, void* factory, void* gd, const void* hand, void* company, void* material, int level) {
    __try { return reinterpret_cast<FnCreateItemSig>(fn)(factory, gd, hand, company, material, level, nullptr); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}

constexpr uintptr_t INV_sectionList = 0x68;         // lektor<InventorySection*> sectionsInSearchOrder
constexpr uintptr_t SEC_items = 0x40;               // std::vector<SectionItem>: first, last, end
constexpr size_t kSectionItemSize = 0x10;           // SectionItem { Item*; u16 x, y, w, h; }

void ReadPointerLektor(const uint8_t* lk, std::vector<void*>& out, uint32_t max) {
    uint32_t count = 0;
    void** data = nullptr;
    if (!Rd(lk, off::LK_count, count) || count > max || !count || !Rd(lk, off::LK_data, data) || !data) return;
    for (uint32_t i = 0; i < count; ++i) {
        void* p = nullptr;
        if (Rd(data, i * sizeof(void*), p) && p) out.push_back(p);
    }
}

// Every item a character carries: the free inventory list does not hold what is worn or wielded,
// that only lives in its equipment section.
std::vector<void*> InventoryItems(void* inv) {
    std::vector<void*> out;
    ReadPointerLektor(reinterpret_cast<const uint8_t*>(inv) + INV_allItems, out, kc::kMaxItemsPerInventory);
    std::vector<void*> sections;
    ReadPointerLektor(reinterpret_cast<const uint8_t*>(inv) + INV_sectionList, sections, 64);
    for (void* sec : sections) {
        uintptr_t first = 0, last = 0;
        if (!Rd(sec, SEC_items, first) || !Rd(sec, SEC_items + 8, last) || last < first || (last - first) % kSectionItemSize ||
            (last - first) / kSectionItemSize > kc::kMaxItemsPerInventory)
            continue;
        for (uintptr_t p = first; p < last; p += kSectionItemSize) {
            void* it = nullptr;
            if (Rd(reinterpret_cast<const void*>(p), 0, it) && it && std::find(out.begin(), out.end(), it) == out.end()) out.push_back(it);
        }
        if (out.size() > kc::kMaxItemsPerInventory) break;
    }
    return out;
}

bool ReadItemState(void* it, kc::ItemState& s) {
    void* gd = nullptr;
    if (!Rd(it, off::RO_data, gd) || !GameDataSid(gd, s.templateSid)) return false;
    void* mat = nullptr;
    void* man = nullptr;
    if (Rd(it, IT_material, mat) && mat) GameDataSid(mat, s.materialSid);
    if (Rd(it, IT_manufacturer, man) && man) GameDataSid(man, s.manufacturerSid);
    ReadGameString(reinterpret_cast<uint8_t*>(it) + IT_section, s.section);
    int32_t pos[2] = {0, 0};
    uint8_t eq = 0;
    Rd(it, IT_pos, pos);
    Rd(it, IT_equipped, eq);
    Rd(it, IT_quantity, s.quantity);
    Rd(it, IT_quality, s.quality);
    Rd(it, IT_charges, s.charges);
    s.x = int16_t(pos[0]);
    s.y = int16_t(pos[1]);
    s.equipped = eq != 0;
    if (void* fn = VSlot(it, ITEM_getLevel)) CallItemInt(fn, it, s.level);
    if (!std::isfinite(s.quality)) s.quality = 0;
    if (!std::isfinite(s.charges)) s.charges = 0;
    return s.templateSid.size() <= kc::kMaxSidLen;
}

void* FindSection(void* inv, const std::string& name) {
    const auto* map = reinterpret_cast<const uint8_t*>(inv) + INV_sections;
    uint64_t size = 0, bucketCount = 0;
    void** buckets = nullptr;
    if (!Rd(map, off::US_size, size) || size == 0 || size > 256) return nullptr;
    if (!Rd(map, off::US_bucketCount, bucketCount) || !Rd(map, off::US_buckets, buckets) || !buckets) return nullptr;
    void* node = nullptr;
    if (!Rd(buckets, bucketCount * sizeof(void*), node)) return nullptr;
    std::string key;
    for (uint64_t i = 0; node && i < size; ++i) {
        void* sec = nullptr;
        if (ReadGameString(reinterpret_cast<uint8_t*>(node) + off::MapNode_key, key) && key == name && Rd(node, off::MapNode_mapped, sec)) return sec;
        if (!Rd(node, off::USNode_next, node)) break;
    }
    return nullptr;
}

// Put an item where a save load would: the named section at (x, y) when it fits, else anywhere.
using FnCanGo = bool (*)(void* sec, void* item, int x, int y);
using FnValidPos = bool (*)(void* sec, void* item, int* x, int* y);
bool CallSectionTakes(void* sec, void* item, int x, int y) {
    __try { return reinterpret_cast<FnCanGo>(FnAddr(FnSectionCanItemGoHere))(sec, item, x, y); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
// The section takes this item there (type, size) and no item it holds overlaps those cells.
bool CallSectionCanGo(void* sec, void* item, int x, int y) {
    if (x < 0 || y < 0 || !CallSectionTakes(sec, item, x, y)) return false;
    int iw = 1, ih = 1;
    Rd(item, IT_width, iw);
    Rd(item, IT_height, ih);
    uintptr_t first = 0, last = 0;
    if (!Rd(sec, SEC_items, first) || !Rd(sec, SEC_items + 8, last) || last < first || (last - first) % kSectionItemSize) return false;
    for (uintptr_t p = first; p < last; p += kSectionItemSize) {
        uint16_t box[4] = {0, 0, 1, 1};   // x, y, w, h
        void* other = nullptr;
        if (!Rd(reinterpret_cast<const void*>(p), 0, other) || other == item || !Rd(reinterpret_cast<const void*>(p), 8, box)) continue;
        if (x < box[0] + box[2] && box[0] < x + iw && y < box[1] + box[3] && box[1] < y + ih) return false;
    }
    return true;
}
bool CallSectionValidPos(void* sec, void* item, int& x, int& y) {
    __try { return reinterpret_cast<FnValidPos>(FnAddr(FnSectionValidPosition))(sec, item, &x, &y); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// gameAddFallback: when the section has no free cell, let the game's Inventory::addItem find a place.
// Never for an item that must survive a failure: addItem may destroy what it cannot store.
// hostLayout: the item is where the host's game has it (a client rebuilding an inventory): a section
// our game holds disabled takes it all the same. canItemGoHere refuses anything in a disabled
// section (InventorySection +0xD0, its first test), so worn boots and shirts of NPC stand-ins went
// into the bag on clients (stress4: "aucun inventaire different", 1:44:... with 2306 boots at
// main 2,0 and 2214 shirt at main 0,2 where the host has them worn). A player's own move (the host
// replaying it) still obeys the section: hostLayout false.
bool PlaceItem(void* inv, void* item, const std::string& section, int x, int y, int qty, bool gameAddFallback = true,
               bool hostLayout = false) {
    if (void* sec = FindSection(inv, section)) {
        int w = 0, h = 0, iw = 1, ih = 1;
        uint8_t enabled = 1;
        Rd(sec, SEC_width, w); Rd(sec, SEC_height, h); Rd(item, IT_width, iw); Rd(item, IT_height, ih); Rd(sec, SEC_enabled, enabled);
        const uint8_t one = 1;
        // enabled for the checks too, put back right after. 0.3.5 (lot 4, point 3): never "shirt" nor "head":
        // the game disables those for a race that cannot wear them (RaceData +0x7F / +0x7E) and Character
        // vt 0x410 (0x6218F0) destroys whatever lies in them ("clearAllItems") the next time it runs.
        const bool unlock = !enabled && hostLayout && section != "shirt" && section != "head";
        auto canGo = [&](int px, int py) {
            if (unlock) Wr(sec, SEC_enabled, one);
            const bool ok = CallSectionCanGo(sec, item, px, py);
            if (unlock) Wr(sec, SEC_enabled, enabled);
            return ok;
        };
        auto tryAt = [&](int px, int py) {
            if (px < 0 || py < 0 || px + iw > w || py + ih > h) return false;
            if (!enabled) Wr(sec, SEC_enabled, one);
            CallSecAddAt(VSlot(sec, SECV_addAt), sec, item, px, py);
            if (!enabled) Wr(sec, SEC_enabled, enabled);
            uint8_t inside = 0;
            return Rd(item, IT_inInventory, inside) && inside != 0;
        };
        if (canGo(x, y) && tryAt(x, y)) return true;
        // somewhere free in that section (the game's own "add" would equip a weapon or armour back
        // into a free slot: dragging a worn item into the bag would then snap it back on)
        for (int py = 0; py + ih <= h && py < 64; ++py)
            for (int px = 0; px + iw <= w && px < 64; ++px)
                if (canGo(px, py) && tryAt(px, py)) return true;
    }
    return gameAddFallback && CallAddItem(VSlot(inv, INVV_addItem), inv, item, qty);
}

// Whether PlaceItem(inv, item, section, x, y, qty, false) would find a cell, without touching anything:
// a move checks this before taking the item out of its place. Putting it back after a failed move
// left an item held by nobody, and the host's next frame read it (kenshi_x64+0x6d1c7, +0x1F8 of a
// null owner): a stove refusing water in the 0.3.2 workstations test, twice.
bool FitsIn(void* inv, void* item, const std::string& section, int x, int y) {
    void* sec = FindSection(inv, section);
    if (!sec) return false;
    int w = 0, h = 0, iw = 1, ih = 1;
    Rd(sec, SEC_width, w); Rd(sec, SEC_height, h); Rd(item, IT_width, iw); Rd(item, IT_height, ih);
    if (CallSectionCanGo(sec, item, x, y)) return true;
    for (int py = 0; py + ih <= h && py < 64; ++py)
        for (int px = 0; px + iw <= w && px < 64; ++px)
            if (CallSectionCanGo(sec, item, px, py)) return true;
    return false;
}

constexpr int kItemTypeWeapon = 2;   // itemType::WEAPON

void* CreateItemFromState(const kc::ItemState& s, std::string* why = nullptr) {
    GameWorld* w = World();
    void* factory = nullptr;
    void* gd = FindGameData(s.templateSid);
    if (!gd) { if (why) *why = "unknown item " + s.templateSid; return nullptr; }
    if (!w || !Rd(w, off::GW_factory, factory) || !factory) { if (why) *why = "no factory"; return nullptr; }
    void* company = s.manufacturerSid.empty() ? nullptr : FindGameData(s.manufacturerSid);
    void* material = s.materialSid.empty() ? nullptr : FindGameData(s.materialSid);
    alignas(8) uint8_t nullHand[off::HandSize] = {};
    const uintptr_t vt = Addr(rva::VtHand);
    const uint32_t nullType = 0xB;   // what the game itself passes for "no handle yet"
    std::memcpy(nullHand, &vt, 8);
    std::memcpy(nullHand + off::H_type, &nullType, 4);
    // Weapons are made from their manufacturer: createItem(company, hand, weapon type, material, ...),
    // exactly how Character::generateWeapon calls it (their level follows from the material).
    int type = -1;
    Rd(gd, off::GD_type, type);
    void* item = nullptr;
    if (type == kItemTypeWeapon) {
        if (!company) { if (why) *why = "weapon " + s.templateSid + " without its manufacturer"; return nullptr; }
        item = CallCreateItem(FnAddr(FnCreateItem), factory, company, nullHand, gd, material, s.level);
    } else {
        item = CallCreateItem(FnAddr(FnCreateItem), factory, gd, nullHand, company, material, s.level);
    }
    if (item) Wr(item, IT_quantity, s.quantity);
    else if (why) {
        *why = "factory refused " + s.templateSid + " (type " + std::to_string(type) + ", company '" + s.manufacturerSid + "' " +
               (company ? "found" : "missing") + ", material '" + s.materialSid + "' " + (material ? "found" : "missing") + ")";
    }
    return item;
}
} // namespace

// The name of an inventory's first section (a backpack's own section: tests put things there).
std::string FirstSectionName(void* holder) {
    void* inv = InventoryOf(holder);
    if (!inv) return {};
    const auto* map = reinterpret_cast<const uint8_t*>(inv) + INV_sections;
    uint64_t size = 0, bucketCount = 0;
    void** buckets = nullptr;
    if (!Rd(map, off::US_size, size) || size == 0 || size > 256) return {};
    if (!Rd(map, off::US_bucketCount, bucketCount) || !Rd(map, off::US_buckets, buckets) || !buckets) return {};
    void* node = nullptr;
    std::string key;
    if (!Rd(buckets, bucketCount * sizeof(void*), node) || !node || !ReadGameString(reinterpret_cast<uint8_t*>(node) + off::MapNode_key, key)) return {};
    return key;
}

std::vector<std::string> SectionNames(void* holder) {
    std::vector<std::string> out;
    void* inv = InventoryOf(holder);
    if (!inv) return out;
    const auto* map = reinterpret_cast<const uint8_t*>(inv) + INV_sections;
    uint64_t size = 0, bucketCount = 0;
    void** buckets = nullptr;
    if (!Rd(map, off::US_size, size) || size == 0 || size > 256) return out;
    if (!Rd(map, off::US_bucketCount, bucketCount) || !Rd(map, off::US_buckets, buckets) || !buckets) return out;
    void* node = nullptr;
    if (!Rd(buckets, bucketCount * sizeof(void*), node)) return out;
    std::string key;
    for (uint64_t i = 0; node && i < size; ++i) {
        if (ReadGameString(reinterpret_cast<uint8_t*>(node) + off::MapNode_key, key) && std::find(out.begin(), out.end(), key) == out.end()) out.push_back(key);
        if (!Rd(node, off::USNode_next, node)) break;
    }
    return out;
}


namespace {
struct Stack { void* item = nullptr; int qty = 0; };
void ItemPlace(void* it, std::string& sec, int& x, int& y) {
    int32_t pos[2] = {0, 0};
    Rd(it, IT_pos, pos);
    ReadGameString(reinterpret_cast<uint8_t*>(it) + IT_section, sec);
    x = pos[0];
    y = pos[1];
}
bool ItemKind(void* it, kc::ItemState& s) {
    void* gd = nullptr;
    if (!Rd(it, off::RO_data, gd) || !GameDataSid(gd, s.templateSid)) return false;
    void* mat = nullptr;
    void* man = nullptr;
    if (Rd(it, IT_material, mat) && mat) GameDataSid(mat, s.materialSid);
    if (Rd(it, IT_manufacturer, man) && man) GameDataSid(man, s.manufacturerSid);
    if (void* fn = VSlot(it, ITEM_getLevel)) CallItemInt(fn, it, s.level);
    return true;
}
// the stack the client moved: same kind, at least that many, preferably at the same place
Stack FindStack(void* inv, const kc::ItemState& want) {
    Stack best;
    for (void* it : InventoryItems(inv)) {
        kc::ItemState s;
        if (!ItemKind(it, s) || !s.sameKind(want)) continue;
        int q = 0, x = 0, y = 0;
        std::string sec;
        Rd(it, IT_quantity, q);
        ItemPlace(it, sec, x, y);
        const bool samePlace = sec == want.section && x == want.x && y == want.y;
        if (q >= want.quantity && (!best.item || samePlace)) { best = {it, q}; if (samePlace) break; }
    }
    return best;
}
// the item lying at that place (its top-left cell) of an inventory, other than `except`
void* ItemAt(void* inv, const std::string& section, int x, int y, void* except) {
    for (void* it : InventoryItems(inv)) {
        std::string sec;
        int ix = 0, iy = 0;
        ItemPlace(it, sec, ix, iy);
        if (it != except && sec == section && ix == x && iy == y) return it;
    }
    return nullptr;
}

// ---- Which inventory owns an item (host crashes of 11 October, 23:04 and 23:48).
// An InventorySection knows its inventory (+0xC8): its _addItem and removeItem update that inventory's
// list (_allItems, +0x10) through the section callbacks (vt 0x40 / 0x50 -> _addToList / _removeFromList).
// Inventory::removeItemDontDestroy (vt 0x28, 0x74A950) finds the item's section BY NAME in its own
// table (+0x28); when that inventory has no section of that name, it only clears the item's flags
// (+0xD8, the section name) and returns it, still listed where it really is. That is what replaying a
// drop out of a worn backpack did: the backpack's Inventory::dropItem calls ContainerItem::dropItem
// (the wearer's dropItem), which removes the item through the CHARACTER's inventory (no
// "backpack_content" there), then the backpack's own remove sees the item flagged out and returns
// too: the item lay on the ground and stayed in the backpack's list and section. Once picked up and
// merged (destroyed), the AI's getResourceItems (0x749490) or the section's weight update (0x749160)
// read it freed. Every operation here therefore goes through the inventory that owns the item, and
// first checks that this inventory finds the item's section by name.
constexpr uintptr_t SEC_equipSection = 0xB4;      // bool isAnEquippedItemSection: its items are not in the list
constexpr uintptr_t SEC_parent = 0xC8;            // Inventory* parentInventory (InventorySection::getInventory 0x745BC0)
constexpr uintptr_t INVV_removeFromList = 0x68;   // Inventory: void _removeFromList(Item*, bool): the list only, pointer compare
constexpr uintptr_t CI_wearer = 0x230;            // ContainerItem: who wears it (ContainerItem::dropItem 0x75D810 calls its dropItem)
constexpr uint32_t kMaxCheckedItems = 4096;

struct ItemHome { void* inv = nullptr; void* sec = nullptr; };

// the raw list (nulls and freed pointers included: what the game itself iterates)
std::vector<void*> ListOf(void* inv) {
    std::vector<void*> out;
    const auto* lk = reinterpret_cast<const uint8_t*>(inv) + INV_allItems;
    uint32_t count = 0;
    void** data = nullptr;
    if (!inv || !Rd(lk, off::LK_count, count) || count > kMaxCheckedItems || !count || !Rd(lk, off::LK_data, data) || !data) return out;
    for (uint32_t i = 0; i < count; ++i) {
        void* p = nullptr;
        Rd(data, i * sizeof(void*), p);
        out.push_back(p);
    }
    return out;
}
std::vector<void*> ItemsOfSection(void* sec) {
    std::vector<void*> out;
    uintptr_t first = 0, last = 0;
    if (!Rd(sec, SEC_items, first) || !Rd(sec, SEC_items + 8, last) || last < first || (last - first) % kSectionItemSize ||
        (last - first) / kSectionItemSize > kMaxCheckedItems)
        return out;
    for (uintptr_t p = first; p < last; p += kSectionItemSize) {
        void* it = nullptr;
        Rd(reinterpret_cast<const void*>(p), 0, it);
        out.push_back(it);
    }
    return out;
}
// every section an inventory shows: its search list, and any one only in its name table
std::vector<void*> SectionsOf(void* inv) {
    std::vector<void*> out;
    if (!inv) return out;
    ReadPointerLektor(reinterpret_cast<const uint8_t*>(inv) + INV_sectionList, out, 64);
    const auto* map = reinterpret_cast<const uint8_t*>(inv) + INV_sections;
    uint64_t size = 0, bucketCount = 0;
    void** buckets = nullptr;
    if (!Rd(map, off::US_size, size) || size == 0 || size > 256) return out;
    if (!Rd(map, off::US_bucketCount, bucketCount) || !Rd(map, off::US_buckets, buckets) || !buckets) return out;
    void* node = nullptr;
    if (!Rd(buckets, bucketCount * sizeof(void*), node)) return out;
    for (uint64_t i = 0; node && i < size; ++i) {
        void* sec = nullptr;
        if (Rd(node, off::MapNode_mapped, sec) && sec && std::find(out.begin(), out.end(), sec) == out.end()) out.push_back(sec);
        if (!Rd(node, off::USNode_next, node)) break;
    }
    return out;
}
void* SectionParent(void* sec, void* fallback) {
    void* p = nullptr;
    return Rd(sec, SEC_parent, p) && p ? p : fallback;
}
bool Has(const std::vector<void*>& v, const void* p) { return std::find(v.begin(), v.end(), p) != v.end(); }
// The inventory that really holds an item `inv` shows, and the section it lies in (none: only listed).
ItemHome HomeOf(void* inv, void* item) {
    if (!inv || !item) return {};
    for (void* sec : SectionsOf(inv))
        if (Has(ItemsOfSection(sec), item)) return {SectionParent(sec, inv), sec};
    if (Has(ListOf(inv), item)) return {inv, nullptr};
    return {};
}
// still referenced by that inventory: its list, one of its sections, or the list of a section's owner
bool Listed(void* inv, void* item) {
    if (!inv || !item) return false;
    if (Has(ListOf(inv), item)) return true;
    for (void* sec : SectionsOf(inv)) {
        if (Has(ItemsOfSection(sec), item)) return true;
        void* parent = SectionParent(sec, inv);
        if (parent != inv && Has(ListOf(parent), item)) return true;
    }
    return false;
}
// Takes `qty` of an item out of the inventory that owns it, never destroyed: the item itself (the
// whole stack) or a copy holding `qty` (the stack keeps the rest). Null (and *err) when the owner would
// not really let it go: then nothing changed.
void* TakeFromHome(const ItemHome& h, void* item, int qty, std::string* err) {
    if (!h.inv || !item) { if (err) *err = "item not found"; return nullptr; }
    std::string name;
    int x = 0, y = 0;
    ItemPlace(item, name, x, y);
    uint8_t in = 0;
    Rd(item, IT_inInventory, in);
    if (!in || !h.sec || FindSection(h.inv, name) != h.sec) {
        if (err) *err = "the item is not where its inventory looks for it (section '" + name + "', in=" + std::to_string(in) + ")";
        return nullptr;
    }
    void* moving = CallRemoveReturns(VSlot(h.inv, INVV_removeDontDestroy), h.inv, item, qty);
    if (!moving) { if (err) *err = "cannot take the item"; return nullptr; }
    if (moving == item && Listed(h.inv, item)) { if (err) *err = "the item stayed listed after its removal"; return nullptr; }
    return moving;
}
// An item taken out (TakeFromHome) that is no longer needed: destroyed like the game's
// removeItemAutoDestroy does (GameWorld::destroy), but only when no inventory involved still lists it.
bool DisposeTaken(void* item, std::initializer_list<void*> invs) {
    for (void* inv : invs)
        if (Listed(inv, item)) return false;   // leaked rather than freed while referenced
    GameWorld* w = World();
    return w && CallDestroy(FnAddr(FnWorldDestroy), w, item);
}
using FnIsStackable = int (*)(void* item, void* section);
int StackMaxSeh(void* item, void* sec) {
    __try { return reinterpret_cast<FnIsStackable>(FnAddr(FnItemIsStackable))(item, sec); } __except (EXCEPTION_EXECUTE_HANDLER) { return 1; }
}
// the most of that item one cell of that section holds (the game's own rule, its stacking bonus included)
int StackMax(void* item, void* sec) {
    const int n = item && sec ? StackMaxSeh(item, sec) : 1;
    return n > 0 ? n : 1;
}
Character* BagWearer(void* bag) {
    void* w = nullptr;
    return bag && !IsCharacter(bag) && IsItemObject(bag) && Rd(bag, CI_wearer, w) && IsCharacter(w) ? static_cast<Character*>(w) : nullptr;
}
using FnRemoveFromList = void (*)(void* inv, void* item, bool checkEverything);
bool RemoveFromListSeh(void* fn, void* inv, void* item) {
    __try { reinterpret_cast<FnRemoveFromList>(fn)(inv, item, false); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
using FnSecRemove = bool (*)(void* sec, void* item);
bool SectionRemoveSeh(void* sec, void* item) {
    __try { return reinterpret_cast<FnSecRemove>(FnAddr(FnSectionRemoveItem))(sec, item); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

namespace {
using FnTypeAllowed = bool (*)(void* sec, void* item);
bool TypeAllowedSeh(void* sec, void* item, bool& allowed) {
    __try { allowed = reinterpret_cast<FnTypeAllowed>(FnAddr(FnSectionIsItemTypeAllowed))(sec, item); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
constexpr uintptr_t CH_race = 0x2E0;   // Character: RaceData* (its GameData at +0x40)
constexpr uintptr_t RD_data = 0x40, RD_noHead = 0x7E, RD_noShirt = 0x7F;   // RaceData: what Character vt 0x410 (0x6218F0) reads to disable "head" / "shirt"
// 0.3.5 (lot 4, point 3): why a worn item of the host cannot be worn here, for the log ("cannot place 543 at
// shirt", 278 lines on 16 October, with no reason). Read, never changed.
std::string WhyNotWorn(void* holder, void* inv, void* item, const std::string& section) {
    void* sec = FindSection(inv, section);
    if (!sec) return "no section '" + section + "' here";
    std::string why;
    auto add = [&](const std::string& s) { why += (why.empty() ? "" : ", ") + s; };
    uint8_t enabled = 1;
    Rd(sec, SEC_enabled, enabled);
    if (!enabled) add("the section is disabled here");
    bool allowed = true;
    if (TypeAllowedSeh(sec, item, allowed) && !allowed) add("the section refuses that item (its slot, or the race of the character here)");
    for (void* other : ItemsOfSection(sec))
        if (other && other != item) { add("it holds " + ItemTemplate(other)); break; }
    if (IsCharacter(holder)) {
        void* race = nullptr;
        void* gd = nullptr;
        std::string sid;
        uint8_t noHead = 0, noShirt = 0;
        if (Rd(holder, CH_race, race) && race && Rd(race, RD_data, gd) && GameDataSid(gd, sid)) {
            Rd(race, RD_noHead, noHead);
            Rd(race, RD_noShirt, noShirt);
            add("race here " + sid + (noShirt ? " (wears no shirt)" : "") + (noHead ? " (wears nothing on the head)" : ""));
        }
    }
    return why.empty() ? "no room at its cell" : why;
}
} // namespace

// Tests ("secnames"): a holder's inventory sections, "name:WxH:enabled:allowed" each (allowed: that item's
// type taken there, '-' without an item).
std::string DescribeSections(void* holder, void* item) {
    void* inv = InventoryOf(holder);
    if (!inv) return "no inventory";
    const auto* map = reinterpret_cast<const uint8_t*>(inv) + INV_sections;
    uint64_t size = 0, bucketCount = 0;
    void** buckets = nullptr;
    if (!Rd(map, off::US_size, size) || size > 256) return "unreadable";
    if (size == 0) return "no sections";
    if (!Rd(map, off::US_bucketCount, bucketCount) || !Rd(map, off::US_buckets, buckets) || !buckets) return "unreadable";
    void* node = nullptr;
    if (!Rd(buckets, bucketCount * sizeof(void*), node)) return "unreadable";
    std::string out, key;
    for (uint64_t i = 0; node && i < size; ++i) {
        void* sec = nullptr;
        if (ReadGameString(reinterpret_cast<uint8_t*>(node) + off::MapNode_key, key) && Rd(node, off::MapNode_mapped, sec) && sec) {
            int w = 0, h = 0;
            uint8_t enabled = 0;
            Rd(sec, SEC_width, w); Rd(sec, SEC_height, h); Rd(sec, SEC_enabled, enabled);
            bool allowed = false;
            const char* a = !item ? "-" : (TypeAllowedSeh(sec, item, allowed) ? (allowed ? "1" : "0") : "?");
            out += (out.empty() ? "" : " ") + (key.empty() ? std::string("''") : key) + ":" + std::to_string(w) + "x" + std::to_string(h) + ":" +
                   std::to_string(int(enabled)) + ":" + a;
        }
        if (!Rd(node, off::USNode_next, node)) break;
    }
    return out;
}

bool RebuildInventory(void* c, const std::vector<kc::ItemState>& items, std::string* err) {
    void* inv = InventoryOf(c);
    if (!inv) { if (err) *err = "no inventory"; return false; }
    // 0.3.5: every reason kept (a later "cannot place" overwrote an earlier "cannot remove")
    auto fail = [&](const std::string& s) {
        if (!err) return;
        if (!err->empty() && err->size() < 600) *err += "; ";
        if (err->size() < 600) *err += s;
    };
    if (err) err->clear();
    // Keep every local item that already is exactly what the host has; only the rest changes.
    std::vector<kc::ItemState> missing = items;
    std::vector<void*> extra;
    bool extraEquipped = false;
    for (void* it : InventoryItems(inv)) {
        kc::ItemState s;
        if (!ReadItemState(it, s)) continue;
        auto m = std::find(missing.begin(), missing.end(), s);
        if (m != missing.end()) { missing.erase(m); continue; }
        extra.push_back(it);
        extraEquipped |= s.equipped;
    }
    if (extraEquipped && IsCharacter(c)) EndCombat(static_cast<Character*>(c));   // it may be holding the weapon that goes away
    bool ok = true;
    for (void* it : extra) {
        // out of the inventory that owns it (a section another inventory owns is not ours to empty),
        // then destroyed once nothing lists it any more
        int q = 1;
        Rd(it, IT_quantity, q);
        std::string why;
        const ItemHome home = HomeOf(inv, it);
        if (void* taken = TakeFromHome(home, it, q, &why)) {
            DisposeTaken(taken, {home.inv, inv});
        } else {
            ok = false;
            fail("cannot remove " + ItemTemplate(it) + ": " + why);
        }
    }
    // the main inventory last: a worn item of the host goes to its slot before anything could take
    // the cell it would fall back to (the host's list is sorted by section name: "main" before "shirt")
    std::stable_sort(missing.begin(), missing.end(), [](const kc::ItemState& a, const kc::ItemState& b) { return a.section != "main" && b.section == "main"; });
    for (const auto& s : missing) {
        std::string why;
        void* item = CreateItemFromState(s, &why);
        if (!item) { ok = false; fail(why); continue; }
        // where the host has it; else anywhere in the bag; only then the game's own add, which destroys
        // what it cannot store: an item the host has must not simply vanish here (v0.3.0 session:
        // "cannot place 42243-rebirth.mod", the item then "missing" on two clients)
        if (PlaceItem(inv, item, s.section, s.x, s.y, s.quantity, false, true)) continue;
        ok = false;
        const std::string reason = s.section == "main" ? std::string("no room") : WhyNotWorn(c, inv, item, s.section);
        if (s.section != "main" && PlaceItem(inv, item, "main", 0, 0, s.quantity, false)) {
            fail("cannot place " + s.templateSid + " at " + s.section + " (" + reason + "): put in the main inventory here");
            continue;
        }
        if (!CallAddItem(VSlot(inv, INVV_addItem), inv, item, s.quantity)) fail("cannot place " + s.templateSid + " at " + s.section + " (" + reason + "): nowhere, lost here");
        else fail("cannot place " + s.templateSid + " at " + s.section + " (" + reason + "): wherever the game put it");
    }
    return ok;
}

namespace {
// The section an item on the mouse came from: the mouse keeps its name while the item is dragged
// (ItemOnMouse +0x30 the item, +0x40 the source section's name; read by disassembly, 0x7136A0 / 0x70D860).
bool MouseSourceSection(void* item, std::string& sec) {
    void* mouse = nullptr;
    void* held = nullptr;
    if (!Rd(reinterpret_cast<void*>(Addr(rva::MouseInventory)), 0, mouse) || !mouse || !Rd(mouse, 0x30, held) || held != item) return false;
    return ReadGameString(static_cast<uint8_t*>(mouse) + 0x40, sec) && !sec.empty();
}
using FnAddItemKeep = bool (*)(void* inv, void* item, int qty, bool dropOnFail, bool destroyOnFail);
bool AddItemKeepSeh(void* fn, void* inv, void* item, int qty) {
    __try { return reinterpret_cast<FnAddItemKeep>(fn)(inv, item, qty, false, false); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

bool KeepInInventory(void* inventory, void* item) {
    if (!inventory || !item) return false;
    for (void* it : InventoryItems(inventory))
        if (it == item) return true;   // never left it
    std::string sec;
    int x = 0, y = 0, q = 1;
    ItemPlace(item, sec, x, y);
    Rd(item, IT_quantity, q);
    if (sec.empty()) MouseSourceSection(item, sec);   // dragged: its section's name is on the mouse
    if (!sec.empty() && PlaceItem(inventory, item, sec, x, y, q, false)) return true;
    if (sec != "main" && PlaceItem(inventory, item, "main", 0, 0, q, false)) return true;
    // any other section of that inventory that is not an equipment slot (a backpack: "backpack_content")
    const auto* map = reinterpret_cast<const uint8_t*>(inventory) + INV_sections;
    uint64_t size = 0, bucketCount = 0;
    void** buckets = nullptr;
    void* node = nullptr;
    if (Rd(map, off::US_size, size) && size > 0 && size <= 256 && Rd(map, off::US_bucketCount, bucketCount) && Rd(map, off::US_buckets, buckets) && buckets &&
        Rd(buckets, bucketCount * sizeof(void*), node)) {
        std::string key;
        for (uint64_t i = 0; node && i < size; ++i) {
            void* s = nullptr;
            uint8_t equip = 0;
            if (ReadGameString(reinterpret_cast<uint8_t*>(node) + off::MapNode_key, key) && key != sec && key != "main" && Rd(node, off::MapNode_mapped, s) && s &&
                Rd(s, SEC_equipSection, equip) && !equip && PlaceItem(inventory, item, key, 0, 0, q, false))
                return true;
            if (!Rd(node, off::USNode_next, node)) break;
        }
    }
    // last: the game's own add, told neither to drop it nor to destroy it when it finds no room
    uint8_t in = 0;
    return AddItemKeepSeh(VSlot(inventory, INVV_addItem), inventory, item, q) && Rd(item, IT_inInventory, in) && in != 0;
}

bool InventoryHolds(void* holder, void* item) {
    void* inv = holder && item ? InventoryOf(holder) : nullptr;
    if (!inv) return false;
    for (void* it : InventoryItems(inv))
        if (it == item) return true;
    return false;
}

namespace {
// Drops an item to the ground. A character's own item: its inventory drops it, as the inventory
// window does (the character's dropItem, then removeItemDontDestroy, both find it there). Anything
// else (a chest's, a worn backpack's, one shown in a section another inventory owns): out of its own
// inventory first, whole stack, never destroyed, then a character drops it: `to` (the player's
// character standing by a chest), else the one wearing the backpack, else `from`.
bool DropOut(void* from, void* to, void* src, const ItemHome& home, void* item, std::string* err) {
    if (!home.inv) { if (err) *err = "item not found"; return false; }
    std::string sec;
    int x = 0, y = 0, q = 1;
    ItemPlace(item, sec, x, y);
    Rd(item, IT_quantity, q);
    if (IsCharacter(from) && home.inv == src && home.sec && FindSection(src, sec) == home.sec && (to == from || !IsCharacter(to))) {
        void* fn = VSlot(src, INVV_drop);
        if (!fn || !CallPtrArg2(fn, src, item)) { if (err) *err = "the drop failed"; return false; }
        if (Listed(src, item)) { if (err) *err = "dropped, but its inventory still lists it"; return false; }
        return true;
    }
    Character* dropper = IsCharacter(to) ? static_cast<Character*>(to) : nullptr;
    if (!dropper) dropper = BagWearer(from);
    if (!dropper && IsCharacter(from)) dropper = static_cast<Character*>(from);
    if (!dropper) { if (err) *err = "nobody to drop it"; return false; }
    void* taken = TakeFromHome(home, item, q, err);
    if (!taken) return false;
    if (CallDropItem(dropper, taken)) return true;
    // never lost: back where it was, in its own inventory
    if (!PlaceItem(home.inv, taken, sec, x, y, q, false)) PlaceItem(home.inv, taken, sec, x, y, q);
    if (err) *err = "the drop failed";
    return false;
}
} // namespace

bool MoveInventoryItem(void* from, void* to, const kc::InvOp& op, std::string* err) {
    void* src = InventoryOf(from);
    void* dst = InventoryOf(to);
    if (!src || !dst) { if (err) *err = "no inventory"; return false; }
    const Stack found = FindStack(src, op.item);
    void* best = found.item;
    const int bestQty = found.qty;
    if (!best) { if (err) *err = "item not found"; return false; }
    const ItemHome home = HomeOf(src, best);   // a backpack's item: the backpack's own inventory
    if (op.kind == kc::InvOpKind::Drop) return DropOut(from, to, src, home, best, err);
    int qty = std::min(op.item.quantity, bestQty);
    if (qty <= 0) { if (err) *err = "nothing to move"; return false; }
    std::string fromSec;
    int fromX = 0, fromY = 0;
    ItemPlace(best, fromSec, fromX, fromY);
    // Dropped on a stack of the same kind: it joins that stack, as the client's game showed it, up to
    // what one cell holds (Item::isStackable with that section's bonus; 1 for weapons, armour,
    // backpacks: two single swords trade places instead). A single unit on a single unit stacks too:
    // the host used to put it in another cell (11 October, rob's backpack filling up on the host only).
    // No cell given (x -1): it first fills the stacks of its kind there, as the game's addItem does (12
    // October: a Traders Backpack with a stack of 1 of 6 and no free cell answered "no room").
    auto stackRoom = [&](void* onto, int& have, ItemHome& there) {
        kc::ItemState k;
        have = 0;
        there = HomeOf(dst, onto);
        return onto != best && there.sec && ItemKind(onto, k) && k.sameKind(op.item) && Rd(onto, IT_quantity, have)
                   ? kc::StackMergeCount(have, qty, StackMax(onto, there.sec))
                   : 0;
    };
    std::vector<void*> targets;
    if (op.toX >= 0) {
        if (void* onto = ItemAt(dst, op.toSection, op.toX, op.toY, best)) targets.push_back(onto);
    } else {
        for (void* it : InventoryItems(dst)) {
            std::string at;
            int ix = 0, iy = 0;
            ItemPlace(it, at, ix, iy);
            if (at == op.toSection) targets.push_back(it);
        }
    }
    for (void* onto : targets) {
        int have = 0;
        ItemHome there;
        const int n = stackRoom(onto, have, there);
        if (n > 0) {
            void* taken = TakeFromHome(home, best, n, err);   // the whole stack, or a copy of n (the stack keeps the rest)
            if (!taken) return false;
            const int sum = have + n;
            Wr(onto, IT_quantity, sum);
            DisposeTaken(taken, {home.inv, src, dst, there.inv});
            qty -= n;
            if (qty == 0) { if (err) err->clear(); return true; }
            // that stack is full: the rest goes like any other move (`best` still holds it)
        }
    }
    if (!FitsIn(dst, best, op.toSection, op.toX, op.toY)) { if (err) *err = "no room"; return false; }
    void* moving = TakeFromHome(home, best, qty, err);
    if (!moving) return false;
    // Only cells we checked are free: the game's addItem could destroy the item when it finds no
    // room, and putting a destroyed item back would leave a dangling pointer in the inventory.
    if (PlaceItem(dst, moving, op.toSection, op.toX, op.toY, qty, false)) return true;
    // never lose it: back where it was, in the inventory that owned it (that cell was just freed)
    if (!PlaceItem(home.inv, moving, fromSec, fromX, fromY, qty, false)) PlaceItem(home.inv, moving, fromSec, fromX, fromY, qty);
    if (err) *err = "no room";
    return false;
}

bool SwapInventoryItems(void* from, void* to, const kc::InvOp& a, const kc::InvOp& b, std::string* err) {
    void* ia = InventoryOf(from);
    void* ib = InventoryOf(to);
    if (!ia || !ib) { if (err) *err = "no inventory"; return false; }
    const Stack sa = FindStack(ia, a.item);
    const Stack sb = FindStack(ib, b.item);
    // whole stacks only, and really where the client saw them (else it is not this swap)
    if (!sa.item || !sb.item || sa.item == sb.item || sa.qty != a.item.quantity || sb.qty != b.item.quantity) { if (err) *err = "not the same items here"; return false; }
    std::string sec, secA;
    int x = 0, y = 0, ax = 0, ay = 0;
    ItemPlace(sb.item, sec, x, y);
    if (sec != a.toSection || x != a.toX || y != a.toY) { if (err) *err = "the slot holds something else here"; return false; }
    ItemPlace(sa.item, secA, ax, ay);
    const ItemHome ha = HomeOf(ia, sa.item);   // each out of the inventory that owns it (a worn backpack's own)
    const ItemHome hb = HomeOf(ib, sb.item);
    std::string why;
    void* ma = TakeFromHome(ha, sa.item, sa.qty, &why);
    if (!ma) { if (err) *err = "cannot take the first item: " + why; return false; }
    void* mb = TakeFromHome(hb, sb.item, sb.qty, &why);
    if (!mb) {
        if (!PlaceItem(ha.inv, ma, secA, ax, ay, sa.qty, false)) PlaceItem(ha.inv, ma, secA, ax, ay, sa.qty);
        if (err) *err = "cannot take the second item: " + why;
        return false;
    }
    const bool okA = PlaceItem(ib, ma, a.toSection, a.toX, a.toY, sa.qty, false);
    if (!okA) {   // both back home, as they were
        if (!PlaceItem(hb.inv, mb, sec, x, y, sb.qty, false)) PlaceItem(hb.inv, mb, sec, x, y, sb.qty);
        if (!PlaceItem(ha.inv, ma, secA, ax, ay, sa.qty, false)) PlaceItem(ha.inv, ma, secA, ax, ay, sa.qty);
        if (err) *err = "no room for the first item";
        return false;
    }
    // the second where the client put it, else anywhere it fits in that inventory, never lost
    if (!PlaceItem(ia, mb, b.toSection, b.toX, b.toY, sb.qty, false) && !PlaceItem(ha.inv, mb, secA, ax, ay, sb.qty, false))
        PlaceItem(ia, mb, b.toSection, b.toX, b.toY, sb.qty);
    return true;
}

namespace {
using FnShowFlag = int (*)(void*);
using FnCallbackChar = void* (*)(void*);
using FnStealNotice = bool (*)(void*, void*, void*);
using FnTheftFrom = void (*)(void*, void*);
using FnSetCrimeSig = bool (*)(void*, int, void*, const void*);
int NumWindowsSeh() {
    __try { return reinterpret_cast<FnShowFlag>(Addr(0x6E2DF0))(reinterpret_cast<void*>(Addr(rva::TradeGui))); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
bool CloseAllSeh() {
    __try { reinterpret_cast<void (*)(void*)>(Addr(0x6E5740))(reinterpret_cast<void*>(Addr(rva::TradeGui))); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void* CallbackCharSeh(void* inv) {
    __try { return reinterpret_cast<FnCallbackChar>(Addr(0x70CEF0))(inv); } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
bool NoticeSeh(void* fn, void* thief, void* from, void* item, bool& caught) {
    __try { caught = reinterpret_cast<FnStealNotice>(fn)(thief, from, item); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool TheftFromSeh(void* fn, void* item, void* owner) {
    __try { reinterpret_cast<FnTheftFrom>(fn)(item, owner); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool SetCrimeSeh(void* bm, int crime, void* faction, const void* hand) {
    __try { return reinterpret_cast<FnSetCrimeSig>(FnAddr(FnSetCrime))(bm, crime, faction, hand); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

int OpenInventoryWindows() { return NumWindowsSeh(); }
bool CloseInventoryWindows() { return CloseAllSeh(); }

void* FindItemIn(void* container, const kc::ItemState& want) {
    void* inv = InventoryOf(container);
    if (!inv) return nullptr;
    void* best = nullptr;
    for (void* it : InventoryItems(inv)) {
        kc::ItemState s;
        if (!ReadItemState(it, s) || !s.sameKind(want)) continue;
        if (s.section == want.section && s.x == want.x && s.y == want.y) return it;
        if (!best) best = it;
    }
    return best;
}

int StealCheck(Character* thief, void* container, void* item) {
    void* inv = InventoryOf(container);
    if (!IsCharacter(thief) || !inv || !item) return 0;
    // the victim: the container's owner (for furniture, its building's resident squad leader)
    void* victim = CallbackCharSeh(inv);
    if (!IsCharacter(victim)) return 0;
    void* faction = nullptr;
    if (void* fn = VSlot(victim, 0x58)) faction = CallNoArgPtrOn(fn, victim);   // getFaction
    void* ourFaction = nullptr;
    if (PlayerInterface* pi = Player()) Rd(pi, 0x2A0, ourFaction);
    if (!faction || faction == ourFaction) return 0;
    uint8_t notReal = 0;
    if (Rd(faction, 0x1D0, notReal) && notReal) return 0;   // Faction::notARealFaction
    // the game's own steps, as its loot window does them: the crime, then the roll to be seen
    SetCrimeSeh(reinterpret_cast<uint8_t*>(thief) + 0xF0, 3, faction, reinterpret_cast<uint8_t*>(victim) + off::RO_handle);   // THEFT
    bool caught = false;
    if (void* fn = VSlot(thief, 0x298); fn && NoticeSeh(fn, thief, container, item, caught) && caught) return 2;   // ImStealingDoYouNotice
    void* owner = nullptr;
    Rd(inv, 0x88, owner);   // Inventory::owner
    if (void* fn = VSlot(item, 0x348)) TheftFromSeh(fn, item, owner);   // Item::notifyTheftFrom
    return 1;
}

// ---------------------------------------------------------------- trade with merchants
namespace {
constexpr uintptr_t OW_home = 0x38;          // Ownerships: hand of the home building (type 0xB: none)
constexpr uintptr_t OW_cats = 0x88;          // Ownerships: money
constexpr uintptr_t BU_interior = 0x1F0;     // Building::myInterior
constexpr int kTradeForMoney = 1;            // TradeWindowType::TW_MONEY_TRADING
// std::map node of the open trade windows: left, parent, right, key (InventoryGUI*) at +0x18,
// InventoryTradeData at +0x20 (+0xA isPlayer), isNil at +0x51
constexpr uintptr_t TP_left = 0x0, TP_right = 0x10, TP_key = 0x18, TP_isPlayer = 0x2A, TP_isNil = 0x51;
constexpr uintptr_t TP_data = 0x20;           // InventoryTradeData in the node
constexpr uintptr_t TD_owner = 0x10;          // InventoryTradeData: the owner's hand (addTradePartner 0x70F2A0 copies it)
constexpr uintptr_t IGUI_shopTrader = 0x50;   // InventoryTraderGUI: its ShopTrader (0x70D520 / 0x70D540 / 0x70D560)
constexpr uintptr_t ST_merchant = 0xC0;       // ShopTrader: the merchant (constructor 0x953850)
constexpr uintptr_t GUIV_getInventory = 0x70;   // InventoryGUI vtable: Inventory* getInventory()

struct ShopLektor {   // the game's lektor<Building*>
    uintptr_t vt;
    uint32_t count, capacity;
    void** data;
};
using FnOwnershipsSig = void* (*)(void* c);
using FnCollectSig = void (*)(void* interior, ShopLektor* out);
using FnNewSig = void* (*)(size_t);
using FnDeleteSig = void (*)(void*);
using FnTakeMoneySig = bool (*)(void* c, int amount);
using FnNpcTraderSig = void* (*)();
using FnRClickSig = int* (*)(void* window, int* out, const void* section, int x, int y, void* to, bool thievery, bool first);

void* OwnershipsSeh(void* c) {
    __try { return reinterpret_cast<FnOwnershipsSig>(FnAddr(FnGetOwnerships))(c); } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
bool CollectSeh(void* interior, ShopLektor* out) {
    __try { reinterpret_cast<FnCollectSig>(FnAddr(FnInteriorShopFurniture))(interior, out); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void* GameNewSeh(size_t n) {
    __try { return reinterpret_cast<FnNewSig>(Addr(rva::GameNew))(n); } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
void GameDeleteSeh(void* p) {
    __try { reinterpret_cast<FnDeleteSig>(Addr(rva::GameDelete))(p); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
bool TakeMoneySeh(void* c, int amount, bool& ok) {
    __try { ok = reinterpret_cast<FnTakeMoneySig>(FnAddr(FnCharTakeMoney))(c, amount); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void* NpcTraderSeh() {
    __try { return reinterpret_cast<FnNpcTraderSig>(FnAddr(FnGetNpcTrader))(); } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
bool RClickSeh(void* window, int* out, const void* section, int x, int y, void* to) {
    __try { reinterpret_cast<FnRClickSig>(FnAddr(FnRClickAutoTrade))(window, out, section, x, y, to, true, true); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// The windows of the open trade (merchant's side, player's side), from the game's partner map.
bool TradeWindows(void*& merchant, void*& player) {
    merchant = player = nullptr;
    void* head = nullptr;
    uint64_t size = 0;
    if (!Rd(reinterpret_cast<void*>(Addr(rva::TradePartnersHead)), 0, head) || !head ||
        !Rd(reinterpret_cast<void*>(Addr(rva::TradePartnersSize)), 0, size) || size < 2 || size > 16)
        return false;
    void* root = nullptr;
    if (!Rd(head, 0x8, root) || !root) return false;   // head->parent is the root
    std::vector<void*> todo{root};
    for (int guard = 0; !todo.empty() && guard < 64; ++guard) {
        void* n = todo.back();
        todo.pop_back();
        uint8_t nil = 1;
        if (!n || !Rd(n, TP_isNil, nil) || nil) continue;
        void* window = nullptr;
        uint8_t isPlayer = 0;
        if (Rd(n, TP_key, window) && window && Rd(n, TP_isPlayer, isPlayer)) (isPlayer ? player : merchant) = window;
        void* l = nullptr;
        void* r = nullptr;
        if (Rd(n, TP_left, l)) todo.push_back(l);
        if (Rd(n, TP_right, r)) todo.push_back(r);
    }
    return merchant && player;
}
} // namespace

bool ShopCounters(Character* trader, std::vector<void*>& out) {
    out.clear();
    if (!IsCharacter(trader)) return false;
    void* own = OwnershipsSeh(trader);
    kc::Handle home;
    if (!own || !ReadHandle(reinterpret_cast<uint8_t*>(own) + OW_home, home) || home.type != 0 || !home.valid()) return false;
    void* building = ResolveObject(home);
    void* interior = nullptr;
    if (!building || !Rd(building, BU_interior, interior) || !interior) return false;
    // what the game's own trade window collects (ShopTrader's constructor), into a list of the
    // game's own kind (its memory comes from the game's allocator: the game may grow it)
    constexpr uint32_t kCap = 256;
    ShopLektor l{Addr(rva::VtLektor), 0, kCap, static_cast<void**>(GameNewSeh(kCap * sizeof(void*)))};
    if (!l.data) return false;
    const bool ok = CollectSeh(interior, &l);
    for (uint32_t i = 0; ok && i < l.count && i < 1024; ++i) {
        void* f = nullptr;
        if (Rd(l.data, i * sizeof(void*), f) && f && InventoryOf(f)) out.push_back(f);
    }
    GameDeleteSeh(l.data);
    return !out.empty();
}

bool HasHomeBuilding(Character* trader) {
    // as ShopTrader's constructor (0x953850) decides: a home hand that is not "none" (0xB) and
    // resolves to an object; otherwise it sells from its squad's worn backpacks
    void* own = IsCharacter(trader) ? OwnershipsSeh(trader) : nullptr;
    kc::Handle home;
    return own && ReadHandle(reinterpret_cast<uint8_t*>(own) + OW_home, home) && home.type != 0xB && home.valid() && ResolveObject(home);
}

// ShopTrader's constructor (0x953850) reads the merchant's home from getOwnerships(merchant)+0x38
// (an NPC's ownerships are its squad's) and builds the window from that building's interior. A
// client's merchant can be a stand-in the mod made for the host's (its own was generated apart and
// had another handle): it has no home, and the window showed nothing while the counters held the
// host's stock. It is given the building the counters belong to, which also covers a home that
// differs here.
int GiveShopHome(Character* trader, const std::vector<void*>& counters) {
    if (!IsCharacter(trader) || counters.empty()) return -1;
    auto covered = [&](const std::vector<void*>& have) {
        size_t n = 0;
        for (void* c : counters) n += std::find(have.begin(), have.end(), c) != have.end();
        return n;
    };
    std::vector<void*> now;
    if (ShopCounters(trader, now) && covered(now) == counters.size()) return 0;
    // the buildings the counters are furniture of; the one whose shop furniture holds most of them
    std::vector<void*> parents;
    auto addParent = [&](void* b) {
        if (b && std::find(parents.begin(), parents.end(), b) == parents.end()) parents.push_back(b);
    };
    for (void* c : counters) addParent(FurnitureParent(c));
    // Town furniture has no link to its building (+0x238 empty, docs/MOTEUR.md): FurnitureParent found
    // nothing for a town shop, and every stand-in merchant of a town generated after the join kept an
    // empty window ("could not be given their building", faraway test, Admag). The candidates are then
    // the buildings around the counters: objects whose interior's Layout (+0x30) points back at them
    // (+0x90), as buildings.cpp checks a building.
    constexpr uintptr_t IN_layout = 0x30, LA_building = 0x90;
    kc::Vec3 mid{};
    size_t np = 0;
    for (void* c : counters)
        if (kc::Vec3 p; ObjectPosition(c, p)) {
            mid.x += p.x;
            mid.y += p.y;
            mid.z += p.z;
            ++np;
        }
    if (np) {
        mid = {mid.x / float(np), mid.y / float(np), mid.z / float(np)};
        std::vector<void*> around;
        ObjectsNear(mid, 1500.0f, around);
        for (void* o : around) {
            void* interior = nullptr;
            void* back = nullptr;
            if (Rd(o, BU_interior, interior) && interior && Rd(reinterpret_cast<uint8_t*>(interior) + IN_layout, LA_building, back) && back == o)
                addParent(o);
        }
    }
    void* best = nullptr;
    size_t bestN = 0;
    constexpr uint32_t kCap = 256;
    for (void* b : parents) {
        void* interior = nullptr;
        if (!Rd(b, BU_interior, interior) || !interior) continue;
        ShopLektor l{Addr(rva::VtLektor), 0, kCap, static_cast<void**>(GameNewSeh(kCap * sizeof(void*)))};
        if (!l.data) continue;
        std::vector<void*> got;
        if (CollectSeh(interior, &l))
            for (uint32_t i = 0; i < l.count && i < 1024; ++i)
                if (void* f = nullptr; Rd(l.data, i * sizeof(void*), f) && f) got.push_back(f);
        GameDeleteSeh(l.data);
        if (const size_t n = covered(got); n > bestN) { best = b; bestN = n; }
    }
    kc::Handle home;
    void* own = OwnershipsSeh(trader);
    if (!best || !own || !ObjectHandle(best, home) || home.type != 0) return -1;
    // the hand's fields only (its vtable stays)
    auto* hand = reinterpret_cast<uint8_t*>(own) + OW_home;
    if (!Wr(hand, off::H_type, home.type) || !Wr(hand, off::H_container, home.container) ||
        !Wr(hand, off::H_containerSerial, home.containerSerial) || !Wr(hand, off::H_index, home.index) || !Wr(hand, off::H_serial, home.serial))
        return -1;
    return ShopCounters(trader, now) && covered(now) > 0 ? 1 : -1;
}

bool FloorFocus(kc::Handle& out) {
    PlayerInterface* pi = Player();
    return pi && ReadHandle(reinterpret_cast<const uint8_t*>(pi) + off::PI_focusHand, out) && out.type != 0xB && out.valid();
}

bool SetFloorFocus(Character* c) {
    PlayerInterface* pi = Player();
    kc::Handle want, cur;
    if (!pi || !IsCharacter(c) || !GetHandle(c, want)) return false;
    auto* hand = reinterpret_cast<uint8_t*>(pi) + off::PI_focusHand;
    if (ReadHandle(hand, cur) && cur == want) return true;
    // the hand's fields as 0x7F5400 copies them (its vtable stays); the last floor seen set to none,
    // so the next update shows the floor this character is on, as 0x7F5400 does
    return Wr(hand, off::H_type, want.type) && Wr(hand, off::H_container, want.container) && Wr(hand, off::H_containerSerial, want.containerSerial) &&
           Wr(hand, off::H_index, want.index) && Wr(hand, off::H_serial, want.serial) && Wr(pi, off::PI_focusFloor, int32_t(-1));
}

namespace {
constexpr uintptr_t SEC_type = 0xB8;      // InventorySection: its kind (Inventory::getSection(type) 0x745EF0 compares it)
constexpr int kSectionBackpack = 12;      // the worn backpack's attach section
constexpr uintptr_t SEC_stackMin = 0x88;  // InventorySection: "stackable bonus minimum" (applyStackingBonuses 0x7466B0)
constexpr uintptr_t SEC_stackMult = 0x8C; // float: "stackable bonus mult"
constexpr uintptr_t SEC_stackOne = 0x98;  // set: the item's own stackable is read as 1 before the bonus
constexpr uintptr_t AP_members = 0x50;    // ActivePlatoon: lektor<Character*> of its members (0x953850 reads +0x58/+0x60)
constexpr size_t kMaxWornInSection = 16;
} // namespace

// The backpack a character wears, as ShopTrader's constructor finds it: the first item of its
// inventory section of kind 12, when that item has an inventory of its own (RootObject::getInventory,
// vt 0x160: 0 for a plain Item (0xD2280), ContainerItem::getInventory (0x76BE60) returns +0x290).
void* WornBackpack(Character* c) {
    if (!IsCharacter(c)) return nullptr;
    void* inv = InventoryOf(c);
    if (!inv) return nullptr;
    std::vector<void*> sections;
    ReadPointerLektor(reinterpret_cast<const uint8_t*>(inv) + INV_sectionList, sections, 64);
    for (void* sec : sections) {
        int32_t type = -1;
        if (!Rd(sec, SEC_type, type) || type != kSectionBackpack) continue;
        uintptr_t first = 0, last = 0;
        if (!Rd(sec, SEC_items, first) || !Rd(sec, SEC_items + 8, last) || last <= first || (last - first) % kSectionItemSize ||
            (last - first) / kSectionItemSize > kMaxWornInSection)
            continue;
        void* item = nullptr;
        if (!Rd(reinterpret_cast<const void*>(first), 0, item) || !item || IsCharacter(item)) continue;
        void* bagInv = InventoryOf(item);
        if (!bagInv) continue;
        std::vector<void*> inner;
        ReadPointerLektor(reinterpret_cast<const uint8_t*>(bagInv) + INV_sectionList, inner, 64);
        if (!inner.empty()) return item;
    }
    return nullptr;
}

bool HasInventory(const void* obj) { return InventoryOf(obj) != nullptr; }

bool TravellingWearers(Character* trader, std::vector<Character*>& out) {
    out.clear();
    if (!IsCharacter(trader) || HasHomeBuilding(trader)) return false;
    void* squad = SquadOf(trader);
    if (!squad) return false;
    std::vector<void*> members;
    ReadPointerLektor(reinterpret_cast<const uint8_t*>(squad) + AP_members, members, 256);
    for (void* m : members)
        if (IsCharacter(m) && WornBackpack(static_cast<Character*>(m))) out.push_back(static_cast<Character*>(m));
    return !out.empty();
}

bool IsAnimal(const void* obj) { return obj && Vtable(obj) == Addr(rva::VtCharacterAnimal); }

float CharacterScale(Character* c) {
    float s = 1.0f;
    void* fn = IsCharacter(c) ? VSlot(c, slot::CH_getScale) : nullptr;
    if (!fn || !CallFloatRet(fn, c, s)) return 1.0f;
    return kc::loot::SaneScale(s);
}

// The race is Character+0x2E0 (RaceData*), its game data at +0x40: what CharMovement reads its
// pathfinding radius from ("pathfind footprint radius", 0x661F90), for humans and animals alike.
bool ReadBodySize(Character* c, kc::loot::BodySize& out, std::string* race) {
    if (!IsCharacter(c)) return false;
    const float scale = CharacterScale(c);
    void* rd = nullptr;
    void* gd = nullptr;
    int type = -1;
    std::string sid;
    if (Rd(c, off::CH_race, rd) && rd && Rd(rd, off::RACE_data, gd) && gd && Rd(gd, off::GD_type, type) && type == kc::loot::kTemplateRace) {
        GameDataSid(gd, sid);
        if (race) ReadGameString(reinterpret_cast<const uint8_t*>(gd) + off::GD_name, *race);
        kc::loot::BodySize b;
        b.scale = scale;
        const bool fp = GameDataFloatField(gd, "pathfind footprint radius", b.footprint);
        GameDataFloatField(gd, "hull size X", b.hullX);
        GameDataFloatField(gd, "hull size Y", b.hullY);
        GameDataFloatField(gd, "hull size Z", b.hullZ);
        if (fp || b.hullX > 0 || b.hullZ > 0) { out = b; return true; }
    }
    if (const kc::loot::CreatureRace* r = sid.empty() ? nullptr : kc::loot::FindCreatureRace(sid)) {
        out = kc::loot::SizeOf(*r, scale);
        if (race && race->empty()) *race = r->name;
        return true;
    }
    out = kc::loot::DefaultBody(scale);
    if (race && race->empty()) *race = "?";
    return true;
}

bool MoneyOf(Character* c, int32_t& out) {
    void* own = IsCharacter(c) ? OwnershipsSeh(c) : nullptr;
    return own && Rd(own, OW_cats, out);
}

bool SetMoneyOf(Character* c, int32_t money) {
    void* own = IsCharacter(c) ? OwnershipsSeh(c) : nullptr;
    return own && Wr(own, OW_cats, money);
}

bool TakeMoney(Character* c, int32_t amount) {
    bool ok = false;
    return IsCharacter(c) && TakeMoneySeh(c, amount, ok) && ok;
}

bool OpenTradeWindow(Character* looter, Character* trader) {
    if (!IsCharacter(looter) || !IsCharacter(trader)) return false;
    // stored by the game, opened by its GUI on the next update (like the loot window)
    const auto* a = reinterpret_cast<const uint8_t*>(looter) + off::RO_handle;
    const auto* b = reinterpret_cast<const uint8_t*>(trader) + off::RO_handle;
    return CallShowTrade(FnAddr(FnShowTradeWindow), reinterpret_cast<void*>(Addr(rva::TradeGui)), a, b, kTradeForMoney);
}

Character* NpcTrader() {
    void* c = NpcTraderSeh();
    return IsCharacter(c) ? static_cast<Character*>(c) : nullptr;
}

bool ReadOperatorCount(void* useable, uint64_t& n) {
    constexpr uintptr_t US_operatorCount = 0x3E0;   // UseableStuff: std::set<hand> of operators (+0x3D0), size
    // only UseableStuff has the set: furniture with a function other than none / fluff
    const int f = BuildingFunctionOf(useable);
    return f > 0 && f != 18 && Rd(useable, US_operatorCount, n) && n < 64;
}

int BuildingFunctionOf(void* building) {
    void* fn = building && !IsCharacter(building) ? VSlot(building, 0x2F0) : nullptr;   // Building::getSpecialFunction
    int v = -1;
    return fn && CallItemInt(fn, building, v) ? v : -1;
}

bool MouseHoldsItem() {
    void* mouse = nullptr;
    void* item = nullptr;
    return Rd(reinterpret_cast<void*>(Addr(rva::MouseInventory)), 0, mouse) && mouse && Rd(mouse, 0x30, item) && item;
}

bool InventoryWindowShows(const void* obj) {
    if (!obj) return false;
    void* head = nullptr;
    uint64_t size = 0;
    if (!Rd(reinterpret_cast<void*>(Addr(rva::TradePartnersHead)), 0, head) || !head ||
        !Rd(reinterpret_cast<void*>(Addr(rva::TradePartnersSize)), 0, size) || size == 0 || size > 16)
        return false;
    if (NpcTrader() == obj) return true;
    void* root = nullptr;
    if (!Rd(head, 0x8, root) || !root) return false;
    std::vector<void*> todo{root};
    for (int guard = 0; !todo.empty() && guard < 64; ++guard) {
        void* n = todo.back();
        todo.pop_back();
        uint8_t nil = 1;
        if (!n || !Rd(n, TP_isNil, nil) || nil) continue;
        void* window = nullptr;
        if (Rd(n, TP_key, window) && window) {
            // InventoryGUI vtable: +0x78 getCallbackCharacter, +0x80 getCallbackObject
            for (uintptr_t slot : {uintptr_t(0x78), uintptr_t(0x80)})
                if (void* fn = VSlot(window, slot); fn && CallNoArgPtrOn(fn, window) == obj) return true;
        }
        void* l = nullptr;
        void* r = nullptr;
        if (Rd(n, TP_left, l)) todo.push_back(l);
        if (Rd(n, TP_right, r)) todo.push_back(r);
    }
    return false;
}

uint8_t* TradeDataDropFlag(void* gui) {
    void* head = nullptr;
    uint64_t size = 0;
    if (!gui || !Rd(reinterpret_cast<void*>(Addr(rva::TradePartnersHead)), 0, head) || !head ||
        !Rd(reinterpret_cast<void*>(Addr(rva::TradePartnersSize)), 0, size) || size == 0 || size > 16)
        return nullptr;
    void* root = nullptr;
    if (!Rd(head, 0x8, root) || !root) return nullptr;
    std::vector<void*> todo{root};
    for (int guard = 0; !todo.empty() && guard < 64; ++guard) {
        void* n = todo.back();
        todo.pop_back();
        uint8_t nil = 1;
        if (!n || n == head || !Rd(n, TP_isNil, nil) || nil) continue;
        void* window = nullptr;
        if (Rd(n, TP_key, window) && window == gui) return static_cast<uint8_t*>(n) + TP_data + 9;   // InventoryTradeData +9: may drop to the world
        void* l = nullptr;
        void* r = nullptr;
        if (Rd(n, TP_left, l)) todo.push_back(l);
        if (Rd(n, TP_right, r)) todo.push_back(r);
    }
    return nullptr;
}

bool ReadMouseDrop(void* mouse, MouseDrop& out) {
    out = MouseDrop{};
    if (!mouse || !Rd(mouse, 0x30, out.item) || !out.item || !Rd(mouse, 0x68, out.gui) || !out.gui) return false;
    void* fn = VSlot(out.gui, GUIV_getInventory);
    out.inventory = fn ? CallNoArgPtrOn(fn, out.gui) : nullptr;
    out.holder = out.inventory ? InventoryCallback(out.inventory) : nullptr;
    out.mayDrop = TradeDataDropFlag(out.gui);
    return true;
}

namespace {
using FnMouseGet = void* (*)();
void* MouseGetSeh() {
    __try { return reinterpret_cast<FnMouseGet>(Addr(0x6EF0E0))(); } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
using FnMouseDropCall = void (*)(void*);
bool MouseDropSeh(void* mouse) {
    __try { reinterpret_cast<FnMouseDropCall>(FnAddr(FnMouseDropToWorld))(mouse); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
using FnShowInvBuildingCall = void* (*)(void* gui, const void* owner);
bool ShowInvBuildingSeh(const void* hand) {
    __try { reinterpret_cast<FnShowInvBuildingCall>(FnAddr(FnShowInventoryBuilding))(reinterpret_cast<void*>(Addr(rva::TradeGui)), hand); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

// Tests (debug "mousedrop", 0.3.5): a drag from the open window that shows the holder's inventory,
// released over the world. The mouse takes the item out of its window's inventory and keeps its section's
// name, as a drag does; then the game's own release (ItemOnMouse::<drop to world>, hooked).
std::string DebugMouseDrop(void* holder, void* item) {
    void* inv = InventoryOf(holder);
    if (!inv || !item) return "err no inventory or no item";
    // the open window showing that inventory (a loot window: the body's side)
    void* gui = nullptr;
    void* head = nullptr;
    uint64_t size = 0;
    if (Rd(reinterpret_cast<void*>(Addr(rva::TradePartnersHead)), 0, head) && head && Rd(reinterpret_cast<void*>(Addr(rva::TradePartnersSize)), 0, size) && size &&
        size <= 16) {
        void* root = nullptr;
        std::vector<void*> todo;
        if (Rd(head, 0x8, root) && root) todo.push_back(root);
        for (int guard = 0; !todo.empty() && guard < 64 && !gui; ++guard) {
            void* n = todo.back();
            todo.pop_back();
            uint8_t nil = 1;
            if (!n || n == head || !Rd(n, TP_isNil, nil) || nil) continue;
            void* window = nullptr;
            if (Rd(n, TP_key, window) && window)
                if (void* fn = VSlot(window, GUIV_getInventory); fn && CallNoArgPtrOn(fn, window) == inv) gui = window;
            void* l = nullptr;
            void* r = nullptr;
            if (Rd(n, TP_left, l)) todo.push_back(l);
            if (Rd(n, TP_right, r)) todo.push_back(r);
        }
    }
    if (!gui) return "err no open window shows that inventory";
    static const uint8_t kGetter[] = {0x48, 0x83, 0xEC, 0x38, 0x48, 0xC7, 0x44, 0x24, 0x20, 0xFE, 0xFF, 0xFF};
    uint8_t live[sizeof(kGetter)];
    if (!SafeCopy(live, reinterpret_cast<void*>(Addr(0x6EF0E0)), sizeof(live)) || std::memcmp(live, kGetter, sizeof(live)) != 0) return "err unexpected code at the mouse's getter";
    void* mouse = MouseGetSeh();
    void* held = nullptr;
    if (!mouse || !Rd(mouse, 0x30, held)) return "err no mouse";
    if (held) return "err the mouse already holds an item";
    std::string sec;
    int x = 0, y = 0;
    ItemPlace(item, sec, x, y);
    if (!InventoryRemove(inv, item)) return "err the window's inventory would not let it go";
    Wr(mouse, 0x30, item);
    AssignGameString(static_cast<uint8_t*>(mouse) + 0x40, sec);
    Wr(mouse, 0x68, gui);
    const bool called = MouseDropSeh(mouse);
    void* after = nullptr;
    Rd(mouse, 0x30, after);
    const bool back = InventoryHolds(holder, item);
    return std::string(called ? "ok" : "err exception") + (back ? " back-in-its-inventory" : " left-its-inventory") + (after ? " still-on-the-mouse" : "");
}

// Tests (debug "peekbuilding", 0.3.5): the building's inventory panel, as a click opens it
// (ForgottenGUI::showInventoryBuilding with its hand, hooked).
bool DebugShowBuildingPanel(void* building) {
    kc::Handle h;
    if (!building || !ObjectHandle(building, h)) return false;
    uint8_t hand[off::HandSize];
    MakeHand(h, hand);
    return ShowInvBuildingSeh(hand);
}

// What the open trade window holds of its merchant (read by disassembly, 13 October 2026):
//  - ForgottenGUI::showTraderInventory (0x6E6AF0) builds a ShopTrader (0x953F90 -> constructor
//    0x953850, vtable 0x1736D48) whose +0xC0 is the merchant (Character*); ShopTrader is a
//    RootObjectBase of its own (hand +0x58, type 0x5B), its inventory +0xC8 (ShopTraderInventory,
//    whose owner is the ShopTrader, sections taken from the shop counters or the squad's backpacks);
//  - the merchant window (InventoryTraderGUI, vtable 0x1707618) holds the ShopTrader at +0x50:
//    getInventory (vt 0x70, 0x70D520), getCallbackCharacter (vt 0x78, 0x70D540: ShopTrader+0xC0),
//    getCallbackObject (vt 0x80, 0x70D560: the ShopTrader); the open-window table (gui+0xA0) and
//    gui+0x120 are keyed by the ShopTrader's own hand, not the merchant's;
//  - the trade partner map (addTradePartner 0x70F2A0) keeps, for the merchant window, the merchant's
//    hand (data +0x10: _showTradeWindow 0x7918A0 passes b+0x58) as a value;
//  - getNPCTrader (0x70E2D0) and isWithinRangeToTrade (0x70D290) read the window's vt 0x78 / vt 0x80
//    each time (nothing cached); ShopTrader's refresh (0x954841) reads +0xC0 -> getMoney (vt 0x1B8):
//    the 12 October crash at kenshi_x64+0x95484B on a freed merchant.
int RetargetTradeWindow(Character* from, Character* to, std::string* why) {
    auto fail = [&](const char* w) {
        if (why) *why = w;
        return -1;
    };
    if (!IsCharacter(from) || !IsCharacter(to) || from == to) return fail("not two characters");
    void* head = nullptr;
    uint64_t size = 0;
    if (!Rd(reinterpret_cast<void*>(Addr(rva::TradePartnersHead)), 0, head) || !head ||
        !Rd(reinterpret_cast<void*>(Addr(rva::TradePartnersSize)), 0, size) || size == 0 || size > 16)
        return 0;
    kc::Handle fromHand, toHand;
    if (!GetHandle(from, fromHand) || !GetHandle(to, toHand)) return fail("no handle");
    void* root = nullptr;
    if (!Rd(head, 0x8, root) || !root) return 0;
    std::vector<void*> shops;      // ShopTraders selling for `from`
    std::vector<uint8_t*> hands;   // partner map hands naming `from`
    bool otherWindow = false;      // a window that shows `from` some other way (its loot window...)
    std::vector<void*> todo{root};
    for (int guard = 0; !todo.empty() && guard < 64; ++guard) {
        void* n = todo.back();
        todo.pop_back();
        uint8_t nil = 1;
        if (!n || !Rd(n, TP_isNil, nil) || nil) continue;
        void* window = nullptr;
        if (Rd(n, TP_key, window) && window) {
            void* shop = nullptr;
            void* merchant = nullptr;
            if (Vtable(window) == Addr(rva::VtInventoryTraderGUI) && Rd(window, IGUI_shopTrader, shop) && shop &&
                Vtable(shop) == Addr(rva::VtShopTrader) && Rd(shop, ST_merchant, merchant) && merchant == from) {
                if (std::find(shops.begin(), shops.end(), shop) == shops.end()) shops.push_back(shop);
            } else {
                for (uintptr_t slot : {uintptr_t(0x78), uintptr_t(0x80)})
                    if (void* fn = VSlot(window, slot); fn && CallNoArgPtrOn(fn, window) == from) otherWindow = true;
            }
            kc::Handle h;
            auto* hand = reinterpret_cast<uint8_t*>(n) + TP_data + TD_owner;
            if (ReadHandle(hand, h) && h == fromHand) hands.push_back(hand);
        }
        void* l = nullptr;
        void* r = nullptr;
        if (Rd(n, TP_left, l)) todo.push_back(l);
        if (Rd(n, TP_right, r)) todo.push_back(r);
    }
    if (shops.empty() && !otherWindow) return 0;
    if (shops.empty()) return fail("the window showing it is not a merchant's");
    if (otherWindow) return fail("another window shows it too");
    // A merchant without a home building sells from its squad's worn backpacks: those sections are
    // items of the stand-in's squad, which may go with it. Only a shop's counters (furniture) stay.
    if (!HasHomeBuilding(from)) return fail("it sells from its squad's backpacks");
    for (void* shop : shops)
        if (!Wr(shop, ST_merchant, static_cast<void*>(to))) return fail("could not write the merchant");
    for (uint8_t* hand : hands) {   // the hand's fields only (its vtable stays)
        Wr(hand, off::H_type, toHand.type);
        Wr(hand, off::H_container, toHand.container);
        Wr(hand, off::H_containerSerial, toHand.containerSerial);
        Wr(hand, off::H_index, toHand.index);
        Wr(hand, off::H_serial, toHand.serial);
    }
    // checked the way the game reads it
    if (NpcTrader() != to || InventoryWindowShows(from)) return fail("the window still shows the stand-in");
    return 1;
}

bool TradeWindowItems(bool merchantSide, std::vector<WindowItem>& out) {
    out.clear();
    void* merchant = nullptr;
    void* player = nullptr;
    if (!TradeWindows(merchant, player)) return false;
    void* window = merchantSide ? merchant : player;
    void* fn = VSlot(window, GUIV_getInventory);
    void* inv = fn ? CallNoArgPtrOn(fn, window) : nullptr;
    if (!inv) return false;
    // every section of that inventory (by name) and the items laid out in it
    const auto* map = reinterpret_cast<const uint8_t*>(inv) + INV_sections;
    uint64_t size = 0, bucketCount = 0;
    void** buckets = nullptr;
    if (!Rd(map, off::US_size, size) || size == 0 || size > 256) return true;
    if (!Rd(map, off::US_bucketCount, bucketCount) || !Rd(map, off::US_buckets, buckets) || !buckets) return true;
    void* node = nullptr;
    if (!Rd(buckets, bucketCount * sizeof(void*), node)) return true;
    for (uint64_t i = 0; node && i < size; ++i) {
        std::string name;
        void* sec = nullptr;
        if (ReadGameString(reinterpret_cast<uint8_t*>(node) + off::MapNode_key, name) && Rd(node, off::MapNode_mapped, sec) && sec) {
            uintptr_t first = 0, last = 0;
            if (Rd(sec, SEC_items, first) && Rd(sec, SEC_items + 8, last) && last >= first && (last - first) % kSectionItemSize == 0 &&
                (last - first) / kSectionItemSize < 2000) {
                for (uintptr_t p = first; p < last; p += kSectionItemSize) {
                    void* it = nullptr;
                    uint16_t box[2] = {0, 0};
                    WindowItem w;
                    if (!Rd(reinterpret_cast<const void*>(p), 0, it) || !it || !Rd(reinterpret_cast<const void*>(p), 8, box) || !ReadItemState(it, w.state)) continue;
                    w.section = name;
                    w.x = box[0];
                    w.y = box[1];
                    out.push_back(std::move(w));
                }
            }
        }
        if (!Rd(node, off::USNode_next, node)) break;
    }
    return true;
}

int TradeRightClick(bool merchantSide, const WindowItem& item) {
    void* merchant = nullptr;
    void* player = nullptr;
    if (!TradeWindows(merchant, player)) return -1;
    alignas(8) uint8_t section[kGameStringSize];
    GameStringView(item.section, section);
    int result = -1;
    if (!RClickSeh(merchantSide ? merchant : player, &result, section, item.x, item.y, merchantSide ? player : merchant)) return -1;
    return result;
}

bool ReadInventory(const void* c, std::vector<kc::ItemState>& out) {
    out.clear();
    void* inv = InventoryOf(c);
    if (!inv) return false;
    for (void* it : InventoryItems(inv)) {
        kc::ItemState s;
        if (ReadItemState(it, s)) out.push_back(std::move(s));
    }
    if (out.size() > kc::kMaxItemsPerInventory) out.resize(kc::kMaxItemsPerInventory);
    std::sort(out.begin(), out.end(), [](const kc::ItemState& a, const kc::ItemState& b) {
        return std::tie(a.section, a.y, a.x, a.templateSid, a.quantity) < std::tie(b.section, b.y, b.x, b.templateSid, b.quantity);
    });
    return true;
}

bool ExpireRegionWeather(void* region) {
    void* inst = nullptr;
    const int32_t zero = 0;
    return region && Rd(region, WR_instance, inst) && inst && Wr(inst, WI_end, zero);
}

namespace {
// WeatherRegion: vector<EffectGroup*>
constexpr uintptr_t WR_effectsBegin = 0x70, WR_effectsEnd = 0x78;
// EffectGroup: effect GameData, vector<EffectHandler*>, countdown to the next spawn
constexpr uintptr_t EG_data = 0x8, EG_handlersBegin = 0x20, EG_handlersEnd = 0x28, EG_spawnTimer = 0x40;
constexpr uintptr_t EG_vSpawn = 0x20;   // bool spawn()
// EffectHandler
constexpr uintptr_t EH_pos = 0x24, EH_strength = 0x48, EH_age = 0x54, EH_life = 0x58, EH_endless = 0x5C;
constexpr uintptr_t EH_vStop = 0x20;    // void stop()
constexpr uintptr_t EHP_struck = 0x69, EHP_strikeIn = 0x6C;                  // EffectHandlerPoint (lightning)
constexpr uintptr_t EHW_dir = 0x68, EHW_turnTo = 0x74, EHW_turnIn = 0x80;    // EffectHandlerWandering
constexpr float kNeverTurn = 1e9f;      // clients' wandering effects turn only when the host's do

thread_local const float* t_effectPos = nullptr;

bool ReadPointerVector(const void* obj, uintptr_t beginOff, uintptr_t endOff, size_t max, std::vector<void*>& out) {
    out.clear();
    void** b = nullptr;
    void** e = nullptr;
    if (!Rd(obj, beginOff, b) || !Rd(obj, endOff, e) || e < b || size_t(e - b) > max) return false;
    out.resize(size_t(e - b));
    return out.empty() || SafeCopy(out.data(), b, out.size() * sizeof(void*));
}

bool HandlerOfKind(const void* h, kc::EffectKind kind) {
    return Vtable(h) == Addr(kind == kc::EffectKind::Point ? rva::VtEffectHandlerPoint : rva::VtEffectHandlerWandering);
}

bool RdVec(const void* p, uintptr_t offset, kc::Vec3& v) {
    float f[3];
    if (!Rd(p, offset, f)) return false;
    v = {f[0], f[1], f[2]};
    return Finite(v);
}
bool WrVec(void* p, uintptr_t offset, const kc::Vec3& v) {
    const float f[3] = {v.x, v.y, v.z};
    return Finite(v) && Wr(p, offset, f);
}
} // namespace

bool ReadEffectGroups(void* region, std::vector<EffectGroupInfo>& out) {
    out.clear();
    std::vector<void*> groups;
    if (!region || !ReadPointerVector(region, WR_effectsBegin, WR_effectsEnd, 64, groups)) return false;
    std::vector<std::pair<kc::EffectKind, std::string>> counted;
    for (void* g : groups) {
        const uintptr_t vt = Vtable(g);
        EffectGroupInfo gi;
        if (vt == Addr(rva::VtEffectGroupPoint)) gi.kind = kc::EffectKind::Point;
        else if (vt == Addr(rva::VtEffectGroupWandering)) gi.kind = kc::EffectKind::Wandering;
        else continue;
        if (!SidAt(g, EG_data, gi.effectSid) || !ReadPointerVector(g, EG_handlersBegin, EG_handlersEnd, 1024, gi.handlers)) continue;
        gi.group = g;
        size_t same = 0;
        for (const auto& c : counted) same += c.first == gi.kind && c.second == gi.effectSid ? 1 : 0;
        if (same > 255) continue;
        gi.ordinal = uint8_t(same);
        counted.emplace_back(gi.kind, gi.effectSid);
        out.push_back(std::move(gi));
    }
    return true;
}

bool ReadEffect(void* h, kc::EffectKind kind, kc::WeatherEffect& e) {
    if (!HandlerOfKind(h, kind)) return false;
    uint8_t endless = 0;
    bool ok = RdVec(h, EH_pos, e.pos) && Rd(h, EH_strength, e.strength) && Rd(h, EH_age, e.age) && Rd(h, EH_life, e.life) &&
              Rd(h, EH_endless, endless);
    e.endless = endless != 0;
    if (kind == kc::EffectKind::Point) {
        uint8_t struck = 0;
        ok = ok && Rd(h, EHP_struck, struck) && Rd(h, EHP_strikeIn, e.strikeIn);
        e.struck = struck != 0;
    } else {
        ok = ok && RdVec(h, EHW_dir, e.dir) && RdVec(h, EHW_turnTo, e.turnTo);
    }
    return ok && std::isfinite(e.strength) && std::isfinite(e.age) && std::isfinite(e.life) && std::isfinite(e.strikeIn);
}

void BlockEffectSpawns(void* group) {
    const float later = 1e6f;
    Wr(group, EG_spawnTimer, later);
}

void* SpawnEffect(void* group, const kc::WeatherEffect& e) {
    void* fn = VSlot(group, EG_vSpawn);
    if (!fn || !Finite(e.pos)) return nullptr;
    std::vector<void*> before, after;
    if (!ReadPointerVector(group, EG_handlersBegin, EG_handlersEnd, 1024, before)) return nullptr;
    const float pos[3] = {e.pos.x, e.pos.y, e.pos.z};
    bool spawned = false;
    t_effectPos = pos;
    const bool called = CallBool(fn, group, spawned);
    t_effectPos = nullptr;
    if (!called || !spawned || !ReadPointerVector(group, EG_handlersBegin, EG_handlersEnd, 1024, after) || after.size() != before.size() + 1)
        return nullptr;
    void* h = after.back();
    if (!HandlerOfKind(h, e.kind)) return nullptr;
    // the host's random rolls instead of ours
    const uint8_t endless = e.endless ? 1 : 0;
    Wr(h, EH_strength, e.strength); Wr(h, EH_age, e.age); Wr(h, EH_life, e.life); Wr(h, EH_endless, endless);
    if (e.kind == kc::EffectKind::Point) {
        const uint8_t struck = e.struck ? 1 : 0;
        Wr(h, EHP_struck, struck);
        Wr(h, EHP_strikeIn, e.strikeIn);
    } else {
        WrVec(h, EHW_dir, e.dir);
        WrVec(h, EHW_turnTo, e.turnTo);
        Wr(h, EHW_turnIn, kNeverTurn);
    }
    return h;
}

bool WriteEffectState(void* h, const kc::EffectState& s) {
    if (!HandlerOfKind(h, kc::EffectKind::Wandering)) return false;
    return WrVec(h, EH_pos, s.pos) && WrVec(h, EHW_dir, s.dir) && WrVec(h, EHW_turnTo, s.turnTo) && Wr(h, EHW_turnIn, kNeverTurn);
}

bool StopEffect(void* h) {
    if (!HandlerOfKind(h, kc::EffectKind::Point) && !HandlerOfKind(h, kc::EffectKind::Wandering)) return false;
    void* fn = VSlot(h, EH_vStop);
    return fn && CallVoid(fn, h);
}

const float* EffectSpawnPosition() { return t_effectPos; }

bool RegionRebuildingEffects(void* region) {
    uint8_t dirty = 0;
    return Rd(region, WR_effectsDirty, dirty) && dirty != 0;
}

bool EffectShown(void* h) {
    uint8_t shown = 0;
    return Rd(h, 0x38, shown) && shown != 0;
}

void HurryEffectSpawn(void* group) {
    const float now = 0.0f;
    Wr(group, EG_spawnTimer, now);
}

std::string DescribeRegionWeathers(void* region) {
    constexpr uintptr_t WEATHER_effectsBegin = 0x10, WEATHER_effectsEnd = 0x18, kEffectEntry = 0x18;   // pair<GameData*, TripleInt>
    auto label = [](void* gd) {
        std::string sid, name;
        GameDataSid(gd, sid);
        ReadGameString(reinterpret_cast<const uint8_t*>(gd) + off::GD_name, name);
        return sid + " '" + name + "'";
    };
    std::vector<void*> seasons;
    if (!region || !ReadPointerVector(region, WR_seasonsBegin, WR_seasonsEnd, 64, seasons)) return "";
    std::string out;
    for (void* season : seasons) {
        uint32_t count = 0;
        void** list = nullptr;
        void* sgd = nullptr;
        if (!Rd(season, SEASON_data, sgd) || !Rd(season, SEASON_weatherCount, count) || !Rd(season, SEASON_weathers, list) || !list || count > 256)
            continue;
        std::string ssid;
        GameDataSid(sgd, ssid);
        for (uint32_t i = 0; i < count; ++i) {
            void* wt = nullptr;
            void* gd = nullptr;
            uint8_t* b = nullptr;
            uint8_t* e = nullptr;
            if (!Rd(list, i * sizeof(void*), wt) || !Rd(wt, WEATHER_data, gd)) continue;
            out += "  weather " + label(gd) + " season " + ssid + " effects:";
            if (Rd(wt, WEATHER_effectsBegin, b) && Rd(wt, WEATHER_effectsEnd, e) && e >= b && size_t(e - b) <= 64 * kEffectEntry)
                for (uint8_t* q = b; q < e; q += kEffectEntry) {
                    void* fx = nullptr;
                    if (Rd(q, 0, fx)) out += " " + label(fx);
                }
            out += "\n";
        }
    }
    return out;
}

void* CameraWeatherRegion() {
    void* system = nullptr;
    void* region = nullptr;
    return Rd(reinterpret_cast<void*>(Addr(rva::WeatherSystem)), 0, system) && system && Rd(system, 0, region) ? region : nullptr;
}

bool SetRagdoll(Character* c, bool on) {
    return IsCharacter(c) && CallBoolInt(FnAddr(FnRagdollMode), c, on, kRagdollWhole);
}

bool StandUp(Character* c) {
    void* m = Medical(c);
    if (!m) return false;
    const bool no = false;
    const float zero = 0.0f;
    Wr(m, off::MS_unconscious, no);
    Wr(m, off::MS_koTimer, zero);
    bool ok = SetRagdoll(c, false);
    if (void* fn = VSlot(c, slot::CH_setProneState)) ok = CallInt(fn, c, kProneNormal) && ok;
    // 0.3.15: lying down took CharMovement's Havok character away (0x5D0DB0 -> 0x65FE40) and only the
    // game's own get-up makes it again (0x33CB6A, right after its ragdollMode(false)). Without it
    // CharMovement's update (0x65FFA0) is skipped: the character and its name walked on, the body
    // stayed where it lay (kobody 07/12). Only when it is missing: the rest of the create's setup is not redone.
    void* mv = Movement(c);
    void* hk = nullptr;
    if (mv && Rd(mv, off::CM_havok, hk) && !hk) ok = CallVoid(FnAddr(FnMoveCreatePhysics), mv) && ok;
    return ok;
}

bool DestroyObject(void* obj) {
    GameWorld* w = World();
    if (!w || !IsCharacter(obj)) return false;
    // a character of the player's squads has a portrait in the squad bar (PortraitData, an item of a
    // tab's ItemBox): the game only takes it out through its squad (ActivePlatoon), never by a
    // straight delete; the mod never deletes one
    if (InPlayerSquad(static_cast<Character*>(obj))) return false;
    return CallDestroy(FnAddr(FnWorldDestroy), w, obj);
}

float GetFrameSpeed() {
    float v = 1.0f;
    GameWorld* w = World();
    return (w && Rd(w, off::GW_frameSpeedMult, v) && std::isfinite(v)) ? v : 1.0f;
}

bool GetPaused() {
    bool v = false;
    GameWorld* w = World();
    return w && Rd(w, off::GW_paused, v) && v;
}

bool Teleport(Character* c, const kc::Vec3& pos, const kc::Quat& rot) {
    void* m = Movement(c);
    if (!m || !Finite(pos)) return false;
    void* fn = VSlot(m, slot::CM_setPositionDirectionAndTeleport);
    const float p[3] = {pos.x, pos.y, pos.z};
    const float q[4] = {rot.w, rot.x, rot.y, rot.z};
    return fn && CallTeleport(fn, m, p, q);
}

namespace {
constexpr uintptr_t CM_speedOrders = 0x20, CM_desiredSpeed = 0xBC;   // CharMovement: MoveSpeed, float
constexpr int32_t kMoveSpeedCount = 4;
} // namespace

bool GetFacing(const Character* c, kc::Vec3& dir) {
    constexpr uintptr_t CM_facing = 0xD0;
    void* m = Movement(c);
    float d[3];
    if (!m || !Rd(m, CM_facing, d)) return false;
    dir = {d[0], d[1], d[2]};
    return Finite(dir);
}

bool FaceMovement(void* m, const kc::Vec3& dir) {
    constexpr uintptr_t CM_vFaceDirection = 0x30;
    void* fn = m ? VSlot(m, CM_vFaceDirection) : nullptr;
    const float d[3] = {dir.x, dir.y, dir.z};
    return fn && Finite(dir) && CallPtrArg2(fn, m, const_cast<float*>(d));
}

bool FaceDirection(Character* c, const kc::Vec3& dir) {
    constexpr uintptr_t CM_vFaceDirection = 0x30;
    void* m = Movement(c);
    void* fn = m ? VSlot(m, CM_vFaceDirection) : nullptr;
    const float d[3] = {dir.x, dir.y, dir.z};
    return fn && Finite(dir) && CallPtrArg2(fn, m, const_cast<float*>(d));
}

void* MovementOf(const Character* c) { return Movement(c); }

kc::Vec3 ForwardOf(const kc::Quat& q) {   // q * (0,0,1)
    return {2 * (q.x * q.z + q.w * q.y), 2 * (q.y * q.z - q.w * q.x), 1 - 2 * (q.x * q.x + q.y * q.y)};
}

bool ReadPace(const Character* c, uint8_t& gait, float& pace) {
    void* m = Movement(c);
    int32_t order = 0;
    if (!m || !Rd(m, CM_speedOrders, order) || !Rd(m, CM_desiredSpeed, pace) || !std::isfinite(pace)) return false;
    gait = uint8_t(order >= 0 && order < kMoveSpeedCount ? order : 0);
    return true;
}

bool ReadGroupSpeed(const Character* c, bool& groupOrder, bool& ownGroup, bool& moving, float& walk, float& cap) {
    void* m = Movement(c);
    int32_t order = 0;
    void* group = nullptr;
    kc::Vec3 dest;
    float speed = 0;
    if (!m || !Rd(m, CM_speedOrders, order) || !Rd(m, 0x10, group) || !Rd(m, 0xB4, walk) || !Rd(m, 0xBC, cap) || !std::isfinite(walk) ||
        !GetMovement(c, dest, moving, speed))
        return false;
    groupOrder = order == 3;
    ownGroup = group != nullptr;
    return true;
}

bool WriteSpeedCap(Character* c, float cap) {
    void* m = Movement(c);
    return m && std::isfinite(cap) && cap > 0 && Wr(m, 0xBC, cap);
}

bool WriteSpeedCapOf(void* movement, float cap) {
    return movement && std::isfinite(cap) && cap > 0 && Wr(movement, 0xBC, cap);
}

bool WritePace(Character* c, uint8_t gait, float pace) {
    void* m = Movement(c);
    if (!m || gait >= kMoveSpeedCount || !std::isfinite(pace) || pace < 0) return false;
    float cur = 0;
    int32_t order = 0;
    if (Rd(m, CM_desiredSpeed, cur) && Rd(m, CM_speedOrders, order) && cur == pace && order == gait) return true;
    return Wr(m, CM_speedOrders, int32_t(gait)) && Wr(m, CM_desiredSpeed, pace);
}

namespace {
constexpr uintptr_t CH_animation = 0x448;      // Character: AnimationClass*
constexpr uintptr_t AC_owner = 0x2D8;          // AnimationClass: Character* me
constexpr uintptr_t AC_animList = 0x2C0;       // AnimationClass: AnimsListsManager::AnimList*
constexpr uintptr_t AL_allAnims = 0xB8;        // AnimList: unordered_map<string, AnimationData*>
constexpr uintptr_t AC_reqAction = 0x210, AC_reqCarryL = 0x21E, AC_reqCarryR = 0x21F, AC_reqCarried = 0x220,
                    AC_reqCombatMode = 0x244;  // AnimationRequirement (at +0xF0) fields
constexpr uintptr_t AD_dataName = 0x8;         // AnimationData
constexpr uintptr_t TQ_animation = 0x0;        // CombatTechniqueData
constexpr uintptr_t kTechniqueList = 0x2011F78;   // lektor<CombatTechniqueData*>: every technique

using FnCombatAnim = void (*)(void* ac, void* technique, float speed, void* extra);
using FnPlayAction = void (*)(void* ac, void* anim, float speedMult, float weight, bool stumble);
using FnAnimPtr = void (*)(void* ac, void* anim);
using FnAnimBool3 = void (*)(void* ac, bool a, bool b, bool c);
using FnAnimStr = bool (*)(void* ac, const void* name);
bool SehCombatAnim(void* fn, void* ac, void* t, float speed, void* extra) {
    __try { reinterpret_cast<FnCombatAnim>(fn)(ac, t, speed, extra); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool SehPlayAction(void* fn, void* ac, void* a, float s, float w, bool st) {
    __try { reinterpret_cast<FnPlayAction>(fn)(ac, a, s, w, st); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool SehAnimPtr(void* fn, void* ac, void* a) {
    __try { reinterpret_cast<FnAnimPtr>(fn)(ac, a); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool SehAnimBool3(void* fn, void* ac, bool a, bool b, bool c) {
    __try { reinterpret_cast<FnAnimBool3>(fn)(ac, a, b, c); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool SehAnimStr(void* fn, void* ac, const void* name) {
    __try { reinterpret_cast<FnAnimStr>(fn)(ac, name); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

bool ReadStdString(const void* p, std::string& out) { return ReadGameString(p, out); }

Character* AnimOwner(const void* ac) {
    void* c = nullptr;
    return ac && Rd(ac, AC_owner, c) && IsCharacter(c) ? static_cast<Character*>(c) : nullptr;
}

void* AnimationOf(const Character* c) {
    void* ac = nullptr;
    return IsCharacter(c) && Rd(c, CH_animation, ac) && AnimOwner(ac) == c ? ac : nullptr;
}

// The body's scene node (AnimationClass +0xB0, live once its visuals are built, +0x88). A ragdoll is
// started from where this node is (AnimationClass::setRagdoll, 0x5B9A10, reads Node::getPosition and
// puts the node on the character only when it reads Vector3::ZERO), and only Character::setPosition
// (0x5CA680, through AnimationClass 0x5B1B00) and the reset of a body put down (0x5CCBA0) move it with
// the character; a CharMovement teleport leaves it where it was.
namespace {
constexpr uintptr_t AC_visualsBuilt = 0x88;    // AnimationClass: bool
constexpr uintptr_t AC_node = 0xB0;            // AnimationClass: Ogre::SceneNode*
using NodeGetPosFn = float* (*)(const void* node, float* out);   // Vector3 Node::getPosition() const (hidden return)
using NodeSetPosFn = void (*)(void* node, const float* pos);      // void Node::setPosition(const Vector3&)
void* OgreNodeExport(const char* name) {
    static HMODULE ogre = GetModuleHandleW(L"OgreMain_x64.dll");
    return ogre ? reinterpret_cast<void*>(GetProcAddress(ogre, name)) : nullptr;
}
void* BodyNode(Character* c) {
    void* ac = AnimationOf(c);
    bool built = false;
    void* node = nullptr;
    return ac && Rd(ac, AC_visualsBuilt, built) && built && Rd(ac, AC_node, node) ? node : nullptr;
}
bool SehNodeGetPos(void* fn, const void* node, float* out) {
    __try { reinterpret_cast<NodeGetPosFn>(fn)(node, out); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool SehNodeSetPos(void* fn, void* node, const float* p) {
    __try { reinterpret_cast<NodeSetPosFn>(fn)(node, p); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
using AnimSetPosFn = void (*)(void* anim, const float* pos, const float* dir);
bool SehAnimSetPos(void* fn, void* anim, const float* p, const float* dir) {
    __try { reinterpret_cast<AnimSetPosFn>(fn)(anim, p, dir); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

// AnimationClass +0x2F8: the body parts in ragdoll, a mask (1 the whole body, 0x800 the whole body
// carried on a shoulder, 2/4/0x10/0x20 limbs). Character::ragdollMode(on, part) is a no-op when that
// mask already says so (its query 0x7D1390: (mask & part) == part).
bool AnimRagdollMask(const Character* c, uint32_t& out) {
    void* ac = AnimationOf(c);
    return ac && Rd(ac, 0x2F8, out);
}

bool BodyNodePosition(Character* c, kc::Vec3& out) {
    static void* fn = OgreNodeExport("?getPosition@Node@Ogre@@QEBA?AVVector3@2@XZ");
    void* node = BodyNode(c);
    float p[3] = {0, 0, 0};
    if (!fn || !node || !SehNodeGetPos(fn, node, p)) return false;
    out = {p[0], p[1], p[2]};
    return Finite(out);
}

// 0.3.4 (suite 13/10 16:19): the node alone did not stay put. The animation update (0x5B5590,
// AnimationClass vtable) puts it back every frame on the anchor AnimationClass +0x258, which only
// AnimationClass::<set position and direction> (0x5B18F0) writes, from CharMovement's update
// (0x65FFA0). A knocked-out body stood up and teleported got neither: its node was back where it
// lay 0.3 s later ("1066 units away again before it lies down"), and its ragdoll started there.
// The anchor is moved with the node (a zero direction leaves the orientation as it is).
bool PlaceBodyNode(Character* c, const kc::Vec3& pos) {
    static void* fn = OgreNodeExport("?setPosition@Node@Ogre@@QEAAXAEBVVector3@2@@Z");
    void* node = BodyNode(c);
    const float p[3] = {pos.x, pos.y, pos.z};
    if (!fn || !node || !Finite(pos)) return false;
    const float noTurn[3] = {0.0f, 0.0f, 0.0f};
    const bool anchored = SehAnimSetPos(FnAddr(FnAnimSetPosition), AnimationOf(c), p, noTurn);
    return SehNodeSetPos(fn, node, p) && anchored;
}

std::string TechniqueName(const void* t) {
    std::string s;
    if (t) ReadGameString(reinterpret_cast<const uint8_t*>(t) + TQ_animation, s);
    return s;
}

std::string AnimDataName(const void* a) {
    std::string s;
    if (a) ReadGameString(reinterpret_cast<const uint8_t*>(a) + AD_dataName, s);
    return s;
}

void* FindTechnique(const std::string& name) {
    static std::unordered_map<std::string, void*> cache;
    if (name.empty()) return nullptr;
    if (auto it = cache.find(name); it != cache.end()) return it->second;
    // attacks, then blocks (and dodges), each a lektor<CombatTechniqueData*> right after the other
    for (uintptr_t listRva : {kTechniqueList, kTechniqueList + 0x18, kTechniqueList + 0x30, kTechniqueList - 0x18}) {
        const void* list = reinterpret_cast<const void*>(Addr(listRva));
        uint32_t n = 0;
        void** data = nullptr;
        if (!Rd(list, off::LK_count, n) || !Rd(list, off::LK_data, data) || !data || n > 100000) continue;
        for (uint32_t i = 0; i < n; ++i) {
            void* t = nullptr;
            if (Rd(data, i * sizeof(void*), t) && t && TechniqueName(t) == name) {
                cache[name] = t;
                return t;
            }
        }
    }
    return nullptr;
}

void* FindAnimData(const Character* c, const std::string& name) {
    void* ac = AnimationOf(c);
    void* list = nullptr;
    if (!ac || name.empty() || !Rd(ac, AC_animList, list) || !list) return nullptr;
    const uint8_t* map = reinterpret_cast<const uint8_t*>(list) + AL_allAnims;
    uint64_t size = 0, bucketCount = 0;
    void** buckets = nullptr;
    void* node = nullptr;
    if (!Rd(map, off::US_size, size) || size == 0 || size > 100000 || !Rd(map, off::US_bucketCount, bucketCount) ||
        !Rd(map, off::US_buckets, buckets) || !buckets || !Rd(buckets, bucketCount * sizeof(void*), node))
        return nullptr;
    for (uint64_t i = 0; node && i < size; ++i) {
        void* a = nullptr;
        if (Rd(node, off::MapNode_mapped, a) && a && AnimDataName(a) == name) return a;
        if (!Rd(node, off::USNode_next, node)) break;
    }
    return nullptr;
}

bool ReadAnimModes(const Character* c, AnimModes& out) {
    void* ac = AnimationOf(c);
    void* action = nullptr;
    int32_t combat = 0;
    uint8_t l = 0, r = 0, carried = 0;
    if (!ac || !Rd(ac, AC_reqAction, action) || !Rd(ac, AC_reqCombatMode, combat) || !Rd(ac, AC_reqCarryL, l) || !Rd(ac, AC_reqCarryR, r) ||
        !Rd(ac, AC_reqCarried, carried))
        return false;
    out.action = AnimDataName(action);
    out.combat = combat == 1;
    out.carried = carried != 0;
    out.carryLeft = l != 0;
    out.carryRight = r != 0;
    uint8_t gl = 0, gu = 0;
    Rd(ac, 0x24C, gl);
    Rd(ac, 0x24D, gu);
    out.guardLegs = gl != 0;
    out.guardUpper = gu != 0;
    return true;
}

std::string CurrentTechniqueName(const Character* c) {
    constexpr uintptr_t AC_reqTechnique = 0x208;
    void* ac = AnimationOf(c);
    void* t = nullptr;
    std::string n = ac && Rd(ac, AC_reqTechnique, t) && t ? TechniqueName(t) : "";
    for (char& ch : n) if (ch == ' ') ch = '_';
    return n.empty() ? "-" : n;
}

std::string ItemTemplate(const void* item);

namespace {
constexpr uintptr_t AC_layers = 0xD0;                       // lektor<AnimationLayer*>
constexpr uintptr_t AL_addList = 0x0, AL_removeList = 0x18;  // lektor<SingleAnimation*>
constexpr uintptr_t SA_name = 0x0, SA_data = 0x30, SA_speed = 0x40, SA_weight = 0x44, SA_desired = 0x48, SA_time = 0x50, SA_time01 = 0x54,
                    SA_looped = 0x5D;
} // namespace

bool ReadPlayingAnims(const Character* c, std::vector<PlayingAnim>& out) {
    out.clear();
    void* ac = AnimationOf(c);
    if (!ac) return false;
    uint32_t nl = 0;
    void** layers = nullptr;
    if (!Rd(ac, AC_layers + off::LK_count, nl) || !Rd(ac, AC_layers + off::LK_data, layers) || !layers || nl > 8) return false;
    for (uint32_t li = 0; li < nl; ++li) {
        void* layer = nullptr;
        if (!Rd(layers, li * sizeof(void*), layer) || !layer) continue;
        for (int list = 0; list < 2; ++list) {
            const uintptr_t lo = list == 0 ? AL_addList : AL_removeList;
            uint32_t n = 0;
            void** items = nullptr;
            if (!Rd(layer, lo + off::LK_count, n) || !Rd(layer, lo + off::LK_data, items) || !items || n > 64) continue;
            for (uint32_t i = 0; i < n; ++i) {
                void* sa = nullptr;
                PlayingAnim a;
                uint8_t looped = 0;
                void* data = nullptr;
                if (!Rd(items, i * sizeof(void*), sa) || !sa || !ReadGameString(sa, a.anim) || !Rd(sa, SA_speed, a.speed) || !Rd(sa, SA_weight, a.weight) ||
                    !Rd(sa, SA_desired, a.desired) || !Rd(sa, SA_time, a.time) || !Rd(sa, SA_time01, a.time01) || !Rd(sa, SA_looped, looped))
                    continue;
                if (Rd(sa, SA_data, data) && data) a.data = AnimDataName(data);
                uint8_t synched = 0;
                Rd(sa, 0x5E, synched);
                a.synched = synched != 0;
                a.layer = uint8_t(li);
                a.looped = looped != 0;
                a.fadingOut = list == 1;
                a.single = sa;
                out.push_back(std::move(a));
            }
        }
    }
    return true;
}

bool ReadAnimMaster(const Character* c, float& time, float& speed) {
    constexpr uintptr_t AC_masterTime = 0xC8, AC_masterSpeed = 0xCC;
    void* ac = AnimationOf(c);
    return ac && Rd(ac, AC_masterTime, time) && Rd(ac, AC_masterSpeed, speed) && std::isfinite(time) && std::isfinite(speed);
}

bool WriteAnimMaster(void* ac, float time, float speed) {
    constexpr uintptr_t AC_masterTime = 0xC8, AC_masterSpeed = 0xCC;
    return ac && std::isfinite(time) && std::isfinite(speed) && Wr(ac, AC_masterTime, time) && Wr(ac, AC_masterSpeed, speed);
}

void* SingleAnimOwner(const void* single) {
    constexpr uintptr_t SA_class = 0x38;
    void* ac = nullptr;
    return single && Rd(single, SA_class, ac) ? ac : nullptr;
}

bool SingleAnimName(const void* single, std::string& out) { return single && ReadGameString(single, out); }

bool ReadSingleAnimTime(const void* sa, float& time) { return sa && Rd(sa, SA_time, time) && std::isfinite(time); }

bool ReadAnimMasterOf(const void* ac, float& time, float& speed) {
    constexpr uintptr_t AC_masterTime = 0xC8, AC_masterSpeed = 0xCC;
    return ac && Rd(ac, AC_masterTime, time) && Rd(ac, AC_masterSpeed, speed) && std::isfinite(time) && std::isfinite(speed);
}

float SyncedAnimTime(const void* sa, float mine, float want, bool looped, float gameSpeed) {
    // closer than that, our own smooth progress stays (the host's samples arrive with network
    // jitter, which the game speed multiplies)
    const float kTolerance = std::min(0.4f, 0.12f * std::max(1.0f, gameSpeed));
    float d = want - mine;
    float t01 = 0;
    if (looped && Rd(sa, SA_time01, t01) && t01 > 0.02f && mine > 0.01f) {
        const float length = mine / t01;
        if (std::isfinite(length) && length > 0.05f) {
            d = std::fmod(d, length);
            if (d > length * 0.5f) d -= length;
            if (d < -length * 0.5f) d += length;
        }
    }
    // far off: jump to the host's (a looping walk or idle: caught up a third of the way per frame
    // instead, a jump in a loop is a visible pop, 11 October); a little off: ease toward it (no
    // visible step); close: ours
    if (std::fabs(d) > kTolerance * 2.5f) return looped ? mine + d * 0.3f : mine + d;
    if (std::fabs(d) > kTolerance * 0.25f) return mine + d * 0.15f;
    return mine;
}

void WriteSingleAnim(void* sa, float time, float speed, float weight, float desired) {
    constexpr uintptr_t SA_stillWanted = 0x67;
    if (!sa || !std::isfinite(time) || !std::isfinite(speed)) return;
    const uint8_t wanted = desired > 0.0f ? 1 : 0;   // the per-frame selection we skip would set it
    Wr(sa, SA_stillWanted, wanted);
    Wr(sa, SA_time, time);
    Wr(sa, SA_speed, speed);
    Wr(sa, SA_weight, weight);
    Wr(sa, SA_desired, desired);
}

namespace {
using FnRunAnimLayer = void (*)(void* ac, void* anim, float speed, int layer, float blend);
bool SehRunAnimLayer(void* fn, void* ac, void* a, float s, int l, float b) {
    __try { reinterpret_cast<FnRunAnimLayer>(fn)(ac, a, s, l, b); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

bool CallRunAnimation(Character* c, void* animData, float speed, int layer, float blend) {
    void* ac = AnimationOf(c);
    return ac && animData && SehRunAnimLayer(FnAddr(FnRunAnimationLayer), ac, animData, speed, layer, blend);
}

std::string CurrentStumbleName(const Character* c) {
    constexpr uintptr_t AC_reqStumble = 0x228;
    void* ac = AnimationOf(c);
    void* a = nullptr;
    std::string n = ac && Rd(ac, AC_reqStumble, a) && a ? AnimDataName(a) : "";
    return n.empty() ? "-" : n;
}

bool WeaponInHands(const Character* c, std::string& itemSid, std::string& fromSection) {
    constexpr uintptr_t CHH_weaponInHands = 0x6D8, CHH_sheathLocation = 0x6E0;
    void* w = nullptr;
    if (Vtable(c) != Addr(rva::VtCharacterHuman) || !Rd(c, CHH_weaponInHands, w) || !w) return false;
    itemSid = ItemTemplate(w);
    ReadGameString(reinterpret_cast<const uint8_t*>(c) + CHH_sheathLocation, fromSection);
    return !itemSid.empty();
}

bool CallStartCombatAnim(void* fn, Character* c, void* technique, float speed) {
    void* ac = AnimationOf(c);
    GameString extra;
    if (!ac || !technique || !fn || !MakeGameString("", extra)) return false;
    return SehCombatAnim(fn, ac, technique, speed, &extra);   // the callee owns (and destroys) the by-value string
}

bool CallAnimVoid(void* fn, Character* c) {
    void* ac = AnimationOf(c);
    return ac && fn && CallVoid(fn, ac);
}

bool CallPlayAction(Character* c, void* animData, float speedMult, float weight, bool stumble) {
    void* ac = AnimationOf(c);
    return ac && animData && SehPlayAction(FnAddr(FnAnimPlayAction), ac, animData, speedMult, weight, stumble);
}

bool CallStopActionNamed(Character* c, const std::string& name) {
    void* ac = AnimationOf(c);
    if (!ac) return false;
    if (name.empty()) return CallVoid(FnAddr(FnAnimStopAction), ac);
    GameString s;
    if (!MakeGameString(name, s)) return CallVoid(FnAddr(FnAnimStopAction), ac);
    return SehAnimStr(FnAddr(FnAnimStopActionNamed), ac, &s);
}

bool CallStartStumble(Character* c, void* animData) {
    void* ac = AnimationOf(c);
    return ac && animData && SehAnimPtr(FnAddr(FnAnimStartStumble), ac, animData);
}

bool CallSetCombatMode(Character* c, bool on) {
    void* ac = AnimationOf(c);
    return ac && CallBoolArg(FnAddr(FnAnimSetCombatMode), ac, on);
}

bool CallSetGuard(Character* c, bool legs, bool on) {
    void* ac = AnimationOf(c);
    return ac && CallBoolArg(FnAddr(legs ? FnAnimGuardLegs : FnAnimGuardUpper), ac, on);
}

Character* CharacterOfHand(const void* hand) {
    void* fn = FnAddr(FnHandleResolve);
    void* table = reinterpret_cast<void*>(Addr(rva::HandleTable));
    void* obj = hand ? CallResolve(fn, table, hand) : nullptr;
    return IsCharacter(obj) ? static_cast<Character*>(obj) : nullptr;
}

namespace {
using FnCreateLabel = void* (*)(void* gui, const void* text, const float* colour, int size, int speed);
using FnLabelTrack = void (*)(void* label, const void* hand, const float* offset);
using FnLabelColor = void (*)(void* label, const float* colour);
void* SehCreateLabel(void* fn, void* gui, const void* t, const float* c, int sz, int sp) {
    __try { return reinterpret_cast<FnCreateLabel>(fn)(gui, t, c, sz, sp); } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
bool SehLabelTrack(void* fn, void* l, const void* h, const float* o) {
    __try { reinterpret_cast<FnLabelTrack>(fn)(l, h, o); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool SehLabelColor(void* fn, void* l, const float* c) {
    __try { reinterpret_cast<FnLabelColor>(fn)(l, c); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

void* ShowFloater(Character* c, const std::string& text, const float colour[4], int size, int speed) {
    GameString s;
    if (!IsCharacter(c) || !MakeGameString(text.substr(0, 15), s)) return nullptr;
    void* label = SehCreateLabel(FnAddr(FnCreateScreenLabel), reinterpret_cast<void*>(Addr(rva::TradeGui)), &s, colour, size, speed);
    if (!label) return nullptr;
    const float offset[3] = {0.0f, 15.0f, 0.0f};   // as addWound places it
    SehLabelTrack(FnAddr(FnLabelSetTracking), label, reinterpret_cast<const uint8_t*>(c) + off::RO_handle, offset);
    return label;
}

namespace {
constexpr uintptr_t IT_inInventoryFlag = 0xD8, IT_itemGroup = 0x188;
constexpr uintptr_t IV_isPhysical = 0xF8, IV_activate = 0x228, IV_setInventoryWeAreIn = 0x358, IV_getPosition = 0x40;
constexpr uintptr_t kNoHandleGlobal = 0x1E3A5F8;      // the empty hand the game gives a dropped item
constexpr uintptr_t kIdentityQuatPtr = 0x2247DA0;     // pointer to Quaternion::IDENTITY, as dropItem uses it
using FnActivate = void (*)(void* item, bool on, const float* pos, const float* quat, bool a, const int* indoors, bool b);
bool SehActivate(void* fn, void* item, const float* pos, const float* quat) {
    const int maybe = 2;
    __try { reinterpret_cast<FnActivate>(fn)(item, true, pos, quat, false, &maybe, false); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

bool ItemOnGround(void* item) {
    uint8_t inInv = 1;
    void* group = nullptr;
    bool physical = false;
    void* fn = VSlot(item, IV_isPhysical);
    return item && Rd(item, IT_inInventoryFlag, inInv) && inInv == 0 && Rd(item, IT_itemGroup, group) && !group && fn &&
           CallBool(fn, item, physical) && physical;
}

bool ItemLoose(void* item) {
    uint8_t inInv = 1;
    return item && !IsCharacter(item) && Rd(item, IT_inInventoryFlag, inInv) && inInv == 0;
}

bool ItemPlacedInWorld(void* item) {
    constexpr uintptr_t kActive = 0x190;   // IT_active below: set by activate, cleared by deactivate
    uint8_t active = 0;
    void* group = nullptr;
    return ItemLoose(item) && ((Rd(item, kActive, active) && active != 0) || (Rd(item, IT_itemGroup, group) && group));
}

bool DescribeGroundItem(void* item, kc::Handle& h, kc::ItemState& s, kc::Vec3& pos) {
    float p[3];
    void* fn = VSlot(item, IV_getPosition);
    if (!item || !ReadHandle(reinterpret_cast<uint8_t*>(item) + off::RO_handle, h) || !ReadItemState(item, s) || !fn || !CallGetVec3(fn, item, p))
        return false;
    pos = {p[0], p[1], p[2]};
    s.section.clear();
    s.x = s.y = 0;
    s.equipped = false;
    return Finite(pos);
}

void* ResolveItem(const kc::Handle& h) {
    alignas(8) uint8_t hand[off::HandSize] = {};
    const uintptr_t vt = Addr(rva::VtHand);
    std::memcpy(hand, &vt, 8);
    std::memcpy(hand + off::H_type, &h.type, 4);
    std::memcpy(hand + off::H_container, &h.container, 4);
    std::memcpy(hand + off::H_containerSerial, &h.containerSerial, 4);
    std::memcpy(hand + off::H_index, &h.index, 4);
    std::memcpy(hand + off::H_serial, &h.serial, 4);
    void* obj = CallResolve(FnAddr(FnHandleResolve), reinterpret_cast<void*>(Addr(rva::HandleTable)), hand);
    kc::Handle back;
    return obj && ReadHandle(reinterpret_cast<uint8_t*>(obj) + off::RO_handle, back) && back == h && !IsCharacter(obj) ? obj : nullptr;
}

void* CreateGroundItem(const kc::ItemState& s, const kc::Vec3& pos, kc::Handle& localHandle, std::string* why) {
    void* item = CreateItemFromState(s, why);
    if (!item) return nullptr;
    void* setInv = VSlot(item, IV_setInventoryWeAreIn);
    void* activate = VSlot(item, IV_activate);
    void* quat = nullptr;
    if (!setInv || !activate || !Rd(reinterpret_cast<void*>(Addr(kIdentityQuatPtr)), 0, quat) || !quat) return nullptr;
    CallPtrArg2(setInv, item, reinterpret_cast<void*>(Addr(kNoHandleGlobal)));
    const float p[3] = {pos.x, pos.y, pos.z};
    if (!SehActivate(activate, item, p, static_cast<const float*>(quat))) return nullptr;
    ReadHandle(reinterpret_cast<uint8_t*>(item) + off::RO_handle, localHandle);
    return item;
}

void* FirstLooseItem(Character* c) {
    void* inv = InventoryOf(c);
    if (!inv) return nullptr;
    for (void* it : InventoryItems(inv)) {
        uint8_t equipped = 0;
        if (Rd(it, IT_equipped, equipped) && !equipped) return it;
    }
    return nullptr;
}

bool CallDropItem(Character* c, void* item) {
    constexpr uintptr_t CH_vDropItem = 0x1A8;
    void* fn = VSlot(c, CH_vDropItem);
    return IsCharacter(c) && item && fn && CallPtrArg2(fn, c, item);
}

bool CallGiveItem(Character* c, void* item) {
    bool given = false;
    return IsCharacter(c) && item && GiveItemSeh(FnAddr(FnGiveItem), c, item, given) && given;
}

bool GiveNewItem(Character* c, const std::string& sid, int32_t qty, std::string* why) {
    if (!IsCharacter(c)) { if (why) *why = "no character"; return false; }
    kc::ItemState st;
    st.templateSid = sid;
    st.quantity = qty > 0 ? qty : 1;
    void* item = CreateItemFromState(st, why);
    if (!item) return false;
    // A refused new item is destroyed here: made by the factory and held by nobody, it stayed in the world (the
    // host crashed in its next frame, kenshi_x64+0x6d1c7 reading +0x1F8, after a refused machinegive)
    bool given = false;
    if (!GiveItemSeh(FnAddr(FnGiveItem), c, item, given) || !given) {
        if (GameWorld* w = World()) CallDestroy(FnAddr(FnWorldDestroy), w, item);   // never left held by nobody
        if (why) *why = "giveItem refused (inventory full?)";
        return false;
    }
    return true;
}

// Tests (sandbox): n new items straight into that section of a holder (a machine), never through a
// character's inventory: 17/10 nightitems, member 0's bag was full, the item went where the game's give
// put it and the host crashed in its next frame (kenshi_x64+0x6d1c7, an item model without "texture
// map"). Not taken there: destroyed at once.
bool GiveNewItemInto(void* holder, const std::string& sid, int32_t qty, const std::string& section, std::string* why) {
    void* inv = InventoryOf(holder);
    if (!inv) { if (why) *why = "no inventory"; return false; }
    kc::ItemState st;
    st.templateSid = sid;
    st.quantity = qty > 0 ? qty : 1;
    void* item = CreateItemFromState(st, why);
    if (!item) return false;
    if (PlaceItem(inv, item, section, -1, -1, st.quantity, false)) return true;
    if (GameWorld* w = World()) CallDestroy(FnAddr(FnWorldDestroy), w, item);
    if (why) *why = "no room";
    return false;
}

namespace {
constexpr uintptr_t kZoneManagerPtr = 0x21349C0;   // GameWorld::zoneMgr, as AI::findFoodOnGround reads it
constexpr uintptr_t ZM_objectGrid = 0x80;          // ZoneSpacialGrid of objects
constexpr uintptr_t kFnGetObjects = 0x9FF210;      // ZoneSpacialGrid::getObjects(point, radius, filter, lektor&, max)
constexpr uintptr_t kLektorPtrVt = 0x168BAF0;      // lektor<RootObject*> vtable
constexpr uintptr_t kGameNew = 0xED6504, kGameDelete = 0xED64FE;   // the game's operator new / delete
struct GameLektor {
    uintptr_t vt;
    uint32_t count, capacity;
    void** data;
};
using FnGetObjects = int (*)(void* grid, const float* pt, float radius, int filter, GameLektor* out, int max);
using FnNew = void* (*)(size_t);
using FnDelete = void (*)(void*);
bool SehGetObjects(void* grid, const float* pt, float r, GameLektor* lk) {
    __try { reinterpret_cast<FnGetObjects>(Addr(kFnGetObjects))(grid, pt, r, 0, lk, 0x7FFFFFFF); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

bool DescribeInventoryItem(void* item, kc::ItemState& s) { return item && ReadItemState(item, s); }

void AllObjectsNear(const kc::Vec3& pos, float radius, std::vector<void*>& out) {
    out.clear();
    void* zm = nullptr;
    if (!Rd(reinterpret_cast<void*>(Addr(kZoneManagerPtr)), 0, zm) || !zm) return;
    // the zone manager keeps one grid per kind: buildings and furniture (beds, stools, chests,
    // machines) at +0x48, items at +0x80 (characters at +0x10, not wanted here)
    for (uintptr_t grid : {uintptr_t(0x48), ZM_objectGrid}) {
        GameLektor lk{Addr(kLektorPtrVt), 0, 10, nullptr};
        lk.data = static_cast<void**>(reinterpret_cast<FnNew>(Addr(kGameNew))(10 * sizeof(void*)));
        if (!lk.data) return;
        const float pt[3] = {pos.x, pos.y, pos.z};
        if (SehGetObjects(reinterpret_cast<uint8_t*>(zm) + grid, pt, radius, &lk))
            for (uint32_t i = 0; i < lk.count && i < 100000; ++i) {
                void* o = nullptr;
                if (Rd(lk.data, i * sizeof(void*), o) && o) out.push_back(o);
            }
        if (lk.data) reinterpret_cast<FnDelete>(Addr(kGameDelete))(lk.data);
    }
}

namespace {
void ItemsNearIf(const kc::Vec3& pos, float radius, std::vector<void*>& out, bool (*keep)(void*));
} // namespace

void GroundItemsNear(const kc::Vec3& pos, float radius, std::vector<void*>& out) {
    ItemsNearIf(pos, radius, out, [](void* o) { return !IsCharacter(o) && ItemOnGround(o); });
}

void LooseItemsNear(const kc::Vec3& pos, float radius, std::vector<void*>& out) {
    ItemsNearIf(pos, radius, out, [](void* o) { return ItemLoose(o); });
}

namespace {
void ItemsNearIf(const kc::Vec3& pos, float radius, std::vector<void*>& out, bool (*keep)(void*)) {
    out.clear();
    void* zm = nullptr;
    if (!Rd(reinterpret_cast<void*>(Addr(kZoneManagerPtr)), 0, zm) || !zm) return;
    // a lektor exactly as the game builds one for this call (its storage from the game's heap)
    GameLektor lk{Addr(kLektorPtrVt), 0, 10, nullptr};
    lk.data = static_cast<void**>(reinterpret_cast<FnNew>(Addr(kGameNew))(10 * sizeof(void*)));
    if (!lk.data) return;
    const float pt[3] = {pos.x, pos.y, pos.z};
    if (SehGetObjects(reinterpret_cast<uint8_t*>(zm) + ZM_objectGrid, pt, radius, &lk))
        for (uint32_t i = 0; i < lk.count && i < 100000; ++i) {
            void* o = nullptr;
            if (Rd(lk.data, i * sizeof(void*), o) && o && keep(o)) out.push_back(o);
        }
    if (lk.data) reinterpret_cast<FnDelete>(Addr(kGameDelete))(lk.data);
}
} // namespace

namespace {
// Every class whose activate is Item::activate (vt 0x228 -> 0x75D9B0): Item and its subclasses.
constexpr uintptr_t kItemVtables[] = {0x1685358 /* SeveredLimbItem */, 0x16857C8 /* Gear */, 0x1685F78 /* RobotLimbItem */,
                                      0x16B61F8 /* BlueprintItem */, 0x170DD18 /* Item */, 0x170E138 /* MapItem */,
                                      0x170E9F8 /* NestItem */, 0x170EF28 /* MoneyItem */, 0x170F4F8 /* ContainerItem */,
                                      0x1723B18 /* Weapon */, 0x1724398 /* Armour */, 0x17247F8 /* LockedArmour */,
                                      0x1726CB8 /* Sword */, 0x17270F8 /* Crossbow */};
constexpr uintptr_t IT_active = 0x190;            // set by activate (vt 0x230), cleared by deactivate
constexpr int kItemTypeArmour = 3;                // itemType::ARMOUR
} // namespace

bool IsItemObject(const void* obj) {
    const uintptr_t vt = obj ? Vtable(obj) : 0;
    if (!vt) return false;
    for (uintptr_t v : kItemVtables)
        if (vt == Addr(v)) return true;
    return false;
}

bool ItemInWorld(void* item) {
    uint8_t inInv = 1, active = 0;
    void* group = nullptr;
    return IsItemObject(item) && Rd(item, IT_inInventoryFlag, inInv) && inInv == 0 && Rd(item, IT_active, active) && active != 0 &&
           Rd(item, IT_itemGroup, group) && !group;
}

void WorldItemsNear(const kc::Vec3& pos, float radius, std::vector<void*>& out) {
    ItemsNearIf(pos, radius, out, [](void* o) { return ItemInWorld(o); });
}

void* InventoryCallback(void* inventory) {
    void* cb = nullptr;
    return inventory && Rd(inventory, 0x80, cb) ? cb : nullptr;
}

void* InventoryOfHolder(void* holder) { return InventoryOf(holder); }

bool InventoryDrop(void* inventory, void* item) {
    void* fn = inventory && item ? VSlot(inventory, INVV_drop) : nullptr;
    return fn && CallPtrArg2(fn, inventory, item);
}

bool InventoryRemove(void* inventory, void* item) {
    void* fn = inventory && item ? VSlot(inventory, INVV_removeDontDestroy) : nullptr;
    using FnRemove = bool (*)(void* inv, void* item, int qty, bool returnCopyIfSomeLeft);
    __try { return fn && reinterpret_cast<FnRemove>(fn)(inventory, item, -1, true); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

bool DropFromHolder(void* holder, void* item, Character* dropper) {
    void* inv = InventoryOf(holder);
    if (!inv || !item || !IsCharacter(dropper)) return false;
    // out of the chest first (the dropper's dropItem would otherwise look for it in its own body's
    // sections), whole stack, never destroyed, through the inventory that really owns it
    int q = 1;
    Rd(item, IT_quantity, q);
    void* taken = TakeFromHome(HomeOf(inv, item), item, q, nullptr);
    return taken && CallDropItem(dropper, taken);
}

void* OwningInventory(void* holder, void* item) { return HomeOf(InventoryOf(holder), item).inv; }
Character* BackpackWearer(void* bag) { return BagWearer(bag); }

namespace {
std::string HolderLabel(void* holder) {
    std::string name;
    if (IsCharacter(holder)) {
        CharacterName(static_cast<Character*>(holder), name);
        return name.empty() ? "a character" : name;
    }
    if (Character* w = BagWearer(holder)) {
        CharacterName(w, name);
        return "backpack " + ItemTemplate(holder) + " of " + (name.empty() ? "a character" : name);
    }
    return "inventory of " + (IsItemObject(holder) ? ItemTemplate(holder) : std::string("a building"));
}
// One inventory: its list against the sections it owns. `seen`: item -> the inventory listing it
// (across every inventory checked). Returns the problems found (repaired ones included).
int CheckOneInventory(void* inv, const std::string& label, bool repair, std::vector<std::string>& lines,
                      std::unordered_map<const void*, std::string>& seen) {
    int problems = 0;
    auto note = [&](const std::string& s) { ++problems; if (lines.size() < 200) lines.push_back(label + ": " + s); };
    const std::vector<void*> list = ListOf(inv);
    std::vector<void*> own;        // sections this inventory owns
    for (void* sec : SectionsOf(inv))
        if (SectionParent(sec, inv) == inv) own.push_back(sec);
    std::vector<std::vector<void*>> secItems;
    for (void* sec : own) secItems.push_back(ItemsOfSection(sec));
    auto secName = [](void* sec) {
        std::string n;
        ReadGameString(reinterpret_cast<uint8_t*>(sec) + 8, n);   // InventorySection::name
        return n;
    };
    void* removeFromList = VSlot(inv, INVV_removeFromList);
    for (size_t i = 0; i < list.size(); ++i) {
        void* p = list[i];
        if (!p) { note("null entry in the list"); continue; }
        if (!IsItemObject(p)) {   // freed (or never an item): what the game crashed on
            const bool fixed = repair && removeFromList && RemoveFromListSeh(removeFromList, inv, p);
            note("freed item still listed (" + std::to_string(reinterpret_cast<uintptr_t>(p)) + ")" + (fixed ? " - repaired: out of the list" : ""));
            continue;
        }
        const std::string sid = ItemTemplate(p);
        if (std::find(list.begin(), list.begin() + ptrdiff_t(i), p) != list.begin() + ptrdiff_t(i)) { note(sid + " listed twice"); continue; }
        if (auto s = seen.find(p); s != seen.end()) note(sid + " also listed by " + s->second);
        else seen[p] = label;
        int in = 0;
        for (const auto& v : secItems) in += Has(v, p) ? 1 : 0;
        if (in == 1) continue;
        if (in > 1) { note(sid + " in " + std::to_string(in) + " sections"); continue; }
        std::string name;
        int x = 0, y = 0;
        ItemPlace(p, name, x, y);
        uint8_t flag = 0;
        Rd(p, IT_inInventory, flag);
        // listed, in no section: an item that left (on the ground, in another inventory) but stayed here
        const bool fixed = repair && (!flag || name.empty()) && removeFromList && RemoveFromListSeh(removeFromList, inv, p);
        note(sid + " listed but in no section (section '" + name + "', in=" + std::to_string(flag) + ")" + (fixed ? " - repaired: out of the list" : ""));
    }
    for (size_t s = 0; s < own.size(); ++s) {
        uint8_t equip = 0;
        Rd(own[s], SEC_equipSection, equip);
        for (void* p : secItems[s]) {
            if (!p) { note("null entry in section " + secName(own[s])); continue; }
            if (!IsItemObject(p)) { note("freed item in section " + secName(own[s]) + " (save and reload; not repairable here)"); continue; }
            const std::string sid = ItemTemplate(p);
            uint8_t flag = 0;
            Rd(p, IT_inInventory, flag);
            if (!flag) {   // the section still has it, the item says it is out (dropped through the wrong inventory)
                const bool fixed = repair && SectionRemoveSeh(own[s], p);
                note(sid + " in section " + secName(own[s]) + " but marked out of every inventory" + (fixed ? " - repaired: out of the section" : ""));
                continue;
            }
            if (!equip && !Has(list, p)) note(sid + " in section " + secName(own[s]) + " but not in the list");
        }
    }
    return problems;
}
} // namespace

int CheckInventories(const std::vector<void*>& holders, bool repair, std::vector<std::string>& lines, int* inventories, int* items) {
    std::vector<std::pair<void*, std::string>> todo;   // inventory, label
    auto add = [&](void* inv, const std::string& label) {
        if (inv && std::none_of(todo.begin(), todo.end(), [&](const auto& t) { return t.first == inv; })) todo.emplace_back(inv, label);
    };
    for (void* h : holders) {
        void* inv = InventoryOf(h);
        if (!inv) continue;
        const std::string label = HolderLabel(h);
        add(inv, label);
        if (IsCharacter(h))
            if (void* bag = WornBackpack(static_cast<Character*>(h))) add(InventoryOf(bag), HolderLabel(bag));
        for (void* sec : SectionsOf(inv))   // a section shown here that another inventory owns
            if (void* parent = SectionParent(sec, inv); parent != inv) add(parent, "owner of a section shown by " + label);
    }
    std::unordered_map<const void*, std::string> seen;
    int problems = 0, count = 0;
    for (const auto& [inv, label] : todo) {
        problems += CheckOneInventory(inv, label, repair, lines, seen);
        count += int(ListOf(inv).size());
    }
    if (inventories) *inventories = int(todo.size());
    if (items) *items = count;
    return problems;
}

void* FindItemOfKind(void* holder, const std::string& kind) {
    void* inv = InventoryOf(holder);
    if (!inv) return nullptr;
    void* worn = nullptr;
    for (void* it : InventoryItems(inv)) {
        void* gd = nullptr;
        int type = -1;
        std::string sid, name;
        if (!Rd(it, off::RO_data, gd) || !gd || !GameDataSid(gd, sid)) continue;
        Rd(gd, off::GD_type, type);
        bool match = false;
        if (kind == "weapon") match = type == kItemTypeWeapon;
        else if (kind == "armour") match = type == kItemTypeArmour;
        else if (kind == "item") match = type != kItemTypeWeapon && type != kItemTypeArmour;
        else {
            std::string part = kind;
            std::replace(part.begin(), part.end(), '_', ' ');
            match = sid == kind || (TemplateDisplayName(sid, name) && name.find(part) != std::string::npos);
        }
        if (!match) continue;
        uint8_t equipped = 0;
        Rd(it, IT_equipped, equipped);
        if (!equipped) return it;
        if (!worn) worn = it;
    }
    return worn;
}

bool DestroyItem(void* item) {
    constexpr uintptr_t IV_deactivate = 0x238;   // out of the world first, as a pickup does
    GameWorld* w = World();
    if (!w || !item || IsCharacter(item)) return false;
    if (void* fn = VSlot(item, IV_deactivate)) CallVoid(fn, item);
    return CallDestroy(FnAddr(FnWorldDestroy), w, item);
}

bool SetLabelColor(void* label, const float colour[4]) { return label && SehLabelColor(FnAddr(FnLabelSetColor), label, colour); }

bool CallSetCarryMode(Character* c, bool carried, bool left, bool right) {
    void* ac = AnimationOf(c);
    return ac && SehAnimBool3(FnAddr(FnAnimSetCarryMode), ac, carried, left, right);
}

namespace {
using FnDraw = bool (*)(void* c, void* item, void* section);
bool SehDraw(void* fn, void* c, void* item, void* section) {
    __try { return reinterpret_cast<FnDraw>(fn)(c, item, section); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

std::string ItemTemplate(const void* item) {
    void* gd = nullptr;
    std::string sid;
    if (item && Rd(item, off::RO_data, gd)) GameDataSid(gd, sid);
    return sid;
}

bool CallDrawWeapon(Character* c, const std::string& itemSid, const std::string& section) {
    void* inv = InventoryOf(c);
    if (!inv || itemSid.empty()) return false;
    for (void* it : InventoryItems(inv)) {
        if (ItemTemplate(it) != itemSid) continue;
        GameString s;
        if (!MakeGameString(section, s)) return false;
        return SehDraw(FnAddr(FnDrawWeapon), c, it, &s);   // the callee owns the by-value string
    }
    return false;
}

std::string DrawnFrom(const Character* c) {
    std::string s;
    if (Vtable(c) == Addr(rva::VtCharacterHuman)) ReadGameString(reinterpret_cast<const uint8_t*>(c) + 0x6E0, s);
    return s.empty() ? "-" : s;
}

bool CallSheathe(Character* c) { return IsCharacter(c) && CallVoid(FnAddr(FnSheatheWeapon), c); }

bool SetDestination(Character* c, const kc::Vec3& dest) {
    void* m = Movement(c);
    if (!m || !Finite(dest)) return false;
    void* fn = VSlot(m, slot::CM_setDestination);
    const float p[3] = {dest.x, dest.y, dest.z};
    return fn && CallSetDest(fn, m, p, HIGH_PRIORITY);
}

using VirtVec = void (*)(void* self, const float* v);
bool CallVec(void* fn, void* self, const float* v) {
    __try {
        reinterpret_cast<VirtVec>(fn)(self, v);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SetPositionSimple(Character* c, const kc::Vec3& pos) {
    void* m = Movement(c);
    if (!m || !Finite(pos)) return false;
    void* fn = VSlot(m, slot::CM_setPositionSimple);
    const float p[3] = {pos.x, pos.y, pos.z};
    return fn && CallVec(fn, m, p);
}

bool IsMoving(const Character* c) {
    void* m = Movement(c);
    bool moving = false;
    return m && Rd(m, off::CM_currentlyMoving, moving) && moving;
}

bool Halt(Character* c) {
    void* m = Movement(c);
    void* fn = m ? VSlot(m, slot::CM_halt) : nullptr;
    return fn && CallVoid(fn, m);
}

namespace {
bool AiTasksClearSeh(void* ts) {
    __try { reinterpret_cast<void (*)(void*)>(FnAddr(FnAiTasksClear))(ts); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

bool StopCharacter(Character* c) {
    if (!IsCharacter(c)) return false;
    const bool halted = Halt(c);
    void* ai = nullptr;
    void* ts = nullptr;   // Character -> AI (+0x650) -> AITaskSystem (+0x20), as stopCharactersMovement reads it
    if (!Rd(c, off::CH_ai, ai) || !ai || !Rd(ai, 0x20, ts) || !ts) return halted;
    return AiTasksClearSeh(ts) && halted;
}

bool CallSetFrameSpeed(float speed) {
    GameWorld* w = World();
    return w && std::isfinite(speed) && CallFloat(FnAddr(FnSetFrameSpeedMultiplier), w, speed);
}

namespace {
bool SetGameSpeedUiSeh(void* fn, void* w, float speed) {
    __try { reinterpret_cast<void (*)(void*, float, bool)>(fn)(w, speed, false); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

bool CallSetGameSpeedUi(float speed) {
    GameWorld* w = World();
    return w && std::isfinite(speed) && speed > 0 && SetGameSpeedUiSeh(FnAddr(FnSetGameSpeedUi), w, speed);
}

bool CallTogglePause(bool paused) {
    GameWorld* w = World();
    return w && CallBoolArg(FnAddr(FnTogglePause), w, paused);
}

bool CallUserPause(bool paused) {
    GameWorld* w = World();
    return w && CallBoolArg(FnAddr(FnUserPause), w, paused);
}

// ---------------------------------------------------------------- 0.3.2: build mode, camera tracking
namespace {
void* BuildModeSeh() {
    __try { return reinterpret_cast<void* (*)()>(FnAddr(FnBuildModeInstance))(); } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
bool BuildModeActiveSeh(void* bm, bool& out) {
    __try { out = reinterpret_cast<bool (*)(void*)>(FnAddr(FnBuildModeIsActive))(bm); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

bool BuildModeActive() {
    bool on = false;
    void* bm = World() && Player() ? BuildModeSeh() : nullptr;
    return bm && BuildModeActiveSeh(bm, on) && on;
}

bool SetBuildMode(bool on) {
    void* bm = World() && Player() ? BuildModeSeh() : nullptr;
    bool now = false;
    if (!bm || !BuildModeActiveSeh(bm, now)) return false;
    if (now == on) return true;
    // what the B key does (0x7884D9): activate(false) to enter, deactivate to leave
    return on ? CallBoolArg(FnAddr(FnBuildModeActivate), bm, false) : CallVoid(FnAddr(FnBuildModeDeactivate), bm);
}

bool StopTrackCharacter() {
    PlayerInterface* pi = Player();
    return pi && CallVoid(FnAddr(FnStopTrackCharacter), pi);
}

// ---------------------------------------------------------------- lot D: prisons
namespace {
constexpr uintptr_t CH_inSomething = 0x2F8, CH_inWhat = 0x300, CH_isChained = 0x320, CH_slaveOwner = 0x328, CH_stateBroadcast = 0x1A0;
constexpr uintptr_t CH_sentenceBegan = 0xF0 + 0x98, CH_sentence = 0xF0 + 0xA0;   // BountyManager crimes (+0xF0)
constexpr uintptr_t SBD_slaveState = 0x0, SBD_isSlaveOf = 0xE0, SBD_escaped = 0xE8, SBD_kidnapped = 0xE9;
constexpr int kUseInPrison = 2, kUseInBed = 1;
constexpr int kBuildingFunctionCage = 8;   // BF_CAGE
using FnPrisonSig = void (*)(void* c, bool on, void* cage);
using FnChainedSig = void (*)(void* c, bool on, const void* ownerHand);
using FnSlaveStateSig = void (*)(void* sbd, int state);
bool InBedSeh(void* c, bool on, void* bed) {
    __try { reinterpret_cast<FnPrisonSig>(FnAddr(FnSetInBed))(c, on, bed); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool PrisonSeh(void* c, bool on, void* cage) {
    __try { reinterpret_cast<FnPrisonSig>(FnAddr(FnSetPrisonMode))(c, on, cage); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool ChainedSeh(void* c, bool on, const void* hand) {
    __try { reinterpret_cast<FnChainedSig>(FnAddr(FnSetChainedMode))(c, on, hand); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool SlaveStateSeh(void* sbd, int state) {
    __try { reinterpret_cast<FnSlaveStateSig>(FnAddr(FnSetSlaveState))(sbd, state); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void* StateBroadcastOf(Character* c) {
    void* sbd = nullptr;
    return IsCharacter(c) && Rd(c, CH_stateBroadcast, sbd) ? sbd : nullptr;
}
} // namespace

bool ReadCaptivity(Character* c, Captivity& out) {
    out = Captivity{};
    if (!IsCharacter(c) || !Rd(c, CH_inSomething, out.inSomething)) return false;
    if (out.inSomething == kUseInPrison || out.inSomething == kUseInBed) {
        kc::Handle cage;
        if (ReadHandle(reinterpret_cast<uint8_t*>(c) + CH_inWhat, cage) && cage.valid()) out.cage = ResolveObject(cage);
    }
    uint8_t chained = 0;
    Rd(c, CH_isChained, chained);
    out.chained = chained != 0;
    kc::Handle owner;
    if (ReadHandle(reinterpret_cast<uint8_t*>(c) + CH_slaveOwner, owner) && owner.valid()) out.slaveOwner = owner;
    if (void* sbd = StateBroadcastOf(c)) {
        uint8_t esc = 0, kid = 0;
        Rd(sbd, SBD_slaveState, out.slaveState);
        Rd(sbd, SBD_isSlaveOf, out.slaveOf);
        Rd(sbd, SBD_escaped, esc);
        Rd(sbd, SBD_kidnapped, kid);
        out.escaped = esc != 0;
        out.kidnapped = kid != 0;
    }
    Rd(c, CH_sentenceBegan, out.sentenceBegan);
    Rd(c, CH_sentence, out.sentence);
    if (!std::isfinite(out.sentence) || out.sentence < 0 || out.sentence > 1e6f) out.sentence = 0;
    if (out.slaveState < 0 || out.slaveState > 3) out.slaveState = 0;
    return true;
}

bool WriteCaptivity(Character* c, const Captivity& s) {
    if (!IsCharacter(c)) return false;
    const uint8_t chained = s.chained ? 1 : 0;
    Wr(c, CH_isChained, chained);
    alignas(8) uint8_t hand[off::HandSize];
    kc::Handle owner = s.slaveOwner;
    if (!owner.valid()) owner = kc::Handle{0xB, 0, 0, 0, 0};   // what the game keeps for "nobody"
    MakeHand(owner, hand);
    // only the identity fields: the hand's own vtable stays
    SafeCopy(reinterpret_cast<uint8_t*>(c) + CH_slaveOwner + 8, hand + 8, off::HandSize - 8);
    if (void* sbd = StateBroadcastOf(c)) {
        const uint8_t esc = s.escaped ? 1 : 0, kid = s.kidnapped ? 1 : 0;
        Wr(sbd, SBD_slaveState, s.slaveState);
        Wr(sbd, SBD_isSlaveOf, s.slaveOf);
        Wr(sbd, SBD_escaped, esc);
        Wr(sbd, SBD_kidnapped, kid);
    }
    Wr(c, CH_sentenceBegan, s.sentenceBegan);
    Wr(c, CH_sentence, s.sentence);
    return true;
}

bool SetPrisonMode(Character* c, bool on, void* cage) {
    if (!IsCharacter(c) || (on && !cage)) return false;
    return PrisonSeh(c, on, cage);
}

bool SetInBed(Character* c, bool on, void* bed) {
    if (!IsCharacter(c) || (on && !bed)) return false;
    return InBedSeh(c, on, bed);
}

bool CallSetChainedMode(Character* c, bool on) {
    if (!IsCharacter(c)) return false;
    alignas(8) uint8_t hand[off::HandSize];
    MakeHand(kc::Handle{0xB, 0, 0, 0, 0}, hand);   // no owner
    return ChainedSeh(c, on, hand);
}

bool CallSetSlaveState(Character* c, int state) {
    void* sbd = StateBroadcastOf(c);
    return sbd && state >= 0 && state <= 3 && SlaveStateSeh(sbd, state);
}

std::string FactionSidOf(void* faction) {
    void* gd = nullptr;
    std::string sid;
    if (faction && Rd(faction, off::FAC_data, gd) && gd) GameDataSid(gd, sid);
    return sid;
}

void* FactionBySid(const std::string& sid) { return sid.empty() ? nullptr : FindFaction(sid); }

void* NearestCage(const kc::Vec3& at, float radius) {
    std::vector<void*> around;
    ObjectsNear(at, radius, around);
    void* best = nullptr;
    float bestD = radius * radius;
    for (void* o : around) {
        kc::Vec3 p;
        if (BuildingFunctionOf(o) != kBuildingFunctionCage || !ObjectPosition(o, p)) continue;
        const float d = (p.x - at.x) * (p.x - at.x) + (p.y - at.y) * (p.y - at.y) + (p.z - at.z) * (p.z - at.z);
        if (d < bestD) { bestD = d; best = o; }
    }
    return best;
}

// ---- lot E: buildings
bool ReadRaw(const void* obj, uintptr_t offset, void* out, size_t n) {
    return obj && SafeCopy(out, reinterpret_cast<const uint8_t*>(obj) + offset, n);
}

bool WriteRaw(void* obj, uintptr_t offset, const void* in, size_t n) {
    return obj && SafeCopy(reinterpret_cast<uint8_t*>(obj) + offset, in, n);
}

void* GameDataBySid(const std::string& sid) { return FindGameData(sid); }

bool GameDataSidOf(const void* gd, std::string& out) { return GameDataSid(gd, out); }

void ItemTemplates(const std::string& part, std::vector<std::pair<std::string, std::string>>& out, size_t max) {
    out.clear();
    if (!g_gameDataBuilt) BuildGameDataIndex();
    // Many records share a name with an item (a research, a dialogue line... "Building Materials"
    // is also type 49, which the item factory refuses): weapons, armour and items (itemType 2, 3, 4)
    // first, exact names first among them.
    std::vector<std::tuple<int, std::string, std::string>> all;
    for (const auto& [sid, gd] : g_gameDataBySid) {
        int type = -1;
        std::string name;
        if (!Rd(gd, off::GD_type, type) || type == 0 || !TemplateDisplayName(sid, name)) continue;   // not a BUILDING
        if (!part.empty() && name.find(part) == std::string::npos && sid != part) continue;
        const int rank = (type >= 2 && type <= 4 ? 0 : 2) + (name == part || sid == part ? 0 : 1);
        all.emplace_back(rank, sid, name);
    }
    std::stable_sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return std::get<0>(a) < std::get<0>(b); });
    for (auto& [rank, sid, name] : all) {
        if (out.size() >= max) break;
        out.emplace_back(std::move(sid), std::move(name));
    }
}

std::string WearNewBackpack(Character* c, const std::string& part, std::string* why) {
    constexpr int kItemTypeBackpack = 0x2E;   // what Item::isStackable and ContainerItem vt 0x2C8 call a backpack
    void* inv = InventoryOf(c);
    if (!IsCharacter(c) || !inv) { if (why) *why = "no character"; return {}; }
    if (void* worn = WornBackpack(c)) {
        // another one asked for by name: the worn one is dropped first, as the inventory window does
        std::string wsid = ItemTemplate(worn), wname;
        if (part.empty() || wsid == part || (TemplateDisplayName(wsid, wname) && wname.find(part) != std::string::npos)) return wsid;
        if (!DropOut(c, c, inv, HomeOf(inv, worn), worn, why) || WornBackpack(c)) { if (why && why->empty()) *why = "could not take off " + wsid; return {}; }
    }
    void* slot = nullptr;   // its backpack slot (section of kind 12)
    for (void* sec : SectionsOf(inv)) {
        int32_t type = -1;
        if (Rd(sec, SEC_type, type) && type == kSectionBackpack) { slot = sec; break; }
    }
    std::string slotName;
    if (!slot || !ReadGameString(reinterpret_cast<uint8_t*>(slot) + 8, slotName)) { if (why) *why = "no backpack slot"; return {}; }
    if (!g_gameDataBuilt) BuildGameDataIndex();
    std::vector<std::string> cands;
    for (const auto& [sid, gd] : g_gameDataBySid) {
        int type = -1;
        std::string name;
        if (!Rd(gd, off::GD_type, type) || type != kItemTypeBackpack) continue;
        if (!part.empty() && sid != part && !(TemplateDisplayName(sid, name) && name.find(part) != std::string::npos)) continue;
        cands.push_back(sid);
    }
    std::sort(cands.begin(), cands.end());
    if (cands.empty()) { if (why) *why = "no backpack template" + (part.empty() ? std::string() : " named " + part); return {}; }
    for (const std::string& sid : cands) {
        kc::ItemState st;
        st.templateSid = sid;
        st.quantity = 1;
        void* item = CreateItemFromState(st, why);
        if (!item) continue;
        // into the slot as the inventory window does (InventorySection::_addItem: the section's equip
        // callback puts it on)
        if (PlaceItem(inv, item, slotName, 0, 0, 1, false) && WornBackpack(c) == item) return sid;
        if (!Listed(inv, item)) DisposeTaken(item, {inv});
        if (why) *why = "the slot " + slotName + " refused " + sid;
    }
    return {};
}

std::string BackpackStackInfo(Character* c) {
    void* pack = WornBackpack(c);
    void* inv = pack ? InventoryOf(pack) : nullptr;
    if (!inv) return {};
    // InventorySection::applyStackingBonuses (0x7466B0): max(stackable, +0x88) * +0x8C, the item's own
    // stackable read as 1 when +0x98 is set
    std::string out = ItemTemplate(pack);
    for (void* sec : SectionsOf(inv)) {
        std::string name;
        int32_t mn = 0, one = 0;
        float mult = 0.f;
        ReadGameString(reinterpret_cast<uint8_t*>(sec) + 8, name);
        Rd(sec, SEC_stackMin, mn);
        Rd(sec, SEC_stackMult, mult);
        Rd(sec, SEC_stackOne, one);
        char b[200];
        std::snprintf(b, sizeof b, " %s:min=%d,mult=%.2f,one=%d", name.c_str(), mn, mult, one);
        out += b;
        for (void* it : InventoryItems(inv)) {
            std::string at;
            int x = 0, y = 0;
            ItemPlace(it, at, x, y);
            if (at != name) continue;
            out += "," + ItemTemplate(it) + "<=" + std::to_string(StackMax(it, sec));
            break;
        }
    }
    return out;
}

namespace {
// A GameData's reference list under that key: (sid, first value) each.
void GameDataRefs(const void* gd, const std::string& key, std::vector<std::pair<std::string, int>>& out) {
    out.clear();
    ForEachNode(gd, GDM_refs, [&](const std::string& k, const uint8_t* lst) {
        if (k != key) return;
        uint8_t* b = nullptr;
        uint8_t* e = nullptr;
        if (!Rd(lst, 0, b) || !Rd(lst, 8, e) || !b || e < b || size_t(e - b) / kRefSize > 4096) return;
        for (uint8_t* r = b; r + kRefSize <= e; r += kRefSize) {
            std::string sid;
            int v = 0;
            if (!ReadGameString(r + 0x10, sid) || sid.empty()) continue;
            Rd(r, 0, v);
            out.emplace_back(std::move(sid), v);
        }
    });
}
} // namespace

void SpawnCatalog(std::vector<SpawnTemplate>& items, std::vector<WeaponMaker>& makers) {
    items.clear();
    makers.clear();
    if (!g_gameDataBuilt) BuildGameDataIndex();
    std::vector<std::pair<std::string, int>> refs;
    std::unordered_set<std::string> made;   // weapons some manufacturer makes
    for (const auto& [sid, gd] : g_gameDataBySid) {
        int type = -1;
        if (!Rd(gd, off::GD_type, type) || type != kc::admin::kTypeWeaponMaker) continue;
        WeaponMaker m;
        m.sid = sid;
        if (!TemplateDisplayName(sid, m.name)) m.name = sid;
        GameDataRefs(gd, "weapon types", refs);
        for (auto& [w, v] : refs) {
            made.insert(w);
            m.weapons.push_back(std::move(w));
        }
        GameDataRefs(gd, "weapon models", refs);
        std::stable_sort(refs.begin(), refs.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
        for (auto& [model, v] : refs) {
            std::string name;
            if (!FindGameData(model)) continue;
            if (!TemplateDisplayName(model, name)) name = model;
            m.models.emplace_back(model, std::move(name));
        }
        if (!m.weapons.empty() && !m.models.empty()) makers.push_back(std::move(m));
    }
    std::sort(makers.begin(), makers.end(), [](const WeaponMaker& a, const WeaponMaker& b) { return a.name < b.name; });
    for (const auto& [sid, gd] : g_gameDataBySid) {
        SpawnTemplate t;
        if (!Rd(gd, off::GD_type, t.type) || !kc::admin::SpawnableType(t.type) || !TemplateDisplayName(sid, t.name)) continue;
        if (t.type == kc::admin::kTypeWeapon && !made.count(sid)) continue;   // no manufacturer: the factory refuses it
        t.sid = sid;
        GameDataIntField(gd, "item function", t.function);
        GameDataBoolField(gd, "artifact", t.artifact);
        if (!GameDataIntField(gd, "stackable", t.stack) || t.stack < 1) t.stack = 1;
        t.stack = std::min(t.stack, 10000);
        items.push_back(std::move(t));
    }
    std::sort(items.begin(), items.end(), [](const SpawnTemplate& a, const SpawnTemplate& b) { return a.name != b.name ? a.name < b.name : a.sid < b.sid; });
}

void GameDataOfType(int type, std::vector<void*>& out, size_t max) {
    out.clear();
    if (!g_gameDataBuilt) BuildGameDataIndex();
    std::vector<std::pair<std::string, void*>> all;
    for (const auto& [sid, gd] : g_gameDataBySid) {
        int t = -1;
        if (Rd(gd, off::GD_type, t) && t == type) all.emplace_back(sid, gd);
    }
    std::sort(all.begin(), all.end());   // the same order on every machine
    for (auto& [sid, gd] : all) {
        if (out.size() >= max) break;
        out.push_back(gd);
    }
}

void BuildingTemplates(const std::string& part, std::vector<std::pair<std::string, std::string>>& out, size_t max) {
    out.clear();
    if (!g_gameDataBuilt) BuildGameDataIndex();
    for (const auto& [sid, gd] : g_gameDataBySid) {
        int type = -1;
        std::string name;
        if (!Rd(gd, off::GD_type, type) || type != 0 || !TemplateDisplayName(sid, name)) continue;   // itemType BUILDING
        if (!part.empty() && name.find(part) == std::string::npos && sid.find(part) == std::string::npos) continue;
        out.emplace_back(sid, name);
        if (out.size() >= max) break;
    }
}

bool DestroyAnyObject(void* obj) {
    GameWorld* w = World();
    return w && obj && CallDestroy(FnAddr(FnWorldDestroy), w, obj);
}

// ---- admin console
namespace {
std::mutex g_godMutex;
std::unordered_set<const void*> g_god;
} // namespace

bool HealCompletely(Character* c) {
    return IsCharacter(c) && CallVoid(FnAddr(FnHealCompletely), c);
}

void SetGodMode(Character* c, bool on) {
    std::lock_guard<std::mutex> lk(g_godMutex);
    if (on) g_god.insert(c);
    else g_god.erase(c);
}

void ForgetGodModes() {
    std::lock_guard<std::mutex> lk(g_godMutex);
    g_god.clear();
}

bool GodMode(const void* c) {
    std::lock_guard<std::mutex> lk(g_godMutex);
    return g_god.count(c) != 0;
}

void SetGodModes(const std::vector<Character*>& chars) {
    std::lock_guard<std::mutex> lk(g_godMutex);
    g_god.clear();
    for (Character* c : chars) if (c) g_god.insert(c);
}

size_t GodModeCount() {
    std::lock_guard<std::mutex> lk(g_godMutex);
    return g_god.size();
}

bool HoldBlood(Character* c, float& peak) {
    void* m = Medical(c);
    float blood = 0;
    if (!m || !Rd(m, off::MS_blood, blood) || !std::isfinite(blood)) return false;
    if (peak < 0 || blood > peak) { peak = blood; return false; }
    if (blood >= peak - 0.001f) return false;
    return Wr(m, off::MS_blood, peak);
}

// ---- tools in hands (mining...)
namespace {
constexpr uintptr_t CH_body = 0x648;          // CharBody*
constexpr uintptr_t CB_currentAction = 0x68;  // Tasker* being run
constexpr uintptr_t TK_tool = 0x88;           // Task_OperateMachine: the tool it put in the hands
constexpr uintptr_t kVtOperateMachine = 0x16BE898;
using FnHandSig = void (*)(void* body, const void* name, void* item);
bool HandSeh(void* fn, void* obj, const void* name, void* item) {
    __try { reinterpret_cast<FnHandSig>(fn)(obj, name, item); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
// what the job calls on: CharBody->vt[0x48]() (the character's attachments owner)
void* HandOwner(Character* c) {
    void* body = nullptr;
    if (!IsCharacter(c) || !Rd(c, CH_body, body) || !body) return nullptr;
    void* fn = VSlot(body, 0x48);
    return fn ? CallNoArgPtrOn(fn, body) : nullptr;
}
} // namespace

void* JobTool(Character* c) {
    void* body = nullptr;
    void* task = nullptr;
    uintptr_t vt = 0;
    void* tool = nullptr;
    if (!IsCharacter(c) || !Rd(c, CH_body, body) || !body || !Rd(body, CB_currentAction, task) || !task || !Rd(task, 0, vt)) return nullptr;
    if (vt != Addr(kVtOperateMachine)) return nullptr;
    return Rd(task, TK_tool, tool) ? tool : nullptr;
}

void* SetHandTool(Character* c, void* current, const std::string& sid) {
    void* owner = HandOwner(c);
    if (!owner) return current;
    alignas(8) uint8_t name[kGameStringSize];
    GameStringView("hands", name);
    if (current) {
        if (void* fn = VSlot(owner, 0x1A0)) HandSeh(fn, owner, name, current);   // out of the hands
        DestroyItem(current);
        current = nullptr;
    }
    if (sid.empty()) return nullptr;
    kc::ItemState s;
    s.templateSid = sid;
    void* item = CreateItemFromState(s);
    if (!item) return nullptr;
    if (void* fn = VSlot(owner, 0x198); fn && HandSeh(fn, owner, name, item)) return item;   // into the hands
    DestroyItem(item);
    return nullptr;
}

// ---- fix G6: floors
// CharMovement::floorGroup (+0x334): getCurrentFloor() derives the floor from it, and
// _setPositionAndTeleport(p, floor) sets it to floor + 9. Taking the stairs changes it; a character
// only placed (as on a client) keeps its old one.
namespace {
constexpr uintptr_t CM_floorGroup = 0x334;
}

bool ReadFloorGroup(const Character* c, int32_t& group) {
    void* m = Movement(c);
    return m && Rd(m, CM_floorGroup, group);
}

bool WriteFloorGroup(Character* c, int32_t group) {
    void* m = Movement(c);
    int32_t cur = 0;
    if (!m || !Rd(m, CM_floorGroup, cur)) return false;
    if (cur == group) return true;
    __try {
        *reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(m) + CM_floorGroup) = group;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

// _setPositionAndTeleport(p, floor) (0x65E940, checked at start): halts, sets the position, then
// floorGroup = floor + 9 when floor >= 0 (the 0xC0 teleport calls it with -1: floor untouched).
// Groups below 9 have no floor number and cannot be set this way.
namespace {
using FnSetPosFloor = void (*)(void* self, const float* pos, int floor);
bool CallSetPosFloor(void* fn, void* self, const float* pos, int floor) {
    __try {
        reinterpret_cast<FnSetPosFloor>(fn)(self, pos, floor);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
} // namespace

bool PlaceOnFloor(Character* c, int32_t group) {
    void* m = Movement(c);
    kc::Vec3 p;
    if (!m || group < 9 || !GetPosition(c, p) || !Finite(p)) return false;
    const float v[3] = {p.x, p.y, p.z};
    return CallSetPosFloor(FnAddr(FnCMSetPositionAndTeleport), m, v, group - 9);
}

bool PlaceOnFloorAt(Character* c, const kc::Vec3& pos, int32_t group) {
    void* m = Movement(c);
    if (!m || group < 9 || !Finite(pos)) return false;
    const float v[3] = {pos.x, pos.y, pos.z};
    return CallSetPosFloor(FnAddr(FnCMSetPositionAndTeleport), m, v, group - 9);
}

// ---- fix G5: selection kept, job lists
namespace {
using FnIntOfConst = int (*)(const void* self);
using FnIntOfInt = int (*)(const void* self, int i);
using FnTwoInts = void (*)(void* self, int a, int b);
bool IntOfSeh(void* fn, const void* self, int& out) {
    __try { out = reinterpret_cast<FnIntOfConst>(fn)(self); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool IntOfIntSeh(void* fn, const void* self, int i, int& out) {
    __try { out = reinterpret_cast<FnIntOfInt>(fn)(self, i); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool TwoIntsSeh(void* fn, void* self, int a, int b) {
    __try { reinterpret_cast<FnTwoInts>(fn)(self, a, b); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
// the job functions go through Character::ai (+0x650) -> AI::orders (+0x20)
bool HasOrdersReceiver(Character* c) {
    void* ai = nullptr;
    void* orders = nullptr;
    return IsCharacter(c) && Rd(c, 0x650, ai) && ai && Rd(ai, 0x20, orders) && orders;
}
} // namespace

void KeepSelection(const std::function<void()>& fn) {
    PlayerInterface* pi = Player();
    if (!pi) { fn(); return; }
    SavedSelection saved;
    SaveSelection(pi, saved);
    fn();
    std::vector<kc::Handle> after;
    SelectedHandles(after);
    void* nowPlatoon = nullptr;
    Rd(pi, PI_currentPlatoon, nowPlatoon);
    if (SameSelection(after, saved.sel) && nowPlatoon == saved.platoon) return;
    if (!RestoreSelection(pi, saved)) ++g_selectionRestoreFailures;
}

void UnselectObject(void* obj) {
    PlayerInterface* pi = Player();
    if (!pi || !obj) return;
    UnselectSeh(FnAddr(FnObjectSelected), pi, obj);
}

int PermajobCount(Character* c) {
    int n = 0;
    if (!HasOrdersReceiver(c) || !IntOfSeh(FnAddr(FnCharPermajobCount), c, n) || n < 0 || n > 256) return 0;
    return n;
}

int PermajobType(Character* c, int slot) {
    int t = -1;
    if (slot < 0 || slot >= PermajobCount(c) || !IntOfIntSeh(FnAddr(FnCharGetPermajob), c, slot, t)) return -1;
    return t;
}

bool RemovePermajob(Character* c, int slot) {
    if (slot < 0 || slot >= PermajobCount(c)) return false;
    if (PermajobBroken(c, slot)) return DropBrokenPermajob(c, slot);
    return CallInt(FnAddr(FnCharRemovePermajob), c, slot);
}

// 0.3.10 (06/11 session: rob1's client crashed removing a job of Khalid's from the Tâches panel,
// kenshi_x64+0x507378: the list's removal deletes the job through its vtable, and that job's object had
// been freed, its vtable word garbage). The permanent jobs are the lektor at AI (+0x650) -> orders
// (+0x20): count +0x90, Task* array +0x98 (what 0x507300, removePermajob's body, walks).
namespace {
constexpr uintptr_t OR_jobCount = 0x90, OR_jobArray = 0x98;
void* PermajobList(Character* c) {
    void* ai = nullptr;
    void* orders = nullptr;
    return HasOrdersReceiver(c) && Rd(c, 0x650, ai) && Rd(ai, 0x20, orders) ? orders : nullptr;
}
} // namespace

bool PermajobBroken(Character* c, int slot) {
    void* orders = PermajobList(c);
    uint32_t n = 0;
    void* arr = nullptr;
    if (!orders || !Rd(orders, OR_jobCount, n) || slot < 0 || uint32_t(slot) >= n || n > 256 || !Rd(orders, OR_jobArray, arr) || !arr) return false;
    void* job = nullptr;
    void* vt = nullptr;
    if (!ReadRaw(arr, uintptr_t(slot) * sizeof(void*), &job, sizeof(job))) return true;
    if (!job) return false;   // the game's removal skips a null one
    if (!Rd(job, 0, vt) || !InGameImage(vt)) return true;
    // 0.3.13 (audit 07/11): the same job listed twice (a stale move re-inserted a live one): deleting this copy
    // would leave the other one dangling
    for (uint32_t i = 0; i < n; ++i) {
        void* other = nullptr;
        if (i != uint32_t(slot) && ReadRaw(arr, uintptr_t(i) * sizeof(void*), &other, sizeof(other)) && other == job) return true;
    }
    return false;
}

void ClearPermajobTail(Character* c) {
    void* orders = PermajobList(c);
    uint32_t n = 0;
    void* arr = nullptr;
    if (!orders || !Rd(orders, OR_jobCount, n) || n >= 256 || !Rd(orders, OR_jobArray, arr) || !arr) return;
    uint32_t cap = 0;   // the lektor's capacity (+0x94): the slot right after the last job exists only below it
    if (!Rd(orders, OR_jobCount + 4, cap) || n >= cap) return;
    void* none = nullptr;
    WriteRaw(arr, uintptr_t(n) * sizeof(void*), &none, sizeof(none));
}

bool DropBrokenPermajob(Character* c, int slot) {
    void* orders = PermajobList(c);
    uint32_t n = 0;
    void* arr = nullptr;
    if (!orders || !Rd(orders, OR_jobCount, n) || slot < 0 || uint32_t(slot) >= n || n > 256 || !Rd(orders, OR_jobArray, arr) || !arr) return false;
    // taken out as the game's removal does (the later ones moved down one), never deleted: leaked
    for (uint32_t i = uint32_t(slot); i + 1 < n; ++i) {
        void* next = nullptr;
        if (!ReadRaw(arr, uintptr_t(i + 1) * sizeof(void*), &next, sizeof(next)) || !WriteRaw(arr, uintptr_t(i) * sizeof(void*), &next, sizeof(next))) return false;
    }
    const uint32_t left = n - 1;
    if (!WriteRaw(orders, OR_jobCount, &left, sizeof(left))) return false;
    void* none = nullptr;   // 0.3.13: no stale pointer left after the end of the list
    WriteRaw(arr, uintptr_t(left) * sizeof(void*), &none, sizeof(none));
    return true;
}

int DropBrokenPermajobs(Character* c) {
    int dropped = 0;
    for (int i = PermajobCount(c) - 1; i >= 0; --i)
        if (PermajobBroken(c, i) && DropBrokenPermajob(c, i)) ++dropped;
    return dropped;
}

bool MovePermajob(Character* c, int from, int to) {
    const int n = PermajobCount(c);
    return from >= 0 && from < n && to >= 0 && to < n && from != to && TwoIntsSeh(FnAddr(FnCharMovePermajob), c, from, to);
}

bool RemoveJobKind(Character* c, int task) {
    return HasOrdersReceiver(c) && task >= 0 && CallInt(FnAddr(FnCharRemoveJob), c, task);
}

// ---- squad window: the player faction's squads, their order, the squad window's own actions
namespace {
constexpr uintptr_t FA_platoonCount = 0x210, FA_platoonData = 0x218;   // Faction::activePlatoons (lektor<Platoon*>)
constexpr uintptr_t PL_activePlatoon = 0x1D8, AP_me = 0x78, AP_count = 0x58;   // Platoon -> ActivePlatoon -> Platoon; members
constexpr uintptr_t PI_deadSquad = 0x2C8;                               // PlayerInterface::deadPlayerSquad (hand)
using FnPtrInt = void (*)(void*, void*, int);
using FnPtrPtr = void (*)(void*, void*);
using FnPtrOfInt = const void* (*)(const void*, int);
using FnAddJobC = void (*)(void*, int, void*, bool, bool, const float*);
bool PtrIntSeh(void* fn, void* a, void* b, int i) {
    __try { reinterpret_cast<FnPtrInt>(fn)(a, b, i); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool PtrPtrSeh(void* fn, void* a, void* b) {
    __try { reinterpret_cast<FnPtrPtr>(fn)(a, b); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool PtrOfIntSeh(void* fn, const void* self, int i, const void*& out) {
    __try { out = reinterpret_cast<FnPtrOfInt>(fn)(self, i); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool AddJobSeh(void* fn, void* c, int task, void* subject, const float* loc) {
    __try { reinterpret_cast<FnAddJobC>(fn)(c, task, subject, true, true, loc); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void* PlayerFaction() {
    PlayerInterface* pi = Player();
    void* f = nullptr;
    return pi && Rd(pi, PI_faction, f) ? f : nullptr;
}
void* PlatoonOf(void* squad) {
    void* p = nullptr;
    return squad && Rd(squad, AP_me, p) ? p : nullptr;
}
} // namespace

namespace {
// The game's own test for the dead squad (MainBarGUI 0x416140 / 0x4167B0, GameWorld's GUI events
// 0x7B65B0): the Platoon's hand (+0x58) == PlayerInterface::deadPlayerSquad (+0x2C8), with
// hand::operator== (0xCD060: type, container, container serial, index, serial). Never through
// kc::Handle::valid(): the player's platoons have hands with index and serial 0, so the old test
// (ObjectHandle(...) && h == dead) never matched and the dead squad was treated as a squad like
// the others (the 20:20 soak: the host sent it, the client made a regular "__DEAD_SQUAD__").
bool DeadSquadPlatoon(const void* platoon) {
    PlayerInterface* pi = Player();
    uint8_t a[off::HandSize], b[off::HandSize];
    if (!pi || !platoon || !SafeCopy(a, static_cast<const uint8_t*>(platoon) + off::RO_handle, sizeof(a)) ||
        !SafeCopy(b, reinterpret_cast<const uint8_t*>(pi) + PI_deadSquad, sizeof(b)))
        return false;
    uint32_t ta = 0, tb = 0;
    std::memcpy(&ta, a + off::H_type, 4);
    std::memcpy(&tb, b + off::H_type, 4);
    if (tb == 0xB) return false;   // no dead squad yet (a null hand names nothing)
    if (ta == tb && std::memcmp(a + off::H_container, b + off::H_container, off::H_serial + 4 - off::H_container) == 0) return true;
    // the game's own name for it, in case the hand ever reads differently
    std::string name;
    return ReadGameString(static_cast<const uint8_t*>(platoon) + off::RO_name, name) && kc::IsDeadSquadName(name);
}
} // namespace

bool IsDeadSquad(void* squad) {
    return squad && DeadSquadPlatoon(PlatoonOf(squad));
}

bool InPlayerSquad(Character* c) {
    void* sq = SquadOf(c);
    void* platoon = PlatoonOf(sq);
    void* f = PlayerFaction();
    uint32_t n = 0;
    void** data = nullptr;
    if (!platoon || !f || !Rd(f, FA_platoonCount, n) || !Rd(f, FA_platoonData, data) || !data || n > 4096) return false;
    for (uint32_t i = 0; i < n; ++i) {
        void* p = nullptr;
        if (Rd(data, i * sizeof(void*), p) && p == platoon) return true;
    }
    return false;
}

void PlayerSquads(std::vector<void*>& out) {
    out.clear();
    void* f = PlayerFaction();
    uint32_t n = 0;
    void** data = nullptr;
    if (!f || !Rd(f, FA_platoonCount, n) || !Rd(f, FA_platoonData, data) || !data || n > 4096) return;
    for (uint32_t i = 0; i < n; ++i) {
        void* platoon = nullptr;
        void* active = nullptr;
        if (!Rd(data, i * sizeof(void*), platoon) || !platoon || !Rd(platoon, PL_activePlatoon, active) || !active) continue;
        if (DeadSquadPlatoon(platoon)) continue;
        out.push_back(active);
    }
}

// A squad's id: its Platoon's address, unique and stable while the squad lives (a synthetic handle,
// type kSquadIdType). Not Platoon::handle (+0x58): in game, the squad window's squads gave no valid
// one, so the host sent no squad at all (squadui and suite, 10 Oct.).
bool SquadHandle(void* squad, kc::Handle& out) {
    void* platoon = PlatoonOf(squad);
    out = kc::Handle{};
    if (!platoon) return false;
    const uint64_t p = reinterpret_cast<uint64_t>(platoon);
    out.type = kSquadIdType;
    out.index = uint32_t(p);
    out.serial = uint32_t(p >> 32) | 0x80000000u;   // never 0: valid()
    return true;
}

bool SwapInSquad(void* squad, int a, int b) {
    const int n = SquadSize(squad);
    return a != b && a >= 0 && b >= 0 && a < n && b < n && TwoIntsSeh(FnAddr(FnSquadSwapCharacters), squad, a, b);
}

int SquadFactionIndex(void* squad) {
    void* f = PlayerFaction();
    void* platoon = PlatoonOf(squad);
    uint32_t n = 0;
    void** data = nullptr;
    if (!f || !platoon || !Rd(f, FA_platoonCount, n) || !Rd(f, FA_platoonData, data) || !data || n > 4096) return -1;
    for (uint32_t i = 0; i < n; ++i) {
        void* p = nullptr;
        if (Rd(data, i * sizeof(void*), p) && p == platoon) return int(i);
    }
    return -1;
}

bool SetSquadOrder(void* squad, int factionIndex) {
    void* f = PlayerFaction();
    void* platoon = PlatoonOf(squad);
    return f && platoon && factionIndex >= 0 && !IsDeadSquad(squad) && PtrIntSeh(FnAddr(FnChangePlatoonIndex), f, platoon, factionIndex);
}

bool DestroySquad(void* squad) {
    void* f = PlayerFaction();
    void* platoon = PlatoonOf(squad);
    return f && platoon && SquadSize(squad) == 0 && !IsDeadSquad(squad) && PtrPtrSeh(FnAddr(FnDestroyPlatoon), f, platoon);
}

int SquadSize(void* squad) {
    int n = 0;
    return squad && Rd(squad, AP_count, n) && n >= 0 && n < 4096 ? n : 0;
}

bool SetCharacterName(Character* c, const std::string& name) {
    std::string cur;
    if (!IsCharacter(c) || name.empty()) return false;
    if (CharacterName(c, cur) && cur == name) return true;
    void* fn = VSlot(c, slot::RO_setName);
    alignas(8) uint8_t gs[0x28];
    GameStringView(name, gs);
    return fn && CallStrBool(fn, c, gs, false);
}

bool PermajobTarget(Character* c, int slot, kc::Handle& subject, kc::Vec3& location) {
    subject = kc::Handle{};
    location = {};
    if (slot < 0 || slot >= PermajobCount(c)) return false;
    const void* t = nullptr;
    if (!PtrOfIntSeh(FnAddr(FnCharGetPermajobData), c, slot, t) || !t) return false;
    ReadHandle(static_cast<const uint8_t*>(t) + 0x10, subject);   // Tasker::subject
    return RdVec(t, 0x58, location);                                // Tasker::location
}

bool AddPermajob(Character* c, int task, void* subject, const kc::Vec3& location) {
    if (!HasOrdersReceiver(c) || task < 0) return false;
    const float loc[3] = {location.x, location.y, location.z};
    return AddJobSeh(FnAddr(FnCharAddJob), c, task, subject, loc);
}

// ---- the Tâches panel shown at once (v0.3.4) [D]
// The job list under the squad bar is MainBarGUI (*(TheGui 0x21337B0 + 0x10) = *0x21337C0) +0x190.
// Its rebuild (0x7263B0) empties the MyGUI::ItemBox (+0x20 -> +0xF0) and adds one row per job of the
// character it shows: rows lektor at +0x40 (count +0x48, array +0x50, 0x40 bytes a row: +0x0 the
// job's Tasker* from Character::getPermajobData, +0x8 the slot, +0x38 drawn enabled), the character
// in its own hand (+0x8.., copied from Character+0x60 by 0x726930, which also sets the bar's toggle
// buttons). The game rebuilds it only from its own paths: the panel's cross and drag (0x7265CE,
// 0x72669D), the tail of newPlayerTaskSelectedCharacters (0x7FA824) and the MEDIC button (0x7FAE11),
// which call 0x6E2050 on TheGui (rebuild for the GUI's hand +0x2C0 = 0x2133A70, the character shown),
// and a JOBS toggle of the shown character (OrdersReceiver 0x508210 posts GUI event 6, whose handler
// 0x7B66C1 calls 0x6E2050 when the hand is 0x2133A70). Character::addJob (0x5C8DA0),
// addJobSelectedCharacters, removePermajob and movePermajob called directly (a client's prediction,
// the host's job lists copied on a client, a client's order run by the host) rebuild nothing: the
// panel kept the old list until another character was clicked.
namespace {
constexpr uintptr_t kRvaShownHand = 0x2133A70;   // TheGui +0x2C0
constexpr uintptr_t TG_mainBar = 0x10, MB_jobsPanel = 0x190, JP_rowCount = 0x48, JP_rows = 0x50, JP_rowSize = 0x40, JR_tasker = 0x0, JR_enabled = 0x38;
// the rebuild's own instructions that write / read these fields (another build: the panel is left alone)
bool JobsPanelLayoutOk() {
    static int ok = -1;
    if (ok < 0) {
        static const uint8_t rowCount[] = {0x44, 0x89, 0x7E, 0x48};   // 0x7263EB mov [rsi+0x48], r15d
        static const uint8_t rows[] = {0x48, 0x8B, 0x46, 0x50};       // 0x7264D1 mov rax, [rsi+0x50]
        static const uint8_t shown[] = {0x48, 0x8D, 0x0D};            // 0x7B66E0 lea rcx, [rip+..] (TheGui)
        uint8_t a[4] = {}, b[4] = {}, c[3] = {};
        int32_t disp = 0;
        ok = SafeCopy(a, reinterpret_cast<void*>(Addr(0x7263EB)), 4) && SafeCopy(b, reinterpret_cast<void*>(Addr(0x7264D1)), 4) &&
                     SafeCopy(c, reinterpret_cast<void*>(Addr(0x7B66E0)), 3) && SafeCopy(&disp, reinterpret_cast<void*>(Addr(0x7B66E3)), 4) &&
                     !std::memcmp(a, rowCount, 4) && !std::memcmp(b, rows, 4) && !std::memcmp(c, shown, 3) && 0x7B66E7 + intptr_t(disp) == intptr_t(kTheGui)
                 ? 1
                 : 0;
    }
    return ok == 1;
}
void* JobsPanelObject() {
    void* bar = nullptr;
    void* panel = nullptr;
    if (!JobsPanelLayoutOk() || !Rd(reinterpret_cast<void*>(Addr(kTheGui)), TG_mainBar, bar) || !bar || !Rd(bar, MB_jobsPanel, panel)) return nullptr;
    return panel;
}
bool GuiRefreshSeh(void* fn, void* gui) {
    __try { reinterpret_cast<void (*)(void*)>(fn)(gui); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

bool ReadJobsPanel(JobsPanelView& out) {
    out = JobsPanelView{};
    void* panel = JobsPanelObject();
    out.panel = panel != nullptr;
    kc::Handle shownH;
    if (!ReadHandle(reinterpret_cast<void*>(Addr(kRvaShownHand)), shownH) || shownH.type != 1) return out.panel;   // nobody, or not a character
    out.shown = Resolve(shownH);
    if (!out.shown || !panel) return out.panel;
    out.jobs = PermajobCount(out.shown);
    out.jobsOn = GetStandingOrder(out.shown, 15);
    int rows = -1;
    void* data = nullptr;
    kc::Handle panelH;
    if (!Rd(panel, JP_rowCount, rows) || rows < 0 || rows > 256 || !Rd(panel, JP_rows, data) || !ReadHandle(panel, panelH)) { out.stale = true; return true; }
    out.rows = rows;
    out.stale = !(panelH == shownH) || rows != out.jobs || (rows && !data);
    for (int i = 0; i < rows && !out.stale; ++i) {
        const void* want = nullptr;
        const void* have = nullptr;
        uint8_t enabled = 0;
        const auto* row = static_cast<const uint8_t*>(data) + size_t(i) * JP_rowSize;
        if (!PtrOfIntSeh(FnAddr(FnCharGetPermajobData), out.shown, i, want) || !Rd(row, JR_tasker, have) || !Rd(row, JR_enabled, enabled)) { out.stale = true; break; }
        // a job moved or replaced; JOBS on draws every row enabled (off: the game's own test per job)
        if (have != want || (out.jobsOn && !enabled)) out.stale = true;
    }
    return true;
}

bool RefreshJobsPanel() {
    if (!JobsPanelObject()) return false;   // no squad bar (menus, loading): nothing to rebuild, and 0x729B70 would read it
    return GuiRefreshSeh(FnAddr(FnGuiRefreshJobs), reinterpret_cast<void*>(Addr(kTheGui)));
}

// ---- squad bar integrity (MainBarGUI, the portraits at the bottom of the screen) [D]
// MainBarGUI (*0x21337C0): +0x210 its tabs (0x40 bytes each: +0x0 PortraitMainItemBox*, +0x8 the
// ActivePlatoon), +0x218 their count. PortraitMainItemBox +0xF0: MyGUI::ItemBox, whose items are
// MyGUI::Any (+0x6A8 / +0x6B0: begin / end, 8 bytes each: the Holder*). Holder<PortraitData*>: vtable
// 0x16D1FB0, +0x8 the PortraitData*. Every PortraitData lives in the PortraitManager (*0x212EBE8,
// built once: guard bit 0 of 0x212EBF4), std::map<hand, ...> at +0x70 (head +0x78; node: +0x0 left,
// +0x8 parent, +0x10 right, +0x38 PortraitData*, +0x49 isnil), and is only deleted with the whole
// world (0x414850, from the world reset 0x36CB80). Only the shown squad's tab is refilled when a
// squad changes (0x4167B0 -> 0x415880); a rebuild of the tabs (0x416140, after a squad empties,
// fills or is removed) resizes every tab kept, which redraws all its items: a PortraitData* that is
// not the manager's is read there (kenshi_x64+0x412D96, the 14:54 and 20:20 soak crashes).
namespace {
constexpr uintptr_t kMainBarGui = 0x21337C0, kPortraitMgr = 0x212EBE8, kPortraitMgrGuard = 0x212EBF4, kVtPortraitHolder = 0x16D1FB0;
constexpr uintptr_t MB_tabs = 0x210, MB_tabCount = 0x218, kTabSize = 0x40, TAB_box = 0x0, TAB_squad = 0x8;
constexpr uintptr_t PB_itemBox = 0xF0, IB_itemsBegin = 0x6A8, IB_itemsEnd = 0x6B0;
constexpr uintptr_t PM_head = 0x78, TN_left = 0x0, TN_parent = 0x8, TN_right = 0x10, TN_portrait = 0x38, TN_isnil = 0x49;
using FnRemoveAll = void (*)(void*);
using FnBarUpdate = void (*)(void*);
bool RemoveAllSeh(void* fn, void* box) {
    __try { reinterpret_cast<FnRemoveAll>(fn)(box); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool BarUpdateSeh(void* fn, void* bar) {
    __try { reinterpret_cast<FnBarUpdate>(fn)(bar); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool IsNil(void* node) {
    uint8_t nil = 1;
    return !node || !Rd(node, TN_isnil, nil) || nil != 0;
}
// Every PortraitData the game has (in-order walk of the manager's map, as 0x414850 does).
bool GamePortraits(std::unordered_set<uintptr_t>& out) {
    out.clear();
    uint32_t guard = 0;
    void* pm = nullptr;
    void* head = nullptr;
    void* n = nullptr;
    if (!Rd(reinterpret_cast<void*>(Addr(kPortraitMgrGuard)), 0, guard) || !(guard & 1) || !Rd(reinterpret_cast<void*>(Addr(kPortraitMgr)), 0, pm) || !pm ||
        !Rd(pm, PM_head, head) || !head || !Rd(head, TN_left, n))
        return false;
    for (int steps = 0; n && n != head; ++steps) {
        if (steps > 8192) return false;
        void* pd = nullptr;
        if (!Rd(n, TN_portrait, pd)) return false;
        out.insert(reinterpret_cast<uintptr_t>(pd));
        void* r = nullptr;
        if (!Rd(n, TN_right, r)) return false;
        if (!IsNil(r)) {
            n = r;
            for (void* l = nullptr; Rd(n, TN_left, l) && !IsNil(l);) n = l;
        } else {
            void* p = nullptr;
            if (!Rd(n, TN_parent, p)) return false;
            for (void* pr = nullptr; !IsNil(p) && Rd(p, TN_right, pr) && pr == n;) {
                n = p;
                if (!Rd(n, TN_parent, p)) return false;
            }
            n = p;
        }
    }
    return true;
}
std::unordered_set<uintptr_t> g_portraitCache;   // game thread only (the squad bar's draw, the tick)
} // namespace

bool IsGamePortrait(const void* portraitData) {
    const auto p = reinterpret_cast<uintptr_t>(portraitData);
    if (!p) return false;
    if (g_portraitCache.count(p)) return true;
    // a portrait made since (a new member): the manager is read again; unreadable (another build of
    // the game?): the game draws as it would without the mod
    if (!GamePortraits(g_portraitCache)) { g_portraitCache.clear(); return true; }
    return g_portraitCache.count(p) != 0;
}

bool CheckSquadBar(SquadBarReport& out, bool repair) {
    out = SquadBarReport{};
    void* bar = nullptr;
    void* tabs = nullptr;
    uint64_t count = 0;
    if (!Rd(reinterpret_cast<void*>(Addr(kMainBarGui)), 0, bar) || !bar || !Rd(bar, MB_tabs, tabs) || !Rd(bar, MB_tabCount, count) || count > 256) return false;
    if (count && !tabs) return false;
    // read again every frame: the cache of the draw hook (IsGamePortrait) never outlives a world
    if (!GamePortraits(g_portraitCache)) { g_portraitCache.clear(); return false; }
    const std::unordered_set<uintptr_t>& portraits = g_portraitCache;
    std::vector<void*> squads;
    PlayerSquads(squads);
    static void* removeAll = nullptr;
    if (!removeAll)
        if (HMODULE gui = GetModuleHandleW(L"MyGUIEngine_x64.dll")) removeAll = reinterpret_cast<void*>(GetProcAddress(gui, "?removeAllItems@ItemBox@MyGUI@@QEAAXXZ"));
    const uintptr_t holderVt = Addr(kVtPortraitHolder);
    bool refill = false;
    for (uint64_t t = 0; t < count; ++t) {
        const uint8_t* tab = static_cast<const uint8_t*>(tabs) + t * kTabSize;
        void* pbox = nullptr;
        void* squad = nullptr;
        void* box = nullptr;
        void** begin = nullptr;
        void** end = nullptr;
        if (!Rd(tab, TAB_box, pbox) || !Rd(tab, TAB_squad, squad)) return false;
        ++out.tabs;
        const bool known = std::find(squads.begin(), squads.end(), squad) != squads.end();
        if (!known) ++out.staleTabs;   // a tab whose squad is not the player's (any more): the next rebuild drops it
        if (!pbox || !Rd(pbox, PB_itemBox, box) || !box || !Rd(box, IB_itemsBegin, begin) || !Rd(box, IB_itemsEnd, end)) continue;
        const ptrdiff_t n = end - begin;
        if (n < 0 || n > 256) { ++out.badTabs; continue; }
        int bad = 0;
        bool holdersOk = true;
        for (ptrdiff_t i = 0; i < n; ++i) {
            ++out.items;
            void* holder = nullptr;
            uintptr_t vt = 0;
            void* pd = nullptr;
            if (!Rd(begin, size_t(i) * sizeof(void*), holder) || !holder || !Rd(holder, 0, vt) || vt != holderVt) { holdersOk = false; ++bad; continue; }
            if (!Rd(holder, 8, pd) || !portraits.count(reinterpret_cast<uintptr_t>(pd))) {
                ++bad;
                if (out.firstBad.empty()) {
                    char b[160];
                    std::string name;
                    if (known) SquadName(squad, name);
                    snprintf(b, sizeof(b), "tab %llu ('%s'%s) item %lld holds %p", static_cast<unsigned long long>(t), name.c_str(), known ? "" : ", not a player squad",
                             static_cast<long long>(i), pd);
                    out.firstBad = b;
                }
            }
        }
        if (!bad) continue;
        out.badItems += bad;
        ++out.badTabs;
        // the items go (MyGUI deletes each Holder by its vtable: only when every one is intact); the
        // shown squad's tab is refilled by the game below, another one when it is shown next
        if (repair && holdersOk && removeAll && RemoveAllSeh(removeAll, box)) { ++out.repairedTabs; refill = true; }
    }
    if (refill) BarUpdateSeh(FnAddr(FnMainBarUpdateCurrent), bar);
    return true;
}

// ---- 0.3.5 (night-stream, A_FAIRE 16/10 point 12)
namespace {
constexpr uintptr_t kVtActivePlatoon = 0x16E2E08;   // RTTI ".?AVActivePlatoon@@"
constexpr uintptr_t AP_leader = 0xA0;               // ActivePlatoon: Character* squad leader
constexpr uintptr_t kCreateThunk = 0x2C5A2;         // jmp RootObjectFactory::create (0x583400)
bool SetLeaderSeh(void* fn, void* sq, void* c) {
    __try { reinterpret_cast<void (*)(void*, void*)>(fn)(sq, c); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
} // namespace

bool IsActivePlatoon(const void* p) { return p && Vtable(p) == Addr(kVtActivePlatoon); }

bool IsPlayerSquad(void* squad) {
    void* platoon = PlatoonOf(squad);
    void* f = PlayerFaction();
    uint32_t n = 0;
    void** data = nullptr;
    if (!platoon || !f || !Rd(f, FA_platoonCount, n) || !Rd(f, FA_platoonData, data) || !data || n > 4096) return false;
    for (uint32_t i = 0; i < n; ++i) {
        void* p = nullptr;
        if (Rd(data, i * sizeof(void*), p) && p == platoon) return true;
    }
    return false;
}

void SquadAllMembers(void* squad, std::vector<Character*>& out) {
    out.clear();
    if (!IsActivePlatoon(squad)) return;
    std::vector<void*> members;
    ReadPointerLektor(reinterpret_cast<const uint8_t*>(squad) + AP_members, members, 256);
    for (void* m : members)
        if (IsCharacter(m)) out.push_back(static_cast<Character*>(m));
}

Character* SquadLeader(void* squad) {
    void* c = nullptr;
    return IsActivePlatoon(squad) && Rd(squad, AP_leader, c) && IsCharacter(c) ? static_cast<Character*>(c) : nullptr;
}

bool SetSquadLeader(void* squad, Character* c) {
    return IsActivePlatoon(squad) && IsCharacter(c) && SquadOf(c) == squad && SetLeaderSeh(FnAddr(FnSetSquadLeader), squad, c);
}

bool FactoryCreateResultUnused(uintptr_t returnRva) {
    static const uintptr_t kSites[] = {0x36B207, 0x36F565, 0x36F88E};
    static const bool sitesOk = [] {
        for (uintptr_t s : kSites) {   // each is right after "call <create's thunk>" (E8 rel32)
            uint8_t b[5];
            if (!SafeCopy(b, reinterpret_cast<const void*>(Addr(s - 5)), sizeof(b)) || b[0] != 0xE8) return false;
            int32_t rel = 0;
            std::memcpy(&rel, b + 1, 4);
            if (s + uintptr_t(intptr_t(rel)) != kCreateThunk) return false;
        }
        return true;
    }();
    if (!sitesOk) return false;
    for (uintptr_t s : kSites) if (s == returnRva) return true;
    return false;
}

std::string GameDataName(const void* gd) {
    std::string s;
    if (gd) ReadGameString(reinterpret_cast<const uint8_t*>(gd) + off::GD_name, s);
    return s;
}

} // namespace kenshi
