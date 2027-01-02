cmake_minimum_required(VERSION 3.10...3.15)

# Automatically installs dependencies (vcpkg).
set(X_VCPKG_APPLOCAL_DEPS_INSTALL ON)

project(taradino
	DESCRIPTION "SDL3 port of Rise of the Triad"
	HOMEPAGE_URL "https://github.com/fabiangreffrath/taradino/"
	LANGUAGES C
	VERSION 2027.01.01
)
if(EMSCRIPTEN)
	enable_language(CXX) # for libADLMIDI
endif()

#
# Options
#

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(TARADINO_ASAN "Use Address Sanitizer and Undefined Behavior Sanitizer" OFF)
option(TARADINO_WARNINGS_AS_ERRORS "Treat all compiler warnings as errors" OFF)
set(TARADINO_DATADIR "" CACHE STRING "Game data file directory")

set(TARADINO_TITLE "Taradino")
if(NOT DEFINED TARADINO_EXEC)
	set(TARADINO_EXEC taradino)
endif()

#
# Modules
#

include(CheckIncludeFile)
include(CheckLibraryExists)
include(GNUInstallDirs)

#
# Dependencies
#

if(EMSCRIPTEN)
	# SDL3 and OpenAL come with Emscripten. libADLMIDI plays the music, FluidSynth and libsndfile aren't used.
	add_library(SDL3::SDL3 INTERFACE IMPORTED)
	target_compile_options(SDL3::SDL3 INTERFACE --use-port=sdl3)
	target_link_options(SDL3::SDL3 INTERFACE --use-port=sdl3)
	add_library(OpenAL::OpenAL INTERFACE IMPORTED)
	target_link_options(OpenAL::OpenAL INTERFACE -lopenal)

	set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
	set(CMAKE_POLICY_DEFAULT_CMP0069 NEW)
	set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
	if(POLICY CMP0135)
		cmake_policy(SET CMP0135 NEW)
	endif()
	# the instruments without a clear license
	set(BUILD_NO_GREY_BANKS ON)
	set(WITH_XMI_SUPPORT OFF)
	foreach(EMULATOR NUKED OPAL JAVA ESFMU MAME YMFM)
		set(USE_${EMULATOR}_EMULATOR OFF)
	endforeach()
	include(FetchContent)
	FetchContent_Declare(libADLMIDI
		URL https://github.com/Wohlstand/libADLMIDI/archive/refs/tags/v1.6.2.1.tar.gz
		URL_HASH SHA256=e01aec7b2bc284476eedab77a8b6e177c5beda2bc2f4545166339badfc0464c5
	)
	FetchContent_MakeAvailable(libADLMIDI)
	add_library(libADLMIDI::ADLMIDI ALIAS ADLMIDI_static)
	set(libADLMIDI_FOUND ON)
else()
	find_package(SDL3 3.4.0 REQUIRED CONFIG)
	find_package(PkgConfig QUIET)
	if(PkgConfig_FOUND)
		pkg_check_modules(OpenAL IMPORTED_TARGET GLOBAL openal)
		pkg_check_modules(SndFile IMPORTED_TARGET GLOBAL sndfile)
		pkg_check_modules(FluidSynth IMPORTED_TARGET GLOBAL fluidsynth)
	endif()
	if(TARGET PkgConfig::OpenAL)
		add_library(OpenAL::OpenAL ALIAS PkgConfig::OpenAL)
	else()
		find_package(OpenAL REQUIRED CONFIG)
	endif()
	if(TARGET PkgConfig::SndFile)
		add_library(SndFile::sndfile ALIAS PkgConfig::SndFile)
	else()
		find_package(SndFile REQUIRED CONFIG)
	endif()
	if(TARGET PkgConfig::FluidSynth)
		add_library(FluidSynth::libfluidsynth ALIAS PkgConfig::FluidSynth)
	else()
		find_package(FluidSynth REQUIRED CONFIG)
	endif()
	find_package(libADLMIDI CONFIG)
endif()

add_library(ASAN::ASAN IMPORTED INTERFACE)
if(MSVC)
	target_compile_options(ASAN::ASAN INTERFACE -fsanitize=address)
	target_link_options(ASAN::ASAN INTERFACE -fsanitize=address)
else()
	# Variable size packets, shifts of negative numbers and overflows are all over the fixed point math,
	# and work as expected with all compilers.
	set(TARADINO_SANITIZERS -fsanitize=address,undefined -fno-sanitize=shift,signed-integer-overflow,pointer-overflow,object-size,alignment)
	target_compile_options(ASAN::ASAN INTERFACE ${TARADINO_SANITIZERS} -fno-omit-frame-pointer)
	target_link_options(ASAN::ASAN INTERFACE ${TARADINO_SANITIZERS})
endif()

#
# Sources
#

file(GLOB TARADINO_SOURCES "${PROJECT_SOURCE_DIR}/rott/*.c")
file(GLOB TARADINO_HEADERS "${PROJECT_SOURCE_DIR}/rott/*.h")

if(WIN32 OR MSVC OR CMAKE_SYSTEM_NAME STREQUAL "Windows")
	list(APPEND TARADINO_SOURCES "${PROJECT_SOURCE_DIR}/misc/taradino.rc")
endif()

#
# Target
#

add_executable(taradino ${TARADINO_SOURCES})

set_target_properties(taradino PROPERTIES
	OUTPUT_NAME ${TARADINO_EXEC}
	C_STANDARD 11
	C_STANDARD_REQUIRED ON
)

target_compile_definitions(taradino PRIVATE
	PACKAGE_STRING="${TARADINO_TITLE} ${CMAKE_PROJECT_VERSION}"
	PACKAGE_TARNAME="${CMAKE_PROJECT_NAME}"
)

target_link_libraries(taradino PRIVATE
	$<IF:$<TARGET_EXISTS:SDL3::SDL3>,SDL3::SDL3,SDL3::SDL3-static>
	OpenAL::OpenAL
	$<$<BOOL:${TARADINO_ASAN}>:ASAN::ASAN>
)

if(EMSCRIPTEN)
	# JSPI suspends the game while it waits, see rott/web.c
	target_compile_options(taradino PRIVATE -msimd128)
	target_link_options(taradino PRIVATE
		-sJSPI
		-sENVIRONMENT=web
		-sINITIAL_MEMORY=64MB
		-sALLOW_MEMORY_GROWTH=1
		-sSTACK_SIZE=2097152
		-sFORCE_FILESYSTEM=1
		-sEXIT_RUNTIME=1
		-sEXPORTED_RUNTIME_METHODS=FS_createDataFile,stringToNewUTF8,UTF8ToString
		-sEXPORTED_FUNCTIONS=_main,_malloc,_free
		$<IF:$<CONFIG:Release>,--closure=1,-sASSERTIONS=1>
	)
else()
	target_compile_definitions(taradino PRIVATE HAVE_FLUIDSYNTH HAVE_SNDFILE)
	target_link_libraries(taradino PRIVATE FluidSynth::libfluidsynth SndFile::sndfile)
endif()

if(NOT TARADINO_DATADIR STREQUAL "")
	target_compile_definitions(taradino PRIVATE DATADIR="${TARADINO_DATADIR}")
endif()

#
# Compiler flags
#

if(MSVC)
	# silence warnings about POSIX functions
	target_compile_options(taradino PRIVATE -D_CRT_SECURE_NO_WARNINGS -D_CRT_NONSTDC_NO_WARNINGS -Dstrcasecmp=_stricmp -Dalloca=_alloca)
	# silence unsigned/signed and integer truncation warnings
	target_compile_options(taradino PRIVATE /wd4267 /wd4244)
	if(TARADINO_WARNINGS_AS_ERRORS)
		target_compile_options(taradino PRIVATE /WX)
	endif()
else()
	target_compile_options(taradino PRIVATE -Wall -Wundef -Wcast-function-type)
	if(TARADINO_WARNINGS_AS_ERRORS)
		target_compile_options(taradino PRIVATE -Werror)
	endif()
endif()

#
# Optional features and platform checks
#

check_library_exists(m pow "" HAVE_LIBM)
if(HAVE_LIBM)
	target_link_libraries(taradino PRIVATE m)
endif()

check_include_file("dirent.h" HAVE_DIRENT_H)
if(HAVE_DIRENT_H)
	target_compile_definitions(taradino PRIVATE HAVE_DIRENT_H)
endif()

if(libADLMIDI_FOUND)
	target_compile_definitions(taradino PRIVATE HAVE_ADLMIDI)
	if(NOT TARGET libADLMIDI::ADLMIDI)
		if(TARGET libADLMIDI::ADLMIDI_shared)
			add_library(libADLMIDI::ADLMIDI ALIAS libADLMIDI::ADLMIDI_shared)
		else()
			add_library(libADLMIDI::ADLMIDI ALIAS libADLMIDI::ADLMIDI_static)
		endif()
	endif()
	target_link_libraries(taradino PRIVATE libADLMIDI::ADLMIDI)
endif()

#
# Installation
#

if(WIN32)
	if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.21 AND NOT VCPKG_TOOLCHAIN)
		install(
			TARGETS taradino
			RUNTIME_DEPENDENCIES
			PRE_EXCLUDE_REGEXES "api-ms-" "ext-ms-"
			POST_EXCLUDE_REGEXES ".*system32/.*\\.dll"
			DIRECTORIES $<TARGET_FILE_DIR:taradino> $ENV{PATH}
			RUNTIME DESTINATION .
		)
	else()
		install(TARGETS taradino RUNTIME DESTINATION .)
	endif()
	install(FILES ${PROJECT_SOURCE_DIR}/COPYING DESTINATION .)
	install(FILES ${PROJECT_SOURCE_DIR}/README.md DESTINATION .)
	install(FILES ${PROJECT_SOURCE_DIR}/CHANGELOG.md DESTINATION .)
else()
	install(TARGETS taradino DESTINATION ${CMAKE_INSTALL_BINDIR})
	install(FILES ${PROJECT_SOURCE_DIR}/misc/io.github.fabiangreffrath.taradino.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
	install(FILES ${PROJECT_SOURCE_DIR}/misc/io.github.fabiangreffrath.taradino.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
	install(FILES ${PROJECT_SOURCE_DIR}/misc/taradino.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/128x128/apps RENAME ${TARADINO_EXEC}.png)
	install(FILES ${PROJECT_SOURCE_DIR}/doc/taradino.6 DESTINATION ${CMAKE_INSTALL_MANDIR}/man6 RENAME ${TARADINO_EXEC}.6)
	install(FILES ${PROJECT_SOURCE_DIR}/COPYING DESTINATION ${CMAKE_INSTALL_DOCDIR})
	install(FILES ${PROJECT_SOURCE_DIR}/README.md DESTINATION ${CMAKE_INSTALL_DOCDIR})
	install(FILES ${PROJECT_SOURCE_DIR}/CHANGELOG.md DESTINATION ${CMAKE_INSTALL_DOCDIR})
endif()

#
# Code formatting
#

find_program(CLANGFORMAT_EXECUTABLE clang-format)
if(CLANGFORMAT_EXECUTABLE)
	add_custom_target(clangformat
		COMMAND ${CLANGFORMAT_EXECUTABLE} -style=file -i ${TARADINO_SOURCES} ${TARADINO_HEADERS}
		WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
	)
endif()

#
# Packaging
#

set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_NAME ${TARADINO_EXEC})
set(CPACK_SOURCE_GENERATOR TGZ ZIP)
set(CPACK_SOURCE_IGNORE_FILES "/.git/;/cmake-build/;/build/;/.vs/;/out/;CMakeSettings.json")
set(CPACK_STRIP_FILES TRUE)
include(CPack)
