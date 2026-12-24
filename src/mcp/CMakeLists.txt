# The protocol and the local connection. No JUCE here, so that daw-mcp stays small and starts at once.
add_library(daw_mcp_protocol STATIC
    protocol/Address.h
    protocol/Json.h
    protocol/LineReader.cpp
    protocol/LineReader.h
    protocol/LocalSocket.h
    protocol/LocalSocketUnix.cpp
    protocol/LocalSocketWindows.cpp
    protocol/MessageStream.cpp
    protocol/MessageStream.h
    protocol/Protocol.cpp
    protocol/Protocol.h
    protocol/ToolDefinitions.cpp
    protocol/ToolDefinitions.h)

find_package(Threads REQUIRED)
target_include_directories(daw_mcp_protocol PUBLIC ${PROJECT_SOURCE_DIR}/src)
if(NOT MSVC)
    target_compile_options(daw_mcp_protocol PRIVATE -Wall -Wextra)
endif()

target_include_directories(daw_mcp_protocol SYSTEM PUBLIC ${asio_SOURCE_DIR}/asio/include)
target_compile_definitions(daw_mcp_protocol PUBLIC ASIO_STANDALONE ASIO_NO_DEPRECATED DAW_VERSION="${PROJECT_VERSION}")
target_link_libraries(daw_mcp_protocol PUBLIC nlohmann_json::nlohmann_json Threads::Threads)

if(WIN32)
    target_compile_definitions(daw_mcp_protocol PUBLIC _WIN32_WINNT=0x0A00 WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(daw_mcp_protocol PUBLIC ws2_32 mswsock advapi32)
endif()

add_executable(daw-mcp
    bridge/Bridge.cpp
    bridge/Bridge.h
    bridge/main.cpp)

target_link_libraries(daw-mcp PRIVATE daw_mcp_protocol)

add_library(daw_mcp STATIC
    ActCommands.cpp
    ActCommands.h
    AgentAccess.cpp
    AgentAccess.h
    AgentExports.cpp
    AgentExports.h
    Listening.cpp
    Listening.h
    MessageThreadQueue.cpp
    MessageThreadQueue.h
    Playback.cpp
    Playback.h
    ProposalText.cpp
    ProposalText.h
    Server.cpp
    Server.h
    Tools.cpp
    Tools.h)

target_link_libraries(daw_mcp PUBLIC daw_ai daw_engine daw_mcp_protocol)
daw_use_precompiled_headers(daw_mcp)

# On Windows Asio has to come before anything that includes windows.h.
set_source_files_properties(MessageThreadQueue.cpp Server.cpp PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
