#ifndef __SPRITE_BUTTON_H__
#define __SPRITE_BUTTON_H__

#include "axmol.h"

namespace opendw
{

/*
 * CLASS: BatchSpriteButton : CCSprite @ 0x1003174B8
 *
 * Includes BatchSpriteButtonDraggable functionality!
 * (it seemed a little bit silly to make a whole separate class for it...)
 * 
 * FIXME: One advantage of BatchSpriteButton was that they could be batched.
 * Unfortunately, because ax::Label does not inherit from ax::Sprite, this is no longer possible.
 */
class SpriteButton : public ax::Sprite
{
public:
    typedef std::function<void()> Callback;

    /* FUNC: BatchSpriteButton::dealloc @ 0x100079D45 */
    virtual ~SpriteButton() override;

    static SpriteButton* createWithSpriteFrame(const std::string& frame);
    static SpriteButton* createWithBackground(const std::string& background,
                                              const std::string& foreground,
                                              bool trimForeground = false);

    /* FUNC: BatchSpriteButton::initWithSpriteFrame:title:block: @ 0x1000792D2 */
    bool initWithSpriteFrame(const std::string& frame);

    /* FUNC: BatchSpriteButton::initWithBackground:trimmedForeground:color:block: @ 0x100079195 */
    bool initWithBackground(const std::string& background, const std::string& foreground, bool trimForeground = false);

    /* FUNC: BatchSpriteButton::onEnter @ 0x1000793F7 */
    void onEnter() override;

    /* FUNC: BatchSpriteButton::onExit @ 0x100079D0F */
    void onExit() override;

    /* FUNC: BatchSpriteButton::showSpinner @ 0x100079743 */
    void showSpinner();

    /* FUNC: BatchSpriteButton::hideSpinner @ 0x1000798A5 */
    void hideSpinner();

    /* FUNC: BatchSpriteButton::scaleToSize:fillForeground: @ 0x100079953 */
    void scaleToSize(const ax::Size& size, bool fillForeground = false);

    /* FUNC: BatchSpriteButton::foregroundSprite @ 0x100079F19 */
    ax::Sprite* getForegroundSprite() const { return _foregroundSprite; }

    /* FUNC: BatchSpriteButton::setBlock: @ 0x1000798F2 */
    void setCallback(const Callback& callback) { _callback = callback; }

    typedef std::function<void(ax::Point)> DragCallback;
    void setDragCallback(DragCallback callback) { _dragCallback = callback; }

    /* FUNC: BatchSpriteButton::setTitle: @ 0x100079E97 */
    void setTitle(const std::string& title) { _titleLabel->setString(title); }

    /* FUNC: BatchSpriteButton::setTitleColor: @ 0x100079ECF */
    void setTitleColor(const ax::Color3B& color) { _titleLabel->setColor(color); }
    void setTitleOffset(const ax::Vec2& offset) { _titleLabel->setPosition(_contentSize * 0.5F + offset); }

    /* FUNC: BatchSpriteButton::ccMouseDown: @ 0x100078E57 */
    bool onTouchBegan(ax::Touch* touch, ax::Event* event);
    void onTouchMoved(ax::Touch* touch, ax::Event* event);

protected:
    ax::EventListenerTouchOneByOne* _touchListener;
    ax::Sprite* _foregroundSprite;  // BatchSpriteButton::foregroundSprite @ 0x100311CC0
    ax::Label* _titleLabel;         // BatchSpriteButton::titleLabel @ 0x100311CD8
    Callback _callback;             // BatchSpriteButton::block_ @ 0x100311CA0
    DragCallback _dragCallback;
    ax::Point _dragOffset;
    ax::Sprite* _spinner;
};

}  // namespace opendw

#endif  // __SPRITE_BUTTON_H__
