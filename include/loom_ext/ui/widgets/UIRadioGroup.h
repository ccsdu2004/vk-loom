#pragma once

#include <loom_ext/ui/UIExport.h>
#include <loom_ext/ui/UiSignal.h>
#include <loom_ext/ui/UiTypes.h>

#include <memory>
#include <vector>

namespace loom::ui {

class UIRadioButton;

class LOOM_UI_API UIRadioGroup : public std::enable_shared_from_this<UIRadioGroup> {
public:
    UIRadioGroup();
    ~UIRadioGroup();

    UIRadioGroup(const UIRadioGroup&) = delete;
    UIRadioGroup& operator=(const UIRadioGroup&) = delete;

    std::shared_ptr<UIRadioButton> addButton(const String& label);
    void notifyChecked(UIRadioButton* radio);
    void selectIndex(int index);
    int selectedIndex() const noexcept;
    int selectedCount() const noexcept;

    Signal<int>& onSelectionChanged() noexcept;

    void addMember(UIRadioButton* radio);
    void removeMember(UIRadioButton* radio);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace loom::ui
