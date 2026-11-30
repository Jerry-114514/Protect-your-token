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
    add_executable(game_backend_tests tests/GameWorldTests.cpp)
    # 测试可执行文件
    target_link_libraries(game_backend_tests PRIVATE game_backend)
    # 测试也链接后端库
    add_test(NAME game_backend_tests COMMAND game_backend_tests)
    # 注册为 CTest 测试
endif()
