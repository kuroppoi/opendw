#ifndef __DIALOG_H__
#define __DIALOG_H__

#include "gui/widget/Panel.h"

namespace opendw
{

class BaseBlock;
class MultiLabel;
class TabsBar;
class TabNode;  // onTabSelected

/*
 * CLASS: Dialog : Panel @ 0x10031AC58
 *
 * Dialogs are configurable modal windows for displaying info or collecting user input.
 */
class Dialog : public Panel
{
public:
    enum class ActionType
    {
        NONE,                // No actions
        OK,                  // [OK]
        YESNO,               // [Yes, No]
        BUY,                 // [Cancel, Buy]
        // FACEBOOK_CONNECT  // [Cancel, Connect]
        // FACEBOOK_INVITE   // [Cancel, Invite]
        CUSTOM,              // Custom array of actions
        AUTO                 // [Cancel, OK] or just [OK] if no inputs are present

    };

    struct Input
    {
        enum class Type
        {
            INVALID,
            TEXT,
            SELECT,
            TEXT_SELECT,
            TEXT_INDEX,
            COLOR
            // ITEM
        } type;
        ax::Node* node;
    };

    static Dialog* createWithConfig(const ax::ValueMap& config);

    bool initWithConfig(const ax::ValueMap& config);

    void updatePosition();

    void ok();
    void cancel();

    MultiLabel* addText(std::string_view text, float scale = 1.0F);

    void addInput(Input::Type type, ax::Node* node, const std::string& key);
    void setInputTint(const std::string& key, const ax::Color3B& color);
    void setInputValue(const std::string& key, const ax::Value& value);
    void setInputValues(const ax::ValueMap& values);
    ax::ValueVector getInputValues() const;
    ax::ValueMap getInputValuesAsMetadata() const;

    void setDialogId(int32_t id) { _dialogId = id; }
    int32_t getDialogId() const { return _dialogId; }

    void setTargetBlock(BaseBlock* block);
    bool isTargetBlock(BaseBlock* block) const;

    typedef std::function<void(Dialog*)> Callback;
    void setOkCallback(Callback callback) { _okCallback = callback; }
    void setCancelCallback(Callback callback) { _cancelCallback = callback; }
    void setChangeCallback(Callback callback) { _changeCallback = callback; }

    void onTabSelected(TabsBar* tabsBar, TabNode* tab, ssize_t index);

private:
    static ActionType getActionTypeForValue(const ax::Value& value);
    static Input::Type getInputTypeForName(const std::string& name);

    ax::Node* _dialogNode;
    int32_t _dialogId;
    int16_t _targetBlockX;
    int16_t _targetBlockY;
    float _padding;
    float _width;
    float _height;
    bool _darkText;
    bool _alignLeft;
    Callback _okCallback;
    Callback _cancelCallback;
    Callback _changeCallback;
    std::vector<Input> _inputs;
    std::map<std::string, Input> _inputsByKey;
    ax::ValueMap _initialValues;
    bool _initialValuesSet;
    ActionType _actionType;
    ax::Value _actionInputValue;
};

}  // namespace opendw

#endif  // __DIALOG_H__
