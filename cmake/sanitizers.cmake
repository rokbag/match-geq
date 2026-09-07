set(MATCHGEQ_SANITIZERS "" CACHE STRING "Semicolon-separated sanitizers to enable: address, undefined, thread, leak")
set_property(CACHE MATCHGEQ_SANITIZERS PROPERTY STRINGS "" "address" "address;undefined" "undefined" "thread" "leak")

if(NOT MATCHGEQ_SANITIZERS)
    return()
endif()

set(_matchgeq_supported_sanitizers address undefined thread leak)

foreach(_matchgeq_sanitizer IN LISTS MATCHGEQ_SANITIZERS)
    if(NOT _matchgeq_sanitizer IN_LIST _matchgeq_supported_sanitizers)
        message(FATAL_ERROR "Unsupported sanitizer '${_matchgeq_sanitizer}'. Supported values: ${_matchgeq_supported_sanitizers}")
    endif()
endforeach()

if("thread" IN_LIST MATCHGEQ_SANITIZERS AND ("address" IN_LIST MATCHGEQ_SANITIZERS OR "leak" IN_LIST MATCHGEQ_SANITIZERS))
    message(FATAL_ERROR "ThreadSanitizer cannot be combined with AddressSanitizer or LeakSanitizer")
endif()

if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    foreach(_matchgeq_sanitizer IN LISTS MATCHGEQ_SANITIZERS)
        if(NOT _matchgeq_sanitizer STREQUAL "address")
            message(FATAL_ERROR "MSVC supports only MATCHGEQ_SANITIZERS=address. Use Clang or GCC for '${_matchgeq_sanitizer}'.")
        endif()
    endforeach()

    add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/fsanitize=address>)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    string(REPLACE ";" "," _matchgeq_sanitizer_flags "${MATCHGEQ_SANITIZERS}")

    add_compile_options(
        $<$<COMPILE_LANGUAGE:C,CXX>:-fsanitize=${_matchgeq_sanitizer_flags}>
        $<$<COMPILE_LANGUAGE:C,CXX>:-fno-omit-frame-pointer>
    )
    add_link_options(-fsanitize=${_matchgeq_sanitizer_flags})
else()
    message(FATAL_ERROR "Sanitizers are not configured for compiler '${CMAKE_CXX_COMPILER_ID}'")
endif()

message(STATUS "Enabled sanitizers: ${MATCHGEQ_SANITIZERS}")
