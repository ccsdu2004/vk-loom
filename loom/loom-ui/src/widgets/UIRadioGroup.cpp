#include <loom_ext/ui/widgets/UIRadioGroup.h>

#include <loom_ext/ui/widgets/UIRadioButton.h>

#include <algorithm>
#include <memory>

namespace loom::ui {

struct UIRadioGroup::Impl {
    std::vector<UIRadioButton*> members;
    Signal<int> selection_changed;
    int selected = -1;
};

UIRadioGroup::UIRadioGroup() : impl_(std::make_unique<Impl>()) {}
UIRadioGroup::~UIRadioGroup() = default;

std::shared_ptr<UIRadioButton> UIRadioGroup::addButton(const String& label) {
    auto self = weak_from_this().lock();
    if (!self) {
        return nullptr;
    }
    auto radio = std::make_shared<UIRadioButton>(self);
    radio->setText(label);
    return radio;
}

void UIRadioGroup::notifyChecked(UIRadioButton* radio) {
    if (radio == nullptr) {
        return;
    }
    int index = -1;
    for (int i = 0; i < static_cast<int>(impl_->members.size()); ++i) {
        if (impl_->members[i] == radio) {
            index = i;
            break;
        }
    }
    if (index < 0) {
        return;
    }
    for (UIRadioButton* member : impl_->members) {
        if (member != radio) {
            member->setChecked(false);
        }
    }
    impl_->selected = index;
    impl_->selection_changed.emit(index);
}

void UIRadioGroup::selectIndex(int index) {
    if (index < 0 || index >= static_cast<int>(impl_->members.size())) {
        return;
    }
    for (int i = 0; i < static_cast<int>(impl_->members.size()); ++i) {
        impl_->members[i]->setChecked(i == index);
    }
    impl_->selected = index;
}

int UIRadioGroup::selectedIndex() const noexcept { return impl_->selected; }

int UIRadioGroup::selectedCount() const noexcept {
    int count = 0;
    for (UIRadioButton* member : impl_->members) {
        if (member->isChecked()) {
            ++count;
        }
    }
    return count;
}

Signal<int>& UIRadioGroup::onSelectionChanged() noexcept {
    return impl_->selection_changed;
}

void UIRadioGroup::addMember(UIRadioButton* radio) {
    if (radio == nullptr) {
        return;
    }
    if (std::find(impl_->members.begin(), impl_->members.end(), radio) ==
        impl_->members.end()) {
        impl_->members.push_back(radio);
    }
}

void UIRadioGroup::removeMember(UIRadioButton* radio) {
    const auto it = std::find(impl_->members.begin(), impl_->members.end(),
                              radio);
    if (it == impl_->members.end()) {
        return;
    }
    const int index = static_cast<int>(it - impl_->members.begin());
    impl_->members.erase(it);
    if (impl_->selected == index) {
        impl_->selected = -1;
    } else if (impl_->selected > index) {
        --impl_->selected;
    }
}

}  // namespace loom::ui
