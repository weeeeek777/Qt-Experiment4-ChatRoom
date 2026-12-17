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
