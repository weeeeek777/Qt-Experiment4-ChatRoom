add_executable(ChatScreenshots screenshot_main.cpp)

target_link_libraries(ChatScreenshots PRIVATE
    chat_server
    chat_client
    Qt6::Widgets
    Qt6::Network
)

set_target_properties(ChatScreenshots PROPERTIES
    WIN32_EXECUTABLE FALSE
)

add_executable(ChatDemo demo_main.cpp)

target_link_libraries(ChatDemo PRIVATE
    chat_server
    chat_client
    Qt6::Widgets
    Qt6::Network
)

set_target_properties(ChatDemo PROPERTIES
    WIN32_EXECUTABLE FALSE
)

find_package(Qt6 QUIET COMPONENTS Multimedia)
if(TARGET Qt6::Multimedia)
    add_executable(ChatVideoEncoder encode_main.cpp)
    target_link_libraries(ChatVideoEncoder PRIVATE
        Qt6::Multimedia
        Qt6::Gui
        Qt6::Core
    )
    set_target_properties(ChatVideoEncoder PROPERTIES
        WIN32_EXECUTABLE FALSE
    )
else()
    message(STATUS "Qt6::Multimedia 未找到，跳过 ChatVideoEncoder（不影响聊天室与测试）")
endif()
