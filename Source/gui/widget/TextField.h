#ifndef __TEXT_FIELD_H__
#define __TEXT_FIELD_H__

#include "axmol.h"

#include "event/EventListenerContainer.h"

namespace opendw
{

class Panel;
class MultiLabel;

/*
 * Widget that handles user text input.
 * 
 * TODO: undo & redo actions, error label...
 */
class TextField : public ax::Node, public ax::IMEDelegate, EventListenerContainer
{
public:
    virtual ~TextField() override;

    /*
     * Detaches the current active text field.
     * Because of limitations with how touch input is currently handled,
     * text fields cannot detach themselves if touch input is swallowed
     * by a node with a higher priority.
     * Therefore, you should call this in your onTouchBegan handlers
     * whenever they stop the propagation of the event.
     */
    static void detachIME();

    static TextField* create(std::string_view fontFile = "console+hd.fnt");

    bool initWithFont(std::string_view fontFile);

    void onEnter() override;
    void onExit() override;

    void draw(ax::Renderer* renderer, const ax::Mat4& transform, uint32_t flags) override;

    void updateLayout();
    void updateValueLabel();

    ax::LayerColor* useColorBackground(const ax::Color4B& color);
    Panel* usePanelBackground(const std::string& style);

    void setTitle(std::string_view title);
    void setTitleColor(const ax::Color3B& color);
    MultiLabel* getTitleLabel() const { return _titleLabel; }

    void setHint(std::string_view hint);
    void setHintColor(const ax::Color3B& color);
    MultiLabel* getHintLabel() const { return _hintLabel; }

    std::string filterText(const char* text, ssize_t length);
    void setText(const std::string& text);
    void setTextColor(const ax::Color3B& color);
    const std::string& getText() const { return _value; }

    void setMaxLength(ssize_t length);
    ssize_t getMaxLength() const { return _maxLength; }

    void moveCaret(int direction, bool jump = false);
    void resetCaretVisibility() { _caretTime = ax::utils::gettime(); }
    void setCaretPosition(ssize_t position);
    ssize_t getCaretPosition() const { return _caretPosition; }
    ssize_t caretPositionForScreenX(float x) const;

    typedef std::pair<ssize_t, ssize_t> Word;
    Word findWordAtIndex(ssize_t charIndex) const;

    bool copySelectionToClipboard();
    void pasteFromClipboard();

    void selectAll();
    Word selectWord(ssize_t charIndex);
    void resetSelection();
    bool eraseSelection();
    bool hasSelection() const;
    ssize_t getSelectionSize() const;
    std::string getSelectedText() const;
    void setSelectionColor(const ax::Color4F& color) { _selectionColor = color; }

    void setNextTextField(TextField* textField) { _nextField = textField; }
    TextField* getNextTextField() const { return _nextField; }

    typedef std::function<void(TextField*)> Callback;
    void setReturnCallback(Callback callback) { _returnCallback = callback; }
    void setCancelCallback(Callback callback) { _cancelCallback = callback; }

    void setWidth(float width);
    void setPadding(float padding);

    void setPassword(bool password);
    bool isPassword() const { return _password; }

    bool isActive() const { return _active; }

    void onWindowUnfocused(ax::Event* event);

    bool onTouchBegan(ax::Touch* touch, ax::Event* event);
    void onTouchMoved(ax::Touch* touch, ax::Event* event);

    typedef ax::EventKeyboard::KeyCode KeyCode;
    void onKeyPressed(KeyCode key, ax::Event* event);

protected:
    void insertText(const char* text, size_t length) override;
    void deleteBackward(size_t length) override;
    void deleteForward(size_t length);
    bool canAttachWithIME() override { return !_active; }
    void didAttachWithIME() override;
    bool canDetachWithIME() override { return _active; }
    void didDetachWithIME() override;

private:
    inline static TextField* sActiveTextField = nullptr;

    ax::EventListenerKeyboard* _keyListener;
    ax::BMFontConfiguration* _fontConfiguration;  // Font configuration for filtering unsupported characters
    ax::ClippingRectangleNode* _clippingNode;
    ax::Node* _background;
    ax::DrawNode* _clippedDrawNode;  // Selection highlight
    ax::DrawNode* _drawNode;  // Caret
    MultiLabel* _titleLabel;
    MultiLabel* _hintLabel;
    MultiLabel* _valueLabel;
    std::string _value;
    ax::Rect _valueRect;
    ssize_t _maxLength;
    ssize_t _caretPosition;
    ssize_t _selectionIndex;  // Index at which text selection began
    ax::Color4F _selectionColor;
    Word _selectedWord;  // Starting word for word selection mode
    TextField* _nextField;
    Callback _returnCallback;
    Callback _cancelCallback;
    bool _wordSelectionMode;
    int _fastClickCount;
    ax::Point _previousTouchLocation;
    double _lastClickAt;
    double _caretTime;  // Used for caret blinking
    float _currentLabelOffset;  // Current X offset of the value label
    bool _labelPositionNeedsUpdate;
    float _width;
    float _padding;
    bool _password;
    bool _valueDirty;
    bool _layoutDirty;
    bool _active;
};

}  // namespace opendw

#endif  // __TEXT_FIELD_H__
