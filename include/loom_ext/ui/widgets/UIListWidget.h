#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/widgets/UIScrollableContainer.h>

#include <functional>
#include <memory>
#include <vector>

namespace loom::ui {

class LOOM_UI_API UIListWidget : public UIScrollableContainer {
public:
    using ItemFactory = std::function<std::shared_ptr<UIWidget>(
        const String& item, std::size_t index)>;

    UIListWidget();
    ~UIListWidget() override;

    void setItems(const std::vector<String>& items);
    void addItem(const String& item);
    void clear();
    void refresh();

    void setItemFactory(ItemFactory factory);

    void update(float dt) override;
    Vec2 naturalSize() const override;

private:
    void rebuild();

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
