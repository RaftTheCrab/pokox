# LOC-10: Android AccessibilityNodeInfo mapping acceptance target.
#
# Include this fragment from the root CMakeLists.txt after
# poko_studio_ui_document has been defined. The adapter is platform-neutral
# C++, so the contract runs under the normal host sanitizer configuration.

if(NOT TARGET poko_studio_ui_document)
  message(FATAL_ERROR
    "loc10_tests.cmake must be included after poko_studio_ui_document")
endif()

add_executable(pokox_ui_android_a11y_test
  studio/shared/ui_document/tests/unit/ui_android_a11y_test.cpp)
target_link_libraries(pokox_ui_android_a11y_test PRIVATE
  poko_studio_ui_document)
target_compile_features(pokox_ui_android_a11y_test PRIVATE cxx_std_20)
set_target_properties(pokox_ui_android_a11y_test PROPERTIES
  CXX_EXTENSIONS OFF)
add_test(NAME pokox_ui_android_a11y_test
  COMMAND pokox_ui_android_a11y_test)
set_tests_properties(pokox_ui_android_a11y_test PROPERTIES TIMEOUT 15)
