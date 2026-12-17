add_library(chat_client STATIC
    chatclient.h
    chatclient.cpp
    clientwindow.h
    clientwindow.cpp
)
target_include_directories(chat_client PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(chat_client PUBLIC chat_shared Qt6::Widgets Qt6::Network)

qt_add_executable(ChatClientApp
    main.cpp
)
set_target_properties(ChatClientApp PROPERTIES WIN32_EXECUTABLE TRUE)
target_link_libraries(ChatClientApp PRIVATE chat_client)
