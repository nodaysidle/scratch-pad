function(scratch_pad_add_test name source)
  add_executable(${name} ${source})
  target_link_libraries(${name} PRIVATE scratch_pad_core Qt6::Test)
  add_test(NAME ${name} COMMAND ${name})
  set_tests_properties(${name} PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
  )
endfunction()

scratch_pad_add_test(theme_tests theme_tests.cpp)
scratch_pad_add_test(notestore_tests notestore_tests.cpp)
scratch_pad_add_test(editorhelper_tests editorhelper_tests.cpp)
scratch_pad_add_test(ui_tests ui_tests.cpp)
