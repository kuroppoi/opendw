#include "GameGui.h"

#include "base/GameConfig.h"
#include "base/InventoryItem.h"
#include "base/Item.h"
#include "base/Player.h"
#include "entity/EntityAnimatedAvatar.h"
#include "event/EventNames.h"
#include "gui/widget/IconBar.h"
#include "gui/widget/InventoryItemSprite.h"
#include "gui/widget/ItemContainer.h"
#include "gui/widget/MultiLabel.h"
#include "gui/widget/Panel.h"
#include "gui/widget/SpriteButton.h"
#include "gui/Dialog.h"
#include "gui/GameGuiWindow.h"
#include "gui/GameMap.h"
#include "gui/MessageWindow.h"
#include "gui/TeleportPanel.h"
#include "network/tcp/MessageIdent.h"
#include "util/AxUtil.h"
#include "util/ColorUtil.h"
#include "util/MapUtil.h"
#include "util/MathUtil.h"
#include "zone/BaseBlock.h"
#include "zone/MetaBlock.h"
#include "zone/WorldZone.h"
#include "AudioManager.h"
#include "CommonDefs.h"
#include "GameManager.h"

#define GUI_SCALE               1.0F  // TOOD: should be a setting
#define HUD_BUTTON_OPACITY      230   // TODO: should be a setting
#define HUD_BUTTON_SCALE        0.5F
#define MIN_ALERT_INTERVAL      1.5
#define BIG_ALERT_TAG           0x3A2
#define ACHIEVEMENT_ALERT_TAG   0x187
#define CHAT_NOTIFICATION_SOUND "notification"  // TODO: chat sound setting

USING_NS_AX;

namespace opendw
{

GameGui* GameGui::createWithZone(WorldZone* zone)
{
    CREATE_INIT(GameGui, initWithZone, zone);
}

static SpriteButton* createTopHudButton(const std::string& name, bool chop, float offsetY, const ax::Color3B& color)
{
    auto background = chop ? "hud/bubble-top-chop" : "hud/bubble-top";
    auto foreground = std::format("hud/bubble-icon-{}", name);
    auto button     = SpriteButton::createWithBackground(background, foreground, true);
    button->setAnchorPoint(Point::ANCHOR_BOTTOM_LEFT);
    button->setOpacity(HUD_BUTTON_OPACITY);
    button->setScale(GUI_SCALE * HUD_BUTTON_SCALE);
    auto sprite = button->getForegroundSprite();
    sprite->setPosition(sprite->getPosition() + Vec2::UNIT_Y * offsetY);
    sprite->setColor(color);
    return button;
}

bool GameGui::initWithZone(WorldZone* zone)
{
    if (!Node::init())
    {
        return false;
    }

    _zone          = zone;
    _gameMenu      = nullptr;
    _panelMargin   = 10.0F;
    _panelPadding  = 20.0F;
    _itemMargin    = 2.0F;
    _itemSize      = 70.0F;
    _inventoryRows = 4;
    _inventoryCols = 6;
    _craftingRows  = 6;
    _craftingCols  = 6;

    // Create message window
    _messageWindow = MessageWindow::create();
    _messageWindow->setAnchorPoint(Point::ANCHOR_BOTTOM_LEFT);
    addChild(_messageWindow, 5);

    // Create announcements node
    _announcementsNode = Node::create();
    addChild(_announcementsNode, 10);

    // 0x10005B986: Create game map
    _gameMap = GameMap::createWithZone(zone);
    addChild(_gameMap, 6);

    // Create teleport panel
    _teleportPanel = TeleportPanel::create();
    _teleportPanel->setVisible(false);
    addChild(_teleportPanel, 15);

    // Create hud node
    _hudNode = Node::create();
    addChild(_hudNode, 1);

    // Create hud labels
    _nameLabel = MultiLabel::createWithBMFont("console-shadow+hd.fnt", "Player Name");
    _nameLabel->setAnchorPoint(Point::ANCHOR_TOP_LEFT);
    _nameLabel->setScale(GUI_SCALE);
    _nameLabel->setOpacity(212);
    _hudNode->addChild(_nameLabel);
    _zoneLabel = MultiLabel::createWithBMFont("console-shadow+hd.fnt", "Mystery Zone");
    _zoneLabel->setAnchorPoint(Point::ANCHOR_TOP_LEFT);
    _zoneLabel->setScale(GUI_SCALE * 0.75F);
    _zoneLabel->setOpacity(212);
    _hudNode->addChild(_zoneLabel);
    _positionLabel = MultiLabel::createWithBMFont("console-shadow+hd.fnt", "0 central :up: 0");
    _positionLabel->setAnchorPoint(Point::ANCHOR_TOP_LEFT);
    _positionLabel->setScale(_zoneLabel->getScale() * 0.85F);
    _positionLabel->setOpacity(_zoneLabel->getOpacity() * 0.8F);
    _hudNode->addChild(_positionLabel);

    // 0x100059A15: Create health bar
    _healthBar = IconBar::createWithIcon("hud/heart", 5.0F);
    _healthBar->setIconColor(color_util::rgbToColor(0xFF4A34));
    _healthBar->setPadding(1.0F);
    _healthBar->setAnchorPoint(Point::ANCHOR_TOP_LEFT);
    _healthBar->setScale(GUI_SCALE * 0.4F);
    _hudNode->addChild(_healthBar);

    // 0x100059BCC: Create steam label
    _steamLabel = MultiLabel::createWithBMFont("console-shadow+hd.fnt", ":gauge:");
    _steamLabel->setAnchorPoint(Point::ANCHOR_TOP_LEFT);
    _steamLabel->setCascadeColorEnabled(true);  // setColorEmoji
    _hudNode->addChild(_steamLabel);

    // 0x10005A079: Create death label
    _deathLabel = MultiLabel::createWithBMFont("console+hd.fnt", "You have died.");
    _deathLabel->setPosition(_director->getWinSize() * 0.5F);
    _deathLabel->setOpacity(212);
    _deathLabel->setVisible(false);
    _hudNode->addChild(_deathLabel);

    // Create hud buttons node
    _hudButtonsNode = Node::create();
    _hudButtonsNode->setAnchorPoint(Point::ANCHOR_TOP_RIGHT);
    addChild(_hudButtonsNode, 8);

    // 0x10005A2D4: Create gui window
    auto slotSize   = _itemSize + _itemMargin;
    auto windowSize = Size(_inventoryCols * slotSize + _panelPadding * 2.0F + 28.0F,
                           (_inventoryRows + 1) * slotSize + _panelPadding * 3.0F + 273.0F);
    _guiWindow = GameGuiWindow::createWithGui(this, windowSize);
    addChild(_guiWindow, 7);

    // TODO: temp
    auto defaultCallback = [=]() { showAlert("Sorry, this feature isn't quite ready yet."); };

    // 0x10005A352: Create profile button
    _profileButton = SpriteButton::createWithSpriteFrame("hud/bubble-corner");
    _profileButton->setCallback(defaultCallback);
    _profileButton->setAnchorPoint(Point::ANCHOR_TOP_LEFT);
    _profileButton->setFlippedY(true);
    _profileButton->setScale(GUI_SCALE * HUD_BUTTON_SCALE);
    addChild(_profileButton, 8);

    // 0x10005A44E: Create avatar picture
    _avatarPicture = new EntityAnimatedAvatar();
    _avatarPicture->initWithConfig(GameConfig::getMain()->getEntityForCode(0), "", ValueMapNull);
    _avatarPicture->autorelease();
    _avatarPicture->showHeadOnly();
    _avatarPicture->setScale(1.8F);
    _avatarPicture->setPosition(_profileButton->getContentSize().width * 0.425F,
                                math_util::getScaledHeight(_avatarPicture) * -0.4F);
    _profileButton->addChild(_avatarPicture);

    // 0x10005AAA4: Create shop button
    _shopButton = createTopHudButton("shop", true, 30.0F, Color3B::WHITE);
    _shopButton->setCallback(defaultCallback);
    _hudButtonsNode->addChild(_shopButton);
    _crownsLabel = MultiLabel::createWithBMFont("console-shadow+hd.fnt", "0");
    _crownsLabel->setAnchorPoint(Point::ANCHOR_MIDDLE_TOP);
    _crownsLabel->setColor(color_util::rgbToColor(0xFFFFA0));
    _crownsLabel->setPosition(_shopButton->getForegroundSprite()->getPosition() - Vec2::UNIT_Y * 46.0F);
    _crownsLabel->setScale(1.25F);
    _shopButton->addChild(_crownsLabel);

    // 0x10005AE56: Create world button
    _worldButton = createTopHudButton("world", true, 20.0F, color_util::rgbToColor(0xC1B09D));
    _worldButton->setCallback(
        [=]() { _eventDispatcher->dispatchCustomEvent(events::kZoneTeleportActivated); });
    _hudButtonsNode->addChild(_worldButton);

    // 0x10005AC33: Create social button
    _socialButton = createTopHudButton("social", true, 30.0F, color_util::rgbToColor(0xC1B09D));
    _socialButton->setCallback(defaultCallback);
    _hudButtonsNode->addChild(_socialButton);
    _socialLabel = MultiLabel::createWithBMFont("console-shadow+hd.fnt", "1");
    _socialLabel->setAnchorPoint(Point::ANCHOR_MIDDLE_TOP);
    _socialLabel->setPosition(_socialButton->getForegroundSprite()->getPosition() - Vec2::UNIT_Y * 46.0F);
    _socialLabel->setScale(1.25F);
    _socialButton->addChild(_socialLabel);

    // 0x10005A980: Create crafting button
    _craftingButton = createTopHudButton("crafting", true, 20.0F, color_util::rgbToColor(0xC1B09D));
    _craftingButton->setCallback([this]() {
        _guiWindow->toggle(GameGuiWindow::PanelType::CRAFTING); });  // 0x10005C7F7
    _hudButtonsNode->addChild(_craftingButton);

    // 0x10005A843: Create inventory button
    _inventoryButton = createTopHudButton("inventory", false, 20.0F, color_util::rgbToColor(0xC1B09D));
    _inventoryButton->setCallback(
        [this]() { _guiWindow->toggle(GameGuiWindow::PanelType::INVENTORY); });  // 0x10005C7A7
    _hudButtonsNode->addChild(_inventoryButton);

    // Position HUD buttons
    auto buttonSize   = math_util::getScaledSize(_inventoryButton);
    auto buttonOffset = buttonSize.width - buttonSize.width * 0.15F;
    _craftingButton->setPositionX(_inventoryButton->getPositionX() + buttonOffset);
    buttonSize   = math_util::getScaledSize(_craftingButton);
    buttonOffset = buttonSize.width - buttonSize.width * 0.15F;
    _socialButton->setPositionX(_craftingButton->getPositionX() + buttonOffset);
    _worldButton->setPositionX(_socialButton->getPositionX() + buttonOffset);
    _shopButton->setPositionX(_worldButton->getPositionX() + buttonOffset);
    _hudButtonsNode->setContentSize({_shopButton->getPositionX() + buttonSize.width, buttonSize.height});

    // 0x10005AF75: Create map button
    _mapButton = SpriteButton::createWithSpriteFrame("hud/map");
    _mapButton->setCallback(AX_CALLBACK_0(GameGui::toggleMap, this));  // 0x10005C968
    _mapButton->setAnchorPoint(Point::ANCHOR_BOTTOM_RIGHT);
    _mapButton->setOpacity(HUD_BUTTON_OPACITY);
    _mapButton->setScale(GUI_SCALE);
    addChild(_mapButton, 7);  // NOTE: Originally a child of hudButtonsNode

    // 0x10005B057: Create console button
    _consoleButton = SpriteButton::createWithBackground("hud/bubble-corner", "hud/bubble-icon-chat");
    _consoleButton->setCallback(defaultCallback);
    _consoleButton->setColor(color_util::rgbToColor(0xE0CCAD));
    _consoleButton->setAnchorPoint(Point::ANCHOR_BOTTOM_LEFT);
    _consoleButton->setOpacity(HUD_BUTTON_OPACITY);
    _consoleButton->setScale(GUI_SCALE * HUD_BUTTON_SCALE);
    _consoleButton->getForegroundSprite()->setScale(0.8F);
    _consoleButton->getForegroundSprite()->setPositionX(_consoleButton->getForegroundSprite()->getPositionX() - 20.0F);
    _consoleButton->getForegroundSprite()->setColor(_consoleButton->getColor());
    addChild(_consoleButton);
    
    // 0x10005B452: Create hotbar
    _primaryHotbar = ItemContainer::createWithGui(this, 1, Player::kHotbarItemCount);
    _primaryHotbar->setAnchorPoint(Point::ANCHOR_TOP_RIGHT);
    _primaryHotbar->updateLayout();
    addChild(_primaryHotbar, 4, "hotbar");
    _containers.insert(ContainerType::HOTBAR, _primaryHotbar);

    // 0x10005B891: Create top sprite layer
    _topSpriteLayer = Node::create();
    addChild(_topSpriteLayer, 10);

    // Create inventory tooltip
    _inventoryTooltip = Panel::createWithStyle("small/white");
    _inventoryTooltip->setCascadeOpacityEnabled(true);
    _inventoryTooltip->setVisible(false);
    addChild(_inventoryTooltip, 8);

    AXLOGI("[GameGui] Initialized");
    sMain = this;
    return true;
}

void GameGui::onEnter()
{
    Node::onEnter();
#ifdef AX_PLATFORM_PC
    addEventListener(RenderViewImpl::EVENT_WINDOW_RESIZED, AX_CALLBACK_0(GameGui::onWindowResized, this));
#endif
    addEventListener(events::kPlayerAlert, EVENT_CALLBACK_REF(Value*, showPlayerAlert));
    addEventListener(events::kNotifyPeerAccomplishment, EVENT_CALLBACK_REF(Value*, showPeerAccomplishmentAlert));
    addEventListener(events::kWarningAlert, EVENT_CALLBACK_REF(Value*, showWarningAlert));
    addEventListener(events::kNotifyAccomplishment, EVENT_CALLBACK_REF(Value*, showAccomplishmentAlert));
    addEventListener(events::kNotifyAchievement, EVENT_CALLBACK_REF(Value*, showAchievementAlert));
    addEventListener(events::kNotifyAlert, EVENT_CALLBACK_REF(Value*, showAlert));
    addEventListener(events::kNotifyBigAlert, EVENT_CALLBACK_REF(Value*, showBigAlert));
    addEventListener(events::kZoneTeleportActivated, EVENT_CALLBACK(BaseBlock*, showTeleportInterface));
    addEventListener(events::kGuiWindowChangedPanel, AX_CALLBACK_0(GameGui::onGuiWindowPanelChanged, this));
    addEventListener(events::kPlayerBreathChanged, EVENT_CALLBACK_REF(float*, _avatarPicture->setBreath));
    addEventListener(events::kPlayerFreezeChanged, EVENT_CALLBACK_REF(float*, _avatarPicture->setFreeze));
    addEventListener(events::kPlayerAccessoriesChanged, EVENT_CALLBACK(Player*, onPlayerAccessoriesChanged));
    addEventListener(events::kPlayerSkillChanged, AX_CALLBACK_0(GameGui::onPlayerSkillChanged, this));
    addEventListener(events::kPlayerAppearanceChanged, EVENT_CALLBACK_REF(ValueMap*, onPlayerAppearanceChanged));
    addEventListener(events::kPlayerHealthChanged, EVENT_CALLBACK_EX(float*, onHealthChanged, data[1], data[2]));
    addEventListener(events::kSteamChanged, EVENT_CALLBACK_REF(float*, onSteamChanged));
    addEventListener(events::kSteamCooldownBegan, AX_CALLBACK_0(GameGui::onSteamCooldownBegan, this));
    addEventListener(events::kSteamCooldownEnded, AX_CALLBACK_0(GameGui::onSteamCooldownEnded, this));
    addEventListener(events::kDeathMessageChanged, EVENT_CALLBACK_REF(std::string*, onDeathMessageChanged));
    addEventListener(events::kPlayerEntered, AX_CALLBACK_0(GameGui::onPlayerCountChanged, this));
    addEventListener(events::kPlayerExited, AX_CALLBACK_0(GameGui::onPlayerCountChanged, this));

    // Create touch listener
    auto touchListener = EventListenerTouchOneByOne::create();
    touchListener->setSwallowTouches(true);
    touchListener->onTouchBegan = AX_CALLBACK_2(GameGui::onTouchBegan, this);
    touchListener->onTouchMoved = AX_CALLBACK_2(GameGui::onTouchMoved, this);
    touchListener->onTouchEnded = AX_CALLBACK_2(GameGui::onTouchEnded, this);
    addEventListener(touchListener, 2);
    onWindowResized();
}

void GameGui::onExit()
{
    removeEventListeners();
    Node::onExit();
}

void GameGui::update(float deltaTime)
{
    Node::update(deltaTime);

    // 0x10005D051: Show next pending notification if no dialog is currently active
    if (!_pendingNotifications.empty() && !_dialog)
    {
        auto it = _pendingNotifications.begin();
        showDialog(*it);
        _pendingNotifications.erase(it);
    }

    // 0x10005D0B2: Show next pending alert if it is time
    if (!_pendingAlerts.empty() && utils::gettime() > _lastAlertShownAt + MIN_ALERT_INTERVAL)
    {
        auto it = _pendingAlerts.begin();
        showAlert(*it);
        _pendingAlerts.erase(it);
    }

    _avatarPicture->updateFaceColor(deltaTime);
    _gameMap->update(deltaTime);
    _messageWindow->update(deltaTime);

    // TODO: use events
    _nameLabel->setString(Player::getMain()->getUsername());
    _zoneLabel->setString(_zone->getZoneName());
    _positionLabel->setString(getPositionDescription());
    _healthBar->setPosition(_nameLabel->getPositionX() + math_util::getScaledWidth(_nameLabel) + 10.0F, _nameLabel->getPositionY());
    _steamLabel->setPosition(_healthBar->getPosition() + Vec2(math_util::getScaledWidth(_healthBar) + 15.0F, 0.0F));
}

void GameGui::ready()
{
    auto message = std::format("Entered {}", _zone->getZoneName());
    _messageWindow->addMessage(message, color_util::rgbToColor(0x80FF00));
    _gameMap->ready();
    onPlayerCountChanged();
}

void GameGui::clear()
{
    for (auto& entry : _containers)
    {
        // Only clear containers that are organizable by the player
        if (entry.second->isOrganizable())
        {
            entry.second->removeAllSprites();
        }
    }

    _itemSprites.clear();
    _pendingNotifications.clear();
    _pendingAlerts.clear();
    _topSpriteLayer->removeAllChildren();
    _activeItemSprite = nullptr;
    _inventoryTooltipOwner = nullptr;
    ax_util::removeAllChildrenByTag(this, ACHIEVEMENT_ALERT_TAG);
    _nextAchievementDisplayAt = 0.0;
    hideDialog();
}

void GameGui::chat(std::string_view message)
{
    _messageWindow->addMessage(message, color_util::rgbToColor(0xDCDCDC), CHAT_NOTIFICATION_SOUND, 0.21F);
}

void GameGui::friendlyChat(std::string_view message)
{
    _messageWindow->addMessage(message, Color3B::WHITE, CHAT_NOTIFICATION_SOUND, 0.21F);
}

void GameGui::privateChat(std::string_view message)
{
    _messageWindow->addMessage(message, color_util::rgbToColor(0x8080FF), CHAT_NOTIFICATION_SOUND, 0.21F);
}

void GameGui::updateInventoryItem(InventoryItem* item)
{
    auto code = item->getItem()->getCode();
    auto it   = _itemSprites.find(code);
    InventoryItemSprite* sprite;

    if (it == _itemSprites.end())
    {
        sprite = InventoryItemSprite::createWithItem(item);
        _itemSprites.insert(code, sprite);
    }
    else
    {
        sprite = (*it).second;
    }

    auto container = getItemContainerForType(item->getContainer());

    if (container)
    {
        container->addSprite(sprite, item->getSlot(), item->getCategory());
    }
    else
    {
        sprite->removeFromContainer();
    }

    sprite->updateQuantity();
}

void GameGui::setItemContainerForType(ContainerType type, ItemContainer* container)
{
    _containers.insert(type, container);
}

ItemContainer* GameGui::getItemContainerForType(ContainerType type) const
{
    auto it = _containers.find(type);
    return it == _containers.end() ? nullptr : (*it).second;
}

ContainerType GameGui::getTypeForItemContainer(ItemContainer* container) const
{
    for (auto& entry : _containers)
    {
        if (entry.second == container)
        {
            return entry.first;
        }
    }

    return ContainerType::NONE;
}

ItemContainer* GameGui::getItemContainerAtScreenPoint(const Point& point) const
{
    for (auto& entry : _containers)
    {
        auto container = entry.second;

        if (!ax_util::isNodeVisible(container))
        {
            continue;
        };

        Rect rect;
        rect.size = container->getContentSize();

        if (rect.containsPoint(container->convertToNodeSpace(point)))
        {
            return container;
        }
    }

    return nullptr;
}

void GameGui::updateAccessoryBar()
{
    auto container = getItemContainerForType(ContainerType::ACCESSORY);

    if (!container)
    {
        return;  // Shouldn't happen
    }

    auto maxAccessories = Player::getMain()->getMaxAccessories();

    for (int64_t i = 0; i < container->getTotalSlotCount(); i++)
    {
        if (i >= maxAccessories)
        {
            container->setSlotSprite(i, "inventory-slot-faded");
        }
        else
        {
            auto item = container->getItemAtSlot(i, 0);
            auto color =
                item ? (item->getItem()->isEquippableAccessory() ? color_util::rgbToColor(0x78FF78) : Color3B::RED)
                     : Color3B::WHITE;
            container->setSlotSprite(i, "inventory-slot", color);
        }
    }

    container->updateSlotSprites();
}

void GameGui::updateInventoryTooltip(Size size)
{
    if (_inventoryTooltipOwner)
    {
        if (size.isZero())
        {
            size = _inventoryTooltip->getContentSize();
        }

        _tooltipOwnerPosition = _inventoryTooltipOwner->getWorldPosition();
        Point position        = _tooltipOwnerPosition;  // Copy
        auto offset           = _itemSize * 0.5F + 5.0F;
        auto viewOffset       = _director->getVisibleOrigin();
        auto visibleSize      = _director->getVisibleSize();
        auto bottom           = floorf(viewOffset.y) + 5.0F;
        auto right            = ceilf(visibleSize.width + viewOffset.x) - 5.0F;
        auto top              = ceilf(visibleSize.height + viewOffset.y) - 5.0F;
        auto maxX             = position.x + size.width * 0.5F;
        auto tipEdge          = Panel::Edge::TOP;
        auto tipPosition      = MAX(0.5F, 0.5F + (maxX - right) / (size.width - 80.0F));

        // Determine tip location based on tooltip size & viewport boundaries
        if (position.y - offset - size.height < bottom)
        {
            if (position.y + offset + size.height < top)
            {
                position.y += offset;
                tipEdge = Panel::Edge::BOTTOM;
            }
            else
            {
                position.x -= offset;
                tipEdge     = Panel::Edge::RIGHT;
                tipPosition = 0.5F;  // TODO: dynamic tip position would be nice
            }
        }
        else
        {
            position.y -= offset;
        }

        // NOTE: The magic number 80.0 is the panel's border width * 2 + tip width
        _inventoryTooltip->setTip(tipEdge, tipPosition);
        _inventoryTooltip->setPosition(position);
        _inventoryTooltip->setSize(size.width, size.height);  // Tip changed = minimum size changed so we gotta reset it
        _inventoryTooltip->anchorToTip();
    }
}

void GameGui::showInventoryTooltipForPoint(const Point& point)
{
    if (!_draggingItemSprite)
    {
        auto container = getItemContainerAtScreenPoint(point);

        if (container)
        {
            auto item = container->getItemAtScreenPoint(point);

            if (item)
            {
                showInventoryTooltip(item);
                return;
            }
        }
    }

    showInventoryTooltip(nullptr);
}

void GameGui::showInventoryTooltip(ItemSprite* sprite)
{
    if (_inventoryTooltipOwner == sprite)
    {
        if (sprite)
        {
            // Update if sprite position has changed
            if (_inventoryTooltipOwner->getWorldPosition() != _tooltipOwnerPosition)
            {
                updateInventoryTooltip();
            }
        }

        return;
    }

    _inventoryTooltipOwner = sprite;  // Weak ref

    if (!sprite)
    {
        _inventoryTooltip->setVisible(false);
        return;
    }

    // Create tooltip components
    auto titleLabel = MultiLabel::createWithBMFont("console+hd.fnt", sprite->getItem()->getTitle());
    titleLabel->setScale(0.75F);
    titleLabel->setColor(Color3B::BLACK);
    std::vector<Node*> components;
    sprite->getTooltipComponents(components);
    std::reverse(components.begin(), components.end());
    components.push_back(titleLabel);

    // Create content pane
    auto content = Node::create();
    content->setCascadeOpacityEnabled(true);
    auto padding = 10.0F;
    auto width   = 0.0F;
    auto height  = 0.0F;

    for (ssize_t i = 0; i < components.size(); i++)
    {
        auto component = components[i];
        component->setAnchorPoint(Point::ANCHOR_MIDDLE_BOTTOM);
        component->setPosition(0.0F, height);
        content->addChild(component);
        width = MAX(width, math_util::getScaledWidth(component));
        height += math_util::getScaledHeight(component);

        if (i + 1 < components.size())
        {
            height += padding;
        }
    }

    _inventoryTooltip->removeChildByName("content");
    _inventoryTooltip->addChild(content, 1, "content");
    _inventoryTooltip->updateLayout();
    updateInventoryTooltip({width + padding * 2.0F, height + padding * 2.0F});
    auto& size = _inventoryTooltip->getContentSize();
    content->setPosition(size.width * 0.5F, padding);
    _inventoryTooltip->setVisible(true);
}

bool GameGui::closeActiveWindow()
{
    if (_gameMenu)
    {
        toggleGameMenu();
        return true;
    }

    if (_dialog)
    {
        _dialog->cancel();  // Close dialog gracefully
        return true;
    }

    if (_guiWindow->getActivePanelType() != GameGuiWindow::PanelType::NONE)
    {
        _guiWindow->hide();
        return true;
    }

    if (_gameMap->isActive())
    {
        toggleMap();  // Also updates button color
        return true;
    }

    if (isTeleportActive())
    {
        hideTeleportInterface();
        return true;
    }

    return false;
}

void GameGui::toggleFeed()
{
    _messageWindow->toggle();
}

void GameGui::toggleGameMenu()
{
    if (_gameMenu)
    {
        _gameMenu->removeFromParent();
        _gameMenu = nullptr;
        return;
    }

    // 0x100064DA2: Create gradient
    _gameMenu = LayerGradient::create(color_util::rgbaToColor(0x42424282), color_util::rgbaToColor(0x00000082));
    addChild(_gameMenu, 21);

    // 0x100064E3E: Create leave button
    auto leaveButton = MenuItemLabel::create(Label::createWithBMFont("menu.fnt", "Leave game"));
    leaveButton->setScale(0.6F);
    leaveButton->setCallback([=](Object*) {
        AudioManager::getInstance()->playButtonSfx();
        toggleGameMenu();
        GameManager::getInstance()->leaveGame();
    });

    // 0x100064EC0: Create cancel button
    auto cancelButton = MenuItemLabel::create(Label::createWithBMFont("menu.fnt", "Cancel"));
    cancelButton->setScale(0.6F);
    cancelButton->setCallback([=](Object*) {
        AudioManager::getInstance()->playButtonSfx();
        toggleGameMenu();
    });

    // 0x100064DC9: Create menu panel
    auto panel = Panel::createWithStyle("v2-opaquer/brass");
    panel->setContentSize({600.0F, 200.0F});
    panel->setPosition(_director->getWinSize() * 0.5F);
    panel->setAnchorPoint(Point::ANCHOR_MIDDLE);
    _gameMenu->addChild(panel, 1);

    // 0x100064F38: Create menu
    auto menu = Menu::createWithArray({leaveButton, cancelButton});
    menu->alignItemsVerticallyWithPadding(10.0F);
    menu->setPosition(panel->getContentSize() * 0.5F + Vec2::UNIT_Y * 10.0F);
    panel->addChild(menu, 2);
}

void GameGui::toggleMap()
{
    _gameMap->toggle();
    _mapButton->setColor(_gameMap->isActive() ? Color3B::YELLOW : Color3B::WHITE);
}

void GameGui::toggleProtectorRangeVisibility()
{
    if (Player::getMain()->canSeeProtectorRanges())
    {
        _protectorRangeVisible = !_protectorRangeVisible;
        AudioManager::getInstance()->playButtonSfx();
    }
}

void GameGui::setHudVisible(bool visible)
{
    // NOTE: Originally, console button & chat window stayed visible...was there a reason?
    _messageWindow->setVisible(visible);
    _primaryHotbar->setVisible(visible);
    _hudNode->setVisible(visible);
    _hudButtonsNode->setVisible(visible);
    _consoleButton->setVisible(visible);
    _mapButton->setVisible(visible);
    _profileButton->setVisible(visible);
}

void GameGui::showTeleportInterface(BaseBlock* block)
{
    _guiWindow->hide();
    closeActiveWindow();
    setHudVisible(false);
    _teleportPanel->showFromBlock(block);
    // FIXME: Calling this function directly won't cause haze to activate
}

void GameGui::hideTeleportInterface()
{
    setHudVisible(true);
    _teleportPanel->setVisible(false);
    _eventDispatcher->dispatchCustomEvent(events::kZoneTeleportDeactivated);
}

void GameGui::showTeleportZones(const std::string& type, const std::vector<ZoneSearchInfo>& data)
{
    _teleportPanel->showZones(type, data);
}

void GameGui::showAlert(const std::string& text)
{
    // Add to pending alerts if not enough time has passed since the previous alert
    if (utils::gettime() <= _lastAlertShownAt + MIN_ALERT_INTERVAL)
    {
        if (text != _lastAlertShown)
        {
            _pendingAlerts.push_back(text);
        }

        return;
    }

    // Create and display alert label
    auto label = MultiLabel::createWithBMFont("console-shadow+hd.fnt", text);
    label->setMaxLineWidth(label->getBMFontSize() * label->getFontScaleAdjustment() * 50.0F);  // 30 for small screen
    auto& winSize = _director->getWinSize();
    label->setPosition(math_util::positionInViewport(0.5F, 0.4F));
    label->setOpacity(0);
    auto duration = text.length() > 50 ? 7.0F : 4.0F;
    auto moveUp   = MoveBy::create(duration, Vec2::UNIT_Y * 40.0F);
    auto fadeIn   = FadeIn::create(duration * 0.333F);
    auto delay    = DelayTime::create(duration * 0.333F);
    auto fadeOut  = FadeOut::create(duration * 0.333F);
    auto cleanup  = CallFuncN::create(&Node::removeFromParent);
    auto sequence = Sequence::create({fadeIn, delay, fadeOut, cleanup});
    label->runAction(Spawn::createWithTwoActions(moveUp, sequence));
    addChild(label, 9);
    AudioManager::getInstance()->playSfx("notification", 1.0F, 0.0F, 0.21F);
    _lastAlertShown   = text;
    _lastAlertShownAt = utils::gettime();
}

void GameGui::showAlert(const Value& data)
{
    // TODO: implement noAlert

    if (data.getType() == Value::Type::MAP)
    {
        auto& config = data.asValueMap();

        if (config.contains("sections"))
        {
            if (_dialog)
            {
                _pendingNotifications.push_back(config);
            }
            else
            {
                showDialog(config);
            }
        }
    }
    else if (data.getType() == Value::Type::STRING)
    {
        showAlert(data.asString());
    }
}

void GameGui::showBigAlert(const std::string& title, const std::string& subtitle, const std::string& image, bool bottom)
{
    // 0x1000615B8: Fade out and remove existing big alert nodes
    auto& children = _announcementsNode->getChildren();

    for (ssize_t i = 0; i < children.size(); i++)
    {
        auto child = children[i];

        if (child->getTag() == BIG_ALERT_TAG)
        {
            child->stopAllActions();
            ax_util::fadeOutAndRemove(child, 0.2F);
            child->setTag(0);  // Prevent from running twice
        }
    }

    // 0x1000616E0: Create title label
    auto titleLabel = Label::createWithBMFont("menu.fnt", title);
    titleLabel->setPosition(math_util::positionInViewport(0.5F, bottom ? 0.2F : 0.75F));
    titleLabel->setScale(bottom ? 0.3F : 0.4F);
    titleLabel->setOpacity(0);
    _announcementsNode->addChild(titleLabel, 2, BIG_ALERT_TAG);
    ax_util::runFadeSequence(titleLabel, 0.2F, 2.5F, 1.0F);
    titleLabel->runAction(ScaleBy::create(3.7F, 1.2F));

    // 0x1000618FC: Create subtitle label
    if (!subtitle.empty())
    {
        auto subtitleLabel = MultiLabel::createWithBMFont("console-shadow+hd.fnt", subtitle);
        subtitleLabel->setPosition(titleLabel->getPositionX(),
                                   titleLabel->getPositionY() - math_util::getScaledHeight(titleLabel) - 10.0F);
        subtitleLabel->setScale(0.75F);
        subtitleLabel->setColor(color_util::rgbToColor(0xE6E6E6));
        subtitleLabel->setOpacity(0);
        _announcementsNode->addChild(subtitleLabel, 2, BIG_ALERT_TAG);
        ax_util::runFadeSequence(subtitleLabel, 0.2F, 2.5F, 1.0F);
        subtitleLabel->runAction(ScaleBy::create(3.7F, 1.2F));
    }

    // 0x100061AEA: Create image sprite
    if (!image.empty())
    {
        if (auto frame = SpriteFrameCache::getInstance()->getSpriteFrameByName(image))
        {
            auto sprite = Sprite::createWithTexture(frame->getTexture(), frame->getRect());
            sprite->setAnchorPoint(Point::ANCHOR_MIDDLE_BOTTOM);
            sprite->setPosition(titleLabel->getPositionX(),
                                titleLabel->getPositionY() + titleLabel->getContentSize().height * 0.5F + 20.0F);
            sprite->setOpacity(0);
            _announcementsNode->addChild(sprite, 2, BIG_ALERT_TAG);
            auto fadeIn    = FadeIn::create(0.2F);
            auto delayTime = DelayTime::create(2.5F);
            auto fadeOut   = FadeOut::create(1.0F);
            auto callFunc  = CallFuncN::create(&Node::removeFromParent);
            auto sequence  = Sequence::create({fadeIn, delayTime, fadeOut, callFunc});
            auto scaleBy   = ScaleBy::create(3.0F, 1.2F);
            sprite->runAction(Spawn::createWithTwoActions(sequence, scaleBy));
        }
    }
}

void GameGui::showBigAlert(const Value& data, bool bottom)
{
    if (data.getType() == Value::Type::MAP)
    {
        auto& map     = data.asValueMap();
        auto title    = map_util::getString(map, "t");
        auto subtitle = map_util::getString(map, "t2");
        auto image    = map_util::getString(map, "i");
        showBigAlert(title, subtitle, image, bottom);
    }
    else
    {
        // Assume string
        showBigAlert(data.asString(), "", "", bottom);
    }
}

void GameGui::showPlayerAlert(const Value& data)
{
    _messageWindow->addMessage(data.asStringRef(), Color3B::YELLOW, CHAT_NOTIFICATION_SOUND, 0.21F);
}

void GameGui::showPeerAccomplishmentAlert(const Value& data)
{
    _messageWindow->addMessage(data.asStringRef(), Color3B::ORANGE, CHAT_NOTIFICATION_SOUND, 0.21F);
}

void GameGui::showWarningAlert(const Value& data)
{
    _messageWindow->addMessage(data.asStringRef(), Color3B::ORANGE, CHAT_NOTIFICATION_SOUND, 0.21F);
    AudioManager::getInstance()->playSfx("karma-negative");
}

void GameGui::showAccomplishmentAlert(const Value& data)
{
    showBigAlert(data, true);
    AudioManager::getInstance()->playSfx("sfx-flourish-1", 1.0F, 0.0F, 0.6F);
}

void GameGui::showAchievementAlert(const Value& data)
{
    if (data.getType() == Value::Type::MAP)
    {
        auto& map   = data.asValueMap();
        auto title  = map_util::getString(map, "title");
        auto points = map_util::getInt32(map, "points");
        showAchievementAlert(title, points);
    }
    else
    {
        // Assume string
        showAchievementAlert(data.asString(), 1);
    }
}

void GameGui::showAchievementAlert(const std::string& title, int32_t points)
{
    // Create root node
    auto node = Node::create();
    node->setPosition(math_util::positionInViewport(0.5F, 0.25F));
    node->setTag(ACHIEVEMENT_ALERT_TAG);
    addChild(node, 8);

    // Create achievement panel
    auto panel = Panel::createWithStyle("v2-opaquer/brass");
    panel->setSize(460.0F, 160.0F);
    panel->setAnchorPoint(Point::ANCHOR_MIDDLE);
    panel->setCascadeOpacityEnabled(true);
    panel->setOpacity(0);
    node->addChild(panel);
    auto panelCenter = panel->getContentSize() * 0.5F;

    // Create header label
    auto label = MultiLabel::createWithBMFont("console+hd.fnt", "New achievement:");
    label->setPosition(panelCenter.x, panelCenter.y + 15.0F);
    label->setColor(color_util::rgbToColor(0xFFDC0A));
    panel->addChild(label, 9);

    // Create achievement title label
    auto titleLabel = Label::createWithBMFont("menu.fnt", title);
    titleLabel->setPosition(panelCenter.x, panelCenter.y - 15.0F);
    titleLabel->setScale(MIN(0.5F, (panel->getContentSize().width - 60.0F) / titleLabel->getContentSize().width));
    panel->addChild(titleLabel, 9);

    // Create trophy sprite
    auto trophy = Sprite::createWithSpriteFrameName("banners/badge-trophy");
    trophy->setAnchorPoint(Point::ANCHOR_MIDDLE_BOTTOM);
    trophy->setPositionY(48.0F);
    trophy->setCascadeOpacityEnabled(true);
    trophy->setScale(0.0F);
    node->addChild(trophy, 1);

    // Create XP label
    auto xpLabel = Label::createWithBMFont("menu.fnt", std::format("+{} xp", points));
    xpLabel->setScale(0.6F);
    xpLabel->setPosition(trophy->getContentSize() * 0.5F);
    trophy->addChild(xpLabel);

    // Run action sequences
    auto delay = MAX(0.0F, _nextAchievementDisplayAt - utils::gettime());
    panel->runAction(Sequence::create({
        DelayTime::create(delay),
        CallFunc::create([] { AudioManager::getInstance()->playSfx("sfx-flourish-1", 1.0F, 0.0F, 0.6F); }),
        FadeIn::create(1.0F),
        DelayTime::create(4.0F),
        FadeOut::create(1.0F),
        CallFuncN::create(&Node::removeFromParent)}));
    trophy->runAction(Sequence::create({
        DelayTime::create(delay + 0.5F),
        EaseBounceOut::create(ScaleTo::create(1.0F, 1.0F)),
        DelayTime::create(3.5),
        FadeOut::create(1.0F),
        CallFuncN::create(&Node::removeFromParent)}));
    _nextAchievementDisplayAt = utils::gettime() + delay + 6.0F;
}

Dialog* GameGui::showDialog(const ValueMap& config, Dialog::Callback callback)
{
    if (_dialog)
    {
        return nullptr;  // Don't show if a dialog is already active
    }

    if (_dialog = Dialog::createWithConfig(config))
    {
        _dialog->retain();
        _dialog->setOkCallback(callback);
        addChild(_dialog, 9);
    }

    return _dialog;
}

Dialog* GameGui::showDialog(const ValueMap& config, BaseBlock* block)
{
    if (auto* dialog = showDialog(config))
    {
        auto x = block->getX();
        auto y = block->getY();
        dialog->setTargetBlock(block);
        dialog->setOkCallback([=](Dialog* dialog) {
            auto values = dialog->getInputValues();
            GameManager::getInstance()->sendMessage(MessageIdent::BLOCK_USE, x, y, 2, values);  // 2 = front
        });  // 0x10006863F

        // Load input values from meta block if dialog targets metadata
        if (map_util::getString(config, "target") == "meta")
        {
            if (auto* metaBlock = _zone->getMetaBlockAt(x, y))
            {
                dialog->setInputValues(metaBlock->getMetadata());
                auto* item = metaBlock->getItem();

                if (!item->isUsableType(UseType::SIGN))
                {
                    // NOTE: I'm not sure what the original intent here was
                    // because this pretty much only works for guild obelisks
                    // since most other blocks target the mod for visual changes.
                    dialog->setChangeCallback([=](Dialog* dialog) {
                        auto metadata = dialog->getInputValuesAsMetadata();
                        metadata["p"] = Player::getMain()->getPlayerId();  // Inject owner ID
                        _zone->setMetaBlock(x, y, item, metadata);
                    });
                }
            }
        }
    }

    return _dialog;
}

Dialog* GameGui::showSimpleDialog(const ValueMap& section, Dialog::Callback callback)
{
    ValueMap config;
    config["sections"] = array_util::arrayOf(section);
    return showDialog(config, callback);
}

Dialog* GameGui::showConfirmDialog(const std::string& title, Dialog::Callback callback)
{
    auto section = map_util::mapOf("title", title);
    auto config  = map_util::mapOf("actions", "yesno");
    config["sections"] = array_util::arrayOf(section);
    return showDialog(config, callback);
}

void GameGui::hideDialog()
{
    if (_dialog)
    {
        _dialog->removeFromParent();
        _dialog->release();
        _dialog = nullptr;
    }
}

bool GameGui::isPointInGui(const Point& point) const
{
    if (_gameMenu || isTeleportActive() || _draggingItemSprite)
    {
        return true;
    }

    std::vector<Node*> nodes = {_profileButton, _inventoryButton, _craftingButton, _socialButton,
                                _worldButton,   _shopButton,      _primaryHotbar,  _consoleButton,
                                _mapButton,     _guiWindow,       _dialog};

    if (_messageWindow->isWindowed())
    {
        nodes.push_back(_messageWindow);
    }

    for (auto& node : nodes)
    {
        if (node && ax_util::isNodeVisible(node))
        {
            Rect rect;
            rect.size = node->getContentSize();

            if (rect.containsPoint(node->convertToNodeSpace(point)))
            {
                return true;
            }
        }
    }

    return false;
}

bool GameGui::isTeleportActive() const
{
    return _teleportPanel->isVisible();
}

const char* GameGui::getRespawnMessage() const
{
#ifdef AX_PLATFORM_PC
    return "Press space bar to respawn.";
#else
    return "Tap the screen to respawn.";
#endif
}

std::string GameGui::getPositionDescription() const
{
    auto player    = Player::getMain();
    auto position  = player->getBlockPositionPoint();
    auto x         = (int16_t)(_zone->getBlocksWidth() * -0.5F + position.x);
    auto longitude = x == 0 ? "center" : x > 0 ? "east" : "west";
    auto depth     = (int16_t)(position.y - (_zone->getBiomeType() == Biome::DEEP ? -1000.0F : 200.0F));
    auto test      = depth > 0 ? ":down:" : ":up:";
    return std::format("{} {} {}{}m", abs(x), longitude, test, abs(depth));
}

Point GameGui::getGuiWindowPosition(bool alignRight) const
{
    auto x = alignRight ? _primaryHotbar->getBoundingBox().getMinX() : _profileButton->getPositionX() + _panelMargin;
    auto y = _profileButton->getBoundingBox().getMinY() + 10.0F;
    return Point(x, y);
}

void GameGui::setActiveItemSprite(InventoryItemSprite* sprite)
{
    if (_activeItemSprite == sprite)
    {
        return;
    }

    // Reset current item sprite
    if (_activeItemSprite)
    {
        _topSpriteLayer->removeChild(_activeItemSprite, false);
        _activeItemSprite->getInventoryItem()->update();
    }

    // Set new item sprite
    if (sprite)
    {
        auto parent = sprite->getParent();

        if (parent)
        {
            auto position = parent->convertToWorldSpace(sprite->getPosition());
            parent->removeChild(sprite, false);
            sprite->setPosition(_topSpriteLayer->convertToNodeSpace(position));
        }

        _topSpriteLayer->addChild(sprite);
    }

    _activeItemSprite = sprite;
}

void GameGui::updateHotbar()
{
    auto cache           = SpriteFrameCache::getInstance();
    auto slotFrame       = cache->getSpriteFrameByName("inventory-slot");
    auto activeSlotFrame = cache->getSpriteFrameByName("inventory-slot-highlighted");
    auto activeSlot      = Player::getMain()->getActiveHotbarSlot();
    auto& slotSprites    = _primaryHotbar->getSlotSprites();

    for (auto i = 0; i < slotSprites.size(); i++)
    {
        auto sprite = slotSprites[i];
        sprite->setSpriteFrame(i == activeSlot ? activeSlotFrame : slotFrame);
    }
}

void GameGui::onGuiWindowPanelChanged()
{
    auto type = _guiWindow->getActivePanelType();
    _inventoryButton->setSpriteFrame(type == GameGuiWindow::PanelType::INVENTORY ? "hud/bubble-top-highlight"
                                                                                 : "hud/bubble-top");
    _craftingButton->setSpriteFrame(type == GameGuiWindow::PanelType::CRAFTING ? "hud/bubble-top-chop-highlight"
                                                                               : "hud/bubble-top-chop");
}

void GameGui::onHealthChanged(float health, float maxHealth)
{
    _healthBar->setMaxValue(maxHealth);
    _healthBar->setValue(health);
    _deathLabel->setVisible(health <= 0.0F);
}

void GameGui::onSteamChanged(float steam)
{
    auto ceiled = (int)ceilf(steam);
    _steamLabel->setString(std::format("{}:gauge:", ceiled));
}

void GameGui::onSteamCooldownBegan()
{
    _steamLabel->setColor(Color3B::RED);
}

void GameGui::onSteamCooldownEnded()
{
    _steamLabel->setColor(Color3B::WHITE);
}

void GameGui::onDeathMessageChanged(const std::string& deathMessage)
{
    _deathLabel->setString(deathMessage);
}

void GameGui::onPlayerCountChanged()
{
    auto count = _zone->getPeerCount();
    _socialLabel->setString(std::to_string(count + 1));
}

void GameGui::onPlayerAccessoriesChanged(Player* player)
{
    _healthBar->setMaxValue(player->getMaxHealth());
    updateAccessoryBar();
}

void GameGui::onPlayerSkillChanged()
{
    // TODO: it'd be neater to check if stamina changed
    _healthBar->setMaxValue(Player::getMain()->getMaxHealth());
}

void GameGui::onPlayerAppearanceChanged(const ValueMap& data)
{
    _avatarPicture->updateAppearance(data);
    _avatarPicture->showHeadOnly();
}

bool GameGui::onTouchBegan(Touch* touch, Event* event)
{
    auto point     = touch->getLocation();
    auto container = getItemContainerAtScreenPoint(point);

    if (container)
    {
        auto item = container->getItemAtScreenPoint(point);

        if (item)
        {
            item->activate();

            if (container == _primaryHotbar)
            {
                item->setScale(item->getScale() * 1.05F);  // TODO: find out how this actually happens
                AudioManager::getInstance()->playButtonSfx();
            }
        }

        return true;
    }

    return false;
}

void GameGui::onTouchMoved(Touch* touch, Event* event)
{
    if (_activeItemSprite)
    {
        _activeItemSprite->setPosition(_topSpriteLayer->convertToNodeSpace(touch->getLocation()));
        _draggingItemSprite = true;
    }
}

void GameGui::onTouchEnded(Touch* touch, Event* event)
{
    if (!_activeItemSprite)
    {
        return;
    }

    auto source = _activeItemSprite->getInventoryItem();

    // Update hotbar selection
    if (!_draggingItemSprite)
    {
        if (source->getContainer() == ContainerType::HOTBAR)
        {
            Player::getMain()->setActiveHotbarSlot(source->getSlot());
        }

        setActiveItemSprite(nullptr);
        return;
    }

    _draggingItemSprite = false;

    if (source->getContainer() == ContainerType::NONE || source->getContainer() == ContainerType::HIDDEN)
    {
        setActiveItemSprite(nullptr);
        return;
    }

    // Drag item to new container
    auto point     = _topSpriteLayer->convertToNodeSpace(touch->getLocation());
    auto container = getItemContainerAtScreenPoint(point);

    if (!container || !container->isOrganizable())
    {
        setActiveItemSprite(nullptr);
        return;
    }

    auto type = getTypeForItemContainer(container);

    // Items are sorted; don't do anything if we're dragging from inventory to inventory
    if (type == ContainerType::INVENTORY && source->getContainer() == ContainerType::INVENTORY)
    {
        setActiveItemSprite(nullptr);
        return;
    }

    auto slot = container->getSlotAtScreenPoint(point);

    if (slot == -1)
    {
        setActiveItemSprite(nullptr);
        return;
    }

    auto item = source->getItem();

    // If there's already an item in the target slot, swap the items
    if (auto sprite = static_cast<InventoryItemSprite*>(container->getItemAtSlot(slot)))
    {
        sprite->getInventoryItem()->moveToContainer(source->getContainer(), source->getSlot());
    }

    auto oldContainer = source->getContainer();
    source->moveToContainer(type, slot);
    Player::getMain()->updateInventory();
    setActiveItemSprite(nullptr);
}

void GameGui::onWindowResized()
{
    auto viewport      = _director->getSafeAreaRect();
    auto viewportScale = viewport.size / _director->getWinSize();
    auto contentScalar = clampf(MIN(viewportScale.x, viewportScale.y), 0.8F, 1.0F);
    auto left          = viewport.getMinX();
    auto bottom        = viewport.getMinY();
    auto right         = viewport.getMaxX();
    auto top           = viewport.getMaxY();

    // Update elements
    _profileButton->setPosition(left, top);
    _nameLabel->setPosition(_profileButton->getBoundingBox().getMaxX() + _panelMargin, top - _panelMargin);
    _zoneLabel->setPosition(_nameLabel->getPositionX(), _nameLabel->getBoundingBox().getMinY() - 5.0F);
    _positionLabel->setPosition(_zoneLabel->getPositionX(), _zoneLabel->getBoundingBox().getMinY() - 5.0F);
    _hudButtonsNode->setPosition(right - _panelMargin - _itemSize * 1.25F, top);
    _mapButton->setPosition(right, bottom);
    _consoleButton->setPosition(left, bottom);
    _messageWindow->onWindowResized();
    _primaryHotbar->setPosition(right - _panelMargin, top - _panelMargin);
    _guiWindow->updatePosition();
    _gameMap->updatePosition();
    _teleportPanel->setScale(contentScalar);
    updateInventoryTooltip();

    if (_dialog)
    {
        _dialog->updatePosition();
    }
}

}  // namespace opendw
