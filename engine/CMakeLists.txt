# The Partimento engine. Plain C++17, no JUCE, no plugin code: the quartet (your script), the transport grid and the
# note keeper.

add_library(partimento_engine STATIC
    src/Music.cpp
    src/Engine.cpp
)

target_include_directories(partimento_engine PUBLIC include)
target_compile_features(partimento_engine PUBLIC cxx_std_17)

# The quartet's choices depend on exact floating-point sums (the same ones the script makes). Apple Silicon compilers
# would otherwise merge a multiply and an add into one differently rounded step.
if(NOT MSVC)
    target_compile_options(partimento_engine PUBLIC -ffp-contract=off)
endif()

# The 0.1.0 engine, frozen: tests only, to prove that sounds made with 0.1.0 have not changed.
add_library(partimento_frozen010 STATIC EXCLUDE_FROM_ALL frozen010/Music.cpp frozen010/Engine.cpp)
target_include_directories(partimento_frozen010 PUBLIC frozen010)
target_compile_features(partimento_frozen010 PUBLIC cxx_std_17)
if(NOT MSVC)
    target_compile_options(partimento_frozen010 PUBLIC -ffp-contract=off)
endif()

if(PARTIMENTO_BUILD_TESTS)
    add_executable(partimento_engine_test tests/engine_test.cpp tests/extras_test.cpp)
    target_link_libraries(partimento_engine_test PRIVATE partimento_engine partimento_frozen010)
    add_test(NAME engine COMMAND partimento_engine_test)
    add_executable(pt_replay tests/pt_replay.cpp)       # used by tools/parity/compare.js
    target_link_libraries(pt_replay PRIVATE partimento_engine)
endif()
