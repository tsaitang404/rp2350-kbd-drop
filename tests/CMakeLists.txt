# Host-side tests are intentionally kept independent of the Pico SDK. They are
# run manually with Python in environments that do not have the RP2350
# cross-toolchain installed.
include(CTest)
find_package(Python3 COMPONENTS Interpreter)
if (BUILD_TESTING)
    if (NOT Python3_Interpreter_FOUND)
        message(WARNING "Python 3 not found; host file-rule test is unavailable")
        return()
    endif()
    add_test(NAME file_rules_python
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_LIST_DIR}/test_file_rules.py)
endif()
