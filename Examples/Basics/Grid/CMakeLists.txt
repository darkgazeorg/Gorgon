cmake_minimum_required(VERSION 3.25)

project(GridExample LANGUAGES CXX)

set(CMAKE_CONFIGURATION_TYPES Debug Release)

set(APP_SOURCES
    Source/Main.cpp
    Source/Renderer.cpp
    Source/Scenarios/BasicsAndViews.cpp
    Source/Scenarios/SelectionsAndFiltering.cpp
    Source/Scenarios/FloodAndRegions.cpp
    Source/Scenarios/DistanceAndCircles.cpp
    Source/Scenarios/VisibilityAndRayCast.cpp
    Source/Scenarios/PathfindingAndMovement.cpp
    Source/Scenarios/HexGrids.cpp
    Source/Scenarios/OperatorsAndTransforms.cpp
    Source/Scenarios/Serialization.cpp
    Source/Scenarios/SlidingAndGravity.cpp
    Source/Scenarios/MorphologyAndPatterns.cpp
)

if(NOT TARGET Gorgon::Gorgon)
    find_package(Gorgon REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
add_executable(${PROJECT_NAME} WIN32 ${APP_SOURCES})
target_link_libraries(${PROJECT_NAME} PRIVATE Gorgon::Gorgon)
target_include_directories(${PROJECT_NAME} PRIVATE Source)

get_filename_component(GRID_DOC_PATH
    "${CMAKE_CURRENT_SOURCE_DIR}/../../../Source/Gorgon/Containers/Grid/Grid.md"
    ABSOLUTE
)
target_compile_definitions(${PROJECT_NAME} PRIVATE GRID_DOC_PATH="${GRID_DOC_PATH}")

add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${GRID_DOC_PATH}"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/Grid.md"
    COMMENT "Copying Grid.md alongside ${PROJECT_NAME}"
)

set_target_properties(${PROJECT_NAME} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/Bin"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_CURRENT_SOURCE_DIR}/Bin"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_CURRENT_SOURCE_DIR}/Bin"
)
