# Address and Undefined Behavior Sanitizers

function(enable_sanitizers target)
    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        set(SANITIZER_FLAGS -fsanitize=address,undefined -fno-omit-frame-pointer)

        target_compile_options(${target} PRIVATE ${SANITIZER_FLAGS})
        target_link_options(${target} PRIVATE ${SANITIZER_FLAGS})
    endif()
endfunction()
