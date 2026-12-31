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
)
target_link_libraries(chess PRIVATE PkgConfig::PULSE Qt6::Widgets)

# the piece sets (pieces/<set>/) and the boards (boards/), the boards as WebP files of a fifth of the size: too big
# for a resource source file, so rcc writes them into an object file
find_program(FFMPEG ffmpeg REQUIRED)
file(GLOB pieces RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS pieces/*/*.png)
file(GLOB boards RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS boards/*.png)
set(images_qrc "<RCC><qresource prefix=\"/\">\n")
foreach(image ${pieces})
    string(APPEND images_qrc "<file alias=\"${image}\">${CMAKE_CURRENT_SOURCE_DIR}/${image}</file>\n")
endforeach()
foreach(board ${boards})
    string(REGEX REPLACE "png$" "webp" webp ${board})
    add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${webp}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/boards
        COMMAND ${FFMPEG} -v error -y -i ${CMAKE_CURRENT_SOURCE_DIR}/${board} -c:v libwebp -quality 90 ${CMAKE_CURRENT_BINARY_DIR}/${webp}
        DEPENDS ${board}
        VERBATIM)
    string(APPEND images_qrc "<file alias=\"${webp}\">${CMAKE_CURRENT_BINARY_DIR}/${webp}</file>\n")
endforeach()
string(APPEND images_qrc "</qresource></RCC>\n")
file(CONFIGURE OUTPUT images.qrc CONTENT "${images_qrc}")
qt_add_big_resources(image_objects ${CMAKE_CURRENT_BINARY_DIR}/images.qrc)
target_sources(chess PRIVATE ${image_objects})

# the program's icon and the labels' icons
qt_add_resources(chess icons PREFIX "/" FILES
    icons/icon.png icons/book.png icons/brilliant.png icons/great.png icons/tricky.png icons/best.png icons/excellent.png icons/good.png
    icons/inaccuracy.png icons/mistake.png icons/miss.png icons/blunder.png
)

# opening names from lichess's chess-openings (public domain)
qt_add_resources(chess openings PREFIX "/" FILES
    openings/a.tsv openings/b.tsv openings/c.tsv openings/d.tsv openings/e.tsv
)

# the opening courses, checked by courses/check.py, and the checkmate, tactics and endgame lessons
qt_add_resources(chess courses PREFIX "/" FILES courses/courses.txt courses/checkmates.txt courses/tactics.txt courses/endgames.txt)

# puzzles from lichess's puzzle database (public domain), picked by puzzles/select.py
qt_add_resources(chess puzzles PREFIX "/" FILES puzzles/puzzles.qz)

# the helper that scores a game's moves with Maia-3 for the estimated ratings
qt_add_resources(chess maia PREFIX "/" FILES maia/review.py)

# the sounds go in decoded to 16-bit stereo at 48 kHz, so the game needs no audio decoder
foreach(file move-self.mp3 move-opponent.mp3 capture.mp3 castle.mp3 promote.mp3 move-check.mp3 game-start.mp3 game-end.mp3
             illegal.mp3 premove.mp3 tenseconds.mp3 notify.wav)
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
