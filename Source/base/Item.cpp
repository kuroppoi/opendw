#include "Item.h"

#include "base/DamageType.h"
#include "base/GameConfig.h"
#include "base/ItemCodes.h"
#include "util/ColorUtil.h"
#include "util/MapUtil.h"
#include "zone/BaseBlock.h"  // BlockLayer
#include "CommonDefs.h"
#include "GameManager.h"

USING_NS_AX;

namespace opendw
{

Item::~Item()
{
    AX_SAFE_RELEASE(_inventoryFrame);
    AX_SAFE_RELEASE(_spriteFrame);
    AX_SAFE_RELEASE(_background);
    AX_SAFE_RELEASE(_maskFrame);
}

Item* Item::createWithManager(GameConfig* config, const ValueMap& data, const std::string& name)
{
    CREATE_INIT(Item, initWithManager, config, data, name);
}

bool Item::initWithManager(GameConfig* config, const ValueMap& data, const std::string& name)
{
    _config              = config;
    _data                = data;
    _category            = map_util::getString(data, "category");
    _name                = name;
    _title               = map_util::getString(data, "title");
    _code                = map_util::getUInt32(data, "code");
    _layer               = getLayerForName(map_util::getString(data, "layer"));
    _modType             = getModTypeForName(map_util::getString(data, "mod"));
    _action              = getActionForName(map_util::getString(data, "action"));
    _craftingIngredients = map_util::getArray(data, "ingredients");
    _craftingHelpers     = map_util::getArray(data, "crafting_helpers");
    _craftingQuantity    = map_util::getInt64(data, "crafting_quantity", 1);
    _specialPlacement    = getSpecialPlacementForName(map_util::getString(data, "special_placement"));
    _inventoryType       = map_util::getString(data, "inventory_type");
    _tooltip             = map_util::getString(data, "tooltip");
    _material            = map_util::getString(data, "material");
    _tool                = _category == "tools";
    _consumable          = _category == "consumables";
    _accessory           = _category == "accessories" || _inventoryType == "accessory";
    _placeable           = !_tool && !_consumable && !_accessory && _layer != BlockLayer::NONE;  // Custom criteria
    _entity              = map_util::getBool(data, "entity");
    _invulnerable        = map_util::getBool(data, "invulnerable");
    _placeover           = map_util::getBool(data, "placeover");
    _diggable            = map_util::getBool(data, "diggable");
    _reach               = map_util::getBool(data, "reach");
    _visible             = map_util::getBool(data, "visible", true);
    _tileable            = map_util::getBool(data, "tileable");
    _opaque              = map_util::getBool(data, "opaque");
    _whole               = map_util::getBool(data, "whole");
    _center              = map_util::getBool(data, "center");
    _shadow              = map_util::getBool(data, "shadow");
    _borderShadow        = map_util::getBool(data, "border_shadow");
    _mounted             = map_util::getBool(data, "mounted");
    _power               = map_util::getFloat(data, "power");
    _rate                = map_util::getFloat(data, "rate");
    _jiggle              = map_util::getFloat(data, "jiggle");
    _glow                = map_util::getFloat(data, "glow");
    _attackInterval      = map_util::getDouble(data, "attack_interval");
    _light               = map_util::getFloat(data, "light");
    _lightColor          = color_util::hexToColor(map_util::getString(data, "light_color"));
    _spriteColor         = color_util::hexToColor(map_util::getString(data, "sprite_color"));
    _color               = color_util::hexToColor(map_util::getString(data, "color"));
    _mirrorable          = map_util::getString(data, "rotation") == "mirror";
    _field               = map_util::getInt32(data, "field");
    _fieldPlace          = map_util::getBool(data, "field_place");
    _rarity              = map_util::getInt32(data, "rarity");
    _placeMod            = map_util::getUInt32(data, "place_mod");
    _use                 = map_util::getMap(data, "use");
    _useProximity        = map_util::getFloat(data, "use_proximity");
    _spriteZ             = map_util::getInt32(data, "sprite_z");
    _steamPowered        = map_util::getBool(data, "steam");
    _emitter             = config->getEmitterForName(map_util::getString(data, "emitter"));

    // 0x10004A98C: Configure physics shape
    auto shape = map_util::getString(data, "shape");

    if (shape == "box")
    {
        _shape = Shape::BOX;
    }
    else if (shape == "polygonal")
    {
        _shape           = Shape::POLYGONAL;
        _shapeDefinition = map_util::getString(data, "shape_definition", _name);
    }
    else
    {
        _shape = Shape::NONE;
    }

    // 0x10004AD9A: Configure fieldability
    auto& fieldable = map_util::getValue(data, "fieldable");

    if (fieldable.getType() == Value::Type::STRING)
    {
        _fieldable = fieldable.asString() == "placed" ? Fieldable::PLACED : Fieldable::NO;
    }
    else
    {
        _fieldable = fieldable.asBool(true) ? Fieldable::YES : Fieldable::NO;
    }

    // 0x10004AE79: Configure field damage
    auto& fieldDamage = map_util::getArray(data, "field_damage");
    _fieldDamageType  = DamageType::NONE;

    if (fieldDamage.size() >= 2)
    {
        _fieldDamageType = getDamageTypeForName(fieldDamage[0].asString());
    }

    // 0x10004AEF3: Configure mining skill
    auto& miningSkill = map_util::getArray(data, "mining_skill");

    if (miningSkill.size() >= 2)
    {
        _miningSkill      = miningSkill[0].asString();
        _miningSkillLevel = miningSkill[1].asInt();
    }

    // 0x10004AF64: Configure placing skill
    auto& placingSkill = map_util::getArray(data, "placing_skill");

    if (placingSkill.size() >= 2)
    {
        _placingSkill      = placingSkill[0].asString();
        _placingSkillLevel = placingSkill[1].asInt();
    }

    // 0x10004B0C3: Configure crafting skill
    if (isCraftable())
    {
        auto& craftingSkill = map_util::getArray(data, "crafting_skill");

        if (craftingSkill.size() >= 2)
        {
            _craftingSkill      = craftingSkill[0].asString();
            _craftingSkillLevel = craftingSkill[1].asInt();
        }
    }

    // 0x10004B009: Configure inventory position
    auto& inventoryPosition = map_util::getArray(data, "inventory_position");

    if (inventoryPosition.size() >= 2)
    {
        _inventoryPosition.category = inventoryPosition[0].asInt64();
        _inventoryPosition.slot     = inventoryPosition[1].asInt64();
    }

    // 0x10004B22C: Configure size
    auto& size = map_util::getArray(data, "size");
    
    if (size.size() >= 2)
    {
        _width  = size[0].asInt();
        _height = size[1].asInt();
    }
    else
    {
        _width  = 1;
        _height = 1;
    }

    // 0x10004B5FC: Configure light position
    auto& lightPosition = map_util::getArray(data, "light_position");

    if (lightPosition.size() >= 2)
    {
        auto x = lightPosition[0].asFloat();
        auto y = lightPosition[1].asFloat();
        _lightPosition.set(x, y);
    }

    // 0x10004B9DA: Configure use mask
    auto& use = map_util::getMap(data, "use");

    for (auto& entry : use)
    {
        auto type = getUseTypeForName(entry.first);

        if (type != UseType::NONE)
        {
            _useMask |= 1ui64 << (static_cast<uint8_t>(type) & 0x3F);
        }
    }

    // 0x10004BAAF: Configure sound
    auto& sound = map_util::getValue(data, "sound");

    if (!sound.isNull())
    {
        switch (sound.getType())
        {
        case Value::Type::STRING:
            _sounds.push_back(sound.asString());
            break;
        case Value::Type::VECTOR:
            for (auto& element : sound.asValueVector())
            {
                _sounds.push_back(element.asString());
            }
            break;
        }
    }

    // 0x10004BF62: Configure inventory frame
    auto inventoryFrame = map_util::getString(data, "inventory_frame", std::format("inventory/{}", name));

    if (!inventoryFrame.empty())
    {
        auto cache      = SpriteFrameCache::getInstance();
        _inventoryFrame = cache->getSpriteFrameByName(inventoryFrame);

        if (!_inventoryFrame)
        {
            _inventoryFrame = cache->getSpriteFrameByName("inventory/unknown");
        }

        AX_SAFE_RETAIN(_inventoryFrame);
    }

    return true;
}

void Item::postProcess()
{
    _inventoryItem      = _config->getItemForName(map_util::getString(_data, "inventory", _name));
    _decayInventoryItem = _config->getItemForName(map_util::getString(_data, "decay_inventory", _name));
}

void Item::processSprites()
{
    AX_SAFE_RELEASE_NULL(_spriteFrame);
    AX_SAFE_RELEASE_NULL(_background);
    AX_SAFE_RELEASE_NULL(_maskFrame);
    _spriteOptions.clear();
    _spriteAnimation.clear();
    _backgroundOptions.clear();
    _spriteContinuity.clear();
    _spriteContinuityAnimation.clear();
    _borderWholeness.clear();
    _borderContinuity.clear();
    _borderContinuityExternal.clear();
    _maskOptions.clear();

    // 0x10004CC16: Process sprite options
    auto cache   = SpriteFrameCache::getInstance();
    auto& sprite = map_util::getValue(_data, "sprite");

    if (sprite.getType() == Value::Type::VECTOR)
    {
        auto& options = sprite.asValueVector();
        AX_ASSERT(options.size() >= 2);
        auto name      = options[0].asString();
        auto count     = options[1].asUint64();
        auto step      = options.size() >= 3 ? options[2].asUint64() : 1;
        _spriteOptions = createSequentialSpriteList(name, count, step);

        if (!_spriteOptions.empty())
        {
            _spriteFrame = _spriteOptions[0];
            AX_SAFE_RETAIN(_spriteFrame);
        }
    }
    else
    {
        // Prioritize spine sprite for clothing
        _spriteName  = map_util::getString(_data, "spine_sprite",
                                          sprite.getType() == Value::Type::STRING ? sprite.asString() : _name);
        _spriteFrame = _config->getCurrentBiomeFrame(_spriteName);
        AX_SAFE_RETAIN(_spriteFrame);
    }

    // 0x10004D042: Process background sprite options
    auto& background = map_util::getValue(_data, "background");

    if (!background.isNull())
    {
        if (background.getType() == Value::Type::VECTOR)
        {
            auto& options = background.asValueVector();
            AX_ASSERT(options.size() >= 2);
            auto name          = options[0].asString();
            auto count         = options[1].asUint64();
            _backgroundOptions = createSequentialSpriteList(name, count);

            if (!_backgroundOptions.empty())
            {
                _background = _backgroundOptions[0];
                AX_SAFE_RETAIN(_background);
            }
        }
        else
        {
            _background = _config->getCurrentBiomeFrame(background.asString());
            AX_SAFE_RETAIN(_background);
        }
    }

    // 0x10004D10C: Process sprite animation
    auto& spriteAnimation = map_util::getArray(_data, "sprite_animation");
    _spriteAnimationColor = color_util::hexToColor(map_util::getString(_data, "sprite_animation_color"));

    if (spriteAnimation != ValueVectorNull)
    {
        auto name        = spriteAnimation[0].asString();
        auto count       = spriteAnimation[1].asUint64();
        _spriteAnimation = createSequentialSpriteList(name, count);
    }

    // 0x10004D1D9: Process continuity
    auto continuity      = map_util::getString(_data, "continuity", _name);
    auto continuityFrame = _config->getCurrentBiomeFrame(continuity);
    _continuity          = continuityFrame ? continuityFrame->getName() : continuity;

    // 0x1004D206: Process sprite continuity
    auto& spriteContinuity = map_util::getValue(_data, "sprite_continuity");

    if (!spriteContinuity.isNull())
    {
        auto name         = spriteContinuity.asString();
        auto connector    = map_util::getString(_data, "sprite_continuity_config", "connectors");
        _spriteContinuity = createContinuitySpriteMap(name, connector, "");
    }

    // 0x10004D287: Process sprite continuity animation
    auto& spriteContinuityAnimation   = map_util::getArray(_data, "sprite_continuity_animation");
    _spriteContinuityAnimationOpacity = map_util::getUInt32(_data, "sprite_continuity_animation_opacity");

    if (spriteContinuityAnimation != ValueVectorNull)
    {
        auto name                  = spriteContinuityAnimation[0].asString();
        auto count                 = spriteContinuityAnimation[1].asUint64();
        _spriteContinuityAnimation = createContinuitySpriteMap(name, "connectors", "", count);
    }

    // 0x10004D347: Process border wholenes
    auto& borderWholeness = map_util::getValue(_data, "border_wholeness");

    if (!borderWholeness.isNull())
    {
        auto name        = borderWholeness.asString();
        _borderWholeness = createContinuitySpriteMap(name, "borders", "borders/");
    }

    // 0x10004D395: Process border continuity
    auto& borderContinuity = map_util::getValue(_data, "border_continuity");
    _borderColor           = color_util::hexToColor(map_util::getString(_data, "border_continuity_color"));

    if (!borderContinuity.isNull())
    {
        auto name         = borderContinuity.asString();
        _borderContinuity = createContinuitySpriteMap(name, "borders", "borders/");
    }

    // 0x10004D3E3: Process external border continuity
    auto& borderExternal = map_util::getValue(_data, "border_continuity_external");

    if (!borderExternal.isNull())
    {
        if (borderExternal.getType() == Value::Type::VECTOR)
        {
            auto& options = borderExternal.asValueVector();
            AX_ASSERT(options.size() >= 2);
            auto name                 = options[0].asString();
            auto count                = options[1].asUint64();
            _borderContinuityExternal = createSequentialSpriteList(name, count);
        }
        else
        {
            _borderContinuityExternal = createSequentialSpriteList("masks/border-external", 12);
        }
    }

    // 0x10004B68E: Process mask options
    auto& mask = map_util::getValue(_data, "mask");

    if (!mask.isNull())
    {
        if (mask.getType() == Value::Type::VECTOR)
        {
            auto& options = mask.asValueVector();
            AX_ASSERT(options.size() >= 2);
            auto name    = options[0].asString();
            auto count   = options[1].asUint64();
            _maskOptions = createSequentialSpriteList(name, count);
        }
        else
        {
            _maskFrame = _config->getCurrentBiomeFrame(mask.asString());
            AX_SAFE_RETAIN(_maskFrame);
        }
    }
}

bool Item::isMiningTool() const
{
    return _action == Action::MINE || _action == Action::DIG || _action == Action::SMASH;
}

bool Item::isSwingableTool() const
{
    return isMiningTool() || _action == Action::MELEE;
}

bool Item::isGun() const
{
    return _action == Action::GUN;
}

bool Item::isEquippableAccessory() const
{
    return _accessory && (isUsable() || _action != Action::NONE || _inventoryType == "accessory");
}

bool Item::isContinuousFor(Item* item) const
{
    auto layer = item->getLayer();
    auto code  = item->getCode();

    // 0x10004D932: Weird hack for base layer continuity
    if (layer == BlockLayer::BASE && _code >= item_codes::BASE_EARTH &&
        (code == item_codes::BASE_EARTH || (code > item_codes::BASE_LIMESTONE && code < item_codes::BASE_WATER) ||
         code == item_codes::BASE_EARTH_ACCENT))
    {
        return true;
    }

    return item->getContinuity() == _continuity;
}

bool Item::isUsableType(UseType type) const
{
    return (_useMask >> (static_cast<uint8_t>(type) & 0x3F) & 1) != 0;
}

bool Item::isClimbable() const
{
    return isUsableType(UseType::CLIMB);
}

const std::string& Item::getRandomSound() const
{
    static const auto empty = ""s;
    return hasSound() ? _sounds[random() % _sounds.size()] : empty;
}

Item::SpriteList Item::createSequentialSpriteList(const std::string& name, size_t count, size_t step) const
{
    auto total = count * step;
    SpriteList result;
    result.reserve(total);

    for (size_t i = 0; i < total; i++)
    {
        auto frame = _config->getCurrentBiomeFrame(std::format("{}-{}", name, i / step + 1));

        // BUGFIX: Try name as-is if first sprite option doesn't exist
        if (!frame && i == 0)
        {
            frame = _config->getCurrentBiomeFrame(name);
        }

        result.push_back(frame);  // Push back even if nullptr (necessary for SPRITE mod)
    }

    return result;
}

Item::ContinuitySpriteMap Item::createContinuitySpriteMap(const std::string& name,
                                                          const std::string& type,
                                                          const std::string& prefix,
                                                          size_t frames) const
{
    ContinuitySpriteMap result;
    result.reserve(17);  // Connector entry count
    auto& templateMap = map_util::getMap(_config->getData(), type);

    for (auto i = 0; i < 17; i++)
    {
        auto& sprites = map_util::getArray(templateMap, std::to_string(i));
        ContinuitySpriteList spritesResult;
        spritesResult.reserve(sprites.size());

        for (auto& sprite : sprites)
        {
            auto& array = sprite.asValueVector();
            AX_ASSERT(array.size() >= 2);
            auto suffix    = array[0].isNull() ? "" : std::format("-{}", array[0].asStringRef());
            auto frameName = std::format("{}{}{}", prefix, name, suffix);
            auto frame     = _config->getCurrentBiomeFrame(frameName);

            if (!frame)
            {
                frame = _config->getCurrentBiomeFrame(std::format("{}-1", frameName));
            }

            auto options  = frames > 0 ? createSequentialSpriteList(frameName, frames) : SpriteList();
            auto rotation = (uint16_t)array[1].asUint();
            auto flipX    = array.size() >= 3 && array[2].asBool();
            auto flipY    = array.size() >= 4 && array[3].asBool();
            spritesResult.push_back(ContinuitySprite(frame, options, rotation, flipX, flipY));
        }

        result.push_back(spritesResult);
    }

    return result;
}

BlockLayer Item::getLayerForName(const std::string& name)
{
    if (name == "base")
        return BlockLayer::BASE;
    else if (name == "back")
        return BlockLayer::BACK;
    else if (name == "front")
        return BlockLayer::FRONT;
    else if (name == "liquid")
        return BlockLayer::LIQUID;

    return BlockLayer::NONE;
}

ModType Item::getModTypeForName(const std::string& name)
{
    if (name == "tiling")
        return ModType::TILING;
    else if (name == "rotation")
        return ModType::ROTATION;
    else if (name == "decay")
        return ModType::DECAY;
    else if (name == "field")
        return ModType::FIELD;
    else if (name == "change")
        return ModType::CHANGE;
    else if (name == "sprite")
        return ModType::SPRITE;
    else if (name == "stack")
        return ModType::STACK;
    else if (name == "height")
        return ModType::HEIGHT;

    return ModType::NONE;
}

SpecialPlacement Item::getSpecialPlacementForName(const std::string& name)
{
    if (name == "framed")
        return SpecialPlacement::FRAMED;
    else if (name == "crest")
        return SpecialPlacement::CREST;
    else if (name == "clock")
        return SpecialPlacement::CLOCK;
    else if (name == "machine")
        return SpecialPlacement::MACHINE;
    else if (name == "unique")
        return SpecialPlacement::UNIQUE;

    return SpecialPlacement::NONE;
}

DamageType Item::getDamageTypeForName(const std::string& name)
{
    if (name == "none")
        return DamageType::NONE;
    else if (name == "bludgeoning")
        return DamageType::BLUDGEONING;
    else if (name == "slashing")
        return DamageType::SLASHING;
    else if (name == "piercing")
        return DamageType::PIERCING;
    else if (name == "crushing")
        return DamageType::CRUSHING;
    else if (name == "acid")
        return DamageType::ACID;
    else if (name == "fire")
        return DamageType::FIRE;
    else if (name == "steam")
        return DamageType::STEAM;
    else if (name == "cold")
        return DamageType::COLD;
    else if (name == "energy")
        return DamageType::ENERGY;
    else if (name == "sonic")
        return DamageType::ENERGY;
    else if (name == "ink")
        return DamageType::INK;
    else if (name == "dessication")
        return DamageType::DESSICATION;
    else if (name == "stink")
        return DamageType::STINK;

    return DamageType::NONE;
}

UseType Item::getUseTypeForName(const std::string& name)
{
    if (name == "change")
        return UseType::CHANGE;
    else if (name == "climb")
        return UseType::CLIMB;
    else if (name == "dialog")
        return UseType::DIALOG;
    else if (name == "create dialog")
        return UseType::CREATE_DIALOG;
    else if (name == "protected")
        return UseType::PROTECTED;
    else if (name == "public")
        return UseType::PUBLIC;
    else if (name == "sign")
        return UseType::SIGN;
    else if (name == "container")
        return UseType::CONTAINER;
    else if (name == "teleport")
        return UseType::TELEPORT;
    else if (name == "zone teleport")
        return UseType::ZONE_TELEPORT;
    else if (name == "geck")
        return UseType::GECK;
    else if (name == "composter")
        return UseType::COMPOSTER;
    else if (name == "fly")
        return UseType::FLY;
    else if (name == "propel")
        return UseType::PROPEL;
    else if (name == "hover")
        return UseType::HOVER;
    else if (name == "skill reset")
        return UseType::SKILL_RESET;
    else if (name == "skill bonus")
        return UseType::SKILL_BONUS;
    else if (name == "steam bonus")
        return UseType::STEAM_BONUS;
    else if (name == "note")
        return UseType::NOTE;
    else if (name == "hidden")
        return UseType::HIDDEN;
    else if (name == "expiator")
        return UseType::EXPIATOR;
    else if (name == "minigame")
        return UseType::MINIGAME;
    else if (name == "warmth")
        return UseType::WARMTH;
    else if (name == "spawn")
        return UseType::SPAWN;
    else if (name == "move")
        return UseType::MOVE;
    else if (name == "switch")
        return UseType::SWITCH;
    else if (name == "inventory")
        return UseType::INVENTORY;
    else if (name == "pvp")
        return UseType::PVP;
    else if (name == "suppress")
        return UseType::SUPPRESS;
    else if (name == "building extension")
        return UseType::BUILDING_EXTENSION;
    else if (name == "hazmat")
        return UseType::HAZMAT;
    else if (name == "field_display")
        return UseType::FIELD_DISPLAY;
    else if (name == "capacity")
        return UseType::CAPACITY;
    else if (name == "afterburner")
        return UseType::AFTERBURNER;

    return UseType::UNKNOWN;
}

Item::Action Item::getActionForName(const std::string& name)
{
    if (name.empty())
        return Action::NONE;
    else if (name == "mine")
        return Action::MINE;
    else if (name == "dig")
        return Action::DIG;
    else if (name == "smash")
        return Action::SMASH;
    else if (name == "gun")
        return Action::GUN;
    else if (name == "shield")
        return Action::SHIELD;
    else if (name == "heal")
        return Action::HEAL;
    else if (name == "refill")
        return Action::REFILL;
    else if (name == "teleport")
        return Action::TELEPORT;
    else if (name == "stealth")
        return Action::STEALTH;
    else if (name == "exoleg")
        return Action::EXOLEG;
    else if (name == "melee")
        return Action::MELEE;
    else if (name == "skill reset")
        return Action::SKILL_RESET;
    else if (name == "revive")
        return Action::REVIVE;
    else if (name == "name change")
        return Action::NAME_CHANGE;

    return Action::UNKNOWN;
}

}  // namespace opendw
