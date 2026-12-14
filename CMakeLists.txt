cmake_minimum_required(VERSION 3.21)
project(bayan VERSION 1.0.0 LANGUAGES CXX)

find_package(Boost 1.87 CONFIG REQUIRED COMPONENTS program_options nowide regex hash2)
find_package(ICU REQUIRED COMPONENTS i18n uc)

add_executable(bayan src/main.cpp src/duplicates.cpp)
set_target_properties(bayan PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
target_link_libraries(bayan PRIVATE Boost::program_options Boost::nowide Boost::regex Boost::hash2 ICU::i18n ICU::uc)

if(WIN32)
    get_filename_component(compiler_directory "${CMAKE_CXX_COMPILER}" DIRECTORY)
    install(TARGETS bayan
        RUNTIME_DEPENDENCIES
            DIRECTORIES "${compiler_directory}" "$<TARGET_FILE_DIR:ICU::uc>"
            PRE_EXCLUDE_REGEXES "^(api-ms-|ext-ms-)"
            POST_EXCLUDE_REGEXES "[/\\\\][Ss][Yy][Ss][Tt][Ee][Mm]32[/\\\\]"
        RUNTIME DESTINATION bin)

    if(MINGW)
        get_filename_component(toolchain_prefix "${compiler_directory}" DIRECTORY)
        set(license_directory "${toolchain_prefix}/share/licenses")
        install(FILES "${license_directory}/boost-libs/LICENSE"
            DESTINATION licenses/boost OPTIONAL)
        install(FILES "${license_directory}/gcc-libs/COPYING3" "${license_directory}/gcc-libs/COPYING.RUNTIME"
            DESTINATION licenses/gcc OPTIONAL)
        install(FILES "${license_directory}/winpthreads/COPYING"
            DESTINATION licenses/winpthreads OPTIONAL)
        install(FILES "${toolchain_prefix}/share/icu/${ICU_VERSION}/LICENSE"
            DESTINATION licenses/icu OPTIONAL)
    endif()
else()
    install(TARGETS bayan RUNTIME DESTINATION bin)
endif()

install(FILES README.md DESTINATION .)
set(CPACK_GENERATOR ZIP)
include(CPack)
