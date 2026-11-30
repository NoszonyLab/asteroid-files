add_executable(files-decode main.cpp)
target_include_directories(files-decode PRIVATE ../src)
target_link_libraries(files-decode PRIVATE Qt6::Gui)

install(
	TARGETS files-decode
	DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}
)
