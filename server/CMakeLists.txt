add_library(chat_server STATIC
    chatserver.h
    chatserver.cpp
    clientsession.h
    clientsession.cpp
    serverwindow.h
    serverwindow.cpp
)
target_include_directories(chat_server PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(chat_server PUBLIC chat_shared Qt6::Widgets Qt6::Network)

qt_add_executable(ChatServerApp
    main.cpp
)
set_target_properties(ChatServerApp PROPERTIES WIN32_EXECUTABLE TRUE)
target_link_libraries(ChatServerApp PRIVATE chat_server)
