#ifndef __TABS_BAR_H__
#define __TABS_BAR_H__

#include "axmol.h"

namespace opendw
{

class MultiLabel;
class TabsBar;

class TabNode : public ax::Node
{
public:
    static TabNode* create(TabsBar* tabsBar);

    bool init(TabsBar* tabsBar);

    void visit(ax::Renderer* renderer, const ax::Mat4& transform, uint32_t flags) override;

    void updateLayout();
    void updateSelection();

    TabNode* setText(std::string_view text);
    TabNode* setImage(std::string_view frameName);
    TabNode* setImage(ax::Sprite* sprite);
    TabNode* setImageColor(const ax::Color3B& color);
    TabNode* setBackgroundColor(const ax::Color3B& color);
    TabNode* setTarget(ax::Node* target);
    TabNode* setValue(const ax::Value& value);

    ssize_t getIndex() const { return _index; }
    const ax::Value& getValue() const { return _value; }

protected:
    friend class TabsBar;

    void setIndex(ssize_t index) { _index = index; }
    void setSelected(bool selected);

    TabsBar* _tabsBar;
    ssize_t _index;
    ax::Sprite* _background;
    ax::Color3B _baseBackgroundColor;
    MultiLabel* _label;
    ax::Sprite* _imageSprite;
    ax::Color3B _baseImageColor;
    ax::Vec2 _baseImageScale;
    ax::Node* _target;
    ax::Value _value;
    bool _selected;
    bool _layoutDirty;
};

class TabsBar : public ax::Node
{
public:
    CREATE_FUNC(TabsBar);
    static TabsBar* createWithBackground(std::string_view frameName);
    static TabsBar* createWithBackground(ax::SpriteFrame* frame);

    bool init() override;
    bool initWithBackground(std::string_view frameName);
    bool initWithBackground(ax::SpriteFrame* frame);

    void onEnter() override;
    void onExit() override;

    void visit(ax::Renderer* renderer, const ax::Mat4& transform, uint32_t flags) override;

    void updateLayout();

    TabNode* addTab();
    void removeTab(ssize_t index);
    void removeTab(TabNode* tab);
    void removeAllTabs();

    ssize_t getTabCount() const { return _tabs.size(); }
    TabNode* getTab(ssize_t index) const;
    const std::vector<TabNode*> getTabs() const { return _tabs; }

    void selectTab(ssize_t index);
    void selectTab(const ax::Value& value);
    void selectTab(TabNode* tab);
    TabNode* getSelectedTab() const { return _selectedTab; }
    ssize_t getSelectedTabIndex() const;
    const ax::Value& getSelectedValue() const;

    void setBackgroundTrimmed(bool trimmed);
    void setBackgroundScale(float scale);
    void setBackgroundColor(const ax::Color3B& color);
    void setSelectedBackground(ax::SpriteFrame* frame);
    void setSelectedBackground(std::string_view frameName);
    void setSelectedBackgroundColor(const ax::Color3B& color);
    void setImageColor(const ax::Color3B& color);
    void setSelectedImageColor(const ax::Color3B& color);
    void setLabelColor(const ax::Color3B& color);
    void setSelectedLabelColor(const ax::Color3B& color);
    void setMaxColumns(int maxColumns);
    void setPadding(float padding);
    void setHorizontalPadding(float padding);
    void setTabSize(const ax::Vec2& size);

    typedef std::function<void(TabsBar*, TabNode*, ssize_t)> Callback;
    void setCallback(Callback callback) { _callback = callback; }

    ax::Size getAbsoluteTabSize() const;

    bool onTouchBegan(ax::Touch* touch, ax::Event* event);

private:
    friend class TabNode;

    ax::EventListenerTouchOneByOne* _touchListener;
    ax::SpriteFrame* _backgroundFrame;
    bool _trimBackground;
    float _backgroundScale;
    ax::Color3B _backgroundColor;
    ax::SpriteFrame* _selectedBackgroundFrame;
    ax::Color3B _selectedBackgroundColor;
    ax::Color3B _imageColor;
    ax::Color3B _selectedImageColor;
    ax::Color3B _labelColor;
    ax::Color3B _selectedLabelColor;
    int _maxColumns;
    float _padding;
    float _horizontalPadding;
    ax::Vec2 _tabSize;
    std::vector<TabNode*> _tabs;
    TabNode* _selectedTab;
    Callback _callback;
    bool _layoutDirty;
};

}  // namespace opendw

#endif  // __TABS_BAR_H__
