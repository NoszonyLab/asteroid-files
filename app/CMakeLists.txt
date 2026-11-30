cmake_minimum_required(VERSION 3.16)

project(
	asteroid-files
	VERSION 0.1.0
	DESCRIPTION "File browser for AsteroidOS"
)

find_package(ECM REQUIRED NO_MODULE)
find_package(AsteroidApp6 REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Gui Quick)
find_package(ZLIB REQUIRED)

set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH} ${ASTEROID_MODULE_PATH})

include(FeatureSummary)
include(GNUInstallDirs)
include(Asteroid6CMakeSettings)
include(Asteroid6Translations)

# Files of any size and date, on 32 bits too
add_compile_definitions(_FILE_OFFSET_BITS=64 _TIME_BITS=64)

add_subdirectory(src)
add_subdirectory(decode)

configure_file(
	${CMAKE_CURRENT_SOURCE_DIR}/asteroid-files.in
	${CMAKE_BINARY_DIR}/asteroid-files
	@ONLY
)

install(
	PROGRAMS ${CMAKE_BINARY_DIR}/asteroid-files
	DESTINATION ${CMAKE_INSTALL_BINDIR}
)

build_translations(i18n)
generate_desktop(${CMAKE_SOURCE_DIR} asteroid-files)

feature_summary(WHAT ALL FATAL_ON_MISSING_REQUIRED_PACKAGES)
