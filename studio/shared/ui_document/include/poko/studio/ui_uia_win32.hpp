#pragma once

// LOC-09: the Windows side of the UIA contract. Opt-in header: only the Windows
// shell (and its tests) include it. The model's numeric ids are asserted
// against the Windows SDK constants at compile time, so a provider built from
// `UiaElement` cannot silently report the wrong control type or pattern.
#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#include <UIAutomationClient.h>

#include <array>
#include <utility>

#include "poko/studio/ui_uia.hpp"

namespace poko::studio {
namespace uia_detail {

inline constexpr std::array<std::pair<A11yRole, long>, 24> kSdkControlTypes{{
    {A11yRole::Group, UIA_GroupControlTypeId},
    {A11yRole::Text, UIA_TextControlTypeId},
    {A11yRole::Button, UIA_ButtonControlTypeId},
    {A11yRole::Checkbox, UIA_CheckBoxControlTypeId},
    {A11yRole::Radio, UIA_RadioButtonControlTypeId},
    {A11yRole::ComboBox, UIA_ComboBoxControlTypeId},
    {A11yRole::Slider, UIA_SliderControlTypeId},
    {A11yRole::ProgressBar, UIA_ProgressBarControlTypeId},
    {A11yRole::ScrollBar, UIA_ScrollBarControlTypeId},
    {A11yRole::List, UIA_ListControlTypeId},
    {A11yRole::ListItem, UIA_ListItemControlTypeId},
    {A11yRole::Grid, UIA_DataGridControlTypeId},
    {A11yRole::TabList, UIA_TabControlTypeId},
    {A11yRole::Tab, UIA_TabItemControlTypeId},
    {A11yRole::Tooltip, UIA_ToolTipControlTypeId},
    {A11yRole::Dialog, UIA_WindowControlTypeId},
    {A11yRole::Window, UIA_WindowControlTypeId},
    {A11yRole::TitleBar, UIA_TitleBarControlTypeId},
    {A11yRole::TextField, UIA_EditControlTypeId},
    {A11yRole::MenuBar, UIA_MenuBarControlTypeId},
    {A11yRole::Menu, UIA_MenuControlTypeId},
    {A11yRole::Pane, UIA_PaneControlTypeId},
    {A11yRole::Image, UIA_ImageControlTypeId},
    {A11yRole::RichText, UIA_DocumentControlTypeId},
}};

inline constexpr std::array<std::pair<UiaPattern, long>, 10> kSdkPatterns{{
    {UiaPattern::invoke, UIA_InvokePatternId},
    {UiaPattern::selection, UIA_SelectionPatternId},
    {UiaPattern::value, UIA_ValuePatternId},
    {UiaPattern::range_value, UIA_RangeValuePatternId},
    {UiaPattern::scroll, UIA_ScrollPatternId},
    {UiaPattern::expand_collapse, UIA_ExpandCollapsePatternId},
    {UiaPattern::window, UIA_WindowPatternId},
    {UiaPattern::selection_item, UIA_SelectionItemPatternId},
    {UiaPattern::text, UIA_TextPatternId},
    {UiaPattern::toggle, UIA_TogglePatternId},
}};

inline constexpr bool sdk_ids_match = [] {
  for (const auto& [role, id] : kSdkControlTypes) {
    if (uia_control_type_id(role) != id) return false;
  }
  for (const auto& [pattern, id] : kSdkPatterns) {
    if (uia_pattern_id(pattern) != id) return false;
  }
  return true;
}();

}  // namespace uia_detail

static_assert(uia_detail::sdk_ids_match,
              "ui_uia ids must equal the Windows SDK control type and pattern ids");

// The RECT a UIA provider reports for an element.
[[nodiscard]] inline RECT uia_rect_to_rect(const UiaRect& rect) {
  RECT out{};
  out.left = rect.left;
  out.top = rect.top;
  out.right = rect.right;
  out.bottom = rect.bottom;
  return out;
}

}  // namespace poko::studio

#endif  // _WIN32
