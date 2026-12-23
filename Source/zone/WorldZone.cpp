#include "WorldZone.h"

#include "base/DamageType.h"
#include "base/GameConfig.h"
#include "base/Item.h"
#include "base/MutableEmitter.h"
#include "base/Player.h"
#include "entity/Entity.h"
#include "entity/EntityAnimatedAvatar.h"
#include "event/EventNames.h"
#include "graphics/Debris.h"
#include "graphics/SceneRenderer.h"
#include "graphics/WorldRenderer.h"
#include "input/InputManager.h"
#include "network/tcp/MessageIdent.h"
#include "physics/ChipmunkShape.h"
#include "physics/ChipmunkSpace.h"
#include "physics/Physical.h"
#include "util/ArrayUtil.h"
#include "util/ColorUtil.h"
#include "util/MapUtil.h"
#include "util/MathUtil.h"
#include "util/StringUtil.h"
#include "zone/BaseBlock.h"
#include "zone/MetaBlock.h"
#include "zone/WorldChunk.h"
#include "AudioManager.h"
#include "CommonDefs.h"
#include "GameManager.h"

#define CHUNK_PREALLOC_COUNT   60
#define WEATHER_STATUS_LENGTH  6
#define CHUNK_REQUEST_INTERVAL 0.5
#define BLOCKS_IGNORE_INTERVAL 0.666
#define RAIN_EMITTER_INTERVAL  1.0 / 60.0
#define MAX_CHUNK_PENDING_TIME 10.0
#define MAX_BLOCK_PHYSICS_TIME 0.005

USING_NS_AX;

namespace opendw
{

WorldZone* WorldZone::createWithGame(GameManager* game)
{
    CREATE_INIT(WorldZone, initWithGame, game);
}

bool WorldZone::initWithGame(GameManager* game)
{
    if (!Node::init())
    {
        return false;
    }

    _game   = game;
    _player = Player::getMain();
    _state  = State::INACTIVE;
    _inactiveChunks.reserve(CHUNK_PREALLOC_COUNT);
    sMain = this;
    return true;
}

void WorldZone::setup()
{
    AXLOGI("[WorldZone] Setting up zone");
    _sceneRenderer = SceneRenderer::createWithZone(this);
    _worldRenderer = _sceneRenderer->getWorldRenderer();
    addChild(_sceneRenderer);
}

void WorldZone::configure(const ValueMap& data)
{
    _receivedInitialStatus = false;

    auto config      = _game->getConfig();
    _documentId      = map_util::getString(data, "id");
    _name            = map_util::getString(data, "name", "Unknown Zone");
    _biome           = map_util::getString(data, "biome", "plain");
    _biomeType       = getBiomeForName(_biome);
    _biomeConfig     = config->getBiomeConfig(_biome);
    _member          = map_util::getBool(data, "member");
    _bookmarked      = map_util::getBool(data, "bookmarked");
    _protected       = map_util::getBool(data, "protected");
    _protectedReason = map_util::getString(data, "protected_reason");
    _seed            = map_util::getUInt64(data, "seed", getDefaultSeed());

    // NOTE: originally done further down at 0x100040482
    config->loadBiome(_biome);
    _worldRenderer->loadBiome(_biome);
    auto precipitation = map_util::getString(_biomeConfig, "precipitation");
    _rainAcidic        = precipitation == "rain";

    if (auto emitter = config->getEmitterForName(precipitation))
    {
        _rainEmitter = MutableEmitter::createWithEmitter(emitter);
        AX_SAFE_RETAIN(_rainEmitter);
    }

    // Configure dimensions
    auto& size      = map_util::getArray(data, "size");
    auto& chunkSize = map_util::getArray(data, "chunk_size");
    _blocksWidth    = size[0].asInt();
    _blocksHeight   = size[1].asInt();
    _blockCount     = _blocksWidth * _blocksHeight;
    _chunkWidth     = chunkSize[0].asInt();
    _chunkHeight    = chunkSize[1].asInt();
    AX_ASSERT(_blocksWidth % _chunkWidth == 0 && _blocksHeight % _chunkHeight == 0);
    _chunkSize   = _chunkWidth * _chunkHeight;
    _chunkCount  = _blockCount / _chunkSize;
    _chunkCountX = _blocksWidth / _chunkWidth;
    _chunkCountY = _blocksHeight / _chunkHeight;
    AXLOGI("[WorldZone] Block instance size: {}", sizeof(BaseBlock));
    AXLOGI("[WorldZone] Chunk instance size: {} ({} with {} blocks)", sizeof(WorldChunk),
           _chunkSize * sizeof(BaseBlock), _chunkSize);

    // Configure surface
    auto& surface = map_util::getArray(data, "surface");
    AX_ASSERT(surface.size() == _blocksWidth);
    AX_SAFE_DELETE_ARRAY(_surface);
    _surface       = new int16_t[_blocksWidth];
    _surfaceTop    = _blocksHeight;
    _surfaceBottom = 0;

    for (int16_t i = 0; i < _blocksWidth; i++)
    {
        auto y         = static_cast<int16_t>(surface[i].asInt());
        _surface[i]    = y;
        _surfaceTop    = MIN(_surfaceTop, y);
        _surfaceBottom = MAX(_surfaceBottom, y);
    }

    AX_SAFE_DELETE_ARRAY(_sunlight);
    _sunlight = new int16_t[_blocksWidth];

    // Configure chunks explored
    auto& chunksExplored = map_util::getArray(data, "chunks_explored");
    _chunksExploredCount = map_util::getInt32(data, "chunks_explored_count");
    AX_ASSERT(chunksExplored.size() == _chunkCount);
    AX_SAFE_DELETE_ARRAY(_chunksExplored);
    _chunksExplored = new bool[_chunkCount];

    for (int16_t i = 0; i < _chunkCount; i++)
    {
        _chunksExplored[i] = chunksExplored[i].asBool();
    }

    // Preallocate a bunch of chunks if none are allocated at the moment
    if (WorldChunk::getChunksAllocated() == 0)
    {
        for (size_t i = 0; i < CHUNK_PREALLOC_COUNT; i++)
        {
            auto chunk = WorldChunk::createWithZone(this, 0, 0, _chunkSize);
            _inactiveChunks.pushBack(chunk);
        }

        AXLOGI("[WorldZone] Preallocated {} chunks", CHUNK_PREALLOC_COUNT);
    }

    // 0x1000400E9: Configure depth graphics
    _depthGraphics.clear();
    auto& depthConfig = map_util::getMap(data, "depth");

    for (auto& source : depthConfig)
    {
        auto& key   = source.first;
        auto& array = source.second.asValueVector();
        std::vector<std::pair<double, SpriteFrame*>> frames;

        for (auto& target : array)
        {
            auto& array = target.asValueVector();
            auto depth  = array[0].asDouble();
            auto frame  = SpriteFrameCache::getInstance()->findFrame(array[1].asStringRef());
            frames.push_back({depth, frame});
        }

        _depthGraphics[key] = frames;
    }

    // 0x100040554: Configure physics space
    AX_SAFE_RELEASE(_space);
    _space = ChipmunkSpace::create();
    _space->retain();
    auto gravity = _biomeType == Biome::SPACE ? 8.0F : 15.0F;
    _space->setGravity(Vec2(0.0F, -gravity) * BLOCK_SIZE);
    Physical::setSpace(_space);
    _fixedTimeStep = 0.011111111F;
    _space->addBounds(Rect(Point(0.0F, _blocksHeight * -BLOCK_SIZE), Size(_blocksWidth, _blocksHeight) * BLOCK_SIZE),
                      0.0F, 0.0F, 0.0F, CP_SHAPE_FILTER_ALL, NULL);

    // 0x100040D78: Add collision handlers
    // FIXME: It would be nicer if we didn't have to cast collision type
    auto playerType = static_cast<cpCollisionType>(CollisionType::PLAYER);
    auto debrisType = static_cast<cpCollisionType>(CollisionType::DEBRIS);
    _space->addCollisionHandler(playerType, NULL, AX_CALLBACK_2(WorldZone::beginAvatarCollision, this), nullptr,
                                AX_CALLBACK_2(WorldZone::postSolveAvatarCollision, this),
                                AX_CALLBACK_2(WorldZone::separateAvatarCollision, this));
    _space->addCollisionHandler(debrisType, NULL, nullptr, nullptr,
                                AX_CALLBACK_2(WorldZone::postSolveDebrisCollision, this), nullptr);
}

void WorldZone::update(float deltaTime)
{
    Node::update(deltaTime);

    // Don't update if we're teleporting to another zone
    if (_player->isZoneTeleporting())
    {
        return;
    }

    // 0x1000415CF: Update day percent
    _dayPercent = _dayTime >= 0.5F ? 1.0F - (_dayTime - 0.5F) * 2.0F : _dayTime * 2.0F;

    // 0x1000416F9: Create a list of on-screen chunks that need to be requested
    // TODO: can probably be optimized by just incrementing by chunk size
    std::unordered_set<int32_t> chunksToRequest;
    Point clampMax(_blocksWidth - 1, _blocksHeight - 1);
    auto upperLeft  = getUpperLeftScreenBlockPoint().getClampPoint(Point::ZERO, clampMax);
    auto lowerRight = getLowerRightScreenBlockPoint().getClampPoint(Point::ZERO, clampMax);

    for (int16_t y = upperLeft.y; y <= lowerRight.y; y++)
    {
        for (int16_t x = upperLeft.x; x <= lowerRight.x; x++)
        {
            // 0x10004181F: tests for getBlockAt(x, y);
            auto chunkX     = x / _chunkWidth;
            auto chunkY     = y / _chunkHeight;
            auto chunkIndex = chunkY * _chunkCountX + chunkX;

            if (_chunks.find(chunkIndex) == _chunks.end())
            {
                chunksToRequest.insert(chunkIndex);
            }
        }
    }

    // 0x100041943: If there are no on-screen chunks to request, try requesting surrounding chunks instead
    if (chunksToRequest.empty())
    {
        if (!_justWaitedForBlocks)
        {
            bool teleporting = false;  // TODO

            if (!teleporting || _pendingChunks.empty())
            {
                if (teleporting && !_worldRenderer->hasRenderedAllPlacedBlocks())
                {
                    waitForBlocks();
                }
                else
                {
                    // TODO: doesn't match original implementation
                    for (int16_t y = upperLeft.y - 20.0F; y <= lowerRight.y + 20.0F; y += _chunkWidth)
                    {
                        for (int16_t x = upperLeft.x - 20.0F; x <= lowerRight.x + 20.0F; x += _chunkHeight)
                        {
                            if (x < 0 || x >= _blocksWidth || y < 0 || y >= _blocksHeight)
                            {
                                continue;
                            }

                            auto chunkX     = x / _chunkWidth;
                            auto chunkY     = y / _chunkHeight;
                            auto chunkIndex = chunkY * _chunkCountX + chunkX;

                            if (_chunks.find(chunkIndex) == _chunks.end())
                            {
                                chunksToRequest.insert(chunkIndex);
                            }
                        }
                    }
                }
            }
        }
        else
        {
            _doneWaitingForBlocksAt = utils::gettime();
            _justWaitedForBlocks    = false;
            _paused                 = false;  // TODO
        }
    }
    else
    {
        waitForBlocks();
        _justWaitedForBlocks = true;
    }

    // 0x100041E6D: Request chunks from the server if necessary
    if (!chunksToRequest.empty() && utils::gettime() >= _lastBlocksRequestAt + CHUNK_REQUEST_INTERVAL)
    {
        // Delete pending chunks that are taking too long
        std::vector<int32_t> expiredChunks;

        for (auto it = _pendingChunks.begin(); it != _pendingChunks.end();)
        {
            if (utils::gettime() >= (*it).second + MAX_CHUNK_PENDING_TIME)
            {
                expiredChunks.push_back((*it).first);
                it = _pendingChunks.erase(it);
            }
            else
            {
                it++;
            }
        }

        if (!expiredChunks.empty())
        {
            AXLOGW("[WorldZone] Giving up on waiting for pending chunks {}", string_util::join(expiredChunks));
        }

        // Create final request list and append to pending chunks
        std::vector<int32_t> chunksToSend;

        for (auto chunk : chunksToRequest)
        {
            if (!_pendingChunks.contains(chunk))
            {
                chunksToSend.push_back(chunk);
                _pendingChunks[chunk] = utils::gettime();
            }
        }

        // Finally, send the blocks request
        if (!chunksToSend.empty())
        {
            AXLOGD("[WorldZone] Requesting chunks for [{}]", string_util::join(chunksToSend));
            _game->sendMessage(MessageIdent::BLOCKS, array_util::arrayOf(array_util::convert(chunksToSend)));
            _lastBlocksRequestAt = utils::gettime();
        }
    }

    // TODO: implement pause
    if (_paused)
    {
        return;
    }

    // 0x100042281: Send block ignore request
    if (!_cleanedChunks.empty() && utils::gettime() >= _lastBlocksIgnoreAt + BLOCKS_IGNORE_INTERVAL)
    {
        AXLOGD("[WorldZone] Ignoring chunks [{}]", string_util::join(_cleanedChunks));
        _game->sendMessage(MessageIdent::BLOCKS_IGNORE, array_util::arrayOf(array_util::convert(_cleanedChunks)));
        _cleanedChunks.clear();
        _lastBlocksIgnoreAt = utils::gettime();
    }

    // 0x10004232E: Process block physics queue
    if (!_physicsBlockQueue.empty())
    {
        auto startTime = utils::gettime();

        while (!_physicsBlockQueue.empty())
        {
            // NOTE: Redundant pause check?
            if (!_paused && utils::gettime() >= startTime + MAX_BLOCK_PHYSICS_TIME)
            {
                break;
            }

            auto block = _physicsBlockQueue.back();
            block->processPhysical();
            _physicsBlockQueue.popBack();
        }
    }
    
    // 0x100042896: Find closest field damage block
    // BUGFIX: Do this *before* updating subcomponents because _fieldDamageBlock might be deleted
    _fieldDamageBlock    = nullptr;
    auto playerPosition  = _player->getBlockPosition();
    auto nearestDistance = 0.0F;

    for (auto& entry : _fieldMetaBlocks)
    {
        auto block = entry.second;
        auto x     = block->getX();
        auto y     = block->getY();
        auto item  = block->getItem();

        if (item->getFieldDamageType() != DamageType::NONE)
        {
            auto distance = math_util::getDistance(x, y, playerPosition.x, playerPosition.y);

            if (!_fieldDamageBlock || distance < nearestDistance)
            {
                _fieldDamageBlock = block;
                nearestDistance   = distance;
            }
        }
    }

    // 0x10004269E: Update entities
    for (auto& entry : _entities)
    {
        entry.second->update(deltaTime);
    }

    _sceneRenderer->hideSpinner();
    _game->hideSnapshotSpinner();
    _game->getInputManager()->checkInput(deltaTime);
    _player->update(deltaTime);
    _sceneRenderer->update(deltaTime);

    // 0x10004257C: Update physics space
    auto fixedTime = sFixedTime + deltaTime;

    while (fixedTime >= _fixedTimeStep)
    {
        _space->update(_fixedTimeStep);
        _player->stopIfHorizontalOverlap();
        fixedTime -= _fixedTimeStep;
    }

    sFixedTime = fixedTime;

    // 0x100042714: Update timed status
    if (_timedStatus.size() >= WEATHER_STATUS_LENGTH)
    {
        updateTimedStatus(deltaTime);
        _receivedInitialStatus = true;
    }

    // 0x100042D1E: Spawn rain particles if it is raining
    if (_rainEmitter && _precipitation > 0.05F && utils::gettime() >= _nextRainAt)
    {
        auto frequency = math_util::lerp(0.05F, _rainAcidic ? 10.0F : 5.0F, _precipitation);
        _rainEmitter->setFrequency(frequency);

        // Update rain color if it's affected by acidity
        if (_rainAcidic)
        {
            auto velocity = math_util::lerp(600.0F, 1100.0F, _precipitation);
            _rainEmitter->setVelocityBase(velocity);
            auto green = math_util::lerp(30.0F, 120.0F, _acidity);
            auto blue  = math_util::lerp(120.0F, 30.0F, _acidity);
            auto color =
                color_util::rgbaToColor(((int)green & 0xFF) * 0x10000 + 0x140000DC + ((int)blue & 0xFF) * 0x100);
            _rainEmitter->setColorBase(color);

            if (auto emitter = _rainEmitter->getCollisionEmitter())
            {
                emitter->setColorBase(color);
            }
        }

        auto scalar      = 1.0F / _worldRenderer->getWorldScale();
        auto count       = math_util::lerp(1.0F, _rainAcidic ? 4.0F : 1.0F, _precipitation) * scalar;
        auto playerSpeed = _player->getPhysical()->getVelocity() / BLOCK_SIZE;

        // Emit some rain particles near the player
        for (auto i = 0; i < count; i++)
        {
            auto x = random(upperLeft.x + playerSpeed.x, lowerRight.x + playerSpeed.x);
            auto y = random(upperLeft.y + clampf(playerSpeed.y, -15.0F, 0.0F), upperLeft.y);
            y      = clampf(y - 1.0F, 0.0F, _blocksHeight - 1);

            if (auto block = getBlockAt((uint16_t)x, (uint16_t)y))
            {
                if (block->getY() < getSunlightAt(block->getX()))
                {
                    if (auto particle = _worldRenderer->emitParticle(_rainEmitter, block))
                    {
                        // Magic number 960 = approximate visible height at 1.0 zoom + 80
                        auto life = 1.0F / -particle->getPhysical()->getVelocity().y * 960.0F * scalar;
                        particle->setCurrentLife(life);
                        particle->setKillOnCollide(true);
                    }
                }
            }
        }

        _nextRainAt = utils::gettime() + RAIN_EMITTER_INTERVAL;
    }

    // 0x100043178: Update ambient noise
    // TODO: ambient noise setting
    auto wind = math_util::lerp(1.0F, 0.3F, _precipitation);
    wind      = math_util::lerp(0.0F, wind, _skyCoverage * 3.0F);
    AudioManager::getInstance()->setAutoLoopLayer("wind", wind, 1.0F);
    auto rain = 0.0F;

    if (_precipitation > 0.05F && _rainAcidic)
    {
        rain = math_util::lerp(0.0F, 0.75F, _precipitation * 2.0F);
        rain = math_util::lerp(0.0F, rain, _skyCoverage * 3.0F);
    }

    AudioManager::getInstance()->setAutoLoopLayer("rain", _precipitation, rain);

    if (utils::gettime() > _nextAmbientSoundAt)
    {
        auto path    = std::format("sound.{}", _skyCoverage > 0.1 ? "aboveground" : "underground");
        auto& sounds = map_util::getMap(_biomeConfig, path);

        if (!sounds.empty())
        {
            auto sound    = map_util::getRandomKeyWeighted(sounds);
            auto x        = random(-25.0F, 25.0F);
            auto y        = random(-25.0F, 25.0F);
            auto position = _player->getPosition() + Vec2(x, y) * BLOCK_SIZE;
            auto pitch    = random(0.8F, 1.2F);
            AudioManager::getInstance()->playSfx(sound, position, pitch, 0.85F);
        }

        _nextAmbientSoundAt = utils::gettime() + random(5.0, 10.0);
    }
}

void WorldZone::updateTimedStatus(float deltaTime)
{
    auto dayTime       = _timedStatus[0].asFloat() / 10000.0F;
    auto precipitation = _timedStatus[4].asFloat() / 10000.0F;
    auto acidity       = _timedStatus[5].asFloat() / 10000.0F;
    auto cloudCover    = _timedStatus[3].asFloat() / 10000.0F;
    auto smoothTime    = _receivedInitialStatus ? 10.0F : 0.0F;

    if (dayTime < _dayTime)
    {
        _dayTime = dayTime;
    }
    else
    {
        MathUtil::smooth(&_dayTime, dayTime, deltaTime, smoothTime);
    }

    MathUtil::smooth(&_precipitation, precipitation, deltaTime, smoothTime);
    MathUtil::smooth(&_acidity, acidity, deltaTime, smoothTime);
    MathUtil::smooth(&_cloudCover, cloudCover, deltaTime, smoothTime);
}

static bool compareValueInt(const Value& a, const Value& b)
{
    return b.asUint() > a.asUint();
}

void WorldZone::updateStatus(const ValueMap& status)
{
    for (auto& entry : status)
    {
        auto& key   = entry.first;
        auto& value = entry.second;

        if (key == "w")
        {
            if (value.getType() == Value::Type::VECTOR)
            {
                _timedStatus = value.asValueVector();
            }
        }
        else if (key == "machines")
        {
            if (value.getType() == Value::Type::MAP)
            {
                _machinePartsDiscovered = value.asValueMap();

                // Sort item codes
                for (auto& entry : _machinePartsDiscovered)
                {
                    auto& codes = entry.second.asValueVector();
                    std::sort(codes.begin(), codes.end(), compareValueInt);
                }
            }
        }
    }
}

void WorldZone::enter()
{
    AXLOGI("[WorldZone] Entering zone!");
    _player->setActiveHotbarSlot(0);
    _sceneRenderer->ready();
    begin();
}

void WorldZone::begin()
{
    AXLOGI("[WorldZone] Beginning zone!");
    _state = State::ACTIVE;
    _sceneRenderer->setVisible(true);
    _nextAmbientSoundAt = utils::gettime() + random(5.0, 10.0);
    _player->begin();
    AudioManager::getInstance()->fadeOutMusic();  // Fade out menu music
    schedule(AX_CALLBACK_0(WorldZone::cleanupChunks, this), 0.033F, "cleanupChunks");
}

void WorldZone::waitForBlocks()
{
    _paused = true;
    _sceneRenderer->showSpinner();
}

void WorldZone::cleanupChunks()
{
    // TODO: static worlds are apparently not cleaned up
    if (_state != State::ACTIVE)
    {
        return;
    }

    auto start   = utils::gettime();
    auto cleaned = 0;

    for (auto it = _activeChunks.begin(); it != _activeChunks.end();)
    {
        auto chunk = *it;

        // Don't try to recycle chunk if it has been active for less than 5 seconds
        if (start <= chunk->getBeganAt() + 5.0F)
        {
            it++;
            continue;
        }

        auto centerX  = (float)chunk->getBlockX() + _chunkWidth * 0.5F;
        auto centerY  = (float)chunk->getBlockY() + _chunkHeight * 0.5F;
        auto position = _player->getBlockPosition();
        auto distance = hypotf(position.x - centerX, position.y - centerY);

        // TODO: this distance check might clean up chunks on screen if zoomed out far enough!
        if (distance <= _chunkWidth * 5)
        {
            it++;
            continue;
        }

        auto index = chunk->getIndex();
        chunk->recycle();
        _chunks.erase(index);
        _inactiveChunks.pushBack(chunk);
        it = _activeChunks.erase(it);
        _cleanedChunks.push_back(index);
        cleaned++;

        if (cleaned >= 2)
        {
            break;
        }
    }
}

void WorldZone::removePendingChunk(int16_t x, int16_t y)
{
    auto chunkX = x / _chunkWidth;
    auto chunkY = y / _chunkHeight;
    _pendingChunks.erase(chunkY * _chunkCountX + chunkX);
}

void WorldZone::updateSunlight(int16_t x, int16_t depth)
{
    if (_sunlight && x >= 0 && x < _blocksWidth)
    {
        _sunlight[x] = depth;
    }
}

int16_t WorldZone::getSunlightAt(int16_t x) const
{
    return _sunlight && x >= 0 && x < _blocksWidth ? _sunlight[x] : -1;
}

int16_t WorldZone::getSurfaceAt(int16_t x) const
{
    return _surface && x >= 0 && x < _blocksWidth ? _surface[x] : -1;
}

void WorldZone::setChunkExplored(int32_t index, bool value)
{
    if (index >= 0 && index < _chunkCount && _chunksExplored[index] != value)
    {
        _chunksExplored[index] = value;
        _chunksExploredCount += value ? 1 : -1;

        if (value)
        {
            // TODO: use struct to pass data & support both states
            _game->getEventDispatcher()->dispatchCustomEvent(events::kChunkExplored, &index);
        }
    }
}

bool WorldZone::isChunkExplored(int32_t index) const
{
    return index >= 0 && index < _chunkCount ? _chunksExplored[index] : false;
}

void WorldZone::toggleBookmark()
{
    _bookmarked = !_bookmarked;
    _game->sendMessage(MessageIdent::BOOKMARK, "zone", _documentId, _bookmarked);
}

Entity* WorldZone::registerEntity(int32_t id, int32_t code, const std::string& name, const ValueMap& details)
{
    // 0x10004775A: Update entity if it already exists
    auto entity = getEntityById(id);

    if (entity)
    {
        entity->setName(name);
        entity->change(details);
        return entity;
    }

    // 0x1000477DE: Handle targeting
    auto parent = getEntityById(map_util::getInt32(details, "<", -1));

    if (parent && parent->isBlock())
    {
        auto target = getEntityById(map_util::getInt32(details, ">", -1));

        if (target)
        {
            auto rotation = -MATH_RAD_TO_DEG(atan2f(target->getPositionY() - parent->getPositionY(),
                                   target->getPositionX() - parent->getPositionX()));
            parent->setRealRotation(rotation);
        }
    }

    // 0x100047A7F: Create entity
    entity = _worldRenderer->addEntity(code, name, details);

    if (!entity)
    {
        return nullptr;
    }

    entity->setEntityId(id);

    if (code == 0)
    {
        auto peer = static_cast<EntityAnimatedAvatar*>(entity);
        _peers.insert(id, peer);
        _eventDispatcher->dispatchCustomEvent(events::kPlayerEntered, &peer);

        if (_state == State::ACTIVE)
        {
            Value alert(std::format("{} entered", peer->getEntityName()));
            _eventDispatcher->dispatchCustomEvent(events::kPlayerAlert, &alert);
        }
    }

    if (!entity->isClientDirected())
    {
        _entities.insert(id, entity);
    }

    // TODO: something with slot
    // TODO: burst

    _space->add(entity->getPhysical());
    return entity;
}

void WorldZone::removeEntity(int32_t id, bool violent)
{
    // TODO: finish
    auto it = _entities.find(id);

    if (it == _entities.end())
    {
        return;
    }

    auto entity = (*it).second;

    if (violent)
    {
        entity->animateViolentDeath();
    }

    _entities.erase(it);

    if (entity->isAvatar())
    {
        auto peer = static_cast<EntityAnimatedAvatar*>(entity);
        _peers.erase(id);
        _eventDispatcher->dispatchCustomEvent(events::kPlayerExited, &peer);
        Value alert(std::format("{} left", peer->getEntityName()));
        _eventDispatcher->dispatchCustomEvent(events::kPlayerAlert, &alert);
    }

    _space->remove(entity->getPhysical());

    // IMPORTANT: Do last to keep refcount
    entity->removeFromParent();  // Removes it from its respective WorldRenderer entity node
}

Entity* WorldZone::getEntityById(int32_t id)
{
    auto it = _entities.find(id);
    return it == _entities.end() ? nullptr : (*it).second;
}

void WorldZone::leave()
{
    if (_state != State::ACTIVE)
    {
        return;
    }

    AXLOGI("[WorldZone] Leaving zone!");
    _state = State::LEAVING;
    unscheduleAllCallbacks();
    _sceneRenderer->clear();
    _sceneRenderer->setVisible(false);
    AX_SAFE_RELEASE_NULL(_rainEmitter);

    // 0x10004988A: Recycle all active chunks
    for (auto chunk : _activeChunks)
    {
        chunk->recycle();
    }

    // 0x1000498F0: Clear containers
    _inactiveChunks.clear();
    _activeChunks.clear();
    _pendingChunks.clear();
    _chunks.clear();
    _metaBlocks.clear();
    _fieldMetaBlocks.clear();
    _fieldDisplayMetaBlocks.clear();
    AX_SAFE_DELETE_ARRAY(_surface);
    AX_SAFE_DELETE_ARRAY(_chunksExplored);
    AX_SAFE_DELETE_ARRAY(_sunlight);
    _entities.clear();
    _peers.clear();
    _physicsBlockQueue.clear();

    // 0x100049A02: Release physics space
    Physical::setSpace(nullptr);
    AX_SAFE_RELEASE_NULL(_space);
}

BaseBlock* WorldZone::getBlockAt(int16_t x, int16_t y, bool allowChunkAlloc)
{
    // Check world bounds
    if (x < 0 || x >= _blocksWidth || y < 0 || y >= _blocksHeight)
    {
        return nullptr;
    }

    auto chunkX     = x / _chunkWidth;
    auto chunkY     = y / _chunkHeight;
    auto chunkIndex = chunkY * _chunkCountX + chunkX;
    auto chunk      = _chunks.at(chunkIndex);

    if (!chunk)
    {
        if (!allowChunkAlloc)
        {
            return nullptr;
        }

        // Recycle inactive chunk or allocate a new one if none are available
        if (_inactiveChunks.empty())
        {
            chunk = WorldChunk::createWithZone(this, chunkX, chunkY, _chunkSize);
            _chunks.insert(chunkIndex, chunk);
            _activeChunks.pushBack(chunk);
        }
        else
        {
            chunk = _inactiveChunks.back();
            chunk->setPosition(chunkX, chunkY);
            _chunks.insert(chunkIndex, chunk);
            _activeChunks.pushBack(chunk);
            _inactiveChunks.popBack();  // Do this last to prevent refcount from reaching zero
        }
    }

    // If chunk is nullptr at this stage then we've got bigger problems
    return chunk->getBlockAt(x - chunk->getBlockX(), y - chunk->getBlockY());
}

BaseBlock* WorldZone::findReachableBlock(int16_t x, int16_t y, BlockLayer layer, bool allowInvulnerable)
{
    auto endX = MAX(0, x - 5);
    auto endY = MIN(_blocksHeight - 1, y + 3);

    for (int16_t i = x; i >= endX; i--)
    {
        for (int16_t j = y; j <= endY; j++)
        {
            auto block = getBlockAt(i, j);

            if (block && block->isReachableFrom(layer, x, y, allowInvulnerable))
            {
                return block;
            }
        }
    }

    return nullptr;
}

uint64_t WorldZone::getDefaultSeed() const
{
    if (_documentId.size() < 10)
    {
        return 0;
    }

    return static_cast<uint64_t>(std::stoll(_documentId.substr(2, 8), nullptr, 16));
}

Point WorldZone::getPointAtBlock(int16_t x, int16_t y) const
{
    return Point(((float)x + 0.5F) * BLOCK_SIZE, ((float)-y - 0.5F) * BLOCK_SIZE);
}

Point WorldZone::getBlockPointAtNodePoint(const Point& point) const
{
    return Point(floorf(point.x / BLOCK_SIZE), floorf(-point.y / BLOCK_SIZE));
}

BaseBlock* WorldZone::getBlockAtNodePoint(const Point& point)
{
    auto blockPoint = getBlockPointAtNodePoint(point);
    return getBlockAt((int16_t)blockPoint.x, (int16_t)blockPoint.y);
}

BaseBlock* WorldZone::getBlockAtScreenPoint(const Point& point)
{
    return getBlockAtNodePoint(_worldRenderer->getNodePointForScreenPoint(point));
}

Point WorldZone::getUpperLeftScreenBlockPoint() const
{
    auto& winSize = _director->getWinSize();
    Point point(1.0F, winSize.height - 1.0F);
    return getBlockPointAtNodePoint(_worldRenderer->getNodePointForScreenPoint(point));
}

Point WorldZone::getLowerRightScreenBlockPoint() const
{
    auto& winSize = _director->getWinSize();
    Point point(winSize.width - 1.0F, 1.0F);
    return getBlockPointAtNodePoint(_worldRenderer->getNodePointForScreenPoint(point));
}

std::vector<BaseBlock*> WorldZone::getBlocksInRect(const Rect& rect)
{
    auto zoneRect    = Rect(0.0F, 0.0F, _blocksWidth, _blocksHeight);
    auto clampedRect = math_util::clampRect(rect, zoneRect);
    std::vector<BaseBlock*> blocks;
    blocks.reserve((size_t)(ceil(clampedRect.size.width) * ceil(clampedRect.size.height)));

    for (auto y = clampedRect.getMinY(); y <= clampedRect.getMaxY(); y++)
    {
        for (auto x = clampedRect.getMinX(); x <= clampedRect.getMaxX(); x++)
        {
            auto block = getBlockAt(x, y);

            if (block)
            {
                blocks.push_back(block);
            }
        }
    }

    return blocks;
}

void WorldZone::setMetaBlock(int16_t x, int16_t y, Item* item, const ValueMap& metadata)
{
    if (x < 0 || x >= _blocksWidth || y < 0 || y >= _blocksHeight)
    {
        return;
    }

    auto index = y * _blocksWidth + x;
    auto it    = _metaBlocks.find(index);
    MetaBlock* metaBlock;

    if (it != _metaBlocks.end())
    {
        if (item)
        {
            metaBlock = (*it).second;
            metaBlock->setItem(item);
            metaBlock->setMetadata(metadata);
        }
        else
        {
            _metaBlocks.erase(it);
        }
    }
    else if (item)
    {
        metaBlock = MetaBlock::createWithData(x, y, item, metadata);
        _metaBlocks.insert(index, metaBlock);
    }

    _fieldMetaBlocks.erase(index);
    _fieldDisplayMetaBlocks.erase(index);

    if (item)
    {
        if (item->getField() > 0)
        {
            _fieldMetaBlocks[index] = metaBlock;
        }

        if (item->isUsableType(UseType::FIELD_DISPLAY) || item->isUsableType(UseType::MINIGAME))
        {
            _fieldDisplayMetaBlocks[index] = metaBlock;
        }
    }

    auto block = getBlockAt(x, y);

    if (block)
    {
        block->updateEnvironment();
    }

    // TODO: use struct so we can pass the instance as well
    _game->getEventDispatcher()->dispatchCustomEvent(events::kMetaBlockChanged, &index);
}

MetaBlock* WorldZone::getMetaBlockAt(int16_t x, int16_t y) const
{
    if (x < 0 || x >= _blocksWidth || y < 0 || y >= _blocksHeight)
    {
        return nullptr;
    }

    auto index = y * _blocksWidth + x;
    return getMetaBlock(index);
}

MetaBlock* WorldZone::getMetaBlock(int32_t index) const
{
    auto it = _metaBlocks.find(index);
    return it == _metaBlocks.end() ? nullptr : (*it).second;
}

void WorldZone::showBlockInfo(BaseBlock* block) const
{
    std::string text = block->getDescription();
    auto metablock   = getMetaBlockAt(block->getX(), block->getY());

    if (metablock)
    {
        Value metadata(metablock->getMetadata());
        text += std::format("\n[Meta] Player: {}, Data: {}", metablock->getPlayerId(), metadata.getDescription());
    }

    _game->notify(NotificationType::ALERT, Value(text));
}

void WorldZone::queueBlockForPhysics(BaseBlock* block)
{
    _physicsBlockQueue.pushBack(block);
}

bool WorldZone::hasPhysickedAllPlacedBlocks() const
{
    if (!_physicsBlockQueue.empty())
    {
        for (auto block : _physicsBlockQueue)
        {
            if (block->getQueuedAt() < _doneWaitingForBlocksAt)
            {
                return false;
            }
        }
    }

    return true;
}

bool WorldZone::beginAvatarCollision(cpArbiter* arbiter, ChipmunkSpace* space)
{
    cpShape *cpShapeA, *cpShapeB;
    cpArbiterGetShapes(arbiter, &cpShapeA, &cpShapeB);
    auto source = static_cast<ChipmunkShape*>(cpShapeGetUserData(cpShapeA));  // Player
    auto target = static_cast<ChipmunkShape*>(cpShapeGetUserData(cpShapeB));

    if (target->getFriction() == 0.0F)
    {
        return true;
    }

    auto avatar = _player->getAvatar();

    // FIXME: Collision events can still occur after the avatar is destroyed
    if (!avatar)
    {
        return true;
    }

    AX_ASSERT(avatar == source->getUserData());

    if (auto entity = dynamic_cast<Entity*>(target->getUserData()))
    {
        // Collision with entity
        if (source == _player->getFeetShape())
        {
            _player->onFeetCollideWithEntity(entity);
        }
        else
        {
            _player->onCollideWithEntity(entity);
        }

        // NOTE: This was originally done in a different handler... was it important?
        _player->slowForEntity(entity);
        return entity->isBlock();
    }
    else
    {
        // Collision with block (most likely)
        if (source == _player->getFeetShape())
        {
            avatar->setFootColliderCount(avatar->getFootColliderCount() + 1);

            if (auto block = dynamic_cast<BaseBlock*>(target->getUserData()))
            {
                _player->onFeetCollideWithBlock(block);
            }
        }
        else if (source == _player->getHeadShape())
        {
            avatar->setHeadColliderCount(avatar->getHeadColliderCount() + 1);
        }
    }

    return true;
}

void WorldZone::postSolveAvatarCollision(cpArbiter* arbiter, ChipmunkSpace* space)
{
    // TODO: implement
}

void WorldZone::separateAvatarCollision(cpArbiter* arbiter, ChipmunkSpace* space)
{
    cpShape *cpShapeA, *cpShapeB;
    cpArbiterGetShapes(arbiter, &cpShapeA, &cpShapeB);
    auto source = static_cast<ChipmunkShape*>(cpShapeGetUserData(cpShapeA));  // Player
    auto target = static_cast<ChipmunkShape*>(cpShapeGetUserData(cpShapeB));

    if (target->getFriction() == 0.0F)
    {
        return;
    }

    auto avatar = _player->getAvatar();

    // FIXME: Collision events can still occur after the avatar is destroyed
    if (!avatar)
    {
        return;
    }

    AX_ASSERT(avatar == source->getUserData());

    if (!dynamic_cast<Entity*>(target->getUserData()))
    {
        if (source == _player->getFeetShape())
        {
            avatar->setFootColliderCount(avatar->getFootColliderCount() - 1);
        }
        else if (source == _player->getHeadShape())
        {
            avatar->setHeadColliderCount(avatar->getHeadColliderCount() - 1);
        }
    }
}

void WorldZone::postSolveDebrisCollision(cpArbiter* arbiter, ChipmunkSpace* space)
{
    cpShape *cpShapeA, *cpShapeB;
    cpArbiterGetShapes(arbiter, &cpShapeA, &cpShapeB);
    auto source = static_cast<ChipmunkShape*>(cpShapeGetUserData(cpShapeA));
    auto debris = static_cast<Debris*>(source->getUserData());
    auto point  = cpArbiterGetPointB(arbiter, 0);
    debris->onCollide({point.x, point.y});
}

Biome WorldZone::getBiomeForName(const std::string& name)
{
    if (name == "plain" || name == "temperate")
        return Biome::TEMPERATE;
    else if (name == "hell")
        return Biome::HELL;
    else if (name == "arctic")
        return Biome::ARCTIC;
    else if (name == "brain")
        return Biome::BRAIN;
    else if (name == "desert")
        return Biome::DESERT;
    else if (name == "ocean")
        return Biome::OCEAN;
    else if (name == "deep")
        return Biome::DEEP;
    else if (name == "space")
        return Biome::SPACE;

    AX_ASSERT(!"Invalid biome name");
    return Biome::TEMPERATE;
}

}  // namespace opendw
