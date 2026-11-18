#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiSignal.h>
#include <loom_ext/ui/UiTypes.h>
#include <loom_ext/ui/widgets/UIWidget.h>

#include <memory>
#include <vector>

namespace loom::ui {

class UIManager;

/// Dropdown selection control. The item list opens as a UIManager popup.
class LOOM_UI_API UIComboBox : public UIWidget {
public:
    UIComboBox();
    ~UIComboBox() override;

    void setUIManager(UIManager* manager) noexcept;

    void setItems(const std::vector<String>& items);
    void addItem(const String& item);
    void clear();
    int selectedIndex() const noexcept;
    void setSelectedIndex(int index);
    const String& currentText() const noexcept;

    Signal<int>& onSelectionChanged() noexcept;

    void open();
    void close();
    bool isPopupOpen() const noexcept;

    void setItemHeight(float height) noexcept;
    float itemHeight() const noexcept;
    void setAlignment(HAnchor align) noexcept;
    HAnchor alignment() const noexcept;

    void update(float dt) override;
    void draw(RenderTarget& target, RenderStates states) const override;
    bool processEvent(const Event& event) override;

protected:
    void handleManagerDestroyed() override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
