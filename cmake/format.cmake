find_program(CLANG_FORMAT clang-format)
if(CLANG_FORMAT)
    file(GLOB_RECURSE FORMAT_SOURCES
        "${CMAKE_SOURCE_DIR}/eq/*.cpp"
        "${CMAKE_SOURCE_DIR}/eq/*.hpp"
        "${CMAKE_SOURCE_DIR}/plugin/*.cpp"
        "${CMAKE_SOURCE_DIR}/plugin/*.hpp"
    )
    add_custom_target(format
        COMMAND ${CLANG_FORMAT} -i ${FORMAT_SOURCES}
        COMMENT "Running clang-format on eq/ and plugin/"
    )
endif()
