#include "Dialog.h"

#include "base/GameConfig.h"
#include "base/Item.h"
#include "gui/widget/MultiLabel.h"
#include "gui/widget/RemoteSprite.h"
#include "gui/widget/SpriteButton.h"
#include "gui/widget/TabsBar.h"
#include "gui/widget/TextField.h"
#include "gui/GameGui.h"
#include "gui/GameMap.h"
#include "network/tcp/MessageIdent.h"
#include "util/ColorUtil.h"
#include "util/MapUtil.h"
#include "util/MathUtil.h"
#include "zone/BaseBlock.h"
#include "CommonDefs.h"
#include "GameManager.h"

#define VIEWPORT_PADDING 20.0F  // Minimum preferred distance between dialog edge and viepwort edge
#define MIN_DIALOG_SCALE 0.8F   // Minimum allowed dialog scale when auto-scaling for smaller viewports

USING_NS_AX;

namespace opendw
{

Dialog* Dialog::createWithConfig(const ValueMap& config)
{
    CREATE_INIT(Dialog, initWithConfig, config);
}

bool Dialog::initWithConfig(const ValueMap& config)
{
    // TODO: horizontal_title
    // TODO: item input type
    // TODO: appearance target support

    auto padding = map_util::getInt32(config, "padding");
    _padding     = padding == 0 ? 8.0F : padding;
    _width       = map_util::getFloat(config, "width");
    _height      = 20.0F;

    if (_width == 0.0F)
    {
        _width = 600.0F;
    }

    auto type = map_util::getString(config, "type", "brass");
    _darkText = type == "android";

    if (!Panel::initWithStyle(std::format("v2-opaquer/{}", type)))
    {
        return false;
    }

    _alignLeft = map_util::getString(config, "alignment") == "left";
    _actionInputValue = Value::Null;
    setTargetBlock(nullptr);
    _dialogNode = Node::create();
    addChild(_dialogNode, 2);

    // 0x100112625: Configure transparency
    if (auto style = map_util::getString(config, "style"); style == "transparent")
    {
        _batch->setVisible(false);
    }

    // 0x100112761: Create android portrait
    if (_darkText)
    {
        _height += 10.0F;
        _padding += 5.0F;
        auto* sprite = Sprite::createWithSpriteFrameName("banners/android");
        sprite->setScale(0.6F);
        sprite->setAnchorPoint(Point::ANCHOR_MIDDLE_BOTTOM);
        sprite->setPosition(_width * 0.5F, -30.0F);
        _dialogNode->addChild(sprite);
    }

    // 0x1001128C2: Configure sections
    auto& sections = map_util::getArray(config, "sections");
    TextField* previousField = nullptr;

    for (ssize_t i = 0; i < sections.size(); i++)
    {
        auto& section = sections[i].asValueMap();
        Sprite* titleSprite = nullptr;  // Sprite the title should be anchored to

        // 0x100112DEC: Image
        // TODO: image_click (seems broken on v2?)
        if (auto image = map_util::getString(section, "image"); !image.empty())
        {
            if (image.starts_with("http"))
            {
                if (auto& size = map_util::getArray(section, "image_size"); size.size() == 2)
                {
                    auto width    = size[0].asInt();
                    auto height   = size[1].asInt();
                    auto maxWidth = _width - 30.0F;

                    if (width >= maxWidth)
                    {
                        height *= (float)maxWidth / width;
                        width = maxWidth;
                    }

                    auto* sprite = RemoteSprite::createWithURL(image);
                    sprite->setContentSize({(float)width, (float)height});
                    sprite->setAnchorPoint(Point::ANCHOR_MIDDLE_TOP);
                    sprite->setPosition(_width * 0.5F, -(_height + 5.0F));
                    _dialogNode->addChild(sprite);
                    _height += height + _padding + 5.0F;
                }
            }
            else
            {
                if (auto* frame = SpriteFrameCache::getInstance()->getSpriteFrameByName(image))
                {
                    titleSprite = Sprite::createWithSpriteFrame(frame);
                    titleSprite->setAnchorPoint(Point::ANCHOR_MIDDLE_TOP);
                    titleSprite->setPosition(_width * 0.5F, -_height);
                    math_util::scaleToSize(titleSprite, Size::ONE * 50.0F, true);
                    _dialogNode->addChild(titleSprite);
                    _height += math_util::getScaledHeight(titleSprite) + _padding;
                }
            }
        }

        // 0x10011304E: Title
        if (auto title = map_util::getString(section, "title"); !title.empty())
        {
            // TODO: horizontal_title == 0.0
            if (i > 0)
            {
                _height += _padding;
            }

            auto scale = section.contains("input") ? 0.85F : 1.0F;
            auto* label = addText(title, scale);

            if (_darkText)
            {
                label->setColor(Color3B::BLACK);
            }

            // Reposition title sprite & label if sprite is present
            if (titleSprite)
            {
                auto spriteWidth = math_util::getScaledWidth(titleSprite);
                auto labelX      = label->getPositionX() + (_padding + spriteWidth) * 0.5F;
                label->setPosition(labelX, titleSprite->getBoundingBox().getMidY());
                auto titleX = labelX - (_padding + (math_util::getScaledWidth(label) + spriteWidth) * 0.5F);
                titleSprite->setPositionX(titleX);
                _height -= math_util::getScaledHeight(titleSprite) - math_util::getScaledHeight(label);
            }
        }

        // 0x1001132F4: Subtitle
        if (auto subtitle = map_util::getString(section, "subtitle"); !subtitle.empty())
        {
            auto* label = addText(subtitle, 0.85F);
            label->setColor(Color3B::WHITE);
        }

        // 0x10011333B: Text
        if (section.contains("text"))
        {
            auto text  = map_util::getString(section, "text");
            auto scale = map_util::getFloat(section, "text-scale", 0.7F);
            auto color = map_util::getString(section, "text-color", _darkText ? "333333" : "FFFFFF");

            if (section.contains("choice"))
            {
                _height += 10.0F;
            }

            auto* label = addText(text, scale);
            label->setColor(color_util::hexToColor(color));

            // Create choice button
            if (section.contains("choice"))
            {
                auto& choice = map_util::getValue(section, "choice");
                auto* button = SpriteButton::createWithSpriteFrame("white");
                button->setTextureRect(Rect::ZERO);
                button->setCallback([=]() {
                    auto input = array_util::arrayOf(choice);  // Choice value is wrapped in an array
                    GameManager::getInstance()->sendMessage(MessageIdent::DIALOG, _dialogId, input);
                    GameGui::getMain()->hideDialog();
                });  // 0x100116B46
                button->setPosition(label->getPosition());
                button->setContentSize(math_util::getScaledSize(label));  // BUGFIX: Take scaled size into account
                _dialogNode->addChild(button);
            }
        }

        // NOTE: 'node' property is unsupported
        if (section.contains("node"))
        {
            AXLOGW("[Dialog] Unsupported section element: node");
        }

        // 0x10011365F: List
        if (auto& list = map_util::getArray(section, "list"); list != ValueVectorNull)
        {
            for (ssize_t i = 0; i < list.size(); i++)
            {
                // Selection is a bit of a mess but it should preserve the priority order
                auto& element      = list[i].asValueMap();
                auto text          = map_util::getString(element, "text");
                SpriteFrame* frame = nullptr;
                Sprite* sprite     = nullptr;
                auto color         = Color3B::WHITE;

                if (auto image = map_util::getString(element, "image"); !image.empty())
                {
                    frame = SpriteFrameCache::getInstance()->getSpriteFrameByName(image);
                }

                if (element.contains("item"))
                {
                    auto* config = GameConfig::getMain();
                    auto code    = map_util::getUInt32(element, "item");

                    if (auto* item = config->getItemForCode(code))
                    {
                        if (!element.contains("image"))
                        {
                            frame = item->getInventoryFrame();
                            color = item->getSpriteColor();  // Crystal block colors
                        }

                        text = element.contains("text") ? text : item->getTitle();
                    }
                }

                auto x = (i & 1) == 0 ? _padding * 4.0F : _width * 0.5F;
                auto y = -((i >> 1) * 32.0F + _padding * 2.0F + _height);

                // Create image/item sprite
                if (frame)
                {
                    sprite = Sprite::createWithTexture(frame->getTexture(), frame->getRect());
                    sprite->setColor(color);
                    sprite->setAnchorPoint(Point::ANCHOR_MIDDLE_LEFT);
                    sprite->setPosition(x, y);
                    math_util::scaleToSize(sprite, Size::ONE * 32.0F, true);
                    _dialogNode->addChild(sprite);
                    x += math_util::getScaledWidth(sprite) + _padding;
                }

                // Create text label
                auto* label = MultiLabel::createWithBMFont("console+hd.fnt", text);
                label->setScale(0.7F);
                label->setColor(_darkText
                                    ? Color3B::BLACK
                                    : color_util::lerpColor(color_util::rgbToColor(0xFFDC0A), Color3B::WHITE, 0.5F));
                label->setAnchorPoint(Point::ANCHOR_MIDDLE_LEFT);
                label->setPosition(x, y);
                _dialogNode->addChild(label);
            }

            _height += ceilf(list.size() * 0.5F) * 32.0F + _padding;
        }

        // 0x100113C4C: Input
        if (auto& input = map_util::getMap(section, "input"); input != ValueMapNull)
        {
            auto type = getInputTypeForName(map_util::getString(input, "type"));
            auto key  = map_util::getString(input, "key", map_util::getBool(input, "mod") ? "mod" : "");

            if (type != Input::Type::TEXT)
            {
                previousField = nullptr;  // Reset text field chain
            }

            switch (type)
            {
            // 0x100113DD7: Text input
            case Input::Type::TEXT:
            {
                _height += 6.0F;  // TODO: mystery padding
                auto* textField = TextField::create();
                textField->setWidth(_padding * -8.0F + _width);  // TODO: horizontal_title
                textField->setText(map_util::getString(input, "value"));
                textField->usePanelBackground("input/border");
                textField->setAnchorPoint(Point::ANCHOR_MIDDLE_TOP);
                textField->setPosition(_width * 0.5F, -_height);
                // TODO: awesome mode sets max length to 100
                // BUGFIX: Some dialogs use 'maxlength' instead, so properly check for that as well
                textField->setMaxLength(map_util::getInt32(input, "max", map_util::getInt32(input, "maxlength", 36)));
                textField->setPassword(map_util::getBool(input, "password"));
                textField->setReturnCallback([=](TextField*) {
                    if (_changeCallback)
                    {
                        _changeCallback(this);
                    }
                });

                if (input.contains("error"))
                {
                    // TODO: implement error label in TextField
                    showAlert(map_util::getString(input, "error"), "Error", AlertStyle::IconError);
                }

                textField->updateLayout();
                addInput(type, textField, key);
                _dialogNode->addChild(textField);

                if (previousField)
                {
                    previousField->setNextTextField(textField);
                }

                if (i == 0)
                {
                    textField->attachWithIME();  // Attach text field if it's the first input
                }

                previousField = textField;
                _height += math_util::getScaledHeight(textField) + _padding;
                break;
            }
            // 0x100114027: Selection input
            case Input::Type::SELECT:
            case Input::Type::TEXT_SELECT:
            case Input::Type::TEXT_INDEX:
            case Input::Type::COLOR:
            {
                // Create tabs bar
                auto* tabsBar = TabsBar::createWithBackground("tabs/background/square");
                tabsBar->setBackgroundTrimmed(true);
                tabsBar->setBackgroundColor(color_util::rgbToColor(0xD68901));
                tabsBar->setSelectedBackgroundColor(color_util::rgbToColor(0xFFF0E6));
                auto maxColumns = map_util::getInt32(input, "max columns");

                if (maxColumns < 1)
                {
                    maxColumns = 8;
                }
                
                tabsBar->setMaxColumns(maxColumns);
                tabsBar->setPadding(5.0F);
                addInput(type, tabsBar, key);
                _dialogNode->addChild(tabsBar);

                // 0x10011417C: Determine options
                auto& options = map_util::getValue(input, "options");
                ValueVector realOptions;

                if (options.getTypeFamily() == Value::Type::STRING)
                {
                    // Game config path
                    // TODO: won't work as-is for appearance dialog
                    auto path = options.asString();

                    if (path.starts_with('@'))
                    {
                        auto& value = map_util::getValue(GameConfig::getMain()->getData(), path.substr(1));

                        if (value.getTypeFamily() == Value::Type::VECTOR)
                        {
                            realOptions = value.asValueVector();
                        }
                        else
                        {
                            GameGui::getMain()->showAlert("Oops - an error occured!");
                        }
                    }
                }
                else if (options.getTypeFamily() == Value::Type::VECTOR)
                {
                    realOptions = options.asValueVector();  // Options as-is
                }

                // Create selection callback
                tabsBar->setCallback([=](TabsBar*, TabNode*, ssize_t index) {
                    if (type == Input::Type::COLOR)
                    {
                        if (auto tint = map_util::getArray(input, "tint"); tint != ValueVectorNull)
                        {
                            // FIXME: Tab value is set after the initial tab is selected, so we can't use it.
                            auto color = color_util::hexToColor(realOptions[index].asString());

                            for (auto& key : tint)
                            {
                                setInputTint(key.asString(), color);
                            }
                        }
                    }

                    // Fire change callback
                    if (_changeCallback)
                    {
                        _changeCallback(this);
                    }

                    // TODO: fire dialogDidChange event
                });  // 0x100116C5A

                // Calculate min & max tab sizes
                auto tabCountX = MIN(maxColumns, realOptions.size());
                auto rowWidth  = ((_padding * -9.0F + _width) - (float)(tabCountX * 5 - 5)) / (float)tabCountX;
                auto minWidth  = 0.0F;
                auto minHeight = 40.0F;  // NOTE: Not how it's done originally but should produce the same result
                auto maxWidth  = _width;

                if (type == Input::Type::TEXT_SELECT || type == Input::Type::TEXT_INDEX)
                {
                    minWidth = 160.0F;
                }
                else
                {
                    maxWidth /= 6.0F;
                }

                maxWidth = MIN(maxWidth, rowWidth);
                auto maxHeight = maxWidth * 0.9F;

                // Prepare tab list & calculate final tab size
                struct Tab
                {
                    Sprite* image;
                    std::string text;
                    Value value;
                };

                std::vector<Tab> tabs;

                for (ssize_t i = 0; i < realOptions.size(); i++)
                {
                    auto& option = realOptions[i];
                    Sprite* sprite = nullptr;
                    std::string text;
                    Value value(option.asString());

                    switch (type)
                    {
                    case Input::Type::SELECT:
                    {
                        if (auto* frame = SpriteFrameCache::getInstance()->getSpriteFrameByName(option.asString()))
                        {
                            sprite = Sprite::createWithTexture(frame->getTexture(), frame->getRect());
                        }

                        break;
                    }
                    case Input::Type::TEXT_SELECT:
                    {
                        text = option.asString();
                        break;
                    }
                    case Input::Type::TEXT_INDEX:
                    {
                        text = option.asString();
                        value = Value(i);  // Return tab index as value
                        break;
                    }
                    case Input::Type::COLOR:
                    {
                        auto width = MIN(maxWidth, 50.0F);
                        sprite = Sprite::createWithSpriteFrameName("buttons/swatch");
                        sprite->setColor(color_util::hexToColor(option.asString()));
                        math_util::scaleToSize(sprite, {width, width * 0.7F});
                        break;
                    }
                    }

                    // Increase min tab size if sprite is larger than it
                    if (sprite)
                    {
                        auto size = math_util::getScaledSize(sprite);
                        minWidth  = MAX(minWidth, size.width);
                        minHeight = MAX(minHeight, size.height);
                    }

                    tabs.push_back({sprite, text, value});
                }

                // Create tabs
                auto tabWidth  = MIN(minWidth, maxWidth);
                auto tabHeight = MIN(minHeight, maxHeight);

                for (auto& tab : tabs)
                {
                    if (tab.image)
                    {
                        math_util::scaleToSize(tab.image, {tabWidth, tabHeight}, true);
                    }

                    tabsBar->addTab()->setImage(tab.image)->setText(tab.text)->setValue(tab.value);
                }

                _height += 5.0F;  // TODO: mystery padding
                tabsBar->setTabSize({tabWidth + 5.0F, tabHeight + 5.0F});
                tabsBar->setAnchorPoint(Point::ANCHOR_MIDDLE_TOP);
                tabsBar->setPosition(_width * 0.5F, -_height);
                tabsBar->updateLayout();
                _height += math_util::getScaledHeight(tabsBar) + _padding;
                break;
            }
            }
        }

        // 0x100115712: Map location
        // NOTE: Mostly customized as the original positioning is borked and
        // our GameMap implementation is different.
        if (auto& map = map_util::getArray(section, "map"); map.size() == 2)
        {
            // Create map sprite
            auto* texture = GameMap::getMain()->getSurfaceMapTexture();
            auto* sprite  = Sprite::createWithTexture(texture);
            auto mapWidth = _width * 0.8F;
            math_util::scaleToSize(sprite, {mapWidth, mapWidth * 0.3F});
            sprite->setAnchorPoint(Point::ANCHOR_MIDDLE_TOP);
            sprite->setPosition(_width * 0.5F, -_height);
            _dialogNode->addChild(sprite);
            _height += math_util::getScaledHeight(sprite) + _padding;

            // X marks the spot!
            auto* marker = Sprite::createWithSpriteFrameName("map/x-red");
            auto point   = _dialogNode->convertToNodeSpace(
                sprite->convertToWorldSpace({map[0].asFloat(), texture->getPixelsHigh() - map[1].asFloat()}));
            marker->setPosition(point);
            marker->setRotation(180.0F);
            marker->setScale(0.3F);
            _dialogNode->addChild(marker);
        }
    }

    if (previousField)
    {
        previousField->setReturnCallback([=](TextField*) { ok(); });

        if (_inputs.size() == 1)
        {
            previousField->setCancelCallback([=](TextField*) { cancel(); });
        }
    }

    _height += _padding + 5.0F;

    // 0x100115B4D: Determine action type
    auto& actions = map_util::getValue(config, "actions");
    _actionType   = getActionTypeForValue(actions);

    if (_actionType !=ActionType::NONE)
    {
        std::vector<std::string> tabNames;

        switch (_actionType)
        {
        case ActionType::OK:
        case ActionType::AUTO:
            tabNames = {"OK"};
            break;
        case ActionType::YESNO:
            tabNames = {"Yes", "No"};
            break;
        case ActionType::BUY:
            tabNames = {"Cancel", "Buy"};
            break;
        case ActionType::CUSTOM:
            for (auto& element : actions.asValueVector())
            {
                tabNames.push_back(element.asString());
            }
            break;
        }

        // 0x100115F0D: Create choice buttons
        auto tabsBar = TabsBar::createWithBackground("buttons/brass");
        tabsBar->setPadding(5.0F);
        tabsBar->setHorizontalPadding(10.0F);
        tabsBar->setBackgroundScale(0.5F);
        tabsBar->setSelectedBackgroundColor(color_util::rgbToColor(0x96320A));

        if (_actionType == ActionType::AUTO && !_inputs.empty())
        {
            tabsBar->addTab()->setText("Cancel")->setBackgroundColor(color_util::rgbToColor(0xC89664));
        }

        for (auto& name : tabNames)
        {
            auto* tab = tabsBar->addTab()->setText(name);

            if (_actionType == ActionType::CUSTOM)
            {
                tab->setValue(Value(name));
            }

            if (name == "Buy")
            {
                tab->setBackgroundColor(color_util::rgbToColor(0x4BFF78));
            }
        }

        tabsBar->updateLayout();
        tabsBar->selectTab(nullptr);
        tabsBar->setCallback(AX_CALLBACK_3(Dialog::onTabSelected, this));
        tabsBar->setAnchorPoint(Point::ANCHOR_MIDDLE_TOP);
        tabsBar->setPosition(_width * 0.5F, -_height);
        _dialogNode->addChild(tabsBar);
        _height += math_util::getScaledHeight(tabsBar) + _padding;
    }

    // Update size & position
    _height += 20.0F;  // 0x100116562
    setBorderScale(0.8F);
    setSize(_width, _height);
    _dialogNode->setContentSize({_width, _height});
    _dialogNode->setAnchorPoint(Point::ANCHOR_TOP_LEFT);
    _dialogNode->setPositionY(_height * 2.0F + (_contentSize.height - _height) * 0.5F);
    updatePosition();
    return true;
}

void Dialog::updatePosition()
{
    auto& winSize = _director->getWinSize();
    auto viewport = _director->getSafeAreaRect();
    Rect dialogArea(viewport.origin + Vec2::ONE * VIEWPORT_PADDING,
                    viewport.size - Vec2::ONE * VIEWPORT_PADDING * 2.0F);
    auto scale = clampf(dialogArea.size.height / _contentSize.height, MIN_DIALOG_SCALE, 1.0F);
    setScale(scale);

    if (_alignLeft)
    {
        setPosition(dialogArea.origin.x, winSize.height * 0.5F);
        setAnchorPoint(Point::ANCHOR_MIDDLE_LEFT);
    }
    else
    {
        auto y = dialogArea.origin.y + dialogArea.size.height * 0.365F;
        auto offsetY = MAX(0.0F, _contentSize.height * scale - dialogArea.size.height * 0.365F);
        setPosition(viewport.getMidX(), MIN((winSize.height + _contentSize.height * scale) * 0.5F, y + offsetY));
        setAnchorPoint(Point::ANCHOR_MIDDLE_TOP);
    }
}

void Dialog::ok()
{
    if (_okCallback)
    {
        _okCallback(this);
    }

    // TODO: event property
    // TODO: fire dialogDidComplete event
    // TODO: autoHideOnComplete

    GameGui::getMain()->hideDialog();
}

void Dialog::cancel()
{
    setInputValues(_initialValues);

    if (_changeCallback)
    {
        _changeCallback(this);
    }

    if (_cancelCallback)
    {
        _cancelCallback(this);
    }

    // TODO: fire dialogDidCancel event

    GameGui::getMain()->hideDialog();
}

MultiLabel* Dialog::addText(std::string_view text, float scale)
{
    auto label = MultiLabel::createWithBMFont("console+hd.fnt", text);
    label->setMaxLineWidth((_width - _padding * 8.0F) / scale);
    label->setScale(scale);
    label->setColor(color_util::rgbToColor(0xFFDC0A));
    auto height = math_util::getScaledHeight(label);
    label->setPosition(_width * 0.5F, -(height * 0.5F + _height));
    _height += _padding + height;
    _dialogNode->addChild(label);
    return label;
}

void Dialog::addInput(Input::Type type, Node* node, const std::string& key)
{
    Input input{type, node};
    _inputs.push_back(input);

    if (!key.empty())
    {
        _inputsByKey[key] = input;
    }
}

void Dialog::setInputTint(const std::string& key, const Color3B& color)
{
    if (auto it = _inputsByKey.find(key); it != _inputsByKey.end())
    {
        if (auto* tabsBar = dynamic_cast<TabsBar*>(it->second.node))
        {
            for (auto* tab : tabsBar->getTabs())
            {
                tab->setImageColor(color);
            }
        }
    }
}

void Dialog::setInputValue(const std::string& key, const Value& value)
{
    if (auto it = _inputsByKey.find(key); it != _inputsByKey.end())
    {
        auto input = it->second;
        auto type  = input.type;

        switch (type)
        {
        case Input::Type::TEXT:
        {
            auto* textField = static_cast<TextField*>(input.node);
            textField->setText(value.asString());
            break;
        }
        case Input::Type::SELECT:
        case Input::Type::TEXT_SELECT:
        case Input::Type::TEXT_INDEX:
        case Input::Type::COLOR:
        {
            auto* tabsBar = static_cast<TabsBar*>(input.node);

            if (type == Input::Type::TEXT_INDEX)
            {
                tabsBar->selectTab(value.asInt());
            }
            else
            {
                tabsBar->selectTab(value);
            }

            break;
        }
        }
    }
}

void Dialog::setInputValues(const ValueMap& values)
{
    if (!_initialValuesSet)
    {
        _initialValues = values;  // Copy
        _initialValuesSet = true;
    }

    for (const auto& entry : values)
    {
        setInputValue(entry.first, entry.second);
    }
}

static Value getInputValue(Dialog::Input input)
{
    switch (input.type)
    {
    case Dialog::Input::Type::TEXT:
    {
        auto* textField = static_cast<TextField*>(input.node);
        return Value(textField->getText());
    }
    case Dialog::Input::Type::SELECT:
    case Dialog::Input::Type::TEXT_SELECT:
    case Dialog::Input::Type::TEXT_INDEX:
    case Dialog::Input::Type::COLOR:
    {
        auto* tabsBar = static_cast<TabsBar*>(input.node);
        return tabsBar->getSelectedValue();
    }
    }

    AX_ASSERT(!"Invalid input type!");
    return Value::Null;
}

ValueVector Dialog::getInputValues() const
{
    ValueVector result;

    for (const auto& input : _inputs)
    {
        result.push_back(getInputValue(input));
    }

    if (!_actionInputValue.isNull())
    {
        result.push_back(_actionInputValue);
    }

    return result;
}

ValueMap Dialog::getInputValuesAsMetadata() const
{
    if (_inputsByKey.empty())
    {
        return ValueMapNull;
    }

    ValueMap result;

    for (const auto& entry : _inputsByKey)
    {
        result[entry.first] = getInputValue(entry.second);
    }

    return result;
}

void Dialog::setTargetBlock(BaseBlock* block)
{
    // The block pointer may get recycled at any time, so we can't safely store it.
    // Store the block position directly instead.
    _targetBlockX = block ? block->getX() : -1;
    _targetBlockY = block ? block->getY() : -1;
}

bool Dialog::isTargetBlock(BaseBlock* block) const
{
    return block->getX() == _targetBlockX && block->getY() == _targetBlockY;
}

void Dialog::onTabSelected(TabsBar* tabsBar, TabNode* node, ssize_t index)
{
    void(Dialog::*handler)() = nullptr;

    switch (_actionType)
    {
    case ActionType::OK:
        handler = &Dialog::ok;
        break;
    case ActionType::YESNO:
        handler = index == 0 ? &Dialog::ok : &Dialog::cancel;
        break;
    case ActionType::BUY:
        handler = index == 1 ? &Dialog::ok : &Dialog::cancel;
        break;
    case ActionType::CUSTOM:
        _actionInputValue = tabsBar->getSelectedValue();
        handler = &Dialog::ok;
        break;
    case ActionType::AUTO:
        handler = index == 1 || tabsBar->getTabCount() == 1 ? &Dialog::ok : &Dialog::cancel;
        break;
    }

    if (handler)
    {
        (this->*handler)();
    }
}

Dialog::ActionType Dialog::getActionTypeForValue(const Value& value)
{
    if (value.getTypeFamily() == Value::Type::VECTOR)
    {
        return ActionType::CUSTOM;
    }
    else if (value.getTypeFamily() == Value::Type::STRING)
    {
        auto name = value.asString();

        if (name == "none")
            return ActionType::NONE;
        if (name == "ok")
            return ActionType::OK;
        if (name == "yesno")
            return ActionType::YESNO;
        else if (name == "buy")
            return ActionType::BUY;
    }

    return ActionType::AUTO;
}

Dialog::Input::Type Dialog::getInputTypeForName(const std::string& name)
{
    if (name == "text")
        return Input::Type::TEXT;
    else if (name == "select")
        return Input::Type::SELECT;
    else if (name == "text select")
        return Input::Type::TEXT_SELECT;
    else if (name == "text index")
        return Input::Type::TEXT_INDEX;
    else if (name == "color")
        return Input::Type::COLOR;

    AX_ASSERT(!"Invalid input type!");
    return Input::Type::INVALID;
}

}  // namespace opendw
