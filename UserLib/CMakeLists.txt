cmake_minimum_required(VERSION 3.22)

# 引入 YmodemLib 子模块
add_subdirectory(Ymodem)
# 引入 SfudLib 子模块
add_subdirectory(SFUD)

# ------------------------------
# 定义 UserLib 接口库（用于聚合所有 UserLib 组件）
# ------------------------------
# 使用 INTERFACE 关键字，表明这是一个接口库
add_library(user_lib INTERFACE)

# 任何链接了 "user_lib" 的目标，都会自动链接
target_link_libraries(user_lib INTERFACE
        YmodemLib
        SfudLib
)

# 暴露 user_lib 公共头文件路径（如果 user_lib 目录下有顶层的公共头文件）
target_include_directories(user_lib INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/
)