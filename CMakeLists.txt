cmake_minimum_required(VERSION 3.16)
project(chess LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# the bot searches far less deep without optimization
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Widgets)
find_package(PkgConfig REQUIRED)
pkg_check_modules(PULSE REQUIRED IMPORTED_TARGET libpulse)

add_executable(chess
    src/main.cpp
    src/board.cpp src/board.h
    src/pgn.cpp src/pgn.h
    src/openings.cpp src/openings.h
    src/puzzles.cpp src/puzzles.h
    src/clock.cpp src/clock.h
    src/maia.cpp src/maia.h
    src/stockfish.cpp src/stockfish.h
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
    src/moveline.cpp src/moveline.h
    src/movetext.cpp src/movetext.h
    src/sounds.cpp src/sounds.h
)
target_link_libraries(chess PRIVATE PkgConfig::PULSE Qt6::Widgets)

qt_add_resources(chess pieces PREFIX "/" FILES
    pieces/wp.png pieces/wn.png pieces/wb.png pieces/wr.png pieces/wq.png pieces/wk.png
    pieces/bp.png pieces/bn.png pieces/bb.png pieces/br.png pieces/bq.png pieces/bk.png
)

# opening names from lichess's chess-openings (public domain)
qt_add_resources(chess openings PREFIX "/" FILES
    openings/a.tsv openings/b.tsv openings/c.tsv openings/d.tsv openings/e.tsv
)

# puzzles from lichess's puzzle database (public domain), picked by puzzles/select.py
qt_add_resources(chess puzzles PREFIX "/" FILES puzzles/puzzles.qz)

# the helper that scores a game's moves with Maia-3 for the estimated ratings
qt_add_resources(chess maia PREFIX "/" FILES maia/review.py)

# the sounds go in decoded to 16-bit stereo at 48 kHz, so the game needs no MP3 decoder
find_program(FFMPEG ffmpeg REQUIRED)
foreach(name move-self move-opponent capture castle promote move-check game-start game-end illegal premove tenseconds)
    set(pcm ${CMAKE_CURRENT_BINARY_DIR}/sounds/${name}.pcm)
    add_custom_command(OUTPUT ${pcm}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/sounds
        COMMAND ${FFMPEG} -v error -y -i ${CMAKE_CURRENT_SOURCE_DIR}/sounds/${name}.mp3 -f s16le -ac 2 -ar 48000 ${pcm}
        DEPENDS sounds/${name}.mp3
        VERBATIM)
    list(APPEND decoded_sounds ${pcm})
endforeach()
qt_add_resources(chess sounds PREFIX "/" BASE ${CMAKE_CURRENT_BINARY_DIR} FILES ${decoded_sounds})
