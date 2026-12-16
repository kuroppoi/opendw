#include "TabsBar.h"

#include "gui/widget/MultiLabel.h"
#include "gui/widget/TextField.h"
#include "util/AxUtil.h"
#include "util/ColorUtil.h"
#include "util/MathUtil.h"
#include "AudioManager.h"
#include "CommonDefs.h"

#define UPDATE_PROPERTY(__PROPERTY__, __VALUE__) \
    do                                           \
    {                                            \
        if (__PROPERTY__ != __VALUE__)           \
        {                                        \
            __PROPERTY__ = __VALUE__;            \
            _layoutDirty = true;                 \
        }                                        \
    } while (0)

USING_NS_AX;

namespace opendw
{

// TabNode

TabNode* TabNode::create(TabsBar* tabsBar)
{
    CREATE_INIT(TabNode, init, tabsBar);
}

bool TabNode::init(TabsBar* tabsBar)
{
    if (!tabsBar || !Node::init())
    {
        return false;
    }

    // Create background (actual frame data is set by updateLayout)
    _background = Sprite::createWithTexture(tabsBar->_backgroundFrame->getTexture(), Rect::ZERO);
    _baseBackgroundColor = _background->getColor();
    addChild(_background);

    // Create label
    _label = MultiLabel::createWithBMFont("console+hd.fnt", "");
    _label->setPosition(_contentSize * 0.5F);
    _label->setScale(0.55F);
    _label->setVisible(false);
    addChild(_label, 2);

    _tabsBar = tabsBar;
    _index = -1;
    setCascadeOpacityEnabled(true);
    return true;
}

void TabNode::visit(Renderer* renderer, const Mat4& transform, uint32_t flags)
{
    if (isVisible() && _layoutDirty)
    {
        updateLayout();
    }

    Node::visit(renderer, transform, flags);
}

void TabNode::updateLayout()
{
    AXASSERT(_index >= 0, "Tab index not set");
    setContentSize(_tabsBar->getAbsoluteTabSize());
    _background->setPosition(_contentSize * 0.5F);

    if (_imageSprite)
    {
        auto imageArea = _contentSize - Vec2::ONE * 10.0F;
        auto scale     = imageArea / (_imageSprite->getContentSize() * _baseImageScale);
        auto scalar    = MIN(1.0F, MIN(scale.x, scale.y));
        _imageSprite->setScaleX(scalar * _baseImageScale.x);
        _imageSprite->setScaleY(scalar * _baseImageScale.y);
        _imageSprite->setPosition(_contentSize * 0.5F);
    }

    _label->setPosition(_contentSize * 0.5F);
    updateSelection();
    _layoutDirty = false;
}

void TabNode::updateSelection()
{
    auto* frame = _selected ? _tabsBar->_selectedBackgroundFrame : _tabsBar->_backgroundFrame;

    if (_tabsBar->_trimBackground)
    {
        _background->setTexture(frame->getTexture());
        _background->setTextureRect(frame->getRect());
    }
    else
    {
        _background->setSpriteFrame(frame);
    }

    math_util::scaleToSize(_background, _contentSize);
    auto backgroundColor = _selected ? _tabsBar->_selectedBackgroundColor : _tabsBar->_backgroundColor;
    _background->setColor(color_util::multiply(_baseBackgroundColor, backgroundColor));

    if (_imageSprite)
    {
        auto imageColor = _selected ? _tabsBar->_selectedImageColor : _tabsBar->_imageColor;
        _imageSprite->setColor(color_util::multiply(_baseImageColor, imageColor));
    }

    _label->setColor(_selected ? _tabsBar->_selectedLabelColor : _tabsBar->_labelColor);

    if (_target)
    {
        _target->setVisible(_selected);
    }
}

TabNode* TabNode::setText(std::string_view text)
{
    _label->setString(text);
    _label->setVisible(!text.empty());
    _layoutDirty = true;
    return this;
}

TabNode* TabNode::setImage(std::string_view frameName)
{
    if (auto* frame = SpriteFrameCache::getInstance()->getSpriteFrameByName(frameName))
    {
        return setImage(Sprite::createWithSpriteFrame(frame));
    }

    return setImage(nullptr);
}

TabNode* TabNode::setImage(Sprite* sprite)
{
    if (_imageSprite != sprite)
    {
        if (_imageSprite)
        {
            _imageSprite->removeFromParent();
        }

        _imageSprite = sprite;

        if (sprite)
        {
            _baseImageColor = sprite->getColor();
            _baseImageScale = Vec2(sprite->getScaleX(), sprite->getScaleY());
            addChild(sprite, 1);
        }

        _layoutDirty = true;
    }

    return this;
}

TabNode* TabNode::setImageColor(const Color3B& color)
{
    if (_baseImageColor != color)
    {
        _baseImageColor = color;
        updateSelection();
    }

    return this;
}

TabNode* TabNode::setBackgroundColor(const Color3B& color)
{
    if (_baseBackgroundColor != color)
    {
        _baseBackgroundColor = color;
        updateSelection();
    }

    return this;
}

TabNode* TabNode::setTarget(Node* target)
{
    if (target)
    {
        target->setVisible(false);
    }

    _target = target;
    return this;
}

TabNode* TabNode::setValue(const Value& value)
{
    _value = value;  // Copy
    return this;
}

void TabNode::setSelected(bool selected)
{
    if (_selected != selected)
    {
        _selected = selected;
        updateSelection();
    }
}

// TabsBar

TabsBar* TabsBar::createWithBackground(std::string_view frameName)
{
    CREATE_INIT(TabsBar, initWithBackground, frameName);
}

TabsBar* TabsBar::createWithBackground(SpriteFrame* frame)
{
    CREATE_INIT(TabsBar, initWithBackground, frame);
}

bool TabsBar::init()
{
    if (!initWithBackground("tabs/dot"))
    {
        return false;
    }

    setSelectedBackground("tabs/dot-selected");
    return true;
}

bool TabsBar::initWithBackground(std::string_view frameName)
{
    if (auto* frame = SpriteFrameCache::getInstance()->getSpriteFrameByName(frameName))
    {
        return initWithBackground(frame);
    }

    return false;
}

bool TabsBar::initWithBackground(SpriteFrame* frame)
{
    if (!frame || !Node::init())
    {
        return false;
    }

    _backgroundFrame         = frame;
    _backgroundScale         = 1.0F;
    _backgroundColor         = Color3B::WHITE;
    _selectedBackgroundFrame = _backgroundFrame;
    _selectedBackgroundColor = _backgroundColor;
    _imageColor              = Color3B::WHITE;
    _selectedImageColor      = _imageColor;
    _labelColor              = color_util::rgbToColor(0xFFF032);
    _selectedLabelColor      = Color3B::WHITE;
    _layoutDirty             = true;
    setCascadeOpacityEnabled(true);
    return true;
}

void TabsBar::onEnter()
{
    Node::onEnter();
    _touchListener = EventListenerTouchOneByOne::create();
    _touchListener->onTouchBegan = AX_CALLBACK_2(TabsBar::onTouchBegan, this);
    _eventDispatcher->addEventListenerWithSceneGraphPriority(_touchListener, this);
}

void TabsBar::onExit()
{
    _eventDispatcher->removeEventListener(_touchListener);
    _touchListener = nullptr;
    Node::onExit();
}

void TabsBar::visit(Renderer* renderer, const Mat4& transform, uint32_t flags)
{
    if (isVisible() && _layoutDirty)
    {
        updateLayout();
    }

    Node::visit(renderer, transform, flags);
}

void TabsBar::updateLayout()
{
    auto rows     = _maxColumns > 0 ? (ssize_t)ceil(_tabs.size() / (double)_maxColumns) : 1;
    auto paddingX = MAX(_padding, _horizontalPadding);
    auto tabSize  = getAbsoluteTabSize();

    // Update tab layout
    for (ssize_t i = 0; i < _tabs.size(); i++)
    {
        auto* tab = _tabs[i];
        tab->setIndex(i);
        tab->updateLayout();

        if (_maxColumns > 0)
        {
            auto row = i / _maxColumns;
            auto x   = (i % _maxColumns) * (tabSize.width + paddingX);
            auto y   = (rows - 1) * (tabSize.height + _padding) - row * (tabSize.height + _padding);
            tab->setPosition(x, y);
        }
        else
        {
            auto x = i * (tabSize.width + paddingX);
            tab->setPositionX(x);
        }
    }

    // Recalculate content size
    auto cols    = _maxColumns > 0 ? MIN(_tabs.size(), _maxColumns) : _tabs.size();
    auto width   = cols * tabSize.width + (MAX(0, cols - 1) * paddingX);
    auto height  = rows * tabSize.height + (MAX(0, rows - 1) * _padding);
    setContentSize({width, height});
    _layoutDirty = false;
}

TabNode* TabsBar::addTab()
{
    auto* tab = TabNode::create(this);
    tab->setIndex(_tabs.size());
    _tabs.push_back(tab);
    addChild(tab);

    if (!_selectedTab)
    {
        selectTab(tab);
    }

    _layoutDirty = true;
    return tab;
}

void TabsBar::removeTab(ssize_t index)
{
    if (index >= 0 && index < _tabs.size())
    {
        auto it = _tabs.begin() + index;
        auto* tab = *it;
        _tabs.erase(it);

        if (tab == _selectedTab)
        {
            _selectedTab = nullptr;
        }

        tab->removeFromParent();
        _layoutDirty = true;
    }
}

void TabsBar::removeTab(TabNode* tab)
{
    if (auto it = std::find(_tabs.begin(), _tabs.end(), tab); it != _tabs.end())
    {
        _tabs.erase(it);

        if (tab == _selectedTab)
        {
            _selectedTab = nullptr;
        }

        tab->removeFromParent();
        _layoutDirty = true;
    }
}

void TabsBar::removeAllTabs()
{
    if (_tabs.empty())
    {
        return;
    }

    for (auto it = _tabs.begin(); it != _tabs.end(); it++)
    {
        auto* tab = *it;
        it = _tabs.erase(it);
        tab->removeFromParent();
    }

    _selectedTab = nullptr;
    _layoutDirty = true;
}

TabNode* TabsBar::getTab(ssize_t index) const
{
    return index >= 0 && index < _tabs.size() ? _tabs[index] : nullptr;
}

void TabsBar::selectTab(ssize_t index)
{
    selectTab(getTab(index));
}

void TabsBar::selectTab(const Value& value)
{
    for (auto* tab : _tabs)
    {
        if (tab->getValue() == value)
        {
            selectTab(tab);
            break;
        }
    }
}

void TabsBar::selectTab(TabNode* tab)
{
    // Clear old tab selection
    if (_selectedTab)
    {
        _selectedTab->setSelected(false);
    }

    // Update new tab selection
    if (tab && tab->getParent() == this)
    {
        tab->setSelected(true);
        _selectedTab = tab;

        if (_callback)
        {
            _callback(this, tab, tab->getIndex());
        }
    }
    else
    {
        _selectedTab = nullptr;
    }
}

ssize_t TabsBar::getSelectedTabIndex() const
{
    return _selectedTab ? _selectedTab->getIndex() : -1;
}

const Value& TabsBar::getSelectedValue() const
{
    return _selectedTab ? _selectedTab->getValue() : Value::Null;
}

void TabsBar::setBackgroundTrimmed(bool trimmed)
{
    UPDATE_PROPERTY(_trimBackground, trimmed);
}

void TabsBar::setBackgroundScale(float scale)
{
    UPDATE_PROPERTY(_backgroundScale, scale);
}

void TabsBar::setBackgroundColor(const Color3B& color)
{
    UPDATE_PROPERTY(_backgroundColor, color);
}

void TabsBar::setSelectedBackground(SpriteFrame* frame)
{
    UPDATE_PROPERTY(_selectedBackgroundFrame, frame ? frame : _backgroundFrame);
}

void TabsBar::setSelectedBackground(std::string_view frameName)
{
    auto* frame = SpriteFrameCache::getInstance()->getSpriteFrameByName(frameName);
    setSelectedBackground(frame);
}

void TabsBar::setSelectedBackgroundColor(const Color3B& color)
{
    UPDATE_PROPERTY(_selectedBackgroundColor, color);
}

void TabsBar::setImageColor(const Color3B& color)
{
    UPDATE_PROPERTY(_imageColor, color);
}

void TabsBar::setSelectedImageColor(const Color3B& color)
{
    UPDATE_PROPERTY(_selectedImageColor, color);
}

void TabsBar::setLabelColor(const Color3B& color)
{
    UPDATE_PROPERTY(_labelColor, color);
}

void TabsBar::setSelectedLabelColor(const Color3B& color)
{
    UPDATE_PROPERTY(_selectedLabelColor, color);
}

void TabsBar::setMaxColumns(int maxColumns)
{
    UPDATE_PROPERTY(_maxColumns, maxColumns);
}

void TabsBar::setPadding(float padding)
{
    UPDATE_PROPERTY(_padding, padding);
}

void TabsBar::setHorizontalPadding(float padding)
{
    UPDATE_PROPERTY(_horizontalPadding, padding);
}

void TabsBar::setTabSize(const Vec2& size)
{
    UPDATE_PROPERTY(_tabSize, size);
}

Size TabsBar::getAbsoluteTabSize() const
{
    Size size = _tabSize;

    if (size.isZero())
    {
        size = _trimBackground ? _backgroundFrame->getRect().size : _backgroundFrame->getOriginalSize();
    }

    return size * _backgroundScale;
}

bool TabsBar::onTouchBegan(Touch* touch, Event* event)
{
    if (!ax_util::isNodeVisible(this))
    {
        return false;
    }

    for (auto* tab : _tabs)
    {
        Rect rect;
        rect.size = tab->getContentSize();

        if (isScreenPointInRect(touch->getLocation(), Camera::getVisitingCamera(), tab->getWorldToNodeTransform(), rect, nullptr))
        {
            AudioManager::getInstance()->playButtonSfx();
            TextField::detachIME();
            selectTab(tab);
            event->stopPropagation();
            return true;
        }
    }

    return false;
}

}  // namespace opendw
