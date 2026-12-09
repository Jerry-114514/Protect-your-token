cmake_minimum_required(VERSION 3.20)
# 最低 CMake 版本要求

project(cmake_test LANGUAGES CXX)
# 项目名，语言为 C++

set(CMAKE_CXX_STANDARD 17)
# 使用 C++17 标准
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# 强制要求该标准（编译器不支持则报错）
set(CMAKE_CXX_EXTENSIONS OFF)
# 关闭编译器扩展，保证可移植性

# 后端静态库：只含逻辑层 .cpp，头文件通过 include 目录暴露。
add_library(game_backend STATIC
    PowerSystem.cpp
    CameraSystem.cpp
    AnimatronicAI.cpp
    GameWorld.cpp
    StatsSystem.cpp
)
# 把四个逻辑源文件编成静态库 game_backend

target_include_directories(game_backend PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
# 让依赖方能直接 include 项目根目录下的头文件

target_compile_features(game_backend PUBLIC cxx_std_17)
# 声明该库需要 C++17 特性

# 警告开关（PUBLIC：随链接传播到演示程序与测试）。GCC/Clang 用 -Wall -Wextra -Wpedantic，MSVC 用 /W4。
target_compile_options(game_backend PUBLIC
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic>
    $<$<CXX_COMPILER_ID:MSVC>:/W4>)

# 可选 sanitizer（默认关；GNU/Clang 下开启 ASan+UBSan，需平台支持）。
option(GAME_BACKEND_SANITIZE "Enable AddressSanitizer + UndefinedBehaviorSanitizer (GNU/Clang)" OFF)
if(GAME_BACKEND_SANITIZE AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(game_backend PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(game_backend PUBLIC -fsanitize=address,undefined)
endif()

add_executable(cmake_test main.cpp)
# 演示程序可执行文件
target_link_libraries(cmake_test PRIVATE game_backend)
# 链接后端静态库

include(CTest)
# 引入 CTest 测试支持
if(BUILD_TESTING)
    configure_file(tests/v100-second-hum.sav v100-second-hum.sav COPYONLY)
    add_executable(game_backend_tests tests/GameWorldTests.cpp)
    # 测试可执行文件
    target_link_libraries(game_backend_tests PRIVATE game_backend)
    # 测试也链接后端库
    add_test(NAME game_backend_tests COMMAND game_backend_tests)
    # 注册为 CTest 测试
    add_executable(refactor_tests tests/RefactorTests.cpp)
    # 1.5 重构回归测试（模板序列化/异常体系/泛型随机/文件流工具）
    target_link_libraries(refactor_tests PRIVATE game_backend)
    # 同样链接后端库
    add_test(NAME refactor_tests COMMAND refactor_tests)
    # 注册为 CTest 测试
endif()
option(BUILD_DESKTOP "Build the SFML desktop game" ON)
if(BUILD_DESKTOP AND NOT EMSCRIPTEN)
    find_package(SFML 3 QUIET COMPONENTS Graphics)
    if(NOT SFML_FOUND)
        if(CMAKE_VERSION VERSION_GREATER_EQUAL 4.0 AND NOT DEFINED CMAKE_POLICY_VERSION_MINIMUM)
            set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
        endif()
        include(FetchContent)
        set(SFML_BUILD_AUDIO OFF CACHE BOOL "")
        set(SFML_BUILD_NETWORK OFF CACHE BOOL "")
        FetchContent_Declare(sfml GIT_REPOSITORY https://github.com/SFML/SFML.git GIT_TAG 3.0.0 GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(sfml)
    endif()
    set(scene_asset "${CMAKE_CURRENT_SOURCE_DIR}/art/scene.png")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${scene_asset}")
    file(READ "${scene_asset}" scene_bytes HEX)
    string(REGEX REPLACE "(..)" "0x\\1," scene_bytes "${scene_bytes}")
    configure_file(scene_data.h.in scene_data.h @ONLY)
    add_executable(RiceWatch desktop.cpp)
    target_include_directories(RiceWatch PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(RiceWatch PRIVATE game_backend SFML::Graphics)
    add_custom_command(TARGET RiceWatch POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_CURRENT_SOURCE_DIR}/art/portraits" "$<TARGET_FILE_DIR:RiceWatch>/art/portraits"
        VERBATIM)
    if(MSVC)
        target_compile_options(RiceWatch PRIVATE /utf-8)
        target_compile_options(game_backend PUBLIC /utf-8)
    endif()
endif()

if(EMSCRIPTEN)
    add_executable(rice_web web/bridge.cpp)
    target_link_libraries(rice_web PRIVATE game_backend)
    target_link_options(rice_web PRIVATE --bind --no-entry -sMODULARIZE=1 -sEXPORT_NAME=createRiceBackend -sSINGLE_FILE=1 -sALLOW_MEMORY_GROWTH=1)
    set_target_properties(rice_web PROPERTIES OUTPUT_NAME rice-backend SUFFIX ".js")
endif()

