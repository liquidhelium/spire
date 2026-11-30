cmake_minimum_required(VERSION 3.18)
project(SpireEngine LANGUAGES C CXX)

# Build the v4.0 engine target, not the upstream tests or Lua bindings.
get_filename_component(COCOS2DX_ROOT_PATH "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
list(APPEND CMAKE_MODULE_PATH "${COCOS2DX_ROOT_PATH}/cmake/Modules")
set(BUILD_SHARED_LIBS OFF)
set(BUILD_LUA_LIBS OFF)
set(BUILD_EDITOR_COCOSTUDIO OFF)
set(BUILD_EXTENSIONS OFF)
include(CocosBuildSet)
add_subdirectory("${COCOS2DX_ROOT_PATH}/cocos" "${ENGINE_BINARY_PATH}/cocos")
target_include_directories(cocos2d PUBLIC "${COCOS2DX_ROOT_PATH}/external")

# Upstream passes /Yu directly without a Ninja dependency on the PCH creator.
set_target_properties(cocos2d PROPERTIES COMPILE_FLAGS "")
set_source_files_properties("${COCOS2DX_ROOT_PATH}/cocos/precheader.cpp"
    TARGET_DIRECTORY cocos2d PROPERTIES COMPILE_FLAGS "")
target_precompile_headers(cocos2d PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:${COCOS2DX_ROOT_PATH}/cocos/cocos2d.h>")

install(TARGETS cocos2d external ARCHIVE DESTINATION lib)
install(DIRECTORY "${COCOS2DX_ROOT_PATH}/cocos/" DESTINATION include/cocos
        FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp" PATTERN "*.inl")
foreach(dir IN ITEMS json rapidxml tinydir)
    install(DIRECTORY "${COCOS2DX_ROOT_PATH}/external/${dir}" DESTINATION include/thirdparty
            FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp" PATTERN "*.inl")
endforeach()
install(DIRECTORY "${COCOS2DX_ROOT_PATH}/licenses/" DESTINATION share/cocos2d-x/licenses)

# Reuse upstream's dependency graph so import libraries and their DLLs stay paired.
search_depend_libs_recursive(cocos2d dependencies)
list(REMOVE_DUPLICATES dependencies)
foreach(dep IN LISTS dependencies)
    get_target_property(imported ${dep} IMPORTED)
    if(imported)
        get_target_property(implib ${dep} IMPORTED_IMPLIB)
        if(implib)
            install(FILES "${implib}" DESTINATION lib)
            install(FILES "$<TARGET_FILE:${dep}>" DESTINATION bin)
        else()
            install(FILES "$<TARGET_FILE:${dep}>" DESTINATION lib)
        endif()
    elseif(NOT dep STREQUAL "cocos2d" AND NOT dep STREQUAL "external")
        install(TARGETS ${dep} ARCHIVE DESTINATION lib)
    endif()

    get_target_property(headers ${dep} INTERFACE_INCLUDE_DIRECTORIES)
    foreach(dir IN LISTS headers)
        if(IS_DIRECTORY "${dir}" AND NOT dep STREQUAL "cocos2d")
            install(DIRECTORY "${dir}/" DESTINATION include/thirdparty
                    FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp" PATTERN "*.inl")
        endif()
    endforeach()
endforeach()
