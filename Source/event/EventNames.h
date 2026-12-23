#ifndef __EVENT_NAMES_H__
#define __EVENT_NAMES_H__

namespace opendw::events
{

inline static const auto kActiveHotbarItemChanged  = "activeItemDidChange";
inline static const auto kChunkExplored            = "playerDidExploreChunk";
inline static const auto kCursorEntered            = "cursorEnteredWindow";
inline static const auto kDeathMessageChanged      = "deathMessageDidChange";
inline static const auto kGuiWindowChangedPanel    = "guiWindowChangedPanel";
inline static const auto kInventoryChanged         = "inventoryDidChange";
inline static const auto kPlayerAccessoriesChanged = "playerAccessoriesDidChange";
inline static const auto kPlayerAlert              = "playerAlert";
inline static const auto kPlayerAppearanceChanged  = "playerDidChangeAppearance";
inline static const auto kPlayerBreathChanged      = "breathDidChange";
inline static const auto kPlayerDeathEvent         = "playerDidDie";
inline static const auto kPlayerEntered            = "playerDidEnter";
inline static const auto kPlayerExited             = "playerDidExit";
inline static const auto kPlayerFreezeChanged      = "freezeDidChange";
inline static const auto kPlayerHealthChanged      = "healthDidChange";
inline static const auto kPlayerMinedBlock         = "playerDidMineBlock";
inline static const auto kPlayerNameChanged        = "playerNameDidChange";
inline static const auto kPlayerSkillChanged       = "playerSkillDidChange";
inline static const auto kMetaBlockChanged         = "metaBlockDidChange";
inline static const auto kNotifyAccomplishment     = "accomplishmentAlert";
inline static const auto kNotifyAchievement        = "playerDidAchieve";
inline static const auto kNotifyAlert              = "alert";
inline static const auto kNotifyBigAlert           = "bigAlert";
inline static const auto kNotifyPeerAccomplishment = "peerAccomplishmentAlert";
inline static const auto kSteamChanged             = "steamDidChange";
inline static const auto kSteamCooldownBegan       = "steamCooldownDidBegin";
inline static const auto kSteamCooldownEnded       = "steamCooldownDidEnd";
inline static const auto kSupernovaEvent           = "supernova";
inline static const auto kWarningAlert             = "warningAlert";
inline static const auto kZoneStatusChanged        = "zoneStatusDidChange";
inline static const auto kZoneTeleportActivated    = "playerDidActivateZoneTeleport";
inline static const auto kZoneTeleportDeactivated  = "playerDidDeactivateZoneTeleport";

}  // namespace opendw::events

#endif  // __EVENT_NAMES_H__
