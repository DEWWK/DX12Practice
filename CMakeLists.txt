cmake_minimum_required(VERSION 3.24)

project(DX12Triangle LANGUAGES CXX)

add_executable(DX12Triangle WIN32
    src/main.cpp
)

target_compile_features(DX12Triangle PRIVATE cxx_std_20)
target_compile_definitions(DX12Triangle PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

if (MSVC)
    target_compile_options(DX12Triangle PRIVATE /W4 /EHsc /permissive-)
endif()

target_link_libraries(DX12Triangle PRIVATE
    d3d12
    dxgi
    d3dcompiler
)

set_target_properties(DX12Triangle PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin"
)

if (CMAKE_CONFIGURATION_TYPES)
    foreach(config IN ITEMS Debug Release RelWithDebInfo MinSizeRel)
        string(TOUPPER "${config}" config_upper)
        set_target_properties(DX12Triangle PROPERTIES
            "RUNTIME_OUTPUT_DIRECTORY_${config_upper}" "${CMAKE_CURRENT_SOURCE_DIR}/bin/${config}"
        )
    endforeach()
endif()

add_custom_command(TARGET DX12Triangle POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/shaders/triangle.hlsl"
        "$<TARGET_FILE_DIR:DX12Triangle>/triangle.hlsl"
)
