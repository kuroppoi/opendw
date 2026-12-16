#include "ItemContainer.h"

#include "gui/widget/ItemSprite.h"
#include "gui/widget/TabsBar.h"
#include "gui/GameGui.h"
#include "util/ColorUtil.h"
#include "util/MathUtil.h"
#include "CommonDefs.h"

#define INVENTORY_FRAME_SIZE 68.0F
#define OPAQUE_SLOT_FRAME    "inventory-slot"

USING_NS_AX;

namespace opendw
{

ItemContainer* ItemContainer::createWithGui(GameGui* gui, int32_t cols, int32_t rows)
{
    CREATE_INIT(ItemContainer, initWithGui, gui, cols, rows);
}

bool ItemContainer::initWithGui(GameGui* gui, int32_t cols, int32_t rows)
{
    if (!Node::init())
    {
        return false;
    }

    _gameGui         = gui;
    _cols            = cols;
    _rows            = rows;
    _slotCount       = (int64_t)cols * rows;
    _itemMargin      = gui->getItemMargin();
    _itemSize        = gui->getItemSize();
    auto width       = (_cols - 1) * _itemMargin + _cols * _itemSize;
    auto height      = (_rows - 1) * _itemMargin + _rows * _itemSize;
    _containerSize   = {width, height};
    _categoryTabs    = nullptr;
    _currentCategory = 0;
    _visibleCategory = 0;
    _currentPage     = 0;
    _previousPage    = 0;
    _pageCount       = 0;
    _dynamicPaging   = false;
    _opaqueSlots     = true;
    _organizable     = true;
    _layoutDirty     = true;
    _inventoryBatch  = SpriteBatchNode::create("inventory+hd2.png");
    _inventoryBatch->setCascadeOpacityEnabled(true);
    addChild(_inventoryBatch, 2);
    _itemSpriteNode = Node::create();
    _itemSpriteNode->setCascadeOpacityEnabled(true);
    addChild(_itemSpriteNode, 3);
    setCascadeOpacityEnabled(true);
    return true;
}

void ItemContainer::visit(Renderer* renderer, const Mat4& transform, uint32_t flags)
{
    if (isVisible())
    {
        if (_layoutDirty)
        {
            updateLayout();
        }

        if (_pagesDirty)
        {
            updatePageTabs();
        }

        if (_slotSpritesDirty)
        {
            updateSlotSprites();
        }
    }

    Node::visit(renderer, transform, flags);
}

void ItemContainer::updateLayout()
{
    auto currentY = 0.0F;

    // Update category tabs
    if (_categoryTabs)
    {
        removeChild(_categoryTabs);
    }

    if (!_categories.empty())
    {
        _categoryTabs = TabsBar::createWithBackground("inventory/tabs/square/regular-faded");
        _categoryTabs->setMaxColumns((ssize_t)ceil(_categories.size() / 2.0F));  // Max 2 rows
        _categoryTabs->setSelectedBackgroundColor(color_util::rgbToColor(0xD68901));
        _categoryTabs->setImageColor(color_util::rgbToColor(0x2B2121));
        _categoryTabs->setSelectedBackground("inventory/tabs/square/regular");
        _categoryTabs->setCallback([this](TabsBar*, TabNode*, ssize_t index) { setCurrentCategory(index); });
        _categoryTabs->setAnchorPoint(Point::ANCHOR_MIDDLE_BOTTOM);

        for (auto& category : _categories)
        {
            auto* sprite = Sprite::createWithSpriteFrameName(category);

            if (sprite)
            {
                sprite->setScale(0.7F);
            }

            _categoryTabs->addTab()->setImage(sprite);
        }

        addChild(_categoryTabs, 5);
        _categoryTabs->updateLayout();
        _categoryTabs->setScale(
            MIN(106.0F / _categoryTabs->getContentSize().height,
                (_containerSize.width - _itemMargin * 2.0F) / _categoryTabs->getContentSize().width));
        _categoryTabs->setPositionX(_containerSize.width * 0.5F);
        currentY += math_util::getScaledHeight(_categoryTabs) + _itemMargin;
    }

    // Update page tabs
    if (_pageTabs)
    {
        removeChild(_pageTabs);
    }

    if (_pageCount > 0)
    {
        _pageTabs = TabsBar::create();
        _pageTabs->setAnchorPoint(Point::ANCHOR_MIDDLE_BOTTOM);
        _pageTabs->setPosition(_containerSize.width * 0.5F, currentY);
        _pageTabs->setBackgroundScale(0.7F);
        _pageTabs->setCallback([this](TabsBar*, TabNode*, ssize_t index) { setCurrentPage(index); });
        _pageTabs->setVisible(_pageCount > 1);
        addChild(_pageTabs);
        _pageTabs->updateLayout();
        currentY += math_util::getScaledHeight(_pageTabs) + _itemMargin;
    }

    // Update slot sprites
    _inventoryBatch->setPositionY(currentY);
    _inventoryBatch->removeAllChildren();
    _slotSprites.clear();
    int64_t slot = 0;

    for (int32_t y = 0; y < _rows; y++)
    {
        for (int32_t x = 0; x < _cols; x++)
        {
            Sprite* sprite = _opaqueSlots ? Sprite::createWithSpriteFrameName(OPAQUE_SLOT_FRAME)
                                          : Sprite::createWithTexture(_inventoryBatch->getTexture(), Rect::ZERO);
            sprite->setPosition(getNodePointAtSlot(slot++));
            _inventoryBatch->addChild(sprite);
            _slotSprites.push_back(sprite);
        }
    }

    if (!_slotSpriteInfo.empty())
    {
        updateSlotSprites();
    }

    _itemSpriteNode->setPosition(_inventoryBatch->getPosition());
    currentY += _containerSize.height;
    setContentSize({_containerSize.width, currentY});
    _layoutDirty = false;
}

void ItemContainer::updatePageTabs()
{
    if (!_pageTabs)
    {
        return;  // Sanity check
    }

    while (_pageCount > _pageTabs->getTabCount())
    {
        _pageTabs->addTab();
    }

    while (_pageCount < _pageTabs->getTabCount())
    {
        _pageTabs->removeTab(_pageTabs->getTabCount() - 1);
    }

    if (!_pageTabs->getSelectedTab())
    {
        _pageTabs->selectTab(_pageCount - 1);
    }

    _pageTabs->setVisible(_pageCount > 1);
    _pageTabs->updateLayout();  // Force update regardless of visibility
    _pagesDirty = false;
}

void ItemContainer::updatePageCount()
{
    if (!_dynamicPaging)
    {
        return;
    }

    // Find the furthest occupied slot and use it to determine the new page count
    int64_t highest = 0;

    for (auto child : _itemSpriteNode->getChildren())
    {
        auto sprite = static_cast<ItemSprite*>(child);

        if (sprite->_container.category == _currentCategory)
        {
            auto slot = sprite->_container.slot;

            if (slot > highest)
            {
                highest = slot;
            }
        }
    }

    setPageCount((highest / _slotCount) + 1);
}

void ItemContainer::updateSlotSprites()
{
    auto start = _currentPage * _slotCount;
    auto end   = start + _slotCount;

    for (auto i = start; i < end; i++)
    {
        auto sprite = _slotSprites[i % _slotCount];
        auto it     = _slotSpriteInfo.find(i);

        if (it != _slotSpriteInfo.end())
        {
            auto& info = (*it).second;
            sprite->setSpriteFrame(info.frame);
            sprite->setColor(info.color);
        }
        else
        {
            if (_opaqueSlots)
            {
                sprite->setSpriteFrame(OPAQUE_SLOT_FRAME);
            }
            else
            {
                sprite->setTextureRect(Rect::ZERO);
            }

            sprite->setColor(Color3B::WHITE);
        }
    }

    _slotSpritesDirty = false;
}

void ItemContainer::resetSlotSprites()
{
    _slotSpriteInfo.clear();
    _slotSpritesDirty = true;
}

void ItemContainer::addSprite(ItemSprite* sprite, int64_t slot, int64_t category)
{
    if (!sprite->getParent())
    {
        _itemSpriteNode->addChild(sprite);
    }
    else if (sprite->getParent() != _itemSpriteNode)
    {
        sprite->removeFromParentAndCleanup(false);
        sprite->removeFromContainer();
        _itemSpriteNode->addChild(sprite);
    }

    sprite->_container = {this, category, slot};
    sprite->setPosition(getNodePointAtSlot(slot));
    sprite->setScale(_itemSize / INVENTORY_FRAME_SIZE * 0.725F);  // NOTE: Originally managed by the item sprite itself
    sprite->setVisible(isItemVisible(sprite));

    if (_dynamicPaging && category == _currentCategory)
    {
        updatePageCount();
    }
}

void ItemContainer::removeSprite(ItemSprite* sprite, bool cleanup)
{
    auto category = sprite->_container.category;
    sprite->_container.pointer = nullptr;

    if (sprite->getParent() == _itemSpriteNode)
    {
        _itemSpriteNode->removeChild(sprite, cleanup);
    }

    if (_dynamicPaging && category == _currentCategory)
    {
        updatePageCount();
    }
}

void ItemContainer::removeAllSprites(bool cleanup)
{
    _itemSpriteNode->removeAllChildrenWithCleanup(cleanup);

    if (_dynamicPaging)
    {
        updatePageCount();
    }
}

void ItemContainer::showSprites(int64_t category, ssize_t page, bool visible)
{
    auto start = page * _slotCount;
    auto end   = start + _slotCount;

    for (auto child : _itemSpriteNode->getChildren())
    {
        auto sprite = static_cast<ItemSprite*>(child);

        if (sprite->_container.category == category)
        {
            auto slot = sprite->_container.slot;

            if (slot >= start && slot < end)
            {
                sprite->setVisible(visible);
            }
        }
    }
}

void ItemContainer::setCategories(const std::vector<std::string>& categories)
{
    _categories  = categories;
    _layoutDirty = true;
}

void ItemContainer::setCurrentCategory(int64_t category)
{
    if (_currentCategory != category && !_categories.empty() && category >= 0 && category < _categories.size())
    {
        if (category != _categoryTabs->getSelectedTabIndex())
        {
            _categoryTabs->selectTab(category);  // TabsBar delegate will call this function again
            return;
        }

        _visibleCategory = _currentCategory;
        _currentCategory = category;

        if (_dynamicPaging)
        {
            updatePageCount();
        }

        if (_currentPage == 0)
        {
            showSprites(_visibleCategory, _currentPage, false);
            showSprites(_currentCategory, _currentPage, true);
            _visibleCategory  = _currentCategory;
            _slotSpritesDirty = true;
        }
        else
        {
            setCurrentPage(0);
        }

        if (_categoryChangeCallback)
        {
            _categoryChangeCallback(category);
        }
    }
}

void ItemContainer::setPageCount(ssize_t pageCount)
{
    if (_pageCount != pageCount)
    {
        // Mark layout as dirty if page count is set to or from zero
        if ((_pageCount == 0 && pageCount != 0) || (_pageCount != 0 && pageCount == 0))
        {
            _layoutDirty = true;
        }

        _pageCount  = pageCount;
        _pagesDirty = true;
    }
}

void ItemContainer::setCurrentPage(ssize_t page)
{
    if (_currentPage != page && _pageCount > 0 && page >= 0 && page < _pageCount)
    {
        if (page != _pageTabs->getSelectedTabIndex())
        {
            _pageTabs->selectTab(page);  // TabsBar delegate will call this function again
            return;
        }

        showSprites(_visibleCategory, _currentPage, false);
        showSprites(_currentCategory, page, true);
        _currentPage      = page;
        _visibleCategory  = _currentCategory;
        _slotSpritesDirty = true;
    }
}

void ItemContainer::setDynamicPaging(bool dynamicPaging)
{
    if (_dynamicPaging != dynamicPaging)
    {
        _dynamicPaging = dynamicPaging;

        if (dynamicPaging)
        {
            updatePageCount();
        }
    }
}

void ItemContainer::setOpaqueSlots(bool opaqueSlots)
{
    if (_opaqueSlots != opaqueSlots)
    {
        _opaqueSlots = opaqueSlots;
        _layoutDirty = true;
    }
}

bool ItemContainer::isItemVisible(ItemSprite* sprite) const
{
    if (sprite->_container.category != _currentCategory)
    {
        return false;
    }

    auto start = _currentPage * _slotCount;
    auto end   = start + _slotCount;
    auto slot  = sprite->_container.slot;
    return slot >= start && slot < end;
}

int64_t ItemContainer::getNextAvailableSlot(int64_t category) const
{
    // Find which slots are occupied
    std::vector<int64_t> occupiedSlots;

    for (auto child : _itemSpriteNode->getChildren())
    {
        auto sprite = static_cast<ItemSprite*>(child);

        if (sprite->_container.category == category)
        {
            occupiedSlots.push_back(sprite->_container.slot);
        }
    }

    std::sort(occupiedSlots.begin(), occupiedSlots.end());

    // Find first unoccupied slot
    int64_t result = 0;

    for (auto slot : occupiedSlots)
    {
        if (slot > result)
        {
            return result;  // There's a gap, meaning the slot is unoccupied
        }
        else
        {
            result++;
        }
    }

    return result >= getTotalSlotCount() ? -1 : result;
}

int64_t ItemContainer::getTotalSlotCount() const
{
    return _slotCount * MAX(1, _pageCount);
}

int64_t ItemContainer::getSlotAtScreenPoint(const Point& point) const
{
    auto nodePoint = _inventoryBatch->convertToNodeSpace(point);
    auto insets    = Vec2::ONE * _itemMargin;
    Rect rect(insets, _containerSize - insets * 2.0F);

    if (!rect.containsPoint(nodePoint))
    {
        return -1;
    }

    int32_t col  = (nodePoint.x - _itemMargin * 0.5F) / (_itemSize + _itemMargin);
    int32_t row  = ((_containerSize.height - nodePoint.y) - _itemMargin * 1.5F) / (_itemSize + _itemMargin);
    int64_t slot = (_rows * _currentPage + row) * _cols + col;
    return slot;
}

ItemSprite* ItemContainer::getItemAtScreenPoint(const Point& point) const
{
    auto slot = getSlotAtScreenPoint(point);
    return getItemAtSlot(slot);
}

ItemSprite* ItemContainer::getItemAtSlot(int64_t slot, int64_t category) const
{
    if (slot < 0 || slot >= getTotalSlotCount())
    {
        return nullptr;
    }

    if (category == -1)
    {
        category = _currentCategory;
    }

    for (auto child : _itemSpriteNode->getChildren())
    {
        auto sprite = static_cast<ItemSprite*>(child);

        if (sprite->_container.category == category && sprite->_container.slot == slot)
        {
            return sprite;
        }
    }

    return nullptr;
}

Point ItemContainer::getNodePointAtSlot(int64_t slot) const
{
    if (slot >= _slotCount)
    {
        slot %= _slotCount;
    }

    auto x      = slot % _cols;
    auto y      = slot / _cols;
    auto pointX = _itemSize * (x + 0.5F) + x * _itemMargin;
    auto pointY = _containerSize.height - (_itemSize * (y + 0.5F) + y * _itemMargin);
    return Point(pointX, pointY);
}

void ItemContainer::setSlotSprite(int64_t slot, const std::string& frame, const ax::Color3B& color)
{
    _slotSpriteInfo[slot] = {frame, color};
    _slotSpritesDirty     = true;
}

}  // namespace opendw
