#ifndef __WORLD_RENDERER_H__
#define __WORLD_RENDERER_H__

#include "axmol.h"

namespace opendw
{

class BaseBlock;
class CavernRenderer;
class Debris;
class Emitter;
class Entity;
class Item;
class Lightmapper;
class MaskedSprite;
class SkyRenderer;
class WorldLayerRenderer;
class WorldZone;
enum class BlockLayer : uint8_t;

/*
 * CLASS: WorldRenderer : CCNode @ 0x1003176C0
 *
 * The world renderer is responsible for displaying all components of a zone.
 */
class WorldRenderer : public ax::Node
{
public:
    typedef std::vector<std::vector<uint16_t>> CornerMasks;

    /* FUNC: WorldRenderer::dealloc @ 0x100086C71 */
    virtual ~WorldRenderer() override;

    /* FUNC: WorldRenderer::main @ 0x10007CD5C */
    static WorldRenderer* getMain() { return sMain; }

    static WorldRenderer* createWithZone(WorldZone* zone);

    /* FUNC: WorldRenderer::initWithWorldZone: @ 0x10007CE2D */
    bool initWithZone(WorldZone* zone);

    /* FUNC: WorldRenderer::ready @ 0x10007E3F9 */
    void ready();

    /* FUNC: WorldRenderer::clear @ 0x100086A09 */
    void clear();

    /* FUNC: WorldRenderer::step: @ 0x10007EA32 */
    void update(float deltaTime) override;

    /* FUNC: WorldRenderer::stepBlocks @ 0x10007FF3B */
    void updateBlocks();

    /* FUNC: WorldRenderer::loadBiome: @ 0x100080126 */
    void loadBiome(const std::string& biome);

    /* FUNC: WorldRenderer::arrangeBlockSprites @ 0x100080495 */
    void arrangeBlockSprites();

    /* FUNC: WorldRenderer::renderBlockSprites @ 0x1000808D3 */
    void renderBlockSprites();

    /* FUNC: WorldRenderer::processEffects @ 0x100080E11 */
    void processEffects();

    /* FUNC: WorldRenderer::updateLiquidInBlock: @ 0x100082164 */
    void updateLiquidInBlock(BaseBlock* block);

    /* FUNC: WorldRenderer::updateViewport: @ 0x100082DE3 */
    void updateViewport(float deltaTime);

    /* FUNC: WorldRenderer::glowSprite: @ 0x10008516C */
    void glowSprite(MaskedSprite* sprite);

    /* FUNC: WorldRenderer::layerRenderer:withLayer:texture:z: @ 0x10007E28D */
    WorldLayerRenderer* createLayerRenderer(const std::string& name,
                                            BlockLayer layer,
                                            const std::string& texture,
                                            bool biomeRenderer = false,
                                            int z              = -1);

    /* FUNC: WorldRenderer::nextZIndex @ 0x10007E39C */
    int getNextZIndex() const;

    /* FUNC: WorldRenderer::isBlockRendered: @ 0x100081B63 */
    bool isBlockInViewport(BaseBlock* block) const;

    /* FUNC: WorldRenderer::queueBlockForRendering: @ 0x100081C10 */
    void queueBlockForRendering(BaseBlock* block);

    /* FUNC: WorldRenderer::hasRenderedAllPlacedBlocks @ 0x100081DAD */
    bool hasRenderedAllPlacedBlocks() const;

    /* FUNC: WorldRenderer::addEntity:name:details: @ 0x1000825E0 */
    Entity* addEntity(int32_t code, const std::string& name, const ax::ValueMap& details);

    /* FUNC: WorldRenderer::emote:color:quick:atPosition: @ 0x1000832B7 */
    ax::Label* emote(const std::string& text, const ax::Point& position, const ax::Color3B& color, bool quick = false);

    /* FUNC: WorldRenderer::generateEffect:quantity:atX:y: @ 0x1000834BF */
    void generateEffect(const std::string& name, ssize_t quantity, const ax::Point& position);

    /* FUNC: WorldRenderer::generateMiningCracks:forLayer:duration: @ 0x100084065 */
    ax::Action* generateMiningCracks(BaseBlock* block, BlockLayer layer, float duration);

    /* FUNC: WorldRenderer::generateMiningDebris:ineffectual: @ 0x100084201 */
    void generateMiningDebris(BaseBlock* block, BlockLayer layer, bool ineffectual);

    /* FUNC: WorldRenderer::generateBlockDebris:ineffectual:count: @ 0x1000842AA */
    void generateBlockDebris(BaseBlock* block, BlockLayer layer, bool ineffectual, ssize_t count);
    
    Debris* emitParticle(const std::string& name, BaseBlock* block);
    Debris* emitParticle(const std::string& name, const ax::Point& point);
    Debris* emitParticle(const std::string& name, const ax::Point& point, float frequency);

    /* FUNC: WorldRenderer::emitParticle:fromBlock: @ 0x100084876 */
    Debris* emitParticle(Emitter* emitter, BaseBlock* block);

    /* FUNC: WorldRenderer::emitParticle:fromPoint: @ 0x10008497E */
    Debris* emitParticle(Emitter* emitter, const ax::Point& point);

    /* FUNC: WorldRenderer::emitParticle:fromPoint:frequency: @ 0x1000849D8 */
    Debris* emitParticle(Emitter* emitter, const ax::Point& point, float frequency);

    /* FUNC: WorldRenderer::recycleDebris: @ 0x100084D39 */
    void recycleDebris(Debris* debris);

    /* FUNC: WorldRenderer::emitItemAnimation:fromPoint: @ 0x100084BDF */
    void emitItemAnimation(Item* item, const ax::Point& position);

    /* FUNC: WorldRenderer::waveYPosition: @ 0x100080391 */
    float getWaveYPosition(int index) const;

    /* FUNC: WorldRenderer::setWorldScale: @ 0x100082B33 */
    void setWorldScale(float scale) { _worldScale = scale; }

    /* FUNC: WorldRenderer::worldScale @ 0x100086DD9 */
    float getWorldScale() const { return _worldScale; }

    /* FUNC: WorldRenderer::nodePointForScreenPoint: @ 0x1000830CB */
    ax::Point getNodePointForScreenPoint(const ax::Point& point) const;

    /* FUNC: WorldRenderer::screenPointForNodePoint: @ 0x1000830E8 */
    ax::Point getScreenPointForNodePoint(const ax::Point& point) const;

    /* FUNC: WorldLayerRenderer::baseAccentsNode @ 0x100086E4D */
    WorldLayerRenderer* getBaseAccentsNode() const { return _baseAccentsNode; }

    /* FUNC: WorldRenderer::backAccentsNode @ 0x100086E5E */
    WorldLayerRenderer* getBackAccentsNode() const { return _backAccentsNode; }

    /* FUNC: WorldRenderer::frontAccentsNode @ 0x100086E6F */
    WorldLayerRenderer* getFronterAccentsNode() const { return _fronterAccentsNode; }

    /* FUNC: WorldRenderer::signsNode @ 0x100086E80 */
    WorldLayerRenderer* getSignsNode() const { return _signsNode; }

    /* FUNC: WorldRenderer::animatedCharactersNode @ 0x100086EA2 */
    ax::Node* getAnimatedCharactersNode() const { return _animatedCharactersNode; }

    /* FUNC: WorldRenderer::effectsNode @ 0x100086EE6 */
    ax::SpriteBatchNode* getEffectsNode() const { return _effectsNode; }

    /* FUNC: WorldRenderer::guiNode @ 0x100086EF7 */
    ax::Node* getGuiNode() const { return _guiNode; }

    /* FUNC: WorldRenderer::physicsDebugNode @ 0x100086F4C */
    ax::Node* getPhysicsDebugNode() const { return _physicsDebugNode; }

    /* FUNC: WorldRenderer::visibleRect @ 0x10008704E */
    const ax::Rect& getVisibleRect() const { return _visibleRect; }

    /* FUNC: WorldRenderer::wholenessCornerMasks @ 0x100086F19 */
    const CornerMasks& getWholenessCornerMasks() const { return _wholenessCornerMasks; }

    /* FUNC: WorldRenderer::continuityCornerMasks @ 0x100086F2A */
    const CornerMasks& getContinuityCornerMasks() const { return _continuityCornerMasks; }

    /* FUNC: WorldRenderer::sky @ 0x100086D95 */
    SkyRenderer* getSky() const { return _sky; }

    /* FUNC: WorldRenderer::lightMapper @ 0x100086F8B */
    Lightmapper* getLightmapper() const { return _lightmapper; }

private:
    inline static WorldRenderer* sMain;  // 0x10032EAF8

    WorldZone* _zone;                             // WorldRenderer::zone @ 0x100311DE8
    ax::Node* _background;                        // WorldRenderer::background @ 0x100311E30
    ax::Node* _foreground;                        // WorldRenderer::foreground @ 0x100311E48
    CavernRenderer* _cavern;                      // WorldRenderer::cavern @ 0x100311E38
    SkyRenderer* _sky;                            // WorldRenderer::sky @ 0x100311E40
    Lightmapper* _lightmapper;                    // WorldRenderer::lightmapper @ 0x100311F18
    WorldLayerRenderer* _baseBiomeBlocksNode;     // WorldRenderer::baseBiomeBlocksNode @ 0x100311E50
    WorldLayerRenderer* _baseBlocksNode;          // WorldRenderer::baseBlocksNode @ 0x100311E58
    WorldLayerRenderer* _baseAccentsNode;         // WorldRenderer::baseAccentsNode @ 0x100311E60
    WorldLayerRenderer* _backBiomeBlocksNode;     // WorldRenderer::backBiomeBlocksNode @ 0x100311E68
    WorldLayerRenderer* _backBlocksNode;          // WorldRenderer::backBlocksNode @ 0x100311E70
    WorldLayerRenderer* _backAccentsNode;         // WorldRenderer::backAccentsNode @ 0x100311E78
    WorldLayerRenderer* _frontBiomeBlocksNode;    // WorldRenderer::frontBiomeBlocksNode @ 0x100311E88
    WorldLayerRenderer* _frontBlocksNode;         // WorldRenderer::frontBlocksNode @ 0x100311E80
    WorldLayerRenderer* _signsNode;               // WorldRenderer::signsNode @ 0x100311E90
    WorldLayerRenderer* _frontQualityBlocksNode;  // WorldRenderer::frontQualityBlocksNode @ 0x100311E98
    WorldLayerRenderer* _liquidBlocksNode;        // WorldRenderer::liquidBlocksNode @ 0x100311EC8
    WorldLayerRenderer* _fronterBiomeBlocksNode;  // WorldRenderer::fronterBiomeBlocksNode @ 0x100311ED0
    WorldLayerRenderer* _fronterBlocksNode;       // WorldRenderer::fronterBlocksNode @ 0x100311ED8
    WorldLayerRenderer* _fronterAccentsNode;      // WorldRenderer::frontAccentsNode @ 0x100311EE0
    ax::SpriteBatchNode* _entitiesNode;           // WorldRenderer::entitiesNode @ 0100311EA0
    ax::Node* _animatedEntitiesNode;              // WorldRenderer::animatedEntitiesNode @ 0x100311EA8
    ax::Node* _animatedCharactersNode;            // WorldRenderer::animatedCharactersNode @ 0x100311EB8
    ax::Node* _animatedGhostlyEntitiesNode;       // WorldRenderer::animatedGhostlyEntitiesNode @ 0x100311EE8
    ax::SpriteBatchNode* _effectsNode;            // WorldRenderer::effectsNode @ 0x100311EF0
    ax::Node* _textNode;                          // WorldRenderer::textNode @ 0x100311EF8
    ax::Node* _guiNode;                           // WorldRenderer::guiNode @ 0x100311F00
    ax::Node* _glowNode;                          // WorldRenderer::glowNode @ 0x100311F08
    ax::Node* _vectorLayer;                       // WorldRenderer::vectorLayer @ 0x100311F10
    ax::Node* _physicsDebugNode;                  // WorldRenderer::physicsDebugNode @ 0x100311F20
    ax::Texture2D* _waveTexture;                  // WorldRenderer::waveTexture @ 0x100311F68
    ax::SpriteBatchNode* _wavesNode;              // WorldRenderer::wavesNode @ 0x100311F70
    ax::Vector<BaseBlock*> _renderQueue;          // WorldRenderer::renderQueue @ 0x100311DF8
    ax::Rect _visibleRect;                        // WorldRenderer::visibleRect @ 0x100311FA0
    ax::Rect _lastArrangeRect;                    // WorldRenderer::lastArrangeRect @ 0x100311FF8
    ax::Rect _blockRect;                          // WorldRenderer::blockRect @ 0x100312008
    float _worldScale;                            // WorldRenderer::worldScale @ 0x100311E20
    ax::Animation* _miningCracksAnimation;        // WorldRenderer::miningCracksAnimation @ 0x100311F30
    CornerMasks _wholenessCornerMasks;            // WorldRenderer::wholenessCornerMasks @ 0x100311F38
    CornerMasks _continuityCornerMasks;           // WorldRenderer::continuityCornerMasks @ 0x100311F40
    Debris** _debrisPool;                         // WorldRenderer::debrisPool @ 0x100311F78
    double _nextDebrisAt;                         // WorldRenderer::nextDebris @ 0x100311DF0
    double _nextFX;                               // WorldRenderer::nextFX @ 0x100311F90
    size_t _fxFrame;                              // WorldRenderer::fxFrame @ 0x100311F50
    double _nextLiquidCycle;                      // WorldRenderer::nextLiquidCycle @ 0x100311F98
    float _earthquake;                            // WorldRenderer::earthquake @ 0x100311FA8
    ax::Point _earthquakeEpicenter;               // WorldRenderer::earthquakeEpicenter @ 0x100311FB0
    float _explosion;                             // WorldRenderer::explosion @ 0x100311FB8
    size_t _liquidFrame;                          // 0x100320BC0
    bool _initialArrange;
    ssize_t _freeDebrisIndex;
    ax::Point _cameraPosition;
};

}  // namespace opendw

#endif  // __WORLD_RENDERER_H__
