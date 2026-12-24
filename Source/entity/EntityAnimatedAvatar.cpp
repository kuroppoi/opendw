#include "EntityAnimatedAvatar.h"

#include "base/Item.h"
#include "base/Player.h"
#include "event/EventNames.h"
#include "physics/Physical.h"
#include "util/MapUtil.h"
#include "zone/BaseBlock.h"
#include "zone/WorldZone.h"
#include "AudioManager.h"
#include "CommonDefs.h"

#define WALK_SFX_INTERVAL 0.15

USING_NS_AX;

namespace opendw
{

void EntityAnimatedAvatar::dieWithDetails(const ValueMap& details)
{
    auto* zone = WorldZone::getMain();

    if (zone->getState() != WorldZone::State::ACTIVE)
    {
        setAlive(false);
        return;
    }

    auto deathAlert = std::format("{} died :(", _name);

    if (int entityId; map_util::getInt32(details, "<", &entityId))
    {
        if (Player::getMain()->getEntityId() == entityId)
        {
            deathAlert = std::format("You killed {}!", _name);
        }
        else if (auto* killer = zone->getEntityById(entityId))
        {
            if (auto& name = killer->getEntityName(); !name.empty())
            {
                deathAlert = std::format("{} killed {}.", name, _name);
            }
        }
    }

    Value alert(deathAlert);
    _eventDispatcher->dispatchCustomEvent(events::kPlayerAlert, &alert);
    setAlive(false);
}

void EntityAnimatedAvatar::setAlive(bool alive)
{
    if (_alive != alive && !alive)
    {
        _mainSkeleton->setAnimation(0, "death-fall-back", false);
        _currentAnimation = -1;  // BUGFIX: Otherwise it might not play the proper animation after respawning
        // TODO: update physical
    }

    EntityAnimated::setAlive(alive);
}

void EntityAnimatedAvatar::walkOnBlock(BaseBlock* block)
{
    _feetItem = block->getFrontItem();
    _feetMod  = block->getFrontMod();

    if (_physical->getVelocity().lengthSquared() >= BLOCK_SIZE * BLOCK_SIZE)
    {
        playWalkSfx();
    }
}

void EntityAnimatedAvatar::playWalkSfx(bool force)
{
    if (_feetItem && (force || utils::gettime() > _lastFootstepSoundAt + WALK_SFX_INTERVAL))
    {
        AudioManager::getInstance()->playSfx("footsteps", _feetItem->getMaterial(), 0.3F, 0.0F, 0.15F);
        _lastFootstepSoundAt = utils::gettime();
    }
}

void EntityAnimatedAvatar::setFootColliderCount(int64_t count)
{
    if (_footColliderCount != count)
    {
        _footColliderCount = count;
        setGrounded(count > 0);
    }
}

}  // namespace opendw
