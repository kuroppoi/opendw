#ifndef __MESSAGE_WINDOW_H__
#define __MESSAGE_WINDOW_H__

#include "axmol.h"

namespace opendw
{

class MultiLabel;
class Panel;
class SpriteButton;

/*
 * CLASS: MessageWindow : CCNode @ 0x10031D390
 */
class MessageWindow : public ax::Node
{
public:
    struct Message
    {
        MultiLabel* label;
        double createdAt;
        float opacity;  // ax::Node uses uint8_t for opacity which makes interpolation tricky
    };

    CREATE_FUNC(MessageWindow);

    bool init() override;

    void update(float deltaTime) override;
    void updateMessages();
    void updateFontSize();
    void updateClippingArea();

    void toggle();

    void addMessage(std::string_view message, const ax::Color3B& color, const std::string& sfx = "", float gain = 0.0F);

    void setWindowSize(ax::Size size);
    void setFontSize(int size);

    void setWindowed(bool windowed);
    bool isWindowed() const { return _windowed; }

    /* @return Rect within the viewport that the message window is allowed to exist in. */
    ax::Rect getSafeAreaRect() const;
    ax::Rect getSafeAreaRect(const ax::Point& position, const ax::Size& size) const;

    float getLineWidth() const;

    void onWindowResized();

private:
    std::vector<Message> _messages;
    ax::ClippingRectangleNode* _clippingNode;
    ax::Node* _messageNode;
    Panel* _panel;
    ax::Sprite* _panelBackground;
    ax::DrawNode* _debugNode;
    SpriteButton* _resizeButton;
    SpriteButton* _moveButton;
    SpriteButton* _fontSizeButton;
    ax::Point _preferredPosition;
    ax::Size _preferredSize;
    int _fontSize;
    float _messageScale;
    float _lastMessagePosition;
    float _offset;
    float _panelOpacity;
    float _buttonOpacity;
    double _lastShowedOptionsAt;
    bool _windowed;
};

}  // namespace opendw

#endif  // __MESSAGE_WINDOW_H__
