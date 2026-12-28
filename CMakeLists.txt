cmake_minimum_required(VERSION 3.24)
project(sotf_complete VERSION 0.1.2 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static CRT everywhere: UnityPlayer.dll imports hid.dll, so a hid.dll that
# cannot load keeps the game from starting. It must not depend on the VC++
# redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/W4> $<$<COMPILE_LANGUAGE:CXX>:/WX> $<$<COMPILE_LANGUAGE:CXX>:/permissive->
                    $<$<COMPILE_LANGUAGE:CXX>:/utf-8> $<$<COMPILE_LANGUAGE:CXX>:/EHsc> $<$<COMPILE_LANGUAGE:CXX>:/MP4>)
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/external:anglebrackets> $<$<COMPILE_LANGUAGE:CXX>:/external:W0>)
add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE SC_VERSION="${PROJECT_VERSION}"
                        SC_VERSION_MAJOR=${PROJECT_VERSION_MAJOR} SC_VERSION_MINOR=${PROJECT_VERSION_MINOR}
                        SC_VERSION_PATCH=${PROJECT_VERSION_PATCH})

# The base layer: everything a feature is written with.
file(GLOB SC_CORE_SOURCES CONFIGURE_DEPENDS src/core/*.cpp)
add_library(sc_core STATIC ${SC_CORE_SOURCES})
target_include_directories(sc_core PUBLIC src src/core)

# The features. A feature is one file in src/features and registers itself
# with a static object, so its object file has to be linked as it is: out of a
# static library the linker would leave it out, because nothing names it.
# Adding a file is all it takes; no build file changes.
file(GLOB SC_FEATURE_SOURCES CONFIGURE_DEPENDS src/features/*.cpp)
set(SC_FEATURE_OBJECTS)
if(SC_FEATURE_SOURCES)
    add_library(sc_features OBJECT ${SC_FEATURE_SOURCES})
    target_link_libraries(sc_features PRIVATE sc_core)
    set(SC_FEATURE_OBJECTS $<TARGET_OBJECTS:sc_features>)
endif()

# The mod: the game's hid.dll.
add_library(hid SHARED src/dllmain.cpp src/hid_exports.cpp src/hid.def src/version.rc ${SC_FEATURE_OBJECTS})
target_link_libraries(hid PRIVATE sc_core)

# Writes the default ini, so that the shipped one always matches the code.
add_executable(sc_write_ini tools/write_ini.cpp ${SC_FEATURE_OBJECTS})
target_link_libraries(sc_write_ini PRIVATE sc_core)
add_custom_command(TARGET sc_write_ini POST_BUILD
    COMMAND sc_write_ini "$<TARGET_FILE_DIR:hid>/sotf-complete.ini"
    COMMENT "Writing the default sotf-complete.ini" VERBATIM)
add_dependencies(sc_write_ini hid)

# The game's own fmodstudio.dll and banks without the game (docs/DEVELOPING.md).
add_library(sc_fmod_bench STATIC tools/fmod_bench/bench.cpp)
target_include_directories(sc_fmod_bench PUBLIC tools/fmod_bench)
target_link_libraries(sc_fmod_bench PUBLIC sc_core)
add_executable(fmod_bench tools/fmod_bench/main.cpp)
target_link_libraries(fmod_bench PRIVATE sc_fmod_bench)

# Records what the speakers play, for checks and films in the real game.
add_executable(record_sound tools/record_sound.cpp)

# ---- Tests

enable_testing()
file(GLOB SC_TEST_SOURCES CONFIGURE_DEPENDS tests/test_*.cpp)
add_executable(sc_tests ${SC_TEST_SOURCES} tests/fake_game.cpp tests/test_version.rc ${SC_FEATURE_OBJECTS})
target_include_directories(sc_tests PRIVATE tests)
target_link_libraries(sc_tests PRIVATE sc_core sc_fmod_bench version)

add_library(fake_gameassembly SHARED tests/fake_gameassembly/fake_gameassembly.cpp)
set_target_properties(fake_gameassembly PROPERTIES OUTPUT_NAME GameAssembly
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/fake_ga")
target_compile_definitions(sc_tests PRIVATE
    SC_HID_PATH=L"$<TARGET_FILE:hid>"
    SC_SOURCE_DIR=L"${CMAKE_SOURCE_DIR}"
    FAKE_GAMEASSEMBLY_PATH=L"$<TARGET_FILE:fake_gameassembly>")
add_dependencies(sc_tests hid fake_gameassembly)

# All of them together are every test once: ctest --parallel 8 runs them side by side, part 0 on its own.
foreach(part RANGE 1 8)
    add_test(NAME unit_${part}_of_8 COMMAND sc_tests --part ${part}/8)
endforeach()
add_test(NAME unit_0_of_8 COMMAND sc_tests --part 0/8)
set_tests_properties(unit_0_of_8 PROPERTIES RUN_SERIAL TRUE)
add_test(NAME imports COMMAND powershell -NoProfile -ExecutionPolicy Bypass
         -File "${CMAKE_SOURCE_DIR}/tools/check-imports.ps1" -Dll "$<TARGET_FILE:hid>")
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    # The checker's own test needs no dump; the check of the sources returns 77
    # (skipped) when there is none.
    add_test(NAME bindings_selftest COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_check_bindings.py")
    add_test(NAME bindings COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/check_bindings.py" --skip-without-dump)
    set_tests_properties(bindings PROPERTIES SKIP_RETURN_CODE 77)
endif()
