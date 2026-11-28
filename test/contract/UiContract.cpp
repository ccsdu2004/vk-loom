#include <gtest/gtest.h>

#include <loom_ext/ui/Ui.h>

#include <loom/Renderer.h>
#include <loom_ext/text/Text.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace {

using namespace loom::ui;

Event mouseMoved(Vec2 position) {
    Event event;
    event.kind = Event::Kind::MouseMoved;
    event.mouse_moved.position = {static_cast<int>(position.x),
                                  static_cast<int>(position.y)};
    return event;
}

Event mousePressed(Vec2 position) {
    Event event;
    event.kind = Event::Kind::MouseButtonPressed;
    event.mouse_button_pressed.button = Mouse::Button::Left;
    event.mouse_button_pressed.position = {static_cast<int>(position.x),
                                           static_cast<int>(position.y)};
    return event;
}

Event mouseReleased(Vec2 position) {
    Event event;
    event.kind = Event::Kind::MouseButtonReleased;
    event.mouse_button_released.button = Mouse::Button::Left;
    event.mouse_button_released.position = {static_cast<int>(position.x),
                                            static_cast<int>(position.y)};
    return event;
}

class TestWidget : public UIWidget {
public:
    explicit TestWidget(WidgetType type = WidgetType::Label)
        : UIWidget(type) {}
};

}  // namespace

TEST(UiContract, WindowPointMapsToFramebufferPixels) {
    EXPECT_EQ(mapWindowPointToFramebuffer({100.0f, 50.0f},
                                          {800.0f, 600.0f},
                                          {1600.0f, 900.0f}),
              (Vec2i{200, 75}));
    EXPECT_EQ(mapWindowPointToFramebuffer({10.0f, 20.0f}, {0.0f, 0.0f},
                                          {800.0f, 600.0f}),
              (Vec2i{10, 20}));
    EXPECT_EQ(mapWindowPointToFramebuffer({10.0f, 20.0f}, {800.0f, 600.0f},
                                          {800.0f, 600.0f}),
              (Vec2i{10, 20}));
}

TEST(UiContract, UnitAndSizePolicyResolve) {
    EXPECT_FLOAT_EQ(UIUnit::px(12.0f).resolve(100.0f), 12.0f);
    EXPECT_FLOAT_EQ(UIUnit::percent(25.0f).resolve(100.0f), 25.0f);
    EXPECT_FLOAT_EQ(UIUnit::flex(1.0f).resolve(100.0f), 0.0f);
    EXPECT_FLOAT_EQ(UIUnit::natural().resolve(100.0f), 0.0f);

    const SizePolicy fixed = SizePolicy::fixed(30.0f, 40.0f);
    EXPECT_EQ(fixed.widthMode, SizeMode::Fixed);
    EXPECT_EQ(fixed.heightMode, SizeMode::Fixed);
    EXPECT_EQ(SizePolicy::fillParent().widthMode, SizeMode::FitParent);
    EXPECT_EQ(SizePolicy::percent(50.0f, 50.0f).widthValue, 50.0f);
}

TEST(UiContract, DockResolveHonoursAnchors) {
    const Vec2 widget{40.0f, 20.0f};
    const Vec2 parent{200.0f, 100.0f};

    EXPECT_EQ(UIDock::topLeft({0.0f, 0.0f}).resolve(widget, parent),
              (Vec2{0.0f, 0.0f}));
    EXPECT_EQ(UIDock::center({0.0f, 0.0f}).resolve(widget, parent),
              (Vec2{80.0f, 40.0f}));
    EXPECT_EQ(UIDock::bottomRight({5.0f, 5.0f}).resolve(widget, parent),
              (Vec2{155.0f, 75.0f}));
    EXPECT_FALSE(UIDock{}.isDocked());
}

TEST(UiContract, WidgetGeometryAndHitTest) {
    TestWidget widget;
    widget.setPosition({10.0f, 20.0f});
    widget.setSize({100.0f, 50.0f});
    widget.setPadding({4.0f, 6.0f});

    EXPECT_EQ(widget.position(), (Vec2{10.0f, 20.0f}));
    EXPECT_EQ(widget.size(), (Vec2{100.0f, 50.0f}));
    EXPECT_TRUE(widget.contains({50.0f, 40.0f}));
    EXPECT_FALSE(widget.contains({0.0f, 0.0f}));

    const Rect content = widget.contentRect();
    EXPECT_EQ(content.position, (Vec2{14.0f, 26.0f}));
    EXPECT_EQ(content.size, (Vec2{92.0f, 38.0f}));

    EXPECT_EQ(widget.hitTest({50.0f, 40.0f}), &widget);
    EXPECT_EQ(widget.hitTest({0.0f, 0.0f}), nullptr);

    widget.setSizePolicy(SizePolicy::fillParent());
    EXPECT_EQ(SizePolicy::modeFromUnit(widget.widthUnit()), SizeMode::FitParent);
}

TEST(UiContract, WidgetStateTransitionsFromPointerEvents) {
    TestWidget widget(WidgetType::Button);
    widget.setPosition({0.0f, 0.0f});
    widget.setSize({100.0f, 40.0f});

    EXPECT_EQ(widget.currentState(), UIWidget::State::Normal);
    EXPECT_FALSE(widget.processEvent(mouseMoved({10.0f, 10.0f})));
    EXPECT_EQ(widget.currentState(), UIWidget::State::Hover);
    EXPECT_TRUE(widget.processEvent(mousePressed({10.0f, 10.0f})));
    EXPECT_EQ(widget.currentState(), UIWidget::State::Pressed);
    EXPECT_TRUE(widget.processEvent(mouseReleased({10.0f, 10.0f})));
    EXPECT_EQ(widget.currentState(), UIWidget::State::Hover);

    widget.processEvent(mouseMoved({500.0f, 500.0f}));
    EXPECT_EQ(widget.currentState(), UIWidget::State::Normal);
}

TEST(UiContract, VBoxStacksChildrenByMainAxis) {
    UIVBox box(10.0f);
    auto first = std::make_shared<TestWidget>();
    auto second = std::make_shared<TestWidget>();
    first->setSize({100.0f, 50.0f});
    second->setSize({80.0f, 30.0f});

    box.addWidget(first);
    box.addWidget(second);
    box.setSize({100.0f, 200.0f});
    box.relayout();

    EXPECT_EQ(first->position(), (Vec2{0.0f, 0.0f}));
    EXPECT_EQ(second->position(), (Vec2{0.0f, 60.0f}));
    EXPECT_EQ(box.naturalSize(), (Vec2{100.0f, 90.0f}));
}

TEST(UiContract, HBoxPlacesChildrenLeftToRight) {
    UIHBox box(5.0f);
    auto first = std::make_shared<TestWidget>();
    auto second = std::make_shared<TestWidget>();
    first->setSize({30.0f, 20.0f});
    second->setSize({40.0f, 20.0f});

    box.addWidget(first);
    box.addWidget(second);
    box.relayout();

    EXPECT_EQ(first->position(), (Vec2{0.0f, 0.0f}));
    EXPECT_EQ(second->position(), (Vec2{35.0f, 0.0f}));
}

TEST(UiContract, GridLayoutFillsCells) {
    UIGridLayout grid(2, 2, 0.0f);
    std::vector<std::shared_ptr<TestWidget>> children;
    for (int i = 0; i < 4; ++i) {
        auto child = std::make_shared<TestWidget>();
        children.push_back(child);
        grid.addWidget(child);
    }
    grid.setSize({200.0f, 100.0f});
    grid.relayout();

    EXPECT_EQ(children[0]->position(), (Vec2{0.0f, 0.0f}));
    EXPECT_EQ(children[1]->position(), (Vec2{100.0f, 0.0f}));
    EXPECT_EQ(children[2]->position(), (Vec2{0.0f, 50.0f}));
    EXPECT_EQ(children[3]->position(), (Vec2{100.0f, 50.0f}));
    EXPECT_EQ(children[0]->size(), (Vec2{100.0f, 50.0f}));
}

TEST(UiContract, StackLayoutShowsOnePage) {
    UIStackLayout stack;
    auto first = std::make_shared<TestWidget>();
    auto second = std::make_shared<TestWidget>();
    first->setSize({40.0f, 30.0f});
    second->setSize({60.0f, 20.0f});

    stack.addPage("first", first);
    stack.addPage("second", second);
    stack.setBaseSize({200.0f, 100.0f});
    stack.setSize({200.0f, 100.0f});
    stack.relayout();

    EXPECT_EQ(stack.pageCount(), 2u);
    EXPECT_EQ(stack.currentName(), "first");
    EXPECT_TRUE(first->isVisible());
    EXPECT_FALSE(second->isVisible());

    stack.showPage("second");
    stack.relayout();
    EXPECT_EQ(stack.currentIndex(), 1u);
    EXPECT_FALSE(first->isVisible());
    EXPECT_TRUE(second->isVisible());
}

TEST(UiContract, RelativeLayoutPositionsAgainstAnchor) {
    UIRelativeLayout layout;
    auto anchor = std::make_shared<TestWidget>();
    auto follower = std::make_shared<TestWidget>();
    anchor->setPosition({10.0f, 10.0f});
    anchor->setSize({40.0f, 20.0f});
    follower->setSize({30.0f, 20.0f});

    UIRelativeLayout::Hint anchor_hint;
    anchor_hint.offset = {10.0f, 10.0f};
    layout.addWidget(anchor, anchor_hint);
    UIRelativeLayout::Hint hint;
    hint.anchor = anchor.get();
    hint.hAlign = HAnchor::Left;
    hint.vAlign = VAnchor::Top;
    hint.targetH = HAnchor::Right;
    hint.targetV = VAnchor::Top;
    hint.offset = {8.0f, 0.0f};
    layout.addWidget(follower, hint);
    layout.relayout();

    EXPECT_EQ(follower->position(), (Vec2{58.0f, 10.0f}));
}

TEST(UiContract, WidgetTreeHitTestPrefersChildren) {
    UIVBox box;
    auto child = std::make_shared<TestWidget>();
    child->setSize({50.0f, 50.0f});
    box.addWidget(child);
    box.setSize({100.0f, 100.0f});
    box.relayout();

    EXPECT_EQ(box.hitTest({10.0f, 10.0f}), child.get());
    EXPECT_EQ(box.hitTest({80.0f, 80.0f}), &box);
}

TEST(UiContract, ManagerTracksRootsFocusAndPopup) {
    UIManager manager;
    auto root = std::make_shared<TestWidget>();
    root->setSize({200.0f, 100.0f});
    UIWidget* root_raw = root.get();
    manager.addWidget(root);

    EXPECT_EQ(manager.widgetAt({10.0f, 10.0f}), root_raw);
    EXPECT_EQ(manager.uiSize().x, 0.0f);

    manager.setFocus(root_raw);
    EXPECT_EQ(manager.focusedWidget(), root_raw);

    auto popup = std::make_shared<TestWidget>();
    popup->setSize({100.0f, 50.0f});
    UIWidget* popup_raw = popup.get();
    manager.setPopup(popup);
    EXPECT_EQ(manager.popupWidget(), popup_raw);

    manager.closePopup();
    EXPECT_EQ(manager.popupWidget(), nullptr);
    EXPECT_EQ(manager.widgetAt({10.0f, 10.0f}), root_raw);

    manager.clear();
    EXPECT_EQ(manager.widgetAt({10.0f, 10.0f}), nullptr);
    EXPECT_EQ(manager.focusedWidget(), nullptr);
}

TEST(UiContract, PicturePropertiesWithoutTexture) {
    UIPicture picture;
    picture.setSize({32.0f, 24.0f});
    EXPECT_EQ(picture.size(), (Vec2{32.0f, 24.0f}));
    EXPECT_EQ(picture.naturalSize(), (Vec2{0.0f, 0.0f}));

    picture.setFitToSize(true);
    EXPECT_TRUE(picture.fitToSize());
    picture.setSizeFollowsImage(true, 2.0f);
    EXPECT_TRUE(picture.sizeFollowsImage());
    picture.setSelected(true);
    EXPECT_TRUE(picture.isSelected());
    picture.setTint(Color::Red);
    picture.clearTint();
    picture.setShadow(Color{0, 0, 0, 128}, {2.0f, 2.0f});
    picture.clearShadow();
    picture.setTexture("missing/texture");
    EXPECT_EQ(picture.naturalSize(), (Vec2{0.0f, 0.0f}));
}

TEST(UiContract, ManagerStoresResourceRegistry) {
    UIManager manager;
    UiResourceRegistry registry;
    manager.setResourceRegistry(&registry);
    EXPECT_EQ(manager.resourceRegistry(), &registry);
    manager.setResourceRegistry(nullptr);
    EXPECT_EQ(manager.resourceRegistry(), nullptr);
}

TEST(UiContract, TextMeasuresAndWraps) {
    loom::text::FontAtlas atlas;
    loom::text::FontAtlasOptions atlas_options;
    atlas_options.sizes = {20};
    atlas_options.sample_text = "Hello World";
    auto loaded = loom::text::FontAtlas::load(
        std::string(LOOM_UI_TEST_FONT_DIR) + "/arial.ttf", atlas_options);
    if (!loaded) {
        GTEST_SKIP() << "font atlas unavailable: "
                     << loaded.error().message;
    }
    atlas = std::move(*loaded);

    auto renderer = loom::Renderer::createHeadless(
        64, 64, loom::Profile::Simple());
    if (!renderer) {
        GTEST_SKIP() << "headless Vulkan renderer unavailable";
    }

    UiText text(*renderer, atlas);
    ASSERT_TRUE(text.valid());
    EXPECT_TRUE(text.texture());
    EXPECT_EQ(text.atlas(), &atlas);

    TextRunStyle style;
    style.size = 20;
    const TextMetrics single = text.measure("Hello", style);
    EXPECT_GT(single.width, 0.0f);
    EXPECT_GT(single.height, 0.0f);
    EXPECT_EQ(single.line_count, 1u);

    const TextMetrics wrapped =
        text.measure("Hello World Hello", style, 30.0f, TextWrap::Character);
    EXPECT_GT(wrapped.line_count, 1u);
    EXPECT_GT(wrapped.height, single.height);
}

TEST(UiContract, LabelUsesManagerTextRenderer) {
    loom::text::FontAtlas atlas;
    loom::text::FontAtlasOptions atlas_options;
    atlas_options.sizes = {20};
    atlas_options.sample_text = "Hello World";
    auto loaded = loom::text::FontAtlas::load(
        std::string(LOOM_UI_TEST_FONT_DIR) + "/arial.ttf", atlas_options);
    if (!loaded) {
        GTEST_SKIP() << "font atlas unavailable: "
                     << loaded.error().message;
    }
    atlas = std::move(*loaded);

    auto renderer = loom::Renderer::createHeadless(
        64, 64, loom::Profile::Simple());
    if (!renderer) {
        GTEST_SKIP() << "headless Vulkan renderer unavailable";
    }

    UiText text(*renderer, atlas);
    ASSERT_TRUE(text.valid());

    UIManager manager;
    manager.setTextRenderer(&text);
    auto label = std::make_shared<UILabel>();
    label->setText("Hello World");
    label->setCharacterSize(20);
    label->setSize({0.0f, 0.0f});
    manager.addWidget(label);

    const Vec2 natural = label->naturalSize();
    EXPECT_GT(natural.x, 0.0f);
    EXPECT_GT(natural.y, 0.0f);

    const Vec2 wrapped = label->naturalSizeForWidth(40.0f);
    EXPECT_GT(wrapped.y, natural.y);
}

TEST(UiContract, LabelIsPassiveForPointerEvents) {
    UIManager manager;
    auto label = std::make_shared<UILabel>();
    label->setPosition({10.0f, 10.0f});
    label->setSize({100.0f, 30.0f});
    label->setText("Passive");
    manager.addWidget(label);

    EXPECT_FALSE(manager.processEvent(mouseMoved({20.0f, 20.0f})));
    EXPECT_FALSE(manager.processEvent(mousePressed({20.0f, 20.0f})));
    EXPECT_FALSE(manager.processEvent(mouseReleased({20.0f, 20.0f})));
    EXPECT_EQ(label->currentState(), UIWidget::State::Normal);
}

TEST(UiContract, LabelContentChangesInvalidateLayout) {
    UILabel label;
    EXPECT_FALSE(label.isLayoutDirty());
    label.setText("Hello");
    EXPECT_TRUE(label.isLayoutDirty());
    label.clearLayoutDirty();
    label.setCharacterSize(20);
    EXPECT_TRUE(label.isLayoutDirty());
    label.clearLayoutDirty();
    label.setWrapEnabled(false);
    EXPECT_TRUE(label.isLayoutDirty());
}

TEST(UiContract, PanelContentFillsContentRect) {
    UIPanel panel;
    panel.setPosition({10.0f, 20.0f});
    panel.setSize({300.0f, 200.0f});
    panel.setTitle("Panel");
    auto content = std::make_shared<TestWidget>();
    panel.setContent(content);

    EXPECT_EQ(panel.title(), "Panel");
    EXPECT_EQ(panel.content(), content.get());
    EXPECT_EQ(content->position(), panel.contentRect().position);
    EXPECT_EQ(content->size(), panel.contentRect().size);
    EXPECT_GT(panel.titleBarHeight(), 0.0f);
}

TEST(UiContract, PanelDragMovesWithTitleBar) {
    UIManager manager;
    auto panel = std::make_shared<UIPanel>();
    panel->setPosition({100.0f, 100.0f});
    panel->setSize({240.0f, 160.0f});
    panel->setTitle("Drag");
    manager.addWidget(panel);

    EXPECT_TRUE(manager.processEvent(mousePressed({110.0f, 110.0f})));
    EXPECT_TRUE(manager.processEvent(mouseMoved({130.0f, 140.0f})));
    EXPECT_EQ(panel->position(), (Vec2{120.0f, 130.0f}));
    EXPECT_TRUE(manager.processEvent(mouseReleased({130.0f, 140.0f})));
}

TEST(UiContract, TextButtonEmitsClickAndRightClick) {
    UIManager manager;
    auto button = std::make_shared<UITextButton>();
    button->setPosition({10.0f, 10.0f});
    button->setSize({120.0f, 40.0f});
    button->setText("OK");
    manager.addWidget(button);

    int clicks = 0;
    int right_clicks = 0;
    button->onClick().connect([&clicks] { ++clicks; });
    button->onRightClick().connect([&right_clicks] { ++right_clicks; });

    EXPECT_TRUE(manager.processEvent(mousePressed({20.0f, 20.0f})));
    EXPECT_TRUE(manager.processEvent(mouseReleased({20.0f, 20.0f})));
    EXPECT_EQ(clicks, 1);

    Event right_press;
    right_press.kind = Event::Kind::MouseButtonPressed;
    right_press.mouse_button_pressed.button = Mouse::Button::Right;
    right_press.mouse_button_pressed.position = {20, 20};
    EXPECT_TRUE(manager.processEvent(right_press));
    EXPECT_EQ(right_clicks, 1);
}

TEST(UiContract, TextButtonHoverPressAndCancel) {
    UIManager manager;
    auto button = std::make_shared<UITextButton>();
    button->setPosition({10.0f, 10.0f});
    button->setSize({120.0f, 40.0f});
    button->setText("OK");
    manager.addWidget(button);

    int clicks = 0;
    button->onClick().connect([&clicks] { ++clicks; });

    EXPECT_FALSE(manager.processEvent(mouseMoved({20.0f, 20.0f})));
    EXPECT_EQ(button->currentState(), UIWidget::State::Hover);
    EXPECT_TRUE(manager.processEvent(mousePressed({20.0f, 20.0f})));
    EXPECT_EQ(button->currentState(), UIWidget::State::Pressed);
    EXPECT_TRUE(manager.processEvent(mouseReleased({200.0f, 200.0f})));
    EXPECT_EQ(button->currentState(), UIWidget::State::Normal);
    EXPECT_EQ(clicks, 0);

    EXPECT_FALSE(manager.processEvent(mouseMoved({20.0f, 20.0f})));
    EXPECT_TRUE(manager.processEvent(mousePressed({20.0f, 20.0f})));
    EXPECT_TRUE(manager.processEvent(mouseReleased({20.0f, 20.0f})));
    EXPECT_EQ(clicks, 1);

    button->setEnabled(false);
    EXPECT_FALSE(manager.processEvent(mousePressed({20.0f, 20.0f})));
    EXPECT_FALSE(manager.processEvent(mouseReleased({20.0f, 20.0f})));
    EXPECT_EQ(clicks, 1);
    EXPECT_EQ(button->currentState(), UIWidget::State::Disabled);
}

TEST(UiContract, TextButtonHitBoundsAndMove) {
    UIManager manager;
    auto button = std::make_shared<UITextButton>();
    button->setPosition({10.0f, 10.0f});
    button->setSize({50.0f, 30.0f});
    manager.addWidget(button);

    EXPECT_EQ(manager.widgetAt({10.0f, 10.0f}), button.get());
    EXPECT_EQ(manager.widgetAt({60.0f, 40.0f}), button.get());
    EXPECT_EQ(manager.widgetAt({60.01f, 40.0f}), nullptr);
    EXPECT_EQ(manager.widgetAt({9.99f, 10.0f}), nullptr);

    button->setPosition({100.0f, 100.0f});
    EXPECT_EQ(manager.widgetAt({20.0f, 20.0f}), nullptr);
    EXPECT_EQ(manager.widgetAt({110.0f, 110.0f}), button.get());
}

TEST(UiContract, TextButtonContentChangesInvalidateLayout) {
    UITextButton button;
    EXPECT_FALSE(button.isLayoutDirty());
    button.setText("OK");
    EXPECT_TRUE(button.isLayoutDirty());
    button.clearLayoutDirty();
    button.setCharacterSize(20);
    EXPECT_TRUE(button.isLayoutDirty());
    button.clearLayoutDirty();
    button.setText("OK");
    EXPECT_FALSE(button.isLayoutDirty());
}

TEST(UiContract, CheckBoxHoverPressCancelAndDisabled) {
    UIManager manager;
    auto check = std::make_shared<UICheckBox>();
    check->setPosition({10.0f, 10.0f});
    check->setSize({160.0f, 24.0f});
    check->setText("Option");
    manager.addWidget(check);

    int toggles = 0;
    check->onToggled().connect([&](bool) { ++toggles; });

    EXPECT_FALSE(manager.processEvent(mouseMoved({20.0f, 20.0f})));
    EXPECT_EQ(check->currentState(), UIWidget::State::Hover);
    EXPECT_TRUE(manager.processEvent(mousePressed({20.0f, 20.0f})));
    EXPECT_EQ(check->currentState(), UIWidget::State::Pressed);
    EXPECT_TRUE(manager.processEvent(mouseReleased({200.0f, 200.0f})));
    EXPECT_EQ(check->currentState(), UIWidget::State::Normal);
    EXPECT_FALSE(check->isChecked());
    EXPECT_EQ(toggles, 0);

    manager.processEvent(mouseMoved({20.0f, 20.0f}));
    manager.processEvent(mousePressed({20.0f, 20.0f}));
    manager.processEvent(mouseReleased({20.0f, 20.0f}));
    EXPECT_TRUE(check->isChecked());
    EXPECT_EQ(toggles, 1);

    check->setEnabled(false);
    EXPECT_FALSE(manager.processEvent(mousePressed({20.0f, 20.0f})));
    EXPECT_FALSE(manager.processEvent(mouseReleased({20.0f, 20.0f})));
    EXPECT_EQ(toggles, 1);
}

TEST(UiContract, CheckBoxContentChangesInvalidateLayout) {
    UICheckBox check;
    EXPECT_FALSE(check.isLayoutDirty());
    check.setText("Option");
    EXPECT_TRUE(check.isLayoutDirty());
    check.clearLayoutDirty();
    check.setCharacterSize(18);
    EXPECT_TRUE(check.isLayoutDirty());
}

TEST(UiContract, RadioButtonExclusiveSelectionAndCancel) {
    auto group = std::make_shared<UIRadioGroup>();
    auto first = group->addButton("One");
    auto second = group->addButton("Two");
    first->setPosition({10.0f, 10.0f});
    first->setSize({160.0f, 24.0f});
    second->setPosition({10.0f, 40.0f});
    second->setSize({160.0f, 24.0f});

    UIManager manager;
    manager.addWidget(first);
    manager.addWidget(second);

    manager.processEvent(mousePressed({20.0f, 20.0f}));
    manager.processEvent(mouseReleased({20.0f, 20.0f}));
    EXPECT_TRUE(first->isChecked());
    EXPECT_FALSE(second->isChecked());
    EXPECT_EQ(group->selectedIndex(), 0);

    manager.processEvent(mousePressed({20.0f, 50.0f}));
    manager.processEvent(mouseReleased({20.0f, 50.0f}));
    EXPECT_FALSE(first->isChecked());
    EXPECT_TRUE(second->isChecked());
    EXPECT_EQ(group->selectedIndex(), 1);

    manager.processEvent(mouseMoved({20.0f, 20.0f}));
    manager.processEvent(mousePressed({20.0f, 20.0f}));
    manager.processEvent(mouseReleased({200.0f, 200.0f}));
    EXPECT_FALSE(first->isChecked());
    EXPECT_TRUE(second->isChecked());
    EXPECT_EQ(group->selectedIndex(), 1);
}

TEST(UiContract, RadioButtonContentChangesInvalidateLayout) {
    auto group = std::make_shared<UIRadioGroup>();
    auto radio = group->addButton("One");
    ASSERT_NE(radio, nullptr);
    radio->clearLayoutDirty();
    EXPECT_FALSE(radio->isLayoutDirty());
    radio->setText("Two");
    EXPECT_TRUE(radio->isLayoutDirty());
    radio->clearLayoutDirty();
    radio->setCharacterSize(18);
    EXPECT_TRUE(radio->isLayoutDirty());
}

TEST(UiContract, SliderRangePercentAndSignal) {
    UISlider slider;
    slider.setRange(0.0f, 100.0f);
    slider.setSize({200.0f, 28.0f});
    slider.setPosition({10.0f, 10.0f});

    int changes = 0;
    float last = -1.0f;
    slider.onValueChanged().connect([&](float value) {
        ++changes;
        last = value;
    });
    slider.setValue(25.0f);
    EXPECT_EQ(changes, 1);
    EXPECT_FLOAT_EQ(last, 25.0f);
    EXPECT_FLOAT_EQ(slider.getPercent(), 25.0f);

    slider.setPercent(75.0f);
    EXPECT_FLOAT_EQ(slider.getValue(), 75.0f);
    EXPECT_EQ(changes, 2);
}

TEST(UiContract, SliderClickDragAndDisabled) {
    UIManager manager;
    auto slider = std::make_shared<UISlider>();
    slider->setPosition({10.0f, 10.0f});
    slider->setSize({200.0f, 28.0f});
    slider->setRange(0.0f, 100.0f);
    manager.addWidget(slider);

    EXPECT_TRUE(manager.processEvent(mousePressed({110.0f, 20.0f})));
    EXPECT_FLOAT_EQ(slider->getValue(), 50.0f);
    EXPECT_TRUE(manager.processEvent(mouseMoved({160.0f, 20.0f})));
    EXPECT_FLOAT_EQ(slider->getValue(), 75.0f);
    EXPECT_TRUE(manager.processEvent(mouseReleased({160.0f, 20.0f})));
    EXPECT_FLOAT_EQ(slider->getValue(), 75.0f);

    slider->setEnabled(false);
    EXPECT_FALSE(manager.processEvent(mousePressed({20.0f, 20.0f})));
    EXPECT_FLOAT_EQ(slider->getValue(), 75.0f);
}

TEST(UiContract, SliderOrientationChangesInvalidateLayout) {
    UISlider slider;
    EXPECT_EQ(slider.naturalSize(), (Vec2{120.0f, 24.0f}));
    slider.clearLayoutDirty();
    slider.setOrientation(UISlider::Orientation::Vertical);
    EXPECT_TRUE(slider.isLayoutDirty());
    EXPECT_EQ(slider.naturalSize(), (Vec2{24.0f, 120.0f}));
}

TEST(UiContract, ProgressBarIsPassiveForPointerEvents) {
    UIManager manager;
    auto bar = std::make_shared<UIProgressBar>();
    bar->setPosition({10.0f, 10.0f});
    bar->setSize({120.0f, 20.0f});
    manager.addWidget(bar);

    EXPECT_FALSE(manager.processEvent(mouseMoved({20.0f, 15.0f})));
    EXPECT_FALSE(manager.processEvent(mousePressed({20.0f, 15.0f})));
    EXPECT_FALSE(manager.processEvent(mouseReleased({20.0f, 15.0f})));
}

TEST(UiContract, CheckBoxTogglesOnClick) {
    UIManager manager;
    auto check = std::make_shared<UICheckBox>();
    check->setPosition({10.0f, 10.0f});
    check->setSize({160.0f, 24.0f});
    check->setText("Option");
    manager.addWidget(check);

    int toggles = 0;
    check->onToggled().connect([&](bool) { ++toggles; });
    EXPECT_FALSE(check->isChecked());
    manager.processEvent(mousePressed({20.0f, 20.0f}));
    manager.processEvent(mouseReleased({20.0f, 20.0f}));
    EXPECT_TRUE(check->isChecked());
    EXPECT_EQ(toggles, 1);
}

TEST(UiContract, RadioGroupEnforcesExclusiveSelection) {
    auto group = std::make_shared<UIRadioGroup>();
    auto first = group->addButton("One");
    auto second = group->addButton("Two");
    first->setPosition({10.0f, 10.0f});
    first->setSize({160.0f, 24.0f});
    second->setPosition({10.0f, 40.0f});
    second->setSize({160.0f, 24.0f});

    UIManager manager;
    manager.addWidget(first);
    manager.addWidget(second);

    manager.processEvent(mousePressed({20.0f, 20.0f}));
    manager.processEvent(mouseReleased({20.0f, 20.0f}));
    EXPECT_TRUE(first->isChecked());
    EXPECT_EQ(group->selectedIndex(), 0);

    manager.processEvent(mousePressed({20.0f, 50.0f}));
    manager.processEvent(mouseReleased({20.0f, 50.0f}));
    EXPECT_FALSE(first->isChecked());
    EXPECT_TRUE(second->isChecked());
    EXPECT_EQ(group->selectedIndex(), 1);
    EXPECT_EQ(group->selectedCount(), 1);
}

TEST(UiContract, ProgressBarRatioAndIndeterminate) {
    UIProgressBar bar;
    bar.setRange(0.0f, 200.0f);
    bar.setValue(50.0f);
    EXPECT_FLOAT_EQ(bar.ratio(), 0.25f);
    bar.setImmediateValue(100.0f);
    EXPECT_FLOAT_EQ(bar.ratio(), 0.5f);
    bar.setIndeterminate(true);
    EXPECT_TRUE(bar.isIndeterminate());
    bar.update(0.1f);
    EXPECT_GE(bar.ratio(), 0.0f);
}

TEST(UiContract, LineAndSpacerProperties) {
    UILine line;
    line.setOrientation(UILine::Vertical);
    line.setLineThickness(2.0f);
    line.setLengthRatio(0.5f);
    EXPECT_EQ(line.orientation(), UILine::Vertical);
    EXPECT_FLOAT_EQ(line.lineThickness(), 2.0f);
    EXPECT_FLOAT_EQ(line.lengthRatio(), 0.5f);

    UISpacer spacer;
    EXPECT_FALSE(spacer.contains({0.0f, 0.0f}));
    EXPECT_FALSE(spacer.processEvent(mouseMoved({0.0f, 0.0f})));
}
TEST(UiContract, SegmentedControlSelectsByClick) {
    UIManager manager;
    auto segments = std::make_shared<UISegmentedControl>();
    segments->addSegment("One");
    segments->addSegment("Two");
    segments->addSegment("Three");
    segments->setPosition({10.0f, 10.0f});
    segments->setSize({300.0f, 30.0f});
    manager.addWidget(segments);

    int selected = -1;
    segments->onSelectionChanged().connect([&](int index) {
        selected = index;
    });
    EXPECT_TRUE(manager.processEvent(mousePressed({210.0f, 20.0f})));
    EXPECT_EQ(segments->selectedIndex(), 2);
    EXPECT_EQ(selected, 2);
}
TEST(UiContract, ImageButtonEmitsClick) {
    UIManager manager;
    auto button = std::make_shared<UIImageButton>();
    button->setIcon("missing/icon");
    button->setPosition({10.0f, 10.0f});
    button->setSize({48.0f, 48.0f});
    manager.addWidget(button);
    int clicks = 0;
    button->onClick().connect([&clicks] { ++clicks; });
    manager.processEvent(mousePressed({20.0f, 20.0f}));
    manager.processEvent(mouseReleased({20.0f, 20.0f}));
    EXPECT_EQ(clicks, 1);
}
TEST(UiContract, ImageButtonHoverPressAndCancel) {
    UIManager manager;
    auto button = std::make_shared<UIImageButton>();
    button->setPosition({10.0f, 10.0f});
    button->setSize({48.0f, 48.0f});
    manager.addWidget(button);

    int clicks = 0;
    button->onClick().connect([&clicks] { ++clicks; });

    EXPECT_FALSE(manager.processEvent(mouseMoved({20.0f, 20.0f})));
    EXPECT_EQ(button->currentState(), UIWidget::State::Hover);
    EXPECT_TRUE(manager.processEvent(mousePressed({20.0f, 20.0f})));
    EXPECT_EQ(button->currentState(), UIWidget::State::Pressed);
    EXPECT_TRUE(manager.processEvent(mouseReleased({80.0f, 80.0f})));
    EXPECT_EQ(button->currentState(), UIWidget::State::Normal);
    EXPECT_EQ(clicks, 0);

    manager.processEvent(mouseMoved({20.0f, 20.0f}));
    manager.processEvent(mousePressed({20.0f, 20.0f}));
    manager.processEvent(mouseReleased({20.0f, 20.0f}));
    EXPECT_EQ(clicks, 1);

    button->setEnabled(false);
    EXPECT_FALSE(manager.processEvent(mousePressed({20.0f, 20.0f})));
    EXPECT_FALSE(manager.processEvent(mouseReleased({20.0f, 20.0f})));
    EXPECT_EQ(clicks, 1);
}

TEST(UiContract, ImageButtonContentChangesInvalidateLayout) {
    UIImageButton button;
    EXPECT_FALSE(button.isLayoutDirty());
    button.setIcon("icon/a");
    EXPECT_TRUE(button.isLayoutDirty());
    button.clearLayoutDirty();
    button.setText("Open");
    EXPECT_TRUE(button.isLayoutDirty());
    button.clearLayoutDirty();
    button.setCharacterSize(14);
    EXPECT_TRUE(button.isLayoutDirty());
}

TEST(UiContract, ListWidgetBuildsRowsAndScrolls) {
    UIManager manager;
    auto list = std::make_shared<UIListWidget>();
    list->setPosition({10.0f, 10.0f});
    list->setSize({200.0f, 120.0f});
    std::vector<String> items;
    for (int i = 0; i < 30; ++i) {
        items.push_back("Item " + std::to_string(i));
    }
    list->setItems(items);
    manager.addWidget(list);
    list->update(0.0f);

    ASSERT_NE(list->content(), nullptr);
    auto* box = dynamic_cast<UILayout*>(list->content());
    ASSERT_NE(box, nullptr);
    EXPECT_EQ(box->children().size(), 30u);

    Event wheel;
    wheel.kind = Event::Kind::MouseWheelScrolled;
    wheel.mouse_wheel_scrolled.position = {30, 30};
    wheel.mouse_wheel_scrolled.delta = -1.0f;
    EXPECT_TRUE(manager.processEvent(wheel));
    EXPECT_GT(list->scrollOffset(), 0.0f);
}
TEST(UiContract, LineEditTypingAndEditing) {
    UIManager manager;
    auto edit = std::make_shared<UILineEdit>();
    edit->setPosition({10.0f, 10.0f});
    edit->setSize({220.0f, 30.0f});
    manager.addWidget(edit);

    manager.processEvent(mousePressed({20.0f, 20.0f}));
    EXPECT_TRUE(edit->isFocused());

    Event text;
    text.kind = Event::Kind::TextEntered;
    text.text_entered.unicode = 'H';
    manager.processEvent(text);
    text.text_entered.unicode = 'i';
    manager.processEvent(text);
    EXPECT_EQ(edit->text(), "Hi");
    EXPECT_EQ(edit->cursorIndex(), 2u);

    Event backspace;
    backspace.kind = Event::Kind::KeyPressed;
    backspace.key_pressed.code = 259;
    manager.processEvent(backspace);
    EXPECT_EQ(edit->text(), "H");

    bool entered = false;
    edit->onEnterPressed().connect([&entered] { entered = true; });
    Event enter;
    enter.kind = Event::Kind::KeyPressed;
    enter.key_pressed.code = 257;
    manager.processEvent(enter);
    EXPECT_TRUE(entered);
    EXPECT_FALSE(edit->isFocused());
}
TEST(UiContract, LineEditMaxLengthReadOnlyAndCursor) {
    UIManager manager;
    auto edit = std::make_shared<UILineEdit>();
    edit->setPosition({10.0f, 10.0f});
    edit->setSize({220.0f, 30.0f});
    edit->setMaxLength(2);
    manager.addWidget(edit);

    manager.processEvent(mousePressed({20.0f, 20.0f}));
    Event text;
    text.kind = Event::Kind::TextEntered;
    for (char ch : std::string("Hi!")) {
        text.text_entered.unicode = static_cast<std::uint32_t>(ch);
        manager.processEvent(text);
    }
    EXPECT_EQ(edit->text(), "Hi");
    EXPECT_EQ(edit->cursorIndex(), 2u);

    Event key;
    key.kind = Event::Kind::KeyPressed;
    key.key_pressed.code = 263;
    manager.processEvent(key);
    EXPECT_EQ(edit->cursorIndex(), 1u);
    key.key_pressed.code = 261;
    manager.processEvent(key);
    EXPECT_EQ(edit->text(), "H");

    key.key_pressed.code = 268;
    manager.processEvent(key);
    EXPECT_EQ(edit->cursorIndex(), 0u);
    key.key_pressed.code = 269;
    manager.processEvent(key);
    EXPECT_EQ(edit->cursorIndex(), 1u);

    edit->setReadOnly(true);
    text.text_entered.unicode = 'X';
    manager.processEvent(text);
    EXPECT_EQ(edit->text(), "H");
}

TEST(UiContract, LineEditContentChangesInvalidateLayout) {
    UILineEdit edit;
    EXPECT_FALSE(edit.isLayoutDirty());
    edit.setText("Hello");
    EXPECT_TRUE(edit.isLayoutDirty());
    edit.clearLayoutDirty();
    edit.clear();
    EXPECT_TRUE(edit.isLayoutDirty());
    edit.clearLayoutDirty();
    edit.setCharacterSize(18);
    EXPECT_TRUE(edit.isLayoutDirty());
    edit.clearLayoutDirty();
    edit.setPlaceholder("Type");
    EXPECT_TRUE(edit.isLayoutDirty());
}

TEST(UiContract, LineEditDisabledDoesNotFocusOrEdit) {
    UIManager manager;
    auto edit = std::make_shared<UILineEdit>();
    edit->setPosition({10.0f, 10.0f});
    edit->setSize({220.0f, 30.0f});
    edit->setEnabled(false);
    manager.addWidget(edit);

    EXPECT_FALSE(manager.processEvent(mousePressed({20.0f, 20.0f})));
    EXPECT_FALSE(edit->isFocused());
    EXPECT_FALSE(edit->isActive());
}

TEST(UiContract, TableHeaderClickDoesNotSelect) {
    UIManager manager;
    auto table = std::make_shared<UITableWidget>();
    table->setPosition({10.0f, 10.0f});
    table->setSize({320.0f, 200.0f});
    table->setColumnCount(1);
    table->setHeader({"A"});
    table->addRow({"1"});
    manager.addWidget(table);
    table->update(0.0f);

    EXPECT_FALSE(manager.processEvent(mousePressed({20.0f, 20.0f})));
    EXPECT_EQ(table->selectedRow(), -1);
    EXPECT_TRUE(manager.processEvent(mousePressed({20.0f, 40.0f})));
    EXPECT_EQ(table->selectedRow(), 0);
}

TEST(UiContract, TreeChildRowClickCollapses) {
    UIManager manager;
    auto tree = std::make_shared<UITreeWidget>();
    tree->setPosition({10.0f, 10.0f});
    tree->setSize({220.0f, 160.0f});
    auto* root = tree->root();
    auto* parent = tree->addNode(root, "Parent");
    auto* child = tree->addNode(parent, "Child");
    tree->addNode(child, "Leaf");
    tree->addNode(root, "Sibling");
    manager.addWidget(tree);
    tree->update(0.0f);

    EXPECT_TRUE(tree->isExpanded(child));
    EXPECT_TRUE(manager.processEvent(mousePressed({80.0f, 43.0f})));
    EXPECT_FALSE(tree->isExpanded(child));
    EXPECT_EQ(tree->selectedNode(), child);
}

TEST(UiContract, ScrollBarStyleHasFullTrackBackground) {
    auto style = UIScrollBarStyle::makeDefault();
    ASSERT_NE(style, nullptr);
    EXPECT_EQ(style->trackThickness, sizes::kScrollbarWidth);
    EXPECT_EQ(style->thumbWidth, sizes::kScrollbarWidth);
    EXPECT_EQ(style->trackFill.color(), colors::kScrollbarTrack);
    EXPECT_EQ(style->normalThumb.color(), colors::kScrollbarThumb);
    EXPECT_EQ(style->hoverThumb.color(), colors::kScrollbarThumb);
    EXPECT_EQ(style->pressedThumb.color(), colors::kScrollbarThumb);
}

TEST(UiContract, ListRowsFillContentWidth) {
    UIManager manager;
    auto list = std::make_shared<UIListWidget>();
    list->setPosition({30.0f, 40.0f});
    list->setSize({180.0f, 260.0f});
    list->setItems({"One", "Two", "Three"});
    manager.addWidget(list);
    list->update(0.0f);

    auto* box = dynamic_cast<UILayout*>(list->content());
    ASSERT_NE(box, nullptr);
    ASSERT_EQ(box->children().size(), 3u);
    for (UIWidget* row : box->children()) {
        EXPECT_GT(row->size().x, 100.0f);
        EXPECT_NE(row->manager(), nullptr);
    }
}

TEST(UiContract, TreeClickSelectsVisibleRow) {
    UIManager manager;
    auto tree = std::make_shared<UITreeWidget>();
    tree->setPosition({10.0f, 10.0f});
    tree->setSize({220.0f, 160.0f});
    auto* root = tree->root();
    auto* a = tree->addNode(root, "A");
    auto* child = tree->addNode(a, "A1");
    tree->addNode(root, "B");
    manager.addWidget(tree);
    tree->update(0.0f);

    int selected = -1;
    tree->onNodeSelected().connect([&selected](UITreeWidget::Node*) {
        ++selected;
    });
    EXPECT_TRUE(manager.processEvent(mousePressed({20.0f, 40.0f})));
    EXPECT_EQ(tree->selectedNode(), child);
    EXPECT_EQ(selected, 0);
}

TEST(UiContract, TableRowsAndSelection) {
    UIManager manager;
    auto table = std::make_shared<UITableWidget>();
    table->setPosition({10.0f, 10.0f});
    table->setSize({320.0f, 200.0f});
    table->setColumnCount(3);
    table->setHeader({"A", "B", "C"});
    table->addRow({"1", "2", "3"});
    table->addRow({"4", "5", "6"});
    manager.addWidget(table);
    table->update(0.0f);

    EXPECT_EQ(table->rowCount(), 2);
    int selected = -1;
    table->onRowSelected().connect([&selected](int row) { selected = row; });
    EXPECT_TRUE(manager.processEvent(mousePressed({20.0f, 60.0f})));
    EXPECT_EQ(table->selectedRow(), 1);
    EXPECT_EQ(selected, 1);
    table->setCellText(1, 1, "updated");
    EXPECT_EQ(table->selectedRow(), 1);
}
TEST(UiContract, TreeWidgetExpandsAndSelects) {
    UIManager manager;
    auto tree = std::make_shared<UITreeWidget>();
    tree->setPosition({10.0f, 10.0f});
    tree->setSize({220.0f, 160.0f});
    auto* root = tree->root();
    auto* a = tree->addNode(root, "A");
    auto* child = tree->addNode(a, "A1");
    auto* b = tree->addNode(root, "B");
    manager.addWidget(tree);
    tree->update(0.0f);

    EXPECT_EQ(tree->childCount(root), 2u);
    EXPECT_EQ(tree->parentOf(child), a);
    EXPECT_TRUE(tree->isExpanded(a));
    tree->setExpanded(a, false);
    EXPECT_FALSE(tree->isExpanded(a));

    int selected_count = 0;
    tree->onNodeSelected().connect([&selected_count](UITreeWidget::Node*) {
        ++selected_count;
    });
    tree->setSelected(b);
    EXPECT_EQ(tree->selectedNode(), b);
    EXPECT_EQ(selected_count, 1);
}
TEST(UiContract, TabWidgetSwitchesPages) {
    UIManager manager;
    auto tabs = std::make_shared<UITabWidget>();
    tabs->setPosition({10.0f, 10.0f});
    tabs->setSize({320.0f, 200.0f});
    auto first = std::make_shared<TestWidget>();
    auto second = std::make_shared<TestWidget>();
    tabs->addTab("One", first);
    tabs->addTab("Two", second);
    manager.addWidget(tabs);
    tabs->relayout();

    EXPECT_EQ(tabs->tabCount(), 2);
    EXPECT_EQ(tabs->selectedIndex(), 0);
    EXPECT_TRUE(first->isVisible());
    EXPECT_FALSE(second->isVisible());

    int changed = -1;
    tabs->onTabChanged().connect([&changed](int index) { changed = index; });
    EXPECT_TRUE(manager.processEvent(mousePressed({200.0f, 20.0f})));
    EXPECT_EQ(tabs->selectedIndex(), 1);
    EXPECT_EQ(changed, 1);
    EXPECT_FALSE(first->isVisible());
    EXPECT_TRUE(second->isVisible());
}

TEST(UiContract, ComboBoxOpensAndSelects) {
    UIManager manager;
    auto combo = std::make_shared<UIComboBox>();
    combo->setPosition({10.0f, 10.0f});
    combo->setSize({180.0f, 30.0f});
    combo->setUIManager(&manager);
    combo->setItems({"A", "B", "C"});
    combo->setSelectedIndex(1);
    manager.addWidget(combo);

    EXPECT_EQ(combo->selectedIndex(), 1);
    EXPECT_EQ(combo->currentText(), "B");
    EXPECT_TRUE(manager.processEvent(mousePressed({20.0f, 20.0f})));
    EXPECT_TRUE(combo->isPopupOpen());
    EXPECT_NE(manager.popupWidget(), nullptr);
    auto* popup = dynamic_cast<UILayout*>(manager.popupWidget());
    ASSERT_NE(popup, nullptr);
    ASSERT_EQ(popup->children().size(), 3u);
    if (auto* box = dynamic_cast<UIVBox*>(popup)) {
        EXPECT_FLOAT_EQ(box->spacing(), 0.0f);
    }
    combo->close();
    EXPECT_FALSE(combo->isPopupOpen());
}

TEST(UiContract, RichLabelBuildsSegments) {
    UIRichLabel label;
    label << Color::Red << "HP: " << Color::Green << "85";
    EXPECT_EQ(label.characterSize(), 16u);
    label.setCharacterSize(20);
    EXPECT_EQ(label.characterSize(), 20u);
    label.clear();
}
TEST(UiContract, ContextMenuShowsItems) {
    UIContextMenu menu;
    int clicks = 0;
    menu.addItem("Copy", [&clicks] { ++clicks; });
    menu.addItem("Paste", [] {});
    EXPECT_FALSE(menu.empty());
    menu.showAt(20.0f, 30.0f);
    EXPECT_TRUE(menu.isVisible());
    auto* box = dynamic_cast<UILayout*>(menu.content());
    ASSERT_NE(box, nullptr);
    EXPECT_EQ(box->children().size(), 2u);
    menu.hide();
    EXPECT_FALSE(menu.isVisible());
}
TEST(UiContract, ThemeXmlLoadApplySave) {
    const auto path =
        std::filesystem::temp_directory_path() / "loom_ui_theme_test.xml";
    {
        std::ofstream out(path);
        out << "<ui>\n"
               "  <style type=\"Button\">\n"
               "    <normal color=\"#112233\"/>\n"
               "    <hover color=\"#445566\"/>\n"
               "    <textColor color=\"#AABBCC\"/>\n"
               "    <fontKey>ui/test</fontKey>\n"
               "  </style>\n"
               "</ui>\n";
    }

    UiTheme theme;
    std::string error;
    ASSERT_TRUE(theme.loadFile(path.string(), error)) << error;

    UIManager manager;
    theme.apply(manager);
    const UIWidgetStyle* button = manager.widgetStyle(WidgetType::Button);
    ASSERT_NE(button, nullptr);
    EXPECT_EQ(button->normal.color(), (Color{0x11, 0x22, 0x33, 0xFF}));
    EXPECT_EQ(button->hover.color(), (Color{0x44, 0x55, 0x66, 0xFF}));
    EXPECT_EQ(button->fontKey, "ui/test");
    ASSERT_TRUE(button->textColor.has_value());
    EXPECT_EQ(*button->textColor, (Color{0xAA, 0xBB, 0xCC, 0xFF}));

    const auto path2 =
        std::filesystem::temp_directory_path() / "loom_ui_theme_test_saved.xml";
    ASSERT_TRUE(theme.saveFile(path2.string(), error)) << error;
    UiTheme reloaded;
    ASSERT_TRUE(reloaded.loadFile(path2.string(), error)) << error;
    const UIWidgetStyle* reloaded_button =
        reloaded.style(WidgetType::Button);
    ASSERT_NE(reloaded_button, nullptr);
    EXPECT_EQ(reloaded_button->normal.color(), button->normal.color());

    std::filesystem::remove(path);
    std::filesystem::remove(path2);
}
TEST(UiContract, ComboBoxSyncsExternalPopupClose) {
    UIManager manager;
    auto combo = std::make_shared<UIComboBox>();
    combo->setPosition({10.0f, 10.0f});
    combo->setSize({180.0f, 30.0f});
    combo->setUIManager(&manager);
    combo->setItems({"A", "B"});
    manager.addWidget(combo);
    combo->open();
    EXPECT_TRUE(combo->isPopupOpen());
    manager.closePopup();
    combo->update(0.0f);
    EXPECT_FALSE(combo->isPopupOpen());
}

TEST(UiContract, TreeRemovingSubtreeClearsSelection) {
    auto tree = std::make_shared<UITreeWidget>();
    auto* root = tree->root();
    auto* parent = tree->addNode(root, "Parent");
    auto* child = tree->addNode(parent, "Child");
    tree->setSelected(child);
    EXPECT_EQ(tree->selectedNode(), child);
    tree->removeNode(parent);
    EXPECT_EQ(tree->selectedNode(), nullptr);
}

TEST(UiContract, SliderStepRequantizesValue) {
    UISlider slider;
    slider.setRange(0.0f, 100.0f);
    slider.setValue(7.0f);
    slider.setStep(5.0f);
    EXPECT_FLOAT_EQ(slider.getValue(), 5.0f);
}

TEST(UiContract, TableRowFactoryBuildsCustomRows) {
    UIManager manager;
    auto table = std::make_shared<UITableWidget>();
    table->setPosition({10.0f, 10.0f});
    table->setSize({300.0f, 200.0f});
    table->setColumnCount(1);
    table->addRow({"a"});
    table->addRow({"b"});
    table->setRowFactory([](std::size_t row) {
        auto label = std::make_shared<UILabel>();
        label->setText("row " + std::to_string(row));
        return label;
    });
    manager.addWidget(table);
    table->update(0.0f);
    auto* box = dynamic_cast<UILayout*>(table->content());
    ASSERT_NE(box, nullptr);
    EXPECT_EQ(box->children().size(), 2u);
}
TEST(UiContract, ToastFinishesAfterDuration) {
    UIToast toast;
    toast.configure("Saved", ToastOptions{.duration = 0.5f});
    toast.start();
    EXPECT_FALSE(toast.isFinished());
    toast.update(0.1f);
    EXPECT_FALSE(toast.isFinished());
    toast.update(1.0f);
    EXPECT_TRUE(toast.isFinished());
}
TEST(UiContract, ToastStacksAndExpires) {
    UIManager manager;
    for (int i = 0; i < 3; ++i) {
        manager.showToast("Toast " + std::to_string(i),
                          ToastOptions{.duration = 0.2f});
    }
    EXPECT_EQ(manager.toastCount(), 3u);
    manager.update(1.0f);
    EXPECT_EQ(manager.toastCount(), 0u);
}

TEST(UiContract, ToastStackIsCapped) {
    UIManager manager;
    for (int i = 0; i < 8; ++i) {
        manager.showToast("Toast " + std::to_string(i),
                          ToastOptions{.duration = 10.0f});
    }
    EXPECT_EQ(manager.toastCount(),
              static_cast<std::size_t>(sizes::kToastMaxStack));
}

TEST(UiContract, BackgroundColourAndHexRoundTrip) {
    Background background(Color{10, 20, 30, 40});
    EXPECT_EQ(background.color(), (Color{10, 20, 30, 40}));
    EXPECT_FALSE(background.isTexture());

    const std::string text = background.toString();
    const Background parsed = Background::fromString(text);
    EXPECT_EQ(parsed.color(), background.color());

    Background texture(std::string{"atlas/panel"});
    EXPECT_TRUE(texture.isTexture());
    EXPECT_EQ(texture.toString(), "atlas/panel");
    EXPECT_EQ(texture.color(), Color::White);
}
