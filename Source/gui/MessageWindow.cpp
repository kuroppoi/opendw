#include "MessageWindow.h"

#include "gui/widget/MultiLabel.h"
#include "gui/widget/Panel.h"
#include "gui/widget/SpriteButton.h"
#include "gui/GameGui.h"
#include "util/ColorUtil.h"
#include "util/MathUtil.h"
#include "AudioManager.h"

#define VIEWPORT_PADDING     10.0F  // Minimum distance between message window edge and viepwort edge
#define MAX_MESSAGE_HISTORY  50  // 10, 30, 50 or 100 depending on device type? Originally 100 but we can't scroll anyway
#define BUTTON_PERSIST_TIME  5.0   // Time in seconds until option buttons fade out after not using them
#define MESSAGE_PERSIST_TIME 7.0   // Time in seconds until messages fade out in unwindowed mode
#define MESSAGE_PADDING      4.0F  // Padding between messages
#define BASE_MESSAGE_SCALE   0.73F
#define CLIPPING_INSET       24.0F
#define MIN_WIDTH            200.0F
#define MIN_HEIGHT           100.0F
#define DEBUG_DRAW_SAFE_AREA 0

// UserDefault keys
#define FONT_SIZE_PREF "chatFontSize"
#define WINDOWED_PREF  "messagesWindowed"
#define POSITION_PREF  "messagesPosition"
#define SIZE_PREF      "messagesSize"

USING_NS_AX;

namespace opendw
{

static Vec2 getVec2ForKey(const char* key, Vec2 defaultValue)
{
    auto data = UserDefault::getInstance()->getLargeIntForKey(key, -1);

    if (data == -1)
    {
        return defaultValue;
    }

    auto x = std::bit_cast<float>((int32_t)((data >> 32) & 0xFFFFFFFF));
    auto y = std::bit_cast<float>((int32_t)(data & 0xFFFFFFFF));
    return (std::isnan(x) || std::isnan(y)) ? defaultValue : Vec2(x, y);
}

static void setVec2ForKey(const char* key, const Vec2& vec)
{
    auto x = std::bit_cast<int32_t>(vec.x);
    auto y = std::bit_cast<int32_t>(vec.y);
    UserDefault::getInstance()->setLargeIntForKey(key, ((int64_t)x << 32) | y);
}

bool MessageWindow::init()
{
    if (!Node::init())
    {
        return false;
    }

    // TODO: finish

#if DEBUG_DRAW_SAFE_AREA
    _debugNode = DrawNode::create();
    addChild(_debugNode);
#endif

    // Create clipping node
    _clippingNode = ClippingRectangleNode::create();
    addChild(_clippingNode, 1);

    // Create message node
    _messageNode = Node::create();
    _messageNode->setAnchorPoint(Point::ZERO);
    _clippingNode->addChild(_messageNode, 1);

    // Create window panel
    _panel = Panel::createWithStyle("v2-transparent/brass");
    _panel->setBorderScale(0.7F);
    addChild(_panel, 2);

    // Create panel background
    _panelBackground = Sprite::createWithSpriteFrameName("white");
    _panelBackground->setAnchorPoint(Point::ANCHOR_BOTTOM_LEFT);
    _panelBackground->setOpacity(100);
    _panelBackground->setColor(Color3B::BLACK);
    _panelBackground->setPosition(10.0F, 10.0F);
    addChild(_panelBackground);

    // Create resize button
    _resizeButton = SpriteButton::createWithBackground("tabs/background/tiny", "hud/icon-resize");
    _resizeButton->setScale(0.6F);
    _resizeButton->setAnchorPoint(Point::ZERO);
    _resizeButton->setColor(color_util::rgbToColor(0xD68901));
    _resizeButton->setCascadeColorEnabled(true);
    _resizeButton->setDragCallback([=](Point point) {
        // NOTE: The button NEEDS to move with the window or this code will break!
        setWindowSize(convertToNodeSpace(point + _panel->getContentSize() - _resizeButton->getPosition()));
        _preferredSize = _panel->getContentSize();
        setVec2ForKey(SIZE_PREF, _preferredSize);
        _lastShowedOptionsAt = utils::gettime();
    });
    addChild(_resizeButton, 3);

    // Create move button
    _moveButton = SpriteButton::createWithBackground("tabs/background/tiny", "hud/icon-move");
    _moveButton->setScale(_resizeButton->getScale());
    _moveButton->setAnchorPoint(Point::ZERO);
    _moveButton->setColor(_resizeButton->getColor());
    _moveButton->setCascadeColorEnabled(true);
    _moveButton->setDragCallback([=](Point point) {
        point -= _moveButton->getPosition();
        auto viewport = getSafeAreaRect(point, _panel->getContentSize());
        auto min      = viewport.origin;
        auto max      = viewport.origin + viewport.size;
        point         = point.getClampPoint(min, max - _panel->getContentSize());

        // TODO: add horizontal support maybe
        if (point.y < min.y)
        {
            point.y = min.y;
        }
        else if (point.y + _preferredSize.height > max.y)
        {
            point.y = MAX(min.y, max.y - _preferredSize.height);
        }

        setPosition(point);
        setWindowSize(_preferredSize);
        _preferredPosition = _position;
        setVec2ForKey(POSITION_PREF, _preferredPosition);
        _lastShowedOptionsAt = utils::gettime();
    });
    addChild(_moveButton, 3);

    // Create font size button
    _fontSizeButton = SpriteButton::createWithBackground("tabs/background/tiny", "hud/icon-font");
    _fontSizeButton->setScale(_resizeButton->getScale());
    _fontSizeButton->setAnchorPoint(Point::ZERO);
    _fontSizeButton->setColor(_resizeButton->getColor());
    _fontSizeButton->setCascadeColorEnabled(true);
    _fontSizeButton->setCallback([=]() {
        setFontSize(_fontSize + 1);
        _lastShowedOptionsAt = utils::gettime();
    });
    addChild(_fontSizeButton, 3);

    // Load user prefs
    auto* prefs          = UserDefault::getInstance();
    _windowed            = prefs->getBoolForKey(WINDOWED_PREF);
    _fontSize            = prefs->getIntegerForKey(FONT_SIZE_PREF) % 3;
    _preferredPosition   = getVec2ForKey(POSITION_PREF, {10.0F, 100.0F});
    _preferredSize       = getVec2ForKey(SIZE_PREF, {350.0F, 600.0F});
    _lastShowedOptionsAt = utils::gettime();
    _panelOpacity        = _windowed ? 1.0F : 0.0F;
    _buttonOpacity       = _panelOpacity;
    updateFontSize();
    // NOTE: onWindowResized() is called by GameGui
    return true;
}

void MessageWindow::update(float deltaTime)
{
    MathUtil::smooth(&_offset, -_lastMessagePosition, deltaTime, 1.0F / 7.0F);
    _messageNode->setPosition(CLIPPING_INSET, CLIPPING_INSET + _offset);
    auto time = utils::gettime();

    // Update message opacity
    for (auto& message : _messages)
    {
        auto opacity = (_windowed || time < message.createdAt + MESSAGE_PERSIST_TIME) ? 1.0F : 0.0F;
        MathUtil::smooth(&message.opacity, opacity, deltaTime, 1.0F / 14.0F);
        message.label->setOpacity((uint8_t)(message.opacity * 255.0F));
        message.label->setVisible(message.label->getOpacity() > 0);
    }

    // Update panel opacity
    MathUtil::smooth(&_panelOpacity, _windowed ? 1.0F : 0.0F, deltaTime, 1.0F / 14.0F);
    _panel->setOpacity((uint8_t)(_panelOpacity * 255));
    _panel->setVisible(_panel->getOpacity() > 0);
    _panelBackground->setOpacity((uint8_t)(_panelOpacity * 100));
    _panelBackground->setVisible(_panelBackground->getOpacity() > 0);

    // Update button opacity
    if (_windowed)
    {
        auto opacity = (time > _lastShowedOptionsAt + BUTTON_PERSIST_TIME) ? 0.0F : 1.0F;
        MathUtil::smooth(&_buttonOpacity, opacity, deltaTime, 1.0F / 7.0F);
    }
    else
    {
        _buttonOpacity = MIN(_buttonOpacity, _panelOpacity);
    }

    auto buttonOpacity = (uint8_t)(_buttonOpacity * 255);
    _resizeButton->setOpacity(buttonOpacity);
    _resizeButton->setVisible(buttonOpacity > 0);
    _moveButton->setOpacity(buttonOpacity);
    _moveButton->setVisible(buttonOpacity > 0);
    _fontSizeButton->setOpacity(buttonOpacity);
    _fontSizeButton->setVisible(buttonOpacity > 0);

    // Draw debug area
#if DEBUG_DRAW_SAFE_AREA
    _debugNode->clear();

    if (_windowed)
    {
        auto rect = getSafeAreaRect();
        rect.origin -= _position;
        _debugNode->drawRect(rect.origin, rect.origin + rect.size, Color4F::RED, 2.0F);
    }
#endif  // DEBUG_DRAW_SAFE_AREA

    Node::update(deltaTime);
}

void MessageWindow::updateMessages()
{
    auto y = _lastMessagePosition;

    for (size_t i = 0; i < _messages.size(); i++)
    {
        auto* label = _messages[_messages.size() - i - 1].label;
        label->setScale(_messageScale);
        label->setMaxLineWidth(getLineWidth());
        label->setPositionY(y);
        y += math_util::getScaledHeight(label) + MESSAGE_PADDING;
    }
}

void MessageWindow::updateFontSize()
{
    _fontSize %= 3;
    _messageScale = BASE_MESSAGE_SCALE * (1.0F + 0.15F * _fontSize);
    updateMessages();
}

void MessageWindow::updateClippingArea()
{
    Rect rect;
    rect.size = _panel->getContentSize();
    rect.size.height -= CLIPPING_INSET;
    rect.size.width -= 10.0F;

    if (_windowed)
    {
        rect.origin.y += CLIPPING_INSET;
        rect.size.height -= CLIPPING_INSET;
    }

    _clippingNode->setClippingRegion(rect);
    updateMessages();
}

void MessageWindow::toggle()
{
    setWindowed(!_windowed);

    if (_windowed)
    {
        _lastShowedOptionsAt = utils::gettime();
    }
}

void MessageWindow::addMessage(std::string_view message, const Color3B& color, const std::string& sfx, float gain)
{
    // Create message label
    auto* label = MultiLabel::createWithBMFont("console+hd.fnt", message);
    label->setIconsEnabled(false);
    label->setAnchorPoint(Point::ANCHOR_BOTTOM_LEFT);
    label->setColor(color);
    label->setScale(_messageScale);
    label->setMaxLineWidth(getLineWidth());
    _lastMessagePosition -= (math_util::getScaledHeight(label) + MESSAGE_PADDING);
    label->setPositionY(_lastMessagePosition);
    _messageNode->addChild(label);
    _messages.push_back({label, utils::gettime(), _windowed ? 1.0F : 0.0F});

    // 0x10015A586: Delete oldest messages if history limit has been reached
    while (_messages.size() > MAX_MESSAGE_HISTORY)
    {
        auto it = _messages.begin();
        it->label->removeFromParent();
        _messages.erase(it);
    }

    // 0x10015A5EA: Play sound effect
    if (!sfx.empty())
    {
        AudioManager::getInstance()->playSfx(sfx, 1.0F, 0.0F, gain);
    }
}

void MessageWindow::setWindowSize(Size size)
{
    // Clamp size to viewport bounds
    auto viewport = getSafeAreaRect(_position, size);
    size.width    = MAX(MIN_WIDTH, MIN(size.width, viewport.getMaxX() - _position.x));
    size.height   = MAX(MIN_HEIGHT, MIN(size.height, viewport.getMaxY() - _position.y));

    // Update window size
    _panel->setSize(size.width, size.height);
    size = _panel->getContentSize();
    _panelBackground->setContentSize(size - Vec2::ONE * 20.0F);
    auto buttonSize = math_util::getScaledSize(_resizeButton);
    setContentSize({size.width, size.height + buttonSize.height});
    updateClippingArea();

    // Update button positions
    // NOTE: There was originally a vertical layout for smaller screens
    auto bounds = _panel->getBoundingBox();
    _resizeButton->setPosition(bounds.getMaxX() - math_util::getScaledWidth(_resizeButton), bounds.getMaxY());
    _moveButton->setPosition(_resizeButton->getPositionX() - buttonSize.width - 10.0F, _resizeButton->getPositionY());
    _fontSizeButton->setPosition(_moveButton->getPositionX() - buttonSize.width - 10.0F, _moveButton->getPositionY());
}

void MessageWindow::setFontSize(int size)
{
    size %= 3;

    if (_fontSize != size)
    {
        _fontSize = size;
        UserDefault::getInstance()->setIntegerForKey(FONT_SIZE_PREF, size);
        updateFontSize();
    }
}

void MessageWindow::setWindowed(bool windowed)
{
    if (_windowed != windowed)
    {
        _windowed = windowed;
        UserDefault::getInstance()->setBoolForKey(WINDOWED_PREF, windowed);
        updateClippingArea();
    }
}

Rect MessageWindow::getSafeAreaRect() const
{
    return getSafeAreaRect(_position, _panel->getContentSize());
}

Rect MessageWindow::getSafeAreaRect(const Point& position, const Size& size) const
{
    auto rect = _director->getSafeAreaRect();
    rect.origin += Vec2::ONE * VIEWPORT_PADDING;
    rect.size -= Vec2::ONE * VIEWPORT_PADDING * 2.0F;
    rect.size.height -= math_util::getScaledHeight(_resizeButton);

    // Apply HUD area restrictions
    auto* gui   = GameGui::getMain();
    auto bounds = gui->getConsoleButton()->getBoundingBox();

    if (position.x < bounds.getMaxX() && position.x + size.width > bounds.getMinX())
    {
        rect.origin.y = bounds.getMaxY();
        rect.size.height -= (bounds.size.height - VIEWPORT_PADDING);
    }

    bounds = gui->getHudButtonsNode()->getBoundingBox();

    if (position.x < bounds.getMaxX() && position.x + size.width > bounds.getMinX())
    {
        rect.size.height -= (bounds.size.height - VIEWPORT_PADDING);
    }

    return rect;
}

float MessageWindow::getLineWidth() const
{
    return (_clippingNode->getClippingRegion().size.width - 10.0F - _messageNode->getPositionX()) / _messageScale;
}

void MessageWindow::onWindowResized()
{
    auto viewport = getSafeAreaRect(_preferredPosition, _preferredSize);
    auto x        = MAX(viewport.getMinX(), MIN(_preferredPosition.x, viewport.getMaxX() - _preferredSize.width));
    auto y        = MAX(viewport.getMinY(), MIN(_preferredPosition.y, viewport.getMaxY() - _preferredSize.height));
    setPosition(x, y);
    setWindowSize(_preferredSize);
}

}  // namespace opendw
