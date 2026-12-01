configure_file(testdir.h.in ${CMAKE_CURRENT_BINARY_DIR}/testdir.h @ONLY)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/addon ${CMAKE_CURRENT_BINARY_DIR}/inputmethod)
configure_file(../src/mixedchewing.conf addon/mixedchewing.conf @ONLY)
configure_file(../src/mixed-chewing.conf inputmethod/mixed-chewing.conf COPYONLY)
add_executable(testchewing testchewing.cpp)
target_include_directories(testchewing PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(testchewing Fcitx5::Core Fcitx5::Config Fcitx5::Module::TestFrontend)
add_dependencies(testchewing mixedchewing)
add_test(NAME chinese-regression COMMAND testchewing)
add_executable(testmixed testmixed.cpp)
target_include_directories(testmixed PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(testmixed Fcitx5::Core Fcitx5::Config Fcitx5::Module::TestFrontend)
add_dependencies(testmixed mixedchewing)
add_test(NAME mixed-input COMMAND testmixed)
add_executable(testlexicon testlexicon.cpp)
target_include_directories(testlexicon PRIVATE ../src ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(testlexicon Fcitx5::Core)
add_test(NAME english-lexicon COMMAND testlexicon)
add_executable(testpaths testpaths.cpp)
target_include_directories(testpaths PRIVATE ../src ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(testpaths Fcitx5::Core)
add_test(NAME user-wordlist-paths COMMAND testpaths)
add_executable(teststory teststory.cpp)
target_include_directories(teststory PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(teststory Fcitx5::Core Fcitx5::Module::TestFrontend)
add_dependencies(teststory mixedchewing)
add_test(NAME story-text-roundtrip COMMAND teststory)
add_executable(testcontext testcontext.cpp)
target_include_directories(testcontext PRIVATE ../src ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(testcontext Fcitx5::Core Fcitx5::Module::TestFrontend)
add_dependencies(testcontext mixedchewing)
add_test(NAME contextual-language-choice COMMAND testcontext)

find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_test(NAME standard-dictionary-snapshot
    COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/update_standard_dictionary.py --check)

add_executable(teststandard teststandard.cpp)
target_include_directories(teststandard PRIVATE ../src ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(teststandard Fcitx5::Core Fcitx5::Config Fcitx5::Module::TestFrontend PkgConfig::Chewing)
add_dependencies(teststandard mixedchewing)
add_test(NAME native-layout-libchewing-parity COMMAND teststandard)

add_test(NAME mixed-decoder-prototype
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_decoder_prototype.py)

add_executable(testdecoded testdecoded.cpp)
target_include_directories(testdecoded PRIVATE ../src ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(testdecoded Fcitx5::Core Fcitx5::Config Fcitx5::Module::TestFrontend)
add_dependencies(testdecoded mixedchewing)
add_test(NAME live-mixed-decoder COMMAND testdecoded)

add_executable(decoderparity decoderparity.cpp)
target_include_directories(decoderparity PRIVATE ../src)
target_link_libraries(decoderparity Fcitx5::Core PkgConfig::Chewing)
add_test(NAME mixed-decoder-port-parity
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_decoder_parity.py $<TARGET_FILE:decoderparity>)

# Manual accuracy audit: mismatches are reported, not hidden as an all-pass test.
add_executable(articleaudit articleaudit.cpp)
target_include_directories(articleaudit PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(articleaudit Fcitx5::Core Fcitx5::Config Fcitx5::Module::TestFrontend)
add_dependencies(articleaudit mixedchewing)

add_test(NAME mixed-article-english-preservation
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_article_english.py
    $<TARGET_FILE:articleaudit> ${CMAKE_CURRENT_SOURCE_DIR}/corpora/user-mixed)
