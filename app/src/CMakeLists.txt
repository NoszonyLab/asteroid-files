include(sources.cmake)
set_source_files_properties(Style.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

add_library(asteroid-files main.cpp ${FILES_SOURCES})
set_target_properties(asteroid-files PROPERTIES PREFIX "")

asteroid_app_qml_module(asteroid-files
	${FILES_QML}
)

target_link_libraries(
	asteroid-files
	PUBLIC
		Asteroid::AsteroidApp6
		Qt6::Quick
		ZLIB::ZLIB
)

install(
	TARGETS asteroid-files
	DESTINATION ${CMAKE_INSTALL_LIBDIR}
)
