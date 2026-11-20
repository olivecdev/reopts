if(NOT TARGET reopts_dev_warnings)
    add_library(reopts_dev_warnings INTERFACE)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
        target_compile_options(reopts_dev_warnings INTERFACE /W4)
        if(REOPTS_WERROR)
            target_compile_options(reopts_dev_warnings INTERFACE /WX)
        endif()
    elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        target_compile_options(reopts_dev_warnings INTERFACE
            -Wall -Wextra
            -Wshadow
            -Wnon-virtual-dtor
            -Wold-style-cast
            -Wcast-qual
            -Woverloaded-virtual
            -Wsuggest-override
            -Wimplicit-fallthrough
            -Wdouble-promotion
            -Wmissing-declarations
            -Wnull-dereference
            -Wconversion
            -Wsign-conversion
            -Weffc++
            -Wcast-align
            -Wformat=2
            -Wpedantic
        )
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            target_compile_options(reopts_dev_warnings INTERFACE
                -Wlogical-op
                -Wduplicated-cond
                -Wduplicated-branches
                -Wuseless-cast
            )
        endif()
        if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
            target_compile_options(reopts_dev_warnings INTERFACE
                -Wdangling-gsl
            )
        endif()
        if(REOPTS_WERROR)
            target_compile_options(reopts_dev_warnings INTERFACE -Werror)
        endif()
    endif()
endif()
