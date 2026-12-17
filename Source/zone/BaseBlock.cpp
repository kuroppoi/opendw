#include "BaseBlock.h"

#include "base/GameConfig.h"
#include "base/InventoryItem.h"
#include "base/Item.h"
#include "base/ItemCodes.h"
#include "base/Player.h"
#include "entity/EntityAnimatedAvatar.h"
#include "event/EventNames.h"
#include "graphics/backend/MaskedSprite.h"
#include "graphics/WorldLayerRenderer.h"
#include "graphics/WorldRenderer.h"
#include "gui/GameGui.h"
#include "network/tcp/MessageIdent.h"
#include "physics/ChipmunkSpace.h"
#include "physics/Physical.h"
#include "util/MapUtil.h"
#include "util/MathUtil.h"
#include "zone/MetaBlock.h"
#include "zone/WorldZone.h"
#include "AudioManager.h"
#include "CommonDefs.h"
#include "GameManager.h"

#define SPECIAL_PIPE_CONTINUITY  1  // Enable this if you want brass pipes to connect to steam-powered machine inputs
#define SPECIAL_FRONT_CONTINUITY 1
#define CRACKS_ACTION_TAG        1
#define SCALE_ACTION_TAG         2

USING_NS_AX;

namespace opendw
{

BaseBlock::~BaseBlock()
{
    // If this triggers then there is a bug in our zone cleanup loop that needs to be addressed
    AXASSERT(_sprites.empty(), "Sprites were not recycled properly!");
    AXASSERT(_accessories.empty(), "Accessories were not recycled properly!");
    AX_SAFE_RELEASE(_miningAction.action);
    sBlocksAllocated--;
}

BaseBlock* BaseBlock::createWithZone(WorldZone* zone, int16_t x, int16_t y)
{
    CREATE_INIT(BaseBlock, initWithZone, zone, x, y);
}

bool BaseBlock::initWithZone(WorldZone* zone, int16_t x, int16_t y)
{
    _zone    = zone;
    _x       = x;
    _y       = y;
    _placing = true;
    sBlocksAllocated++;
    return true;
}

std::string BaseBlock::getDescription() const
{
    return std::format("<Block {}x{}: Base {}:{}, Back {}:{}:{}, Front {}:{}:{}:{}, Liquid {}:{}:{}>", _x, _y, _base,
                       _baseItem->getName(), _back, _backItem->getName(), _backMod, _front, _frontItem->getName(),
                       _frontMod, _frontNatural ? "natural" : "user", _liquid, _liquidItem->getName(), _liquidMod);
}

void BaseBlock::setData(const ValueVector& data, uint32_t index)
{
    auto base     = data[(size_t)index * 3].asUint();
    auto back     = data[(size_t)index * 3 + 1].asUint();
    auto front    = data[(size_t)index * 3 + 2].asUint();
    _base         = base & 0xF;
    _liquid       = (base >> 8) & 0xFF;
    _liquidMod    = (base >> 16) & 0x1F;
    _back         = back & 0xFFFF;
    _backMod      = (back >> 16) & 0x1F;
    _front        = front & 0xFFFF;
    _frontMod     = (front >> 16) & 0x1F;
    _frontNatural = front < 0x100000;

    // 0x10002E853: This check is not necessary because opendw has a much higher item limit
    /*if (_front >= 2000)
    {
        AXLOGW("SUPER BAD WARNING: invalid item code {} detected at block front {} {}", _front, _x, _y);
    }*/

    auto config = GameManager::getInstance()->getConfig();
    _baseItem   = config->getItemForCode(_base);
    _liquidItem = config->getItemForCode(_liquid);
    updateBack();
    updateFront();
    // TODO: updateIllumination(false);
}

void BaseBlock::postPlace()
{
    updateEnvironment();
    updatePhysical();  // NOTE: adminLoad seems to be practically unused
    _placing = false;
}

void BaseBlock::updateEnvironment(bool light, bool liquid, bool wholeness, bool continuity)
{
    if (liquid)
    {
        updateLiquid(true);
    }

    if (wholeness || continuity)
    {
        BaseBlock* neighbors[8];  // Stack allocation; no need to delete
        getNeighbors(neighbors);

        // 0x10002F96C: Update wholeness
        if (wholeness)
        {
            _wholeness = 0;

            for (uint8_t i = 0; i < 8; i++)
            {
                auto block = neighbors[i];
                _wholeness |= (!block || block->getFrontItem()->isWhole()) << i;
            }
        }

        // 0x10002FB7D: Update continuity
        if (continuity)
        {
            _baseContinuity     = 0;
            _backContinuity     = 0;
            _backModContinuity  = 0;
            _frontContinuity    = 0;
            _frontModContinuity = 0;

            for (uint8_t i = 0; i < 8; i++)
            {
                auto block = neighbors[i];

                // Corner blocks do not affect base continuity
                if (i < 4)
                {
                    _baseContinuity |= (!block || block->getBaseItem()->isContinuousFor(_baseItem)) << i;
                }

                _backContinuity |= (!block || block->getBackItem()->isContinuousFor(_backItem)) << i;
                _backModContinuity |= (block && block->getBackMod() > 0) << i;
                _frontContinuity |= (!block || block->getFrontItem()->isContinuousFor(_frontItem)) << i;
                _frontModContinuity |= (block && block->getFrontMod() > 0) << i;

#if SPECIAL_PIPE_CONTINUITY
                if (i == 1 && _front == item_codes::MECHANICAL_PIPE && block &&
                    block->getRealFrontItem()->isSteamPowered())
                {
                    _frontContinuity |= CONTINUITY_RIGHT;
                }
#endif  // SPECIAL_PIPE_CONTINUITY
            }

            // 0x10003046A: Handle special front continuity
#if SPECIAL_FRONT_CONTINUITY
            if (_front == item_codes::GLASS || _front == item_codes::BALLOON || _front == item_codes::BALLOON_STRIPED)
            {
                // Unset top continuity if front is continuous with its right neighbor but not with its top right
                // neighbor OR if it is continuous with its left neighbor but not with its top left neighbor
                if ((_frontContinuity & (CONTINUITY_RIGHT | CONTINUITY_TOP_RIGHT)) == CONTINUITY_RIGHT ||
                    (_frontContinuity & (CONTINUITY_LEFT | CONTINUITY_TOP_LEFT)) == CONTINUITY_LEFT)
                {
                    _frontContinuity &= ~CONTINUITY_TOP;
                }

                // Unset bottom continuity if front is continuous with its right neighbor but not with its bottom right
                // neighbor OR if it is continuous with its left neighbor but not with its bottom left neighbor
                if ((_frontContinuity & (CONTINUITY_RIGHT | CONTINUITY_BOTTOM_RIGHT)) == CONTINUITY_RIGHT ||
                    (_frontContinuity & (CONTINUITY_LEFT | CONTINUITY_BOTTOM_LEFT)) == CONTINUITY_LEFT)
                {
                    _frontContinuity &= ~CONTINUITY_BOTTOM;
                }

                // Reset continuity if front is continuous with only its top OR bottom neighbor and one or both of its
                // respective corners
                auto edgeContinuity = _frontContinuity & CONTINUITY_EDGES;

                if ((edgeContinuity == CONTINUITY_TOP &&
                     _frontContinuity & (CONTINUITY_TOP_RIGHT | CONTINUITY_TOP_LEFT)) ||
                    (edgeContinuity == CONTINUITY_BOTTOM &&
                     _frontContinuity & (CONTINUITY_BOTTOM_RIGHT | CONTINUITY_BOTTOM_LEFT)))
                {
                    _frontContinuity = 0;
                }
            }
#endif  // SPECIAL_FRONT_CONTINUITY
        }
    }

    // 0x100030557: Queue block for rendering if necessary
    // TODO: it specifically checks for `placing != 1` (placing is set to 2 on chunk recycle)
    if (!_rendering && !_placing)
    {
        _zone->getWorldRenderer()->queueBlockForRendering(this);
    }
}

void BaseBlock::updateNeighbors()
{
    BaseBlock* neighbors[8];  // Stack allocation; no need to delete
    getNeighbors(neighbors);

    for (auto block : neighbors)
    {
        if (block)
        {
            block->updateEnvironment();
        }
    }
}

void BaseBlock::setLayer(BlockLayer layer, uint16_t item, uint8_t mod)
{
    switch (layer)
    {
    case BlockLayer::BASE:
        setBase(item);
        break;
    case BlockLayer::BACK:
        if (_back != item || _backMod != mod)
        {
            _back    = item;
            _backMod = mod;
            updateBack();
        }

        break;
    case BlockLayer::FRONT:
        if (_front != item || _frontMod != mod)
        {
            _front    = item;
            _frontMod = mod;
            updateFront();
        }

        break;
    case BlockLayer::LIQUID:
        mod = MIN(5, mod);

        if (_liquid != item || _liquidMod != mod)
        {
            _liquid     = item;
            _liquidMod  = mod;
            _liquidItem = GameManager::getInstance()->getConfig()->getItemForCode(_liquid);
            // TODO: updateIllumination(true);

            if (!_placing)
            {
                updateLiquid(true);
            }
        }

        break;
    }
}

void BaseBlock::setItemForLayer(BlockLayer layer, uint16_t item)
{
    switch (layer)
    {
    case BlockLayer::BASE:
        setBase((uint8_t)item);
        break;
    case BlockLayer::BACK:
        setBack(item);
        break;
    case BlockLayer::FRONT:
        setFront(item);
        break;
    case BlockLayer::LIQUID:
        setLiquid((uint8_t)item);
        break;
    }
}

Item* BaseBlock::getItemForLayer(BlockLayer layer) const
{
    switch (layer)
    {
    case BlockLayer::BASE:
        return _baseItem;
    case BlockLayer::BACK:
        return _backItem;
    case BlockLayer::FRONT:
        return _frontItem;
    case BlockLayer::LIQUID:
        return _liquidItem;
    default:
        return nullptr;
    }
}

void BaseBlock::setModForLayer(BlockLayer layer, uint8_t mod)
{
    switch (layer)
    {
    case BlockLayer::BACK:
        setBackMod(mod);
        break;
    case BlockLayer::FRONT:
        setFrontMod(mod);
        break;
    case BlockLayer::LIQUID:
        setLiquidMod(mod);
        break;
    }
}

uint8_t BaseBlock::getModForLayer(BlockLayer layer) const
{
    switch (layer)
    {
    case BlockLayer::BACK:
        return _backMod;
    case BlockLayer::FRONT:
        return _frontMod;
    case BlockLayer::LIQUID:
        return _liquidMod;
    default:
        return 0;
    }
}

uint8_t BaseBlock::getContinuityForLayer(BlockLayer layer) const
{
    switch (layer)
    {
    case BlockLayer::BASE:
        return _baseContinuity;
    case BlockLayer::BACK:
        return _backContinuity;
    case BlockLayer::FRONT:
        return _frontContinuity;
    default:
        return 0;
    }
}

Point BaseBlock::getWorldPosition() const
{
    return _zone->getPointAtBlock(_x, _y);
}

void BaseBlock::setBase(uint8_t base)
{
    if (_base != base)
    {
        _base     = base;
        _baseItem = GameManager::getInstance()->getConfig()->getItemForCode(_base);

        if (!_placing)
        {
            updateEnvironment();
            updateNeighbors();
        }
    }
}

void BaseBlock::setBack(uint16_t back)
{
    if (_back != back)
    {
        _back = back;
        updateBack();
    }
}

void BaseBlock::setBackMod(uint8_t backMod)
{
    if (_backMod != backMod)
    {
        _backMod = backMod;
        updateBack();
    }
}

void BaseBlock::setFront(uint16_t front)
{
    if (_front != front)
    {
        _front = front;
        updateFront();
    }
}

void BaseBlock::setFrontMod(uint8_t frontMod)
{
    if (_frontMod != frontMod)
    {
        _frontMod = frontMod;
        updateFront();
    }
}

void BaseBlock::setLiquid(uint8_t liquid)
{
    if (_liquid != liquid)
    {
        _liquidItem = GameManager::getInstance()->getConfig()->getItemForCode(liquid);
        // TODO: updateIllumination(true);

        if (!_placing)
        {
            updateLiquid(true);
        }
    }
}

void BaseBlock::setLiquidMod(uint8_t liquidMod)
{
    liquidMod = MIN(5, liquidMod);

    if (_liquidMod != liquidMod)
    {
        _liquidMod = liquidMod;

        if (!_placing)
        {
            updateLiquid(true);
        }
    }
}

void BaseBlock::updateLiquid(bool updateNeighbors)
{
    _liquidity = 0;

    if (_liquid > 0)
    {
        // 0x1000305E0: Check volume of surrounding liquid blocks
        auto above = getAbove();
        auto right = getRight();
        auto below = getBelow();
        auto left  = getLeft();
        BaseBlock* blocks[4]{above, right, below, left};

        for (auto i = 0; i < 4; i++)
        {
            auto block = blocks[i];

            if (block && block->getLiquid() > 0)
            {
                _liquidity |= (block->getLiquidMod() & 0xF) << (i * 4);
            }
        }

        if (updateNeighbors)
        {
            if (left)
            {
                left->updateLiquid();
            }

            if (right)
            {
                right->updateLiquid();
            }
        }
    }
    else if (updateNeighbors)
    {
        auto left  = getLeft();
        auto right = getRight();

        if (left)
        {
            left->updateLiquid();
        }

        if (right)
        {
            right->updateLiquid();
        }
    }

    // It's faster to just render it directly rather than redrawing the entire block.
    // Liquid doesn't really interact with/affect any other layers anyway.
    _zone->getWorldRenderer()->updateLiquidInBlock(this);
}

void BaseBlock::updateFront()
{
    auto config = GameManager::getInstance()->getConfig();
    auto item   = config->getItemForCode(_front);
    AX_ASSERT(item);

    // 0x10002EFA8: Update change item
    if (item->getUseChangeItem() && _frontMod > 0)
    {
        item = item->getUseChangeItem();
    }
    else if (item->getModType() == ModType::CHANGE)
    {
        auto parent = item->getParentItem();

        if (parent)
        {
            item = parent;
        }

        if (_frontMod > 0)
        {
            auto& changeItems = item->getChangeItems();

            if (_frontMod <= changeItems.size())
            {
                item = changeItems[_frontMod - 1];  // Safe
                AX_ASSERT(item);
            }
        }
    }

    _front     = item->getCode();
    _frontItem = item;

    if (!_placing)
    {
        updateEnvironment();
        updateNeighbors();
        updatePhysical();

        // 0x10002F136: Play sound
        if (item->hasSound())
        {
            auto& sound = item->getRandomSound();
            AudioManager::getInstance()->playSfx(sound, getWorldPosition(), 1.0F, 0.5F);
        }

        // 0x10002F188: Close any active windows that belong to this block if it was destroyed.
        // NOTE: It originally does this outside of the if(!_placing) block, but that seemed a bit redundant. 
        if (_front == 0)
        {
            if (auto* dialog = GameGui::getMain()->getDialog())
            {
                if (dialog->isTargetBlock(this))
                {
                    GameGui::getMain()->hideDialog();
                }
            }

            // TODO: teleporter stuff
        }
    }
}

void BaseBlock::updateBack()
{
    auto config = GameManager::getInstance()->getConfig();
    auto item   = config->getItemForCode(_back);
    AX_ASSERT(item);

    // 0x10002F2DC: Update change item
    if (item->getUseChangeItem() && _backMod > 0)
    {
        item = item->getUseChangeItem();
    }
    else if (item->getModType() == ModType::CHANGE)
    {
        auto parent = item->getParentItem();

        if (parent)
        {
            item = parent;
        }

        if (_backMod > 0)
        {
            auto& changeItems = item->getChangeItems();

            if (_backMod <= changeItems.size())
            {
                item = changeItems[_backMod - 1];  // Safe
                AX_ASSERT(item);
            }
        }
    }

    _back     = item->getCode();
    _backItem = item;

    if (!_placing)
    {
        updateEnvironment();
        updateNeighbors();
    }
}

void BaseBlock::clearFromWorld()
{
    clearPhysical();
    recycleSprites();
}

void BaseBlock::clearPhysical()
{
    if (_physical)
    {
        _zone->getSpace()->remove(_physical);
        AX_SAFE_RELEASE_NULL(_physical);
    }
}

void BaseBlock::updatePhysical()
{
    _zone->queueBlockForPhysics(this);
}

void BaseBlock::processPhysical()
{
    auto shape = _frontItem->getShape();
    auto space = _zone->getSpace();

    if (shape == Item::Shape::NONE)
    {
        clearPhysical();
        return;
    }

    if (_physical)
    {
        space->remove(_physical);
    }
    else
    {
        _physical = Physical::createWithTarget(this);
        _physical->retain();
        _physical->useStaticBody();
    }

    auto blockSize = Size::ONE * BLOCK_SIZE;
    auto position  = getWorldPosition() - blockSize * 0.5F;
    auto size      = blockSize;

    if (!_frontItem->isTileable())
    {
        size.width *= _frontItem->getWidth();
        size.height *= _frontItem->getHeight();
    }

    switch (shape)
    {
    case Item::Shape::BOX:
    {
        auto offset = position + size * 0.5F;
        _physical->setShapeAsBox(size, offset);
        break;
    }
    case Item::Shape::POLYGONAL:
    {
        auto& definition = GameConfig::getMain()->getPhysicsDefinitionForItem(_frontItem->getShapeDefinition());

        if (definition.empty())
        {
            AXLOGW("WARNING: Item {} has polygonal shape but no def", _frontItem->getName());
            AX_SAFE_RELEASE_NULL(_physical);
            return;
        }

        auto flipped  = _frontItem->isMirrorable() && _frontMod == 4;
        auto rotation = _frontItem->getModType() == ModType::ROTATION && !flipped ? (_frontMod % 4) * 90.0F : 0.0F;
        _physical->setShapeFromDefinition(definition, size, position, rotation, flipped);
        break;
    }
    }

    AX_ASSERT(_physical);
    _physical->setLayer(0x7D6);
    _physical->setGroup(_zone);
    space->add(_physical);
}

BlockLayer BaseBlock::getTopUsableLayer() const
{
    if (_front > 0 && _frontItem->isUsable())
    {
        return BlockLayer::FRONT;
    }

    if (_back > 0 && _backItem->isUsable())
    {
        return BlockLayer::BACK;
    }

    return BlockLayer::NONE;
}

void BaseBlock::useLayer(BlockLayer layer, bool sendMessage)
{
    auto item = getItemForLayer(layer);

    if (!item)
    {
        return;
    }

    // 0x100031020: Check permission
    if (item->isUsableType(UseType::PROTECTED))
    {
        auto metaBlock = _zone->getMetaBlockAt(_x, _y);

        if (metaBlock && !metaBlock->isOwnedByPlayer())
        {
            if (item->isUsableType(UseType::PUBLIC))
            {
                sendUseMessageForLayer(layer);
            }

            return;
        }
    }

    // TODO: teleport

    if (item->isUsableType(UseType::ZONE_TELEPORT))
    {
        _zone->getEventDispatcher()->dispatchCustomEvent(events::kZoneTeleportActivated, this);
        return;
    }

    // 0x1000311AF: Handle simple use types
    auto simpleTypes = {UseType::CONTAINER, UseType::GECK,  UseType::COMPOSTER, UseType::EXPIATOR, UseType::NOTE,
                        UseType::WARMTH,    UseType::SPAWN, UseType::SWITCH,    UseType::UNKNOWN};

    for (auto type : simpleTypes)
    {
        if (item->isUsableType(type))
        {
            sendUseMessageForLayer(layer);
            break;
        }
    }

    // 0x1000312B5: Handle advanced use types
    for (auto& entry : item->getUse())
    {
        auto& key   = entry.first;
        auto& value = entry.second;

        if (value.getType() == Value::Type::MAP)
        {
            auto& map = value.asValueMap();

            if (key == "change")
            {
                auto name = map_util::getString(map, "name");
                auto mod  = map_util::getUInt32(map, "mod value");
                auto item = GameConfig::getMain()->getItemForName(name);

                if (item)
                {
                    setLayer(layer, item->getCode(), mod);
                }

                if (sendMessage)
                {
                    sendUseMessageForLayer(layer);
                }
            }
            else if (key == "dialog")
            {
                GameGui::getMain()->showDialog(map, this);
            }
        }
    }
}

void BaseBlock::sendUseMessageForLayer(BlockLayer layer, const Value& data)
{
    GameManager::getInstance()->sendMessage(MessageIdent::BLOCK_USE, _x, _y, static_cast<uint8_t>(layer) - 1, data);
}

void BaseBlock::startMining(BlockLayer layer, Item* tool)
{
    if (_miningAction.action)
    {
        return;
    }

    auto player    = Player::getMain();
    auto power     = tool ? tool->getPower() : 1.0F;
    auto speed     = player->getMiningSpeed();
    auto duration  = 0.5F / (MAX(FLT_EPSILON, power * speed));
    auto item      = getItemForLayer(layer);
    auto& material = item->getMaterial();
    duration *= material == "metal" ? 1.8F : material == "stone" ? 1.4F : 1.0F;

    if (tool && tool->getAction() == Item::Action::DIG)
    {
        if (item->getCode() == item_codes::EARTH_DUG)
        {
            return;
        }

        duration *= item->isDiggable() ? 0.654F : 2.5F;
    }

    // Prevent insta mining blocks when trying to use them
    if (item->getUseMask() > 0)
    {
        duration = clampf(duration, 0.4F, 999.0F);
    }

    if (auto sprite = getMainSpriteForLayer(layer))
    {
        Action* action = nullptr;

        if (item->isOpaque() || item->isWhole())
        {
            action = WorldRenderer::getMain()->generateMiningCracks(this, layer, duration);
            action->setTag(CRACKS_ACTION_TAG);
            // No need to run here
        }
        else
        {
            auto scaleBy  = ScaleBy::create(0.12F, 0.9F);
            auto scaleTo  = ScaleTo::create(0.03F, sprite->getScale());
            auto sequence = Sequence::createWithTwoActions(scaleBy, scaleTo);
            auto repeat   = Repeat::create(sequence, abs(duration / 0.15F));
            auto callFunc = CallFunc::create([=]() { completeMining(layer); });
            action        = Sequence::createWithTwoActions(repeat, callFunc);
            action->setTag(SCALE_ACTION_TAG);
            sprite->runAction(action);
        }

        AX_SAFE_RETAIN(action);
        _miningAction.action = action;
        _miningAction.startingScale = sprite->getScale();
    }
}

void BaseBlock::cancelMining()
{
    cleanupMiningAction();
    auto player = Player::getMain();
    player->setMiningBlock(nullptr);
    player->getAvatar()->setTargetItem(nullptr);
}

void BaseBlock::completeMining(BlockLayer layer)
{
    auto game   = GameManager::getInstance();
    auto player = game->getPlayer();
    AX_ASSERT(player->getMiningBlock() == this && player->getMiningLayer() == layer);
    cancelMining();
    auto tool = player->getActiveHotbarItem() ? player->getActiveHotbarItem()->getItem() : nullptr;
    auto item = getItemForLayer(layer);
    auto mod  = getModForLayer(layer);
    auto code = item->getParentItem() ? item->getParentItem()->getCode() : item->getCode();
    game->sendMessage(MessageIdent::BLOCK_MINE, _x, _y, static_cast<uint8_t>(layer) - 1, code, mod);

    if (tool && tool->getAction() == Item::Action::DIG && item->isDiggable())
    {
        setLayer(layer, item_codes::EARTH_DUG, 0);
    }
    else
    {
        setLayer(layer, 0, 0);
        auto modType = item->getModType();
        auto inventory =
            modType == ModType::DECAY && mod > 0 ? item->getDecayInventoryItem() : item->getInventoryItem();

        if (inventory)
        {
            auto quantity = modType == ModType::STACK ? MAX(1, mod) : 1;
            player->addInventory(inventory, quantity);
        }
    }

    // TODO: track statistic
    // TODO: fire playerDidMineItem event
    _zone->getEventDispatcher()->dispatchCustomEvent(events::kPlayerMinedBlock, this);
}

void BaseBlock::cleanupMiningAction()
{
    auto* action = _miningAction.action;

    if (!action)
    {
        return;
    }

    auto target = action->getTarget();
    AX_ASSERT(target);

    switch (action->getTag())
    {
    case CRACKS_ACTION_TAG:
        target->removeFromParent();
        break;
    case SCALE_ACTION_TAG:
        target->stopAction(action);
        target->setScale(_miningAction.startingScale);
        break;
    }

    action->release();
    _miningAction.action = nullptr;
}

void BaseBlock::pushSprite(MaskedSprite* sprite)
{
    _sprites.pushBack(sprite);
}

void BaseBlock::pushAccessory(Node* node)
{
    _accessories.pushBack(node);
}

void BaseBlock::recycleSprites(BlockLayer layer)
{
    // Recycle sprites
    for (auto it = _sprites.begin(); it != _sprites.end();)
    {
        auto sprite = *it;
        AX_ASSERT(sprite->getUserData());
        auto renderer = static_cast<WorldLayerRenderer*>(sprite->getUserData());

        if (layer == BlockLayer::NONE || renderer->getLayer() == layer)
        {
            renderer->recycleSprite(sprite);
            it = _sprites.erase(it);
        }
        else
        {
            it++;
        }
    }

    // Clear accessories
    for (auto it = _accessories.begin(); it != _accessories.end();)
    {
        auto node = *it;
        AX_ASSERT(node->getUserData());
        auto renderer = static_cast<WorldLayerRenderer*>(node->getUserData());

        if (layer == BlockLayer::NONE || renderer->getLayer() == layer)
        {
            node->removeFromParent();
            it = _accessories.erase(it);
        }
        else
        {
            it++;
        }
    }
}

void BaseBlock::recycleSpriteWithTag(int tag)
{
    // Removing while iterating should be slightly faster than using getSpriteWithTag
    for (auto it = _sprites.begin(); it != _sprites.end(); it++)
    {
        auto sprite = *it;

        if (sprite->getTag() == tag)
        {
            auto renderer = static_cast<WorldLayerRenderer*>(sprite->getParent()->getParent());
            renderer->recycleSprite(sprite);
            _sprites.erase(it);
            break;
        }
    }
}

MaskedSprite* BaseBlock::getSpriteWithTag(int tag) const
{
    for (auto& sprite : _sprites)
    {
        if (sprite->getTag() == tag)
        {
            return sprite;
        }
    }

    return nullptr;
}

MaskedSprite* BaseBlock::getTopSpriteForLayer(BlockLayer layer) const
{
    MaskedSprite* result = nullptr;

    for (auto& sprite : _sprites)
    {
        AX_ASSERT(sprite->getUserData());
        auto renderer = static_cast<WorldLayerRenderer*>(sprite->getUserData());

        if (renderer->getLayer() == layer && (!result || sprite->getLocalZOrder() > result->getLocalZOrder()))
        {
            result = sprite;
        }
    }

    return result;
}

MaskedSprite* BaseBlock::getBottomSpriteForLayer(BlockLayer layer) const
{
    MaskedSprite* result = nullptr;

    for (auto& sprite : _sprites)
    {
        AX_ASSERT(sprite->getUserData());
        auto renderer = static_cast<WorldLayerRenderer*>(sprite->getUserData());

        if (renderer->getLayer() == layer && (!result || sprite->getLocalZOrder() < result->getLocalZOrder()))
        {
            result = sprite;
        }
    }

    return result;
}

MaskedSprite* BaseBlock::getMainSpriteForLayer(BlockLayer layer) const
{
    for (auto& sprite : _sprites)
    {
        AX_ASSERT(sprite->getUserData());
        auto renderer = static_cast<WorldLayerRenderer*>(sprite->getUserData());

        if (renderer->getLayer() == layer)
        {
            return sprite;
        }
    }

    return nullptr;
}

bool BaseBlock::canPlace(Item* item) const
{
    auto layer = item->getLayer();

    // 0x100030E25: Check front occupation
    if (_front > 0)
    {
        if (!_frontItem->canPlaceover())
        {
            if (layer == BlockLayer::FRONT || _frontItem->isWhole())
            {
                return false;
            }
        }
    }

    // 0x100030E5B: Check for wall if item is wall mounted
    if (item->isMounted() && _back == 0 && _base < 2)
    {
        return false;
    }

    // 0x100030E8D: Check back occupation
    if (layer == BlockLayer::BACK && _back > 0 && !_backItem->canPlaceover())
    {
        return false;
    }

    return true;
}

bool BaseBlock::isProtectedByField() const
{
    // TODO: awesome mode, validations, karma level
    auto item      = _front > 0 ? _frontItem : _backItem;
    auto fieldable = item->getFieldable();

    // Check fieldability
    if (fieldable == Item::Fieldable::NO || (_front > 0 && fieldable == Item::Fieldable::PLACED && _frontNatural))
    {
        return false;
    }

    // Check zone-level protection
    if (_zone->isProtected() && !_zone->isMember())
    {
        return true;
    }

    // Check self protection
    if (item->getField() > 0)
    {
        auto metaBlock = _zone->getMetaBlockAt(_x, _y);

        if (!metaBlock || !metaBlock->isOwnedByPlayer())
        {
            return true;
        }
    }

    // Check field protection
    for (auto& entry : _zone->getFieldMetaBlocks())
    {
        auto metaBlock  = entry.second;

        if (metaBlock->getItem()->getField() > 1)
        {
            auto permission = metaBlock->isOwnedByPlayer() || (map_util::getInt32(metaBlock->getMetadata(), "t") == 1 &&
                                                               metaBlock->isOwnedByPlayerOrFollower());

            if (!permission && math_util::getDistance(_x, _y, metaBlock->getX(), metaBlock->getY()) <=
                                   metaBlock->getItem()->getField())
            {
                return true;
            }
        }
    }

    return false;
}

bool BaseBlock::isReachableFrom(BlockLayer layer, int16_t x, int16_t y, bool allowInvulnerable) const
{
    auto item = getItemForLayer(layer);

    if (item->getCode() == 0 || (!allowInvulnerable && (item->isInvulnerable() || item->isEntity())))
    {
        return false;
    }

    auto distanceX = x - _x;
    auto distanceY = _y - y;
    return distanceX >= 0 && distanceX < item->getWidth() && distanceY >= 0 && distanceY < item->getHeight();
}

bool BaseBlock::isOpaque() const
{
    return isBackOpaque() && isFrontOpaque();
}

bool BaseBlock::isOpaque(BlockLayer layer) const
{
    switch (layer)
    {
    case BlockLayer::BACK:
        return isBackOpaque();
    case BlockLayer::FRONT:
        return isFrontOpaque();
    default:
        return true;
    }
}

bool BaseBlock::isBackOpaque() const
{
    return _backItem->isOpaque() && (_backItem->getModType() != ModType::DECAY || _backMod < 2);
}

bool BaseBlock::isFrontOpaque() const
{
    return _frontItem->isOpaque() && (_frontItem->getModType() != ModType::DECAY || _frontMod < 2);
}

BaseBlock* BaseBlock::getAbove() const
{
    return _zone->getBlockAt(_x, _y - 1);
}

BaseBlock* BaseBlock::getBelow() const
{
    return _zone->getBlockAt(_x, _y + 1);
}

BaseBlock* BaseBlock::getLeft() const
{
    return _zone->getBlockAt(_x - 1, _y);
}

BaseBlock* BaseBlock::getRight() const
{
    return _zone->getBlockAt(_x + 1, _y);
}

bool BaseBlock::isWhole() const
{
    return _frontItem->isWhole();
}

Item* BaseBlock::getRealFrontItem() const
{
    auto parent = _frontItem->getParentItem();
    return parent ? parent : _frontItem;
}

void BaseBlock::getNeighbors(BaseBlock* neighbors[8]) const
{
    // We're just going to assume that there's enough room for 8
    neighbors[0] = _zone->getBlockAt(_x, _y - 1);      // Top
    neighbors[1] = _zone->getBlockAt(_x + 1, _y);      // Right
    neighbors[2] = _zone->getBlockAt(_x, _y + 1);      // Bottom
    neighbors[3] = _zone->getBlockAt(_x - 1, _y);      // Left
    neighbors[4] = _zone->getBlockAt(_x + 1, _y - 1);  // Top right
    neighbors[5] = _zone->getBlockAt(_x + 1, _y + 1);  // Bottom right
    neighbors[6] = _zone->getBlockAt(_x - 1, _y + 1);  // Bottom left
    neighbors[7] = _zone->getBlockAt(_x - 1, _y - 1);  // Top left
}

}  // namespace opendw
