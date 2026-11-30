# TestLTC

file(GLOB SOURCES
	"./*.cpp"
	"./*.hpp"
	"./*.h"
)

add_executable(TestLTC ${SOURCES})

if(WIN32)
	target_compile_options(TestLTC PRIVATE "/utf-8")
endif()

# 链接LunarImageIO
target_link_libraries(TestLTC PUBLIC LunarImageIO)

target_include_directories(
	TestLTC
		PRIVATE
			"${CMAKE_CURRENT_SOURCE_DIR}/../vendor/Linearly-Transformed-Cosine/include"
			"${GLM_INSTALLED_DIR}/include"
	
)

# 设置工作目录
if(WIN32)
	set_target_properties(
		TestLTC PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "$(OutDir)"
	)
else()
# TODO
endif()