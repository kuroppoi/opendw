#include "TextField.h"

#include "gui/widget/MultiLabel.h"
#include "gui/widget/Panel.h"
#include "util/AxUtil.h"
#include "util/ColorUtil.h"
#include "util/MathUtil.h"
#include "CommonDefs.h"

#define FAST_CLICK_THRESHOLD 0.3F
#define MAX_CLIPBOARD_LENGTH 256
#define ACTIVE_OPACITY       0xFF
#define INACTIVE_OPACITY     0xC0

USING_NS_AX;

namespace opendw
{

TextField::~TextField()
{
    AX_SAFE_RELEASE(_fontConfiguration);

    if (_active)
    {
        detachWithIME();
    }
}

void TextField::detachIME()
{
    if (sActiveTextField)
    {
        sActiveTextField->detachWithIME();
        sActiveTextField = nullptr;
    }
}

TextField* TextField::create(std::string_view font)
{
    CREATE_INIT(TextField, initWithFont, font);
}

bool TextField::initWithFont(std::string_view font)
{
    if (!Node::init())
    {
        return false;
    }

    // Create font configuration
    _fontConfiguration = BMFontConfiguration::create(font);
    AX_SAFE_RETAIN(_fontConfiguration);

    // Create value clipping node
    _clippingNode = ClippingRectangleNode::create();
    addChild(_clippingNode, 1);

    // Create title label
    _titleLabel = MultiLabel::createWithBMFont(font, "");
    _titleLabel->setAnchorPoint(Point::ANCHOR_BOTTOM_LEFT);
    _titleLabel->setScale(0.85F);
    _titleLabel->setVisible(false);
    addChild(_titleLabel);
    
    // Create hint label
    _hintLabel = MultiLabel::createWithBMFont(font, "");
    _hintLabel->setAnchorPoint(Point::ANCHOR_BOTTOM_LEFT);
    _hintLabel->setScale(0.75F);
    _hintLabel->setVisible(false);
    addChild(_hintLabel);

    // Create value label
    _valueLabel = MultiLabel::createWithBMFont(font, " ");
    _valueLabel->setIconsEnabled(false);
    _valueLabel->setAnchorPoint(Point::ANCHOR_BOTTOM_LEFT);
    _valueLabel->setOpacity(INACTIVE_OPACITY);
    _valueLabel->updateContent();
    _clippingNode->addChild(_valueLabel, 1);

    // Create clipped draw node
    _clippedDrawNode = DrawNode::create();
    _clippingNode->addChild(_clippedDrawNode);

    // Create draw node
    _drawNode = DrawNode::create();
    addChild(_drawNode, 2);

    // Set default configuration
    _selectionIndex = -1;
    setMaxLength(96);
    setWidth(400.0F);
    setPadding(6.0F);
    setTitleColor(color_util::rgbToColor(0xFFDC0A));
    setHintColor(color_util::rgbToColor(0x281401));
    setSelectionColor({0.0F, 0.6F, 1.0F, 0.5F});
    setCascadeOpacityEnabled(true);
    return true;
}

void TextField::onEnter()
{
    Node::onEnter();
    auto touchListener = EventListenerTouchOneByOne::create();
    touchListener->onTouchBegan = AX_CALLBACK_2(TextField::onTouchBegan, this);
    touchListener->onTouchMoved = AX_CALLBACK_2(TextField::onTouchMoved, this);
    addEventListener(touchListener, this);
    _keyListener = EventListenerKeyboard::create();
    _keyListener->onKeyPressed = AX_CALLBACK_2(TextField::onKeyPressed, this);
    addEventListener(_keyListener, this);
    addEventListener(RenderViewImpl::EVENT_WINDOW_UNFOCUSED, AX_CALLBACK_1(TextField::onWindowUnfocused, this));
}

void TextField::onExit()
{
    detachWithIME();
    removeEventListeners();
    _keyListener = nullptr;
    Node::onExit();
}

static float calculateCaretPosition(MultiLabel* label, ssize_t index)
{
    if (index == 0)
    {
        return 0.0F;
    }

    if (index >= label->getStringLength())
    {
        return label->getLetterRect(label->getStringLength() - 1).getMaxX();
    }

    auto left  = label->getLetterRect(index - 1);
    auto right = label->getLetterRect(index);
    return (left.getMaxX() + right.getMinX()) * 0.5F;
}

void TextField::draw(Renderer* renderer, const Mat4& transform, uint32_t flags)
{
    if (_valueDirty)
    {
        _valueLabel->updateContent();
        _valueDirty = false;
    }

    if (_layoutDirty)
    {
        updateLayout();
    }

    _clippedDrawNode->clear();
    _drawNode->clear();
    auto height = _valueLabel->getLineHeight();
    auto caretX = calculateCaretPosition(_valueLabel, _caretPosition);

    // Draw selection rect
    if (hasSelection())
    {
        auto start = MIN(_selectionIndex, _caretPosition);
        auto end   = MAX(_selectionIndex, _caretPosition);
        auto left  = calculateCaretPosition(_valueLabel, start);
        auto right = calculateCaretPosition(_valueLabel, end);
        _clippedDrawNode->drawSolidRect({left, 0.0F}, {right, height}, _selectionColor);
    }

    // Draw caret
    if (_active && fmodf(utils::gettime() - _caretTime, 1.0F) < 0.5F)
    {
        auto& color = _valueLabel->getColor();
        Color4F caretColor(color.r / 255.0F, color.g / 255.0F, color.b / 255.0F, 1.0F);
        _drawNode->drawLine({caretX, 0.0F}, {caretX, height}, caretColor, 1.0F);
    }

    // Update value label offset if necessary
    if (_labelPositionNeedsUpdate)
    {
        auto clipWidth = _clippingNode->getClippingRegion().size.width;

        if (caretX < _currentLabelOffset)
        {
            _currentLabelOffset = caretX;
        }
        else if (caretX > _currentLabelOffset + clipWidth)
        {
            _currentLabelOffset = caretX - clipWidth;
        }

        auto labelWidth     = _valueLabel->getLetterRect(_value.size() - 1).getMaxX();  // Safe; performs bounds check
        _currentLabelOffset = MIN(_currentLabelOffset, MAX(0.0F, labelWidth - clipWidth));
        _valueLabel->setPositionX(_padding - _currentLabelOffset);
        _clippedDrawNode->setPosition(_valueLabel->getPosition());
        _drawNode->setPosition(_valueLabel->getPosition());
        _labelPositionNeedsUpdate = false;
    }

    Node::draw(renderer, transform, flags);
}

void TextField::updateLayout()
{
    auto paddingY = _padding * 0.75F;
    auto currentY = 0.0F;

    // Update hint label
    if (_hintLabel->isVisible())
    {
        _hintLabel->setMaxLineWidth(_width / _hintLabel->getScaleX());
        _hintLabel->setPositionX(_padding);
        currentY += math_util::getScaledHeight(_hintLabel) + paddingY;
    }

    // Update background
    auto lineHeight = _valueLabel->getLineHeight();
    _valueRect = Rect(0.0F, currentY, _width, lineHeight + _padding * 2.0F);
    currentY += paddingY;

    if (_background)
    {
        _background->setPosition(_valueRect.origin);
        _background->setContentSize(_valueRect.size);
    }

    // Update value clipping rect
    Vec2 clippingOffset(_padding, paddingY);
    Rect clippingRect(_valueRect.origin + clippingOffset, _valueRect.size - clippingOffset * 2.0F);
    _clippingNode->setClippingRegion(clippingRect);

    // Update value label
    _valueLabel->setPositionY(currentY);  // X position is managed by caret handler
    currentY += _valueRect.size.height - _padding;

    // Update title label
    if (_titleLabel->isVisible())
    {
        _titleLabel->setPosition(_padding, currentY + paddingY);
        currentY += math_util::getScaledHeight(_titleLabel) + paddingY;
    }

    setContentSize({_width, currentY});
    _layoutDirty = false;
    _labelPositionNeedsUpdate = true;
}

void TextField::updateValueLabel()
{
    if (_password)
    {
        std::string text = _value;  // Explicit copy
        text = text.replace(text.begin(), text.end(), text.length(), '*');
        _valueLabel->setString(text);
    }
    else
    {
        _valueLabel->setString(_value);
    }

    _valueDirty = true;
    _labelPositionNeedsUpdate = true;
}

LayerColor* TextField::useColorBackground(const Color4B& color)
{
    if (_background)
    {
        _background->removeFromParent();
    }

    auto layer = LayerColor::create(color);
    layer->setAnchorPoint(Point::ANCHOR_BOTTOM_LEFT);
    layer->setContentSize(_contentSize);
    _background = layer;
    addChild(layer);
    _layoutDirty = true;
    return layer;
}

Panel* TextField::usePanelBackground(const std::string& style)
{
    if (_background)
    {
        _background->removeFromParent();
    }

    auto* panel = Panel::createWithStyle(style);

    if (panel)
    {
        panel->setAnchorPoint(Point::ANCHOR_BOTTOM_LEFT);
        _background = panel;
        addChild(panel);
    }

    _layoutDirty = true;
    return panel;
}

void TextField::setTextColor(const Color3B& color)
{
    _valueLabel->setColor(color);
}

void TextField::setTitle(std::string_view title)
{
    _titleLabel->setString(title);
    _titleLabel->setVisible(!title.empty());
    _layoutDirty = true;
}

void TextField::setTitleColor(const Color3B& color)
{
    _titleLabel->setColor(color);
}

void TextField::setHint(std::string_view hint)
{
    _hintLabel->setString(hint);
    _hintLabel->setVisible(!hint.empty());
    _layoutDirty = true;
}

void TextField::setHintColor(const Color3B& color)
{
    _hintLabel->setColor(color);
}

std::string TextField::filterText(const char* text, ssize_t length)
{
    std::ostringstream result;
    auto* charset = _fontConfiguration->getCharacterSet();

    for (ssize_t i = 0; i < length; i++)
    {
        if (auto c = text[i]; charset->contains(c))
        {
            result << c;
        }
    }

    return result.str();
}

void TextField::setText(const std::string& text)
{
    if (auto filtered = filterText(text.c_str(), text.length()); _value != filtered)
    {
        if (filtered.length() > _maxLength)
        {
            filtered = filtered.substr(0, _maxLength);
        }

        auto initial = _value.empty();
        _value = filtered;
        updateValueLabel();
        setCaretPosition(initial ? _value.size() : _caretPosition);  // Clamps between 0 and value length
    }
}

void TextField::setMaxLength(ssize_t length)
{
    if (length > 0 && _maxLength != length)
    {
        // Trim current value if it exceeds the new length
        if (_value.size() > length)
        {
            setText(_value.substr(0, length));
        }

        _maxLength = length;
    }
}

void TextField::moveCaret(int direction, bool jump)
{
    if (_value.empty())
    {
        return;
    }

    direction = direction > 0 ? 1 : -1;  // Normalize

    if (jump)
    {
        auto end = direction > 0 ? _value.size() : 0;

        if (_password)
        {
            setCaretPosition(end);
            return;
        }

        ssize_t index = 0;

        for (index = _caretPosition; index != end;)
        {
            auto word = findWordAtIndex(index - (direction < 0));
            index     = direction > 0 ? word.second : word.first;

            if (index == end)
            {
                break;
            }

            if (!std::isspace(_value[index]))
            {
                break;  // Found the start of the next word that isn't whitespace
            }
        }

        setCaretPosition(index);
    }
    else
    {
        setCaretPosition(_caretPosition + direction);
    }
}

void TextField::setCaretPosition(ssize_t position)
{
    if (auto clamped = MAX(0, MIN((ssize_t)_value.size(), position)); _caretPosition != clamped)
    {
        _caretPosition = clamped;
        resetCaretVisibility();
        _labelPositionNeedsUpdate = true;
    }

    // Reset selection if caret moved back to the selection starting point
    if (_caretPosition == _selectionIndex)
    {
        resetSelection();
    }
}

ssize_t TextField::caretPositionForScreenX(float x) const
{
    if (_value.empty())
    {
        return 0;
    }

    auto closest  = 0.0F;
    ssize_t index = 0;

    for (; index < (ssize_t)_value.length(); index++)
    {
        auto rect     = _valueLabel->getLetterRect(index);
        rect.origin   = _valueLabel->convertToWorldSpace(rect.origin);
        auto distance = abs(rect.getMidX() - x);

        if (index == 0 || distance < closest)
        {
            closest = distance;
        }
        else if (distance > closest)
        {
            break;
        }
    }

    auto rect   = _valueLabel->getLetterRect(index - 1);
    rect.origin = _valueLabel->convertToWorldSpace(rect.origin);
    return x > rect.getMidX() ? index : index - 1;
}

static int getCharWordType(char c)
{
    enum
    {
        ALNUM,
        SPACE,
        SPECIAL
    };

    return std::isalnum(c) ? ALNUM : std::isspace(c) ? SPACE : SPECIAL;
}

TextField::Word TextField::findWordAtIndex(ssize_t charIndex) const
{
    Word word{0, _value.size()};

    if (_value.empty())
    {
        return word;
    }

    charIndex     = MAX(0, MIN(_value.size() - 1, charIndex));
    auto scanType = getCharWordType(_value[charIndex]);

    // Left
    if (charIndex == 0)
    {
        word.first = 0;
    }
    else
    {
        for (ssize_t i = charIndex; i > 0; i--)
        {
            if (getCharWordType(_value[i]) != scanType)
            {
                word.first = i + 1;
                break;
            }
        }
    }

    // Right
    for (ssize_t i = charIndex; i < _value.length(); i++)
    {
        if (getCharWordType(_value[i]) != scanType)
        {
            word.second = i;
            break;
        }
    }

    return word;
}

void TextField::insertText(const char* text, size_t length)
{
    if (_caretPosition + length > _maxLength)
    {
        length = _maxLength - _caretPosition;
    }

    AX_ASSERT(text && length >= 0);

    if (length > 0)
    {
        eraseSelection();
        auto filtered = filterText(text, length);
        _value.insert(_caretPosition, filtered);
        updateValueLabel();
        setCaretPosition(_caretPosition + filtered.length());
    }
}

void TextField::deleteBackward(size_t length)
{
    if (eraseSelection())
    {
        return;
    }

    length = MIN(length, _caretPosition);

    if (length > 0)
    {
        auto start = _caretPosition - length;
        _value.erase(start, length);
        updateValueLabel();
        setCaretPosition(start);
    }
}

void TextField::deleteForward(size_t length)
{
    if (eraseSelection())
    {
        return;
    }

    length = MIN(length, (ssize_t)_value.size() - _caretPosition);

    if (length > 0)
    {
        _value.erase(_caretPosition, length);
        updateValueLabel();
    }
}

bool TextField::copySelectionToClipboard()
{
    if (_password)
    {
        return false;  // Don't allow copying password fields
    }

#if defined(AX_PLATFORM_PC)
    if (auto* window = static_cast<RenderViewImpl*>(_director->getRenderView())->getWindow())
    {
        if (hasSelection())
        {
            auto selection = getSelectedText();
            glfwSetClipboardString(window, selection.c_str());
            return true;
        }
    }
#endif
    return false;
}

void TextField::pasteFromClipboard()
{
#if defined(AX_PLATFORM_PC)
    if (auto* window = static_cast<RenderViewImpl*>(_director->getRenderView())->getWindow())
    {
        auto* text  = glfwGetClipboardString(window);
        auto length = strnlen(text, MAX_CLIPBOARD_LENGTH);
        insertText(text, length);
    }
#endif
}

void TextField::selectAll()
{
    if (!_value.empty())
    {
        _selectionIndex = 0;
        setCaretPosition(_value.size());
    }
}

TextField::Word TextField::selectWord(ssize_t charIndex)
{
    auto word  = findWordAtIndex(charIndex);
    auto start = word.first;
    auto end   = word.second;

    if (start != end)
    {
        _selectionIndex = start;
        setCaretPosition(end);
    }

    return word;
}

void TextField::resetSelection()
{
    _selectionIndex    = -1;
    _selectedWord      = {0, 0};
    _wordSelectionMode = false;
}

bool TextField::eraseSelection()
{
    if (!hasSelection())
    {
        return false;
    }

    auto start = MIN(_selectionIndex, _caretPosition);
    _value.erase(start, getSelectionSize());
    updateValueLabel();
    setCaretPosition(start);
    resetSelection();
    resetCaretVisibility();
    return true;
}

bool TextField::hasSelection() const
{
    return getSelectionSize() > 0;
}

ssize_t TextField::getSelectionSize() const
{
    if (_selectionIndex < 0)
    {
        return 0;
    }

    return _selectionIndex > _caretPosition ? _selectionIndex - _caretPosition : _caretPosition - _selectionIndex;
}

std::string TextField::getSelectedText() const
{
    if (auto size = getSelectionSize(); size > 0)
    {
        auto start = MIN(_selectionIndex, _caretPosition);
        return _value.substr(start, size);
    }

    return STD_STRING_EMPTY;
}

void TextField::setWidth(float width)
{
    if (_width != width)
    {
        _width       = width;
        _layoutDirty = true;
    }
}

void TextField::setPadding(float padding)
{
    if (_padding != padding)
    {
        _padding     = padding;
        _layoutDirty = true;
    }
}

void TextField::setPassword(bool password)
{
    if (_password != password)
    {
        _password = password;
        updateValueLabel();
    }
}

void TextField::didAttachWithIME()
{
    if (_keyListener)
    {
        _keyListener->setEnabled(true);
    }

    _active = true;
    _valueLabel->setOpacity(ACTIVE_OPACITY);
    resetCaretVisibility();
    AX_ASSERT(!sActiveTextField);
    sActiveTextField = this;
}

void TextField::didDetachWithIME()
{
    if (_keyListener)
    {
        _keyListener->setEnabled(false);
    }

    resetSelection();
    _valueLabel->setOpacity(INACTIVE_OPACITY);
    _active = false;
    AX_ASSERT(sActiveTextField == this);
    sActiveTextField = nullptr;
}

void TextField::onWindowUnfocused(Event* event)
{
    if (_active)
    {
        detachWithIME();
    }
}

bool TextField::onTouchBegan(Touch* touch, Event* event)
{
    if (!ax_util::isNodeVisible(this))
    {
        if (_active)
        {
            detachWithIME();
        }

        return false;
    }
    
    auto point = touch->getLocation();

    if (isScreenPointInRect(point, Camera::getVisitingCamera(), getWorldToNodeTransform(), _valueRect, nullptr))
    {
        if (!_active)
        {
            attachWithIME();
        }

        event->stopPropagation();
        resetSelection();

        // Check double click
        auto time       = utils::gettime();
        auto distance   = point.distance(_previousTouchLocation);
        _fastClickCount = distance < 4.0F && time - _lastClickAt < FAST_CLICK_THRESHOLD ? (_fastClickCount + 1) % 3 : 0;
        _lastClickAt    = time;

        if (_fastClickCount == 2)
        {
            // Triple click
            selectAll();
        }
        else if (_fastClickCount == 1)
        {
            // Double click
            _selectedWord      = selectWord(_caretPosition);
            _wordSelectionMode = true;
        }
        else
        {
            // Single click
            setCaretPosition(caretPositionForScreenX(point.x));
        }

        _previousTouchLocation = point;
        return true;
    }

    if (_active)
    {
        detachWithIME();
    }

    return false;
}

void TextField::onTouchMoved(Touch* touch, Event* event)
{
    if (!hasSelection())
    {
        _selectionIndex = _caretPosition;
    }

    auto point = touch->getLocation();
    auto index = caretPositionForScreenX(point.x);

    if (_wordSelectionMode)
    {
        auto word = findWordAtIndex(index);

        if (index <= _selectedWord.first)
        {
            _selectionIndex = _selectedWord.second;
            setCaretPosition(word.first);
        }
        else if (index > _selectedWord.first)
        {
            _selectionIndex = _selectedWord.first;
            setCaretPosition(word.second);
        }
    }
    else
    {
        setCaretPosition(index);
    }
}

void TextField::onKeyPressed(KeyCode key, Event* event)
{
    if (!_active)
    {
        return;
    }

    event->stopPropagation();  // Swallow input
    auto* keyEvent = static_cast<EventKeyboard*>(event);
    auto mods      = keyEvent->getModifiers();

    switch (key)
    {
    // [Enter] - Return
    case KeyCode::KEY_ENTER:
    case KeyCode::KEY_KP_ENTER:
    {
        detachWithIME();

        if (_nextField)
        {
            _nextField->attachWithIME();
        }
        
        if (_returnCallback)
        {
            _returnCallback(this);  // Callback may destroy the TextField, so do it last!
        }

        break;
    }
    // [Escape] - Drop focus
    case KeyCode::KEY_ESCAPE:
    {
        detachWithIME();

        if (_cancelCallback)
        {
            _cancelCallback(this);
        }

        break;
    }
    // [Delete] - Delete character or word forward
    case KeyCode::KEY_DELETE:
    {
        if (!eraseSelection() && _caretPosition < _value.size())
        {
            if (mods & EventKeyboard::CONTROL)
            {
                auto word = findWordAtIndex(_caretPosition);
                deleteForward(word.second - MAX(_caretPosition, word.first));
            }
            else
            {
                deleteForward(1);
            }
        }

        break;
    }
    // [Backspace] - Delete character or word backward
    case KeyCode::KEY_BACKSPACE:
    {
        if (!eraseSelection() && _caretPosition > 0)
        {
            if (mods & EventKeyboard::CONTROL)
            {
                auto word = findWordAtIndex(_caretPosition - 1);
                deleteBackward(MIN(_caretPosition, word.second) - word.first);
            }
            else
            {
                deleteBackward(1);
            }
        }

        break;
    }
    // [Home] - Move caret to line start
    case KeyCode::KEY_HOME:
    case KeyCode::KEY_KP_HOME:
    {
        setCaretPosition(0);
        break;
    }
    // [End] - Move caret to line end
    case KeyCode::KEY_END:
    case KeyCode::KEY_KP_END:
    {
        setCaretPosition(_value.size());
        break;
    }
    // [>]         - Move caret left
    // [CTRL + >]  - Jump caret left
    // [SHIFT + >] - Select
    case KeyCode::KEY_LEFT_ARROW:
    {
        if (!_value.empty())
        {
            if (mods & EventKeyboard::SHIFT)
            {
                if (!hasSelection())
                {
                    _selectionIndex = _caretPosition;
                }
            }
            else if (hasSelection())
            {
                setCaretPosition(MIN(_caretPosition, _selectionIndex));
                resetSelection();
                resetCaretVisibility();
                break;  // Don't move caret
            }

            moveCaret(-1, mods & EventKeyboard::CONTROL);
        }

        break;
    }
    // [>]         - Move caret right
    // [CTRL + >]  - Jump caret right
    // [SHIFT + >] - Select
    case KeyCode::KEY_RIGHT_ARROW:
    {
        if (!_value.empty())
        {
            if (mods & EventKeyboard::SHIFT)
            {
                if (!hasSelection())
                {
                    _selectionIndex = _caretPosition;
                }
            }
            else if (hasSelection())
            {
                setCaretPosition(MAX(_caretPosition, _selectionIndex));
                resetSelection();
                resetCaretVisibility();
                break;  // Don't move caret
            }

            moveCaret(1, mods & EventKeyboard::CONTROL);
        }

        break;
    }
    // [CTRL + A] - Select all
    case KeyCode::KEY_A:
    {
        if (mods & EventKeyboard::CONTROL)
        {
            selectAll();
        }

        break;
    }
    // [CTRL + C] - Copy selection to clipboard
    case KeyCode::KEY_C:
    {
        if (mods & EventKeyboard::CONTROL)
        {
            copySelectionToClipboard();
        }

        break;
    }
    // [CTRL + V] - Paste from clipboard
    case KeyCode::KEY_V:
    {
        if (mods & EventKeyboard::CONTROL)
        {
            pasteFromClipboard();
        }

        break;
    }
    // [CTRL + X] - Cut selection
    case KeyCode::KEY_X:
    {
        if (mods & EventKeyboard::CONTROL)
        {
            if (copySelectionToClipboard())
            {
                eraseSelection();
            }
        }

        break;
    }
    }
}

}  // namespace opendw
