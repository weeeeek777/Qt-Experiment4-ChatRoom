add_library(chat_shared STATIC
    chatprotocol.h
    chatprotocol.cpp
)
target_include_directories(chat_shared PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(chat_shared PUBLIC Qt6::Core)
