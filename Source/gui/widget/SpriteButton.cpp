#include "SpriteButton.h"

#include "gui/widget/MultiLabel.h"
#include "gui/widget/TextField.h"
#include "util/AxUtil.h"
#include "util/MathUtil.h"
#include "AudioManager.h"
#include "CommonDefs.h"

USING_NS_AX;

namespace opendw
{

SpriteButton::~SpriteButton()
{
    _eventDispatcher->removeEventListener(_touchListener);
}

SpriteButton* SpriteButton::createWithSpriteFrame(const std::string& frame)
{
    CREATE_INIT(SpriteButton, initWithSpriteFrame, frame);
}

SpriteButton* SpriteButton::createWithBackground(const std::string& background,
                                                 const std::string& foreground,
                                                 bool trimForeground)
{
    CREATE_INIT(SpriteButton, initWithBackground, background, foreground, trimForeground);
}

bool SpriteButton::initWithSpriteFrame(const std::string& frame)
{
    if (!Sprite::initWithSpriteFrameName(frame))
    {
        return false;
    }

    _callback   = nullptr;
    _titleLabel = MultiLabel::createWithBMFont("console+hd.fnt", "");  // Create even if it isn't used
    _titleLabel->setPosition(_contentSize * 0.5F);
    _titleLabel->setColor(Color3B::BLACK);
    addChild(_titleLabel, 2);
    setCascadeOpacityEnabled(true);
    return true;
}

bool SpriteButton::initWithBackground(const std::string& background, const std::string& foreground, bool trimForeground)
{
    if (!initWithSpriteFrame(background))
    {
        return false;
    }

    if (trimForeground)
    {
        auto frame = SpriteFrameCache::getInstance()->getSpriteFrameByName(foreground);

        if (!frame)
        {
            return false;
        }

        _foregroundSprite = Sprite::createWithTexture(frame->getTexture(), frame->getRect());
    }
    else
    {
        _foregroundSprite = Sprite::createWithSpriteFrameName(foreground);
    }

    _foregroundSprite->setPosition(_contentSize * 0.5F);
    addChild(_foregroundSprite, 1);
    return true;
}

void SpriteButton::onEnter()
{
    Sprite::onEnter();

    // Create touch listener
    _touchListener = EventListenerTouchOneByOne::create();
    _touchListener->setSwallowTouches(true);
    _touchListener->onTouchBegan = AX_CALLBACK_2(SpriteButton::onTouchBegan, this);
    _touchListener->onTouchMoved = AX_CALLBACK_2(SpriteButton::onTouchMoved, this);
    _eventDispatcher->addEventListenerWithSceneGraphPriority(_touchListener, this);
}

void SpriteButton::onExit()
{
    _eventDispatcher->removeEventListener(_touchListener);
    Sprite::onExit();
}

void SpriteButton::showSpinner()
{
    hideSpinner();
    _titleLabel->setVisible(false);
    _spinner        = Sprite::createWithSpriteFrameName("icons/gear");
    auto& size      = _spinner->getContentSize();
    auto targetSize = (_contentSize - Vec2::ONE * 10.0F) / (size);
    _spinner->setPosition(_contentSize * 0.5F);
    _spinner->setScale(fminf(1.0F, fminf(targetSize.width, targetSize.height)));
    addChild(_spinner);
    _spinner->runAction(RepeatForever::create(RotateBy::create(1.0F, 360.0F)));
}

void SpriteButton::hideSpinner()
{
    if (_spinner)
    {
        _spinner->removeFromParent();
        _spinner = nullptr;
        _titleLabel->setVisible(true);
    }
}

void SpriteButton::scaleToSize(const Size& size, bool fillForeground)
{
    math_util::scaleToSize(this, size);

    if (_foregroundSprite)
    {
        auto scaleX = _foregroundSprite->getScaleX();
        auto scaleY = _foregroundSprite->getScaleY();

        if (scaleX == scaleY)
        {
            if (fillForeground)
            {
                scaleX = _contentSize.height / (_foregroundSprite->getContentSize().width - 4.0F);
                _foregroundSprite->setScaleX(scaleX);
            }

            _foregroundSprite->setScaleY(scaleX / (_scaleY / _scaleX));
        }
    }
}

bool SpriteButton::onTouchBegan(Touch* touch, Event* event)
{
    if (!ax_util::isNodeVisible(this) || _spinner)
    {
        return false;
    }

    auto location = touch->getLocation();
    auto rect     = Rect(Point::ZERO, _contentSize);

    if (isScreenPointInRect(location, Camera::getVisitingCamera(), getWorldToNodeTransform(), rect, nullptr))
    {
        AudioManager::getInstance()->playButtonSfx();
        TextField::detachIME();

        if (_callback)
        {
            _callback();
        }

        _dragOffset = convertToNodeSpace(location);
        event->stopPropagation();
        return true;
    }

    return false;
}

void SpriteButton::onTouchMoved(Touch* touch, Event* event)
{
    if (_dragCallback)
    {
        auto point = convertToWorldSpace(convertToNodeSpace(touch->getLocation()) - _dragOffset);
        _dragCallback(point);
    }
}

}  // namespace opendw
