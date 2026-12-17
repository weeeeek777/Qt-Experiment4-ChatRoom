add_executable(ChatTests chattests.cpp)
target_link_libraries(ChatTests PRIVATE
    chat_server
    chat_client
    Qt6::Test
    Qt6::Widgets
    Qt6::Network
)
add_test(NAME ChatTests COMMAND ChatTests)
set_tests_properties(ChatTests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
