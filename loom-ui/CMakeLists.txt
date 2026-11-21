add_library(loom-ui ${LOOM_LIBRARY_TYPE}
    src/UiInput.cpp
    src/UiRenderTarget.cpp
    src/UiResourceRegistry.cpp
    src/UiText.cpp
    src/layout/UIBox.cpp
    src/layout/UIDock.cpp
    src/layout/UIGridLayout.cpp
    src/layout/UILayout.cpp
    src/layout/UIRelativeLayout.cpp
    src/layout/UIStackLayout.cpp
    src/style/Background.cpp
    src/style/UiTheme.cpp
    src/style/UIButtonStyle.cpp
    src/style/UICheckBoxStyle.cpp
    src/style/UILineEditStyle.cpp
    src/style/UILineStyle.cpp
    src/style/UIPanelStyle.cpp
    src/style/UIPictureStyle.cpp
    src/style/UIProgressBarStyle.cpp
    src/style/UIRadioButtonStyle.cpp
    src/style/UIScrollBarStyle.cpp
    src/style/UISliderStyle.cpp
    src/style/UIWidgetStyle.cpp
    src/widgets/UICheckBox.cpp
    src/widgets/UIComboBox.cpp
    src/widgets/UIContextMenu.cpp
    src/widgets/UIImageButton.cpp
    src/widgets/UILabel.cpp
    src/widgets/UILineEdit.cpp
    src/widgets/UILine.cpp
    src/widgets/UIManager.cpp
    src/widgets/UIPanel.cpp
    src/widgets/UIProgressBar.cpp
    src/widgets/UIRadioButton.cpp
    src/widgets/UIRadioGroup.cpp
    src/widgets/UIScrollBar.cpp
    src/widgets/UIScrollableContainer.cpp
    src/widgets/UIListWidget.cpp
    src/widgets/UISegmentedControl.cpp
    src/widgets/UIRichLabel.cpp
    src/widgets/UISlider.cpp
    src/widgets/UITableWidget.cpp
    src/widgets/UITabWidget.cpp
    src/widgets/UITreeWidget.cpp
    src/widgets/UISpacer.cpp
    src/widgets/UITextButton.cpp
    src/widgets/UIToast.cpp
    src/widgets/UIPicture.cpp
    src/widgets/UIWidget.cpp
)
loom_compile_shaders(
    loom-ui LOOM_UI_SHADER_DIR
    src/shaders/ui.vert
    src/shaders/ui.frag
)
if(LOOM_BUILD_SHARED_LIBS)
    target_compile_definitions(loom-ui PRIVATE LOOM_UI_EXPORTS)
endif()
set_target_properties(loom-ui PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(
    loom-ui PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(loom-ui PUBLIC loom::loom loom::text loom::tinyxml2)
add_library(loom::ui ALIAS loom-ui)
