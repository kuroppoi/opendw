#ifndef __ENTITY_H__
#define __ENTITY_H__

#include "axmol.h"

namespace opendw
{

class EntityConfig;
class Physical;

/*
 * CLASS: Entity : BaseGameObject @ 0x100318638
 */
class Entity : public ax::Sprite
{
public:
    /* FUNC: Entity::dealloc @ 0x1000C0CB1 */
    virtual ~Entity() override;

    static Entity* createWithConfig(EntityConfig* config, const std::string& name, const ax::ValueMap& details);

    /* FUNC: Entity::initWithConfig:name:details: @ 0x1000BB75A */
    virtual bool initWithConfig(EntityConfig* config, const std::string& name, const ax::ValueMap& details);

    /* FUNC: Entity::onExit @ 0x1000C0C10 */
    virtual void onExit() override;

    /* FUNC: Entity::step: @ 0x1000BCE54 */
    virtual void update(float deltaTime) override;

    /* FUNC: Entity::step:onscreen: @ 0x1000BD0BA */
    virtual void updateOnscreen(float deltaTime, bool onscreen);

    /* FUNC: Entity::buildGraphics: @ 0x1000BE7DA */
    virtual void buildGraphics() {}

    /* FUNC: Entity::finishGraphics @ 0x1000BE7E0 */
    virtual void finishGraphics() {}

    /* FUNC: Entity::buildPhysicalFromConfig @ 0x1000BFBD3 */
    virtual void buildPhysical();

    /* FUNC: Entity::playEntrySoundEffects @ 0x1000BC730 */
    virtual void playEntrySoundEffects();

    /* FUNC: Entity::change: @ 0x1000BCB73 */
    virtual void change(const ax::ValueMap& data);

    /* FUNC: Entity::runAnimation: @ 0x1000BEA8D */
    virtual bool runAnimation(int32_t id) { return false; }

    /* FUNC: Entity::runEmitters @ 0x1000BF450 */
    virtual void runEmitters();

    /* FUNC: Entity::animateViolentDeath @ 0x1000BF10B */
    virtual void animateViolentDeath();

    /* FUNC: Entity::dieWithDetails: @ 0x1000BE453 */
    virtual void dieWithDetails(const ax::ValueMap& details) {};

    /* FUNC: Entity::emote:color:quick:replaceLast: @ 0x1000BF992 */
    virtual void emote(const std::string& text, const ax::Color3B& color, bool quick = false, bool replaceLast = false);

    /* FUNC: Entity::setFlipX: @ 0x1000BC034 */
    virtual void setFlippedX(bool flippedX);

    /* FUNC: Entity::isHuman @ 0x1000BE597 */
    virtual bool isHuman() const { return false; }

    /* FUNC: Entity::isAvatar @ 0x1000BE59F */
    virtual bool isAvatar() const { return false; }

    /* FUNC: Entity::physicalSize @ 0x1000C0484 */
    virtual ax::Size getPhysicalSize() const { return _contentSize; }

    /* FUNC: Entity::physicalOffset @ 0x1000C049F */
    virtual ax::Point getPhysicalOffset() const { return ax::Point::ZERO; }

    /* FUNC: Entity::config @ 0x1000C0F2E */
    EntityConfig* getConfig() const { return _config; }

    /* FUNC: Entity::setName: @ 0x1000C0E19 */
    void setEntityName(const std::string& name) { _name = name; }

    /* FUNC: Entity::name @ 0x1000C0E08 */
    const std::string& getEntityName() const { return _name; }

    /* FUNC: Entity::setEntityId: @ 0x1000C0DD5 */
    void setEntityId(int32_t entityId) { _entityId = entityId; }

    /* FUNC: Entity::entityId @ 0x1000C0DC4 */
    int32_t getEntityId() const { return _entityId; }

    /* FUNC: Entity::currentAnimation @ 0x1000C1086 */
    int32_t getCurrentAnimation() const { return _currentAnimation; }

    /* FUNC: Entity::clientDirected @ 0x1000C0F72 */
    bool isClientDirected() const { return _clientDirected; }

    /* FUNC: Entity::createNameLabel @ 0x1000BE9A1 */
    void createNameLabel();

    /* FUNC: Entity::nameLabel @ 0x1000C0E36 */
    ax::Label* getNameLabel() const { return _nameLabel; }

    /* FUNC: Entity::setRealPosition: @ 0x1000BC321 */
    void setRealPosition(const ax::Point& position);

    /* FUNC: Entity::realPosition @ 0x1000C0F93 */
    const ax::Point& getRealPosition() const { return _realPosition; }

    /* FUNC: Entity::setRealRotation: @ 0x1000CCFED */
    void setRealRotation(float rotation) { _realRotation = rotation; }

    /* FUNC: Entity::realRotation @ 0x1000C0FDB */
    float getRealRotation() const { return _realRotation; }

    /* FUNC: Entity::setAlive: @ 0x1000C1125 */
    virtual void setAlive(bool alive) { _alive = alive; }

    /* FUNC: Entity::alive @ 0x1000C1114 */
    bool isAlive() const { return _alive; }

    /* FUNC: Entity::isStealthy @ 0x1000C1156 */
    bool isStealthy() const { return _stealthy; }

    /* FUNC: Entity::setIsPlayerAvatar: @ 0x1000C1104 */
    void setIsPlayerAvatar(bool value) { _playerAvatar = value; }

    /* FUNC: Entity::setGrounded: @ 0x1000C0ECC */
    void setGrounded(bool grounded) { _grounded = grounded; }

    /* FUNC: Entity::grounded @ 0x1000C0EBB */
    bool isGrounded() const { return _grounded; }

    /* FUNC: Entity::groundedRecently @ 0x1000BC2C8 */
    bool wasGroundedRecently() const;

    /* FUNC: Entity::lastGroundedAt @ 0x1000C0EEE */
    double getLastGroundedAt() const { return _lastGroundedAt; }

    /* FUNC: Entity::isBlock @ 0x1000BE520 */
    bool isBlock() const;

    Physical* getPhysical() const { return _physical; }

protected:
    EntityConfig* _config;                   // Entity::config @ 0x1003128A0
    EntityConfig* _aggregateConfig;          // Entity::aggregateConfig @ 0x100312928
    ax::ValueMap _details;                   // Entity::details @ 0x1003128A8
    std::string _name;                       // Entity::name @ 0x100312970
    int32_t _entityId;                       // Entity::entityId @ 0x100312A08
    int32_t _currentAnimation;               // Entity::currentAnimation @ 0x1003128D8
    bool _clientDirected;                    // Entity::clientDirected @ 0x1003128C0
    ax::Label* _nameLabel;                   // Entity::nameLabel @ 0x100312960
    std::vector<EntityConfig*> _components;  // Entity::components @ 0x1003128B0
    ax::StringMap<Sprite*> _sprites;         // Entity::sprites @ 0x100312940
    ax::Point _realPosition;                 // Entity::realPosition @ 0x100312958
    float _realRotation;                     // Entity::realRotation @ 0x100312990
    ax::Color3B _changeColor;                // Entity::changeColor @ 0x100312908
    bool _colorize;                          // Entity::shouldColorize @ 0x100312910
    bool _positioned;                        // Entity::hasBeenPositioned @ 0x100312900
    bool _alive;                             // Entity::alive @ 0x1003128F0
    bool _stealthy;                          // Entity::isStealthy @ 0x100312978
    bool _playerAvatar;                      // Entity::isPlayerAvatar @ 0x100312930
    bool _grounded;                          // Entity::grounded @ 0x100312948
    double _lastGroundedAt;                  // Entity::lastGroundedAt @ 0x100312950
    ax::Label* _lastEmote;                   // Entity:lastEmote @ 0x1003129E0
    double _lastEmoteAt;                     // Entity::lastEmoteAt @ 0x1003129E8
    float _emoteOffset;                      // Entity::emoteCount @ 0x100312998
    Physical* _physical;                     // NOTE: Originally inherited from GameObject
    double _nextFX;
};

}  // namespace opendw

#endif  // __ENTITY_H__
