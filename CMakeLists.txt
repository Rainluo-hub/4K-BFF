cmake_minimum_required(VERSION 3.16)
project(RhythmForge VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt5 5.15 REQUIRED COMPONENTS Widgets Multimedia)

set(RHYTHMFORGE_SOURCES
    src/main.cpp
    src/core/Log.cpp
    src/core/Models.cpp
    src/core/ProjectManager.cpp
    src/audio/AudioEngine.cpp
    src/audio/HitSound.cpp
    src/ui/Theme.cpp
    src/ui/ProjectHub.cpp
    src/ui/ChartCanvas.cpp
    src/ui/EditorPage.cpp
    src/ui/PlayPage.cpp
    src/ui/MainWindow.cpp
)

set(RHYTHMFORGE_HEADERS
    src/core/Log.h
    src/core/Models.h
    src/core/ProjectManager.h
    src/audio/AudioEngine.h
    src/audio/HitSound.h
    src/ui/Theme.h
    src/ui/ProjectHub.h
    src/ui/ChartCanvas.h
    src/ui/EditorPage.h
    src/ui/PlayPage.h
    src/ui/MainWindow.h
)

if(WIN32)
    add_executable(RhythmForge WIN32 ${RHYTHMFORGE_SOURCES} ${RHYTHMFORGE_HEADERS})
    target_compile_definitions(RhythmForge PRIVATE UNICODE _UNICODE)
else()
    add_executable(RhythmForge ${RHYTHMFORGE_SOURCES} ${RHYTHMFORGE_HEADERS})
endif()

target_include_directories(RhythmForge PRIVATE src)
target_link_libraries(RhythmForge PRIVATE Qt5::Widgets Qt5::Multimedia)

set_target_properties(RhythmForge PROPERTIES
    OUTPUT_NAME "RhythmForge"
    WIN32_EXECUTABLE TRUE
)
