#include "GameManager.h"

#include "base/GameConfig.h"
#include "base/Player.h"
#include "entity/SpineManager.h"
#include "event/EventNames.h"
#include "graphics/WorldRenderer.h"
#include "gui/GameGui.h"
#include "gui/MainMenu.h"
#include "input/DefaultInputManager.h"
#include "network/http/HttpFetcher.h"
#include "network/tcp/command/GameCommand.h"
#include "network/tcp/TcpClient.h"
#include "util/ColorUtil.h"
#include "util/MapUtil.h"
#include "zone/WorldZone.h"
#include "AssetManager.h"
#include "AudioManager.h"
#include "CommonDefs.h"

#define ENABLE_UPDATE_CHECKER 1

#if ENABLE_UPDATE_CHECKER
#    define LATEST_RELEASE_API_URL "https://api.github.com/repos/kuroppoi/opendw/releases/latest"
#endif

USING_NS_AX;

namespace opendw
{

GameManager::~GameManager()
{
    AXLOGD("[GameManager] In destructor!");
    AX_SAFE_RELEASE(_tcpClient);
    AX_SAFE_RELEASE(_config);
    AX_SAFE_RELEASE(_player);
    AX_SAFE_RELEASE(_inputManager);
    SpineManager::destroyInstance();
    AudioManager::destroyInstance();
    removeEventListeners();
}

static GameManager* sInstance;

GameManager* GameManager::getInstance()
{
    if (!sInstance)
    {
        sInstance = new GameManager();

        if (sInstance->init())
        {
            sInstance->autorelease();
            sInstance->retain();
        }
        else
        {
            AX_SAFE_DELETE(sInstance);
        }
    }

    return sInstance;
}

Scene* GameManager::createScene()
{
    auto scene = Scene::create();
    scene->addChild(this);
    return scene;
}

#if defined(AX_PLATFORM_PC)
static void glfwCursorEnterCallback(GLFWwindow* window, int entered)
{
    bool flag = entered;
    Director::getInstance()->getEventDispatcher()->dispatchCustomEvent(events::kCursorEntered, &flag);
}
#endif

bool GameManager::init()
{
    if (!Node::init())
    {
        return false;
    }

    // Try to load base assets
    if (!AssetManager::loadBaseSpriteSheets())
    {
        showAlert("Failed to load base game assets.\nThe application will close.", "Error");
        return false;
    }

    // NOTE: Order of initialization is important!
    _assetsToLoad = assets::kGameAssets;
    addChild(AudioManager::getInstance());  // HACK: Music volume tweening

    // 0x100035AA9: Set gateway server
    _default       = UserDefault::getInstance();
    _gatewayServer = _default->getStringForKey("gatewayServer", DEFAULT_GATEWAY);
    AXLOGI("[GameManager] Gateway server: {}", _gatewayServer);

    // Create main menu
    _menu = MainMenu::create();
    addChild(_menu);

    // Check latest version
    // NOTE: GitHub API enforces a rate limit of 60 requests per hour, per IP address.
    _updateAvailable = false;
#if ENABLE_UPDATE_CHECKER
    http::get(LATEST_RELEASE_API_URL, [=](const std::string& error, const rapidjson::Document& document) {
        if (!error.empty())
        {
            AXLOGE("[GameManager] Couldn't fetch release info: {}", error);
            return;
        }

        if (document.HasMember("tag_name"))
        {
            auto& tagName = document["tag_name"];

            if (tagName.IsString())
            {
                std::string latestVersion = document["tag_name"].GetString();
                auto currentVersion = latestVersion.starts_with("v") ? std::format("v{}", APP_VERSION) : APP_VERSION;
                AXLOGI("[GameManager] Fetched latest release: {}", latestVersion);

                if (currentVersion.compare(latestVersion))
                {
                    _updateAvailable = true;

                    // Refresh the play menu to show the update button
                    if (_menu->getCurrentMenuType() == MainMenu::MenuType::PLAY && !_menu->isSpinnerVisible())
                    {
                        _menu->showPlayMenu();
                    }
                }
            }
        }
    });
#endif  // ENABLE_UPDATE_CHECKER

    // Request client data
    auto url = std::format("{}/clients", _gatewayServer);
    http::get(url, [=](const std::string& error, const rapidjson::Document& document) {
        if (!error.empty())
        {
            AXLOGE("[GameManager] Couldn't fetch client data: {}", error);
            return;
        }

        if (document.HasMember("posts"))
        {
            // TODO: needs better verification to avoid undefined behavior
            const auto& posts = document["posts"].GetArray();
            std::vector<MainMenu::News> news;

            for (auto& element : posts)
            {
                auto title   = element["title"].GetString();
                auto content = element["content"].GetString();
                auto date    = element["published_at"].GetString();
                news.push_back(MainMenu::News(title, content, date));
            }

            _menu->showNews(news);
        }
    });

    // Create player
    _player = Player::createWithGame(this);
    _player->retain();

    // Create input manager
    // TODO: add support for other platforms
#if defined(AX_PLATFORM_PC)
    _inputManager = DefaultInputManager::createWithGame(this);
    auto* window = static_cast<RenderViewImpl*>(_director->getRenderView())->getWindow();
    glfwSetInputMode(window, GLFW_LOCK_KEY_MODS, GLFW_TRUE);
    glfwSetCursorEnterCallback(window, glfwCursorEnterCallback);
#else
    AXASSERT(!"Unsupported platform");
#endif
    AX_ASSERT(_inputManager);
    _inputManager->retain();

    // Create TCP client
    _tcpClient = new TcpClient();
    AX_ASSERT(_tcpClient);
    _tcpClient->autorelease();
    _tcpClient->retain();

    AXLOGI("[GameManager] Current user: {}", getCurrentUser().username);
    scheduleUpdate();
    schedule(AX_CALLBACK_0(GameManager::runCommands, this), "runCommands");
    addEventListener(events::kPlayerNameChanged, EVENT_CALLBACK_REF(Value*, onPlayerNameChanged));
    return true;
}

void GameManager::update(float deltaTime)
{
    deltaTime = MIN(MAX_DELTA_TIME, deltaTime);
    Node::update(deltaTime);

    // 0x100036185: Load next game asset if necessary
    if (_loadAssets)
    {
        loadNextAsset();

        if (_assetsToLoad.empty())
        {
            _loadAssets = false;
            connectToGameServer();
        }
    }

    _tcpClient->dispatch();

    // 0x1000361D4: Update zone
    if (_zone && _zone->getState() == WorldZone::State::ACTIVE)
    {
        _zone->update(deltaTime);
    }

    AudioManager::getInstance()->update(deltaTime);
    _elapsedTime += deltaTime;
}

void GameManager::snapshotScreenAsSpinner(bool snapshotZone)
{
    if (_snapshotSpinner)
    {
        return;
    }

    _snapshotSpinner = Node::create();
    addChild(_snapshotSpinner, 80);

    // 0x100036FAB: Create render texture
    auto& winSize      = _director->getWinSize();
    auto renderTexture = RenderTexture::create(winSize.width, winSize.height, backend::PixelFormat::RGB8);
    renderTexture->beginWithClear(0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0);

    if (snapshotZone)
    {
        _zone->getWorldRenderer()->visit();
    }
    else
    {
        _menu->visit();
    }

    renderTexture->end();
    _director->getRenderer()->render();  // https://github.com/axmolengine/axmol/issues/3191
    _snapshotSpinner->addChild(LayerColor::create(Color4B::BLACK));  // HACK: fix transparency issue
    _snapshotSpinner->addChild(renderTexture, 1);

    // 0x100037148: Create overlay
    auto layer = LayerColor::create(color_util::rgbaToColor(0x000032FF));
    layer->setOpacity(0);
    _snapshotSpinner->addChild(layer, 2);
    layer->runAction(FadeTo::create(3.0F, 0x80));

    // Create spinner if we're not snapshotting the menu
    if (snapshotZone)
    {
        auto spinner = Sprite::createWithSpriteFrameName("icons/gear");
        spinner->setPosition(winSize * 0.5F);
        spinner->setScale(0.75F);
        _snapshotSpinner->addChild(spinner, 3);
        spinner->runAction(RepeatForever::create(RotateBy::create(1.0F, 360.0F)));
    }
}

void GameManager::hideSnapshotSpinner()
{
    if (_snapshotSpinner)
    {
        _snapshotSpinner->removeFromParent();
        _snapshotSpinner = nullptr;
    }
}

void GameManager::loginAsCurrentUser()
{
    const auto& currentUser = getCurrentUser();
    loginWithToken(currentUser.username, currentUser.token);
}

void GameManager::loginWithPassword(const std::string& username, const std::string& password)
{
    rapidjson::Document data(rapidjson::kObjectType);
    auto& allocator = data.GetAllocator();
    data.AddMember("name", username, allocator);
    data.AddMember("password", password, allocator);
    data.AddMember("version", GAME_VERSION, allocator);
    data.AddMember("platform", APP_PLATFORM, allocator);
    authenticateWithData("sessions", data);
}

void GameManager::loginWithToken(const std::string& username, const std::string& token)
{
    rapidjson::Document data(rapidjson::kObjectType);
    auto& allocator = data.GetAllocator();
    data.AddMember("name", username, allocator);
    data.AddMember("token", token, allocator);
    data.AddMember("version", GAME_VERSION, allocator);
    data.AddMember("platform", APP_PLATFORM, allocator);
    authenticateWithData("sessions", data);
}

void GameManager::registerWithName(const std::string& username)
{
    rapidjson::Document data(rapidjson::kObjectType);
    auto& allocator = data.GetAllocator();
    data.AddMember("name", username, allocator);
    data.AddMember("current_client_version", GAME_VERSION, allocator);
    data.AddMember("platform", APP_PLATFORM, allocator);
    authenticateWithData("players", data);
}

void GameManager::authenticateWithData(const std::string& path, const rapidjson::Document& data)
{
    auto url = std::format("{}/{}", _gatewayServer, path);
    http::post(url, data, [=](const std::string& error, const rapidjson::Document& document) {
        if (!error.empty())
        {
            _menu->showAlert(error);
            return;
        }

        AXLOGI("[GameManager] Authentication status: OK");
        // TODO: will probably shit itself if response data is invalid
        auto server = document["server"].GetString();
        auto name   = document["name"].GetString();
        auto token  = document["auth_token"].GetString();
        setCurrentUser(name, token);
        connectToGameServer(server);  // Skip GameCommandConnect, just connect directly
    });
}

void GameManager::connectToGameServer(const std::string& server)
{
    auto portIndex = server.find_last_of(':');  // This *should* support IPV6 out of the box

    if (portIndex == std::string::npos)
    {
        AXLOGI("[GameManager] Invalid server host: {}", server);
        return;
    }

    _gameServerHost = server.substr(0, portIndex);
    _gameServerPort = static_cast<uint16_t>(stoi(server.substr(portIndex + 1)));  // TODO: can err
    connectToGameServer();
}

void GameManager::connectToGameServer()
{
    // Start loading game assets if necessary
    if (!_assetsToLoad.empty())
    {
        _loadAssets = true;
        return;
    }

    _tcpClient->connect(_gameServerHost.c_str(), _gameServerPort);
}

void GameManager::sendForgotPasswordRequest(const std::string& email)
{
    auto url = std::format("{}/passwords/request", _gatewayServer);
    rapidjson::Document data(rapidjson::kObjectType);
    auto& allocator = data.GetAllocator();
    data.AddMember("email", email, allocator);
    http::post(url, data, [=](const std::string& error, const rapidjson::Document& document) {
        if (!error.empty())
        {
            _menu->showAlert(error);
            return;
        }

        _menu->showResetPasswordMenu();
    });
}

void GameManager::sendResetPasswordRequest(const std::string& email,
                                           const std::string& token,
                                           const std::string& password)
{
    auto url = std::format("{}/passwords/reset", _gatewayServer);
    rapidjson::Document data(rapidjson::kObjectType);
    auto& allocator = data.GetAllocator();
    data.AddMember("email", email, allocator);
    data.AddMember("token", token, allocator);
    data.AddMember("password", password, allocator);
    http::post(url, data, [=](const std::string& error, const rapidjson::Document& document) {
        if (!error.empty())
        {
            _menu->showAlert(error);
            return;
        }

        _menu->showPlayMenu();
    });
}

void GameManager::configure(const ValueMap& data)
{
    snapshotScreenAsSpinner(false);
    _menu->setVisible(false);

    if (!_config)
    {
        _config = GameConfig::createWithData(data);
        _config->retain();
    }

    if (!_zone)
    {
        _zone = WorldZone::createWithGame(this);
        _zone->setup();
        addChild(_zone);
    }

    auto& audio = map_util::getMap(data, "audio");
    AudioManager::getInstance()->configure(audio);
}

void GameManager::notify(NotificationType type, const Value& data)
{
    // TODO: implement MAINTENANCE and other notification types

    std::string event;

    switch (type)
    {
    case NotificationType::ALERT:
    case NotificationType::MAP_NOTE:
        event = events::kNotifyAlert;
        break;
    case NotificationType::WARNING:
        event = events::kWarningAlert;
        break;
    case NotificationType::EMOTE:
        _player->emote(data.asString(), Color3B::WHITE, true);
        break;
    case NotificationType::FANCY_EMOTE:
        _player->emote(data.asString(), color_util::rgbToColor(0xFFE61E), true);
        break;
    case NotificationType::TRANSPARENT_DIALOG:
    {
        auto section = map_util::mapOf("text", data.asString(), "text-color", "FFFFFF");
        auto config = map_util::mapOf("style", "transparent");
        config["sections"] = array_util::arrayOf(section);
        GameGui::getMain()->showDialog(config);
        break;
    }
    case NotificationType::BIG_ALERT:
        event = events::kNotifyBigAlert;
        break;
    case NotificationType::ACCOMPLISHMENT:
        event = events::kNotifyAccomplishment;
        break;
    case NotificationType::PEER_ACCOMPLISHMENT:
        event = events::kNotifyPeerAccomplishment;
        break;
    case NotificationType::REWARD:
        AudioManager::getInstance()->playSfx("sfx-flourish-2", 1.0F, 0.0F, 0.6F);
        event = events::kNotifyAlert;
        break;
    case NotificationType::WELCOME:
        enterGame(data.asString());
        break;
    default:
        break;
    }

    // Dispatch event if necessary
    if (!event.empty())
    {
        Value copy = data;  // Can't pass const
        _eventDispatcher->dispatchCustomEvent(event, &copy);
    }
}

void GameManager::kickPlayer(const std::string& message, bool shouldReconnect)
{
    if (shouldReconnect)
    {
        AXLOGI("[GameManager] Kick wants reconnect: {}", message);
        snapshotScreenAsSpinner(true);
        _player->setZoneTeleporting(true);
        return;
    }

    _menu->showPlayMenu();
    _menu->showAlert(message);
    // Server is responsible for closing the connection afterwards
}

void GameManager::enterGame(const std::string& message)
{
    AXLOGI("[GameManager] Entering game");
    _zone->enter();
    _inputManager->enterGame();
    _zone->setVisible(true);

    // 0x10003A712: Show welcome message
    auto peers    = _zone->getPeerCount();
    auto subtitle = !peers ? "You are alone at the moment."
                           : std::format("You are joining {} other player{}.", peers, peers > 1 ? "s" : "");
    notify(NotificationType::BIG_ALERT, Value(map_util::mapOf("t", message, "t2", subtitle)));
}

void GameManager::leaveGame()
{
    _tcpClient->stop();  // This should fire the close handler immediately
    AX_ASSERT(!_tcpClient->isOpen());
    _menu->showPlayMenu();
    _menu->setVisible(true);
}

void GameManager::reset()
{
    AXLOGI("[GameManager] reset");
    AX_ASSERT(!_tcpClient->isOpen());

    // Force flush the command queue (unless the game is closing) to enure any state changes are properly processed
    if (_director->getRenderView())
    {
        while (!_commandQueue.empty())
        {
            runCommands();
        }
    }

    _player->reset();

    if (_zone)
    {
        _zone->leave();
    }

    _inputManager->exitGame();
    AudioManager::getInstance()->clearLoopLayers();
}

void GameManager::runCommands()
{
    for (auto it = _commandQueue.begin(); it != _commandQueue.end();)
    {
        auto command = *it;
        command->run();

        if (command->isDone())
        {
            it = _commandQueue.erase(it);
        }
        else
        {
            it++;
        }
    }
}

void GameManager::enqueueCommand(GameCommand* command)
{
    if (command->isHighPriorty())
    {
        size_t index = 0;

        while (index < _commandQueue.size())
        {
            if (!_commandQueue[index]->isHighPriorty())
            {
                break;
            }

            index++;
        }

        _commandQueue.insert(index, command);
    }
    else
    {
        _commandQueue.pushBack(command);
    }
}

void GameManager::loadNextAsset()
{
    auto total      = assets::kGameAssets.size();
    auto loaded     = total - _assetsToLoad.size();
    auto progress   = (float)(loaded + 1) / total;
    auto& nextAsset = _assetsToLoad[0];

    if (!AssetManager::loadSpriteSheets({nextAsset}))
    {
        _loadAssets = false;
        _menu->showAlert(std::format("Oops! Failed to load asset:\n{}", nextAsset));
        return;
    }

    _assetsToLoad.erase(_assetsToLoad.begin());
    auto message = _assetsToLoad.empty() ? "Configuring..." : std::format("Loading texture {} of {}...", loaded, total);
    _menu->setAssetLoadStatus(message, progress);
}

void GameManager::onDisconnected()
{
    auto zoneState = "none";
    auto active    = false;

    if (_zone)
    {
        switch (_zone->getState())
        {
        case WorldZone::State::INACTIVE:
            zoneState = "inactive";
            break;
        case WorldZone::State::ACTIVE:
            zoneState = "active";
            break;
        case WorldZone::State::LEAVING:
            zoneState = "leaving";
            break;
        }
    }

    AXLOGI("[GameManager] ===== Socket disconnected (zone state: {}) =====", zoneState);

    if (_zone)
    {
        if (_zone->getState() == WorldZone::State::ACTIVE)
        {
            reset();
        }
    }

    if (_player->isZoneTeleporting())
    {
        loginAsCurrentUser();
    }
    else
    {
        _menu->setVisible(true);
    }
}

void GameManager::clearCurrentUser()
{
    _default->deleteValueForKey("currentUser.username");
    _default->deleteValueForKey("currentUser.token");
}

void GameManager::setCurrentUser(const std::string& username, const std::string& token)
{
    _player->setUsername(username);
    _default->setStringForKey("currentUser.username", username);
    _default->setStringForKey("currentUser.token", token);
}

GameManager::User GameManager::getCurrentUser() const
{
    // Load directly from user defaults; don't cache
    std::string username(_default->getStringForKey("currentUser.username"));
    std::string token(_default->getStringForKey("currentUser.token"));
    return User(username, token);
}

void GameManager::onPlayerNameChanged(const Value& value)
{
    setCurrentUser(value.asString(), getCurrentUser().token);
}

}  // namespace opendw
