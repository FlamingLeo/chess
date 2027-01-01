cmake_minimum_required(VERSION 3.16)
project(chess VERSION 1.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# the bot searches far less deep without optimization
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Widgets Svg)
find_package(Threads REQUIRED)

add_executable(chess
    src/main.cpp
    src/board.cpp src/board.h
    src/pgn.cpp src/pgn.h
    src/openings.cpp src/openings.h
    src/courses.cpp src/courses.h
    src/coordinates.cpp src/coordinates.h
    src/mates.cpp src/mates.h
    src/puzzles.cpp src/puzzles.h
    src/clock.cpp src/clock.h
    src/maia.cpp src/maia.h
    src/stockfish.cpp src/stockfish.h
    src/explainer.cpp src/explainer.h
    src/tacticstopic.cpp src/tacticstopic.h
    src/review.cpp src/review.h
    src/drawresign.cpp src/drawresign.h
    src/insights.cpp src/insights.h
    src/badges.cpp src/badges.h
    src/evalgraph.cpp src/evalgraph.h
    src/pieces.cpp src/pieces.h
    src/boardview.cpp src/boardview.h
    src/checklist.cpp src/checklist.h
    src/history.cpp src/history.h
    src/insightswindow.cpp src/insightswindow.h
    src/mainwindow.cpp src/mainwindow.h
    src/checkmatestopic.cpp src/checkmatestopic.h
    src/endgamestopic.cpp src/endgamestopic.h
    src/coordinatestopic.cpp src/coordinatestopic.h
    src/studytopic.h
    src/moveline.cpp src/moveline.h
    src/movetext.cpp src/movetext.h
    src/sounds.cpp src/sounds.h
    src/boardlook.cpp src/boardlook.h
    src/imports.h
    src/helpwindow.cpp src/helpwindow.h
    third_party/miniaudio/miniaudio.c
)
target_link_libraries(chess PRIVATE Qt6::Widgets Qt6::Svg Threads::Threads ${CMAKE_DL_LIBS})
target_compile_definitions(chess PRIVATE CHESS_VERSION="${PROJECT_VERSION}")

# miniaudio (public domain or MIT No Attribution) plays the sounds, through WASAPI on Windows and PulseAudio (or
# PipeWire's PulseAudio server) elsewhere, loaded when the game starts
target_include_directories(chess PRIVATE third_party/miniaudio)
if(WIN32)
    set(audio_backend MA_ENABLE_WASAPI)
    # a program without a console window, with the icon in Explorer
    set_target_properties(chess PROPERTIES WIN32_EXECUTABLE ON)
    target_sources(chess PRIVATE icons/chess.rc)
else()
    set(audio_backend MA_ENABLE_PULSEAUDIO)
    target_link_libraries(chess PRIVATE m)
endif()
target_compile_definitions(chess PRIVATE MA_ENABLE_ONLY_SPECIFIC_BACKENDS ${audio_backend} MA_NO_DECODING MA_NO_ENCODING
                                         MA_NO_GENERATION MA_NO_RESOURCE_MANAGER MA_NO_NODE_GRAPH MA_NO_ENGINE)

# the built-in piece set
file(GLOB pieces RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS pieces/*/*.svg)
qt_add_resources(chess pieces PREFIX "/" FILES ${pieces})

# the program's icon
qt_add_resources(chess icons PREFIX "/" FILES icons/icon.png)

# opening names from lichess's chess-openings (public domain)
qt_add_resources(chess openings PREFIX "/" FILES
    openings/a.tsv openings/b.tsv openings/c.tsv openings/d.tsv openings/e.tsv
)

# the opening courses, checked by courses/check.py, and the checkmate, tactics and endgame lessons
qt_add_resources(chess courses PREFIX "/" FILES courses/courses.txt courses/checkmates.txt courses/tactics.txt courses/endgames.txt)

# puzzles from lichess's puzzle database (public domain), picked by puzzles/select.py
qt_add_resources(chess puzzles PREFIX "/" FILES puzzles/puzzles.qz)

# the help pages
file(GLOB help RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS help/*.md)
qt_add_resources(chess help PREFIX "/" FILES ${help})

# the helper that scores a game's moves with Maia-3 for the estimated ratings
qt_add_resources(chess maia PREFIX "/" FILES maia/review.py)

# the sounds go in decoded to 16-bit stereo at 48 kHz, so the game needs no audio decoder
find_program(FFMPEG ffmpeg REQUIRED)
foreach(file move-self.mp3 move-opponent.mp3 capture.wav castle.mp3 promote.mp3 move-check.mp3 game-start.mp3 game-end.mp3
             illegal.wav premove.mp3 tenseconds.wav notify.wav)
    get_filename_component(name ${file} NAME_WE)
    set(pcm ${CMAKE_CURRENT_BINARY_DIR}/sounds/${name}.pcm)
    add_custom_command(OUTPUT ${pcm}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/sounds
        COMMAND ${FFMPEG} -v error -y -i ${CMAKE_CURRENT_SOURCE_DIR}/sounds/${file} -f s16le -ac 2 -ar 48000 ${pcm}
        DEPENDS sounds/${file}
        VERBATIM)
    list(APPEND decoded_sounds ${pcm})
endforeach()
qt_add_resources(chess sounds PREFIX "/" BASE ${CMAKE_CURRENT_BINARY_DIR} FILES ${decoded_sounds})
