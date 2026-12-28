# Common tests, included from the root CMakeLists.txt when
# _51DEGREES_COMMON_CXX_BUILD_TESTING is on.

add_executable(CachePerf ${CMAKE_CURRENT_LIST_DIR}/performance/CachePerf.c)
target_link_libraries(CachePerf fiftyone-common-c)
if (MSVC)
	target_compile_options(CachePerf PRIVATE "/W4" ${_51DEGREES_WX})
	target_link_options(CachePerf PRIVATE ${_51DEGREES_WX})
else ()
	target_compile_options(CachePerf PRIVATE ${COMPILE_OPTION_DEBUG} "-Wall" "-Wextra" ${_51DEGREES_WERROR})
endif()
set_target_properties(CachePerf PROPERTIES FOLDER "Examples/Common")

FILE(GLOB COM_TEST_SRC ${CMAKE_CURRENT_LIST_DIR}/*.cpp ${CMAKE_CURRENT_LIST_DIR}/*.c)
FILE(GLOB COM_TEST_H ${CMAKE_CURRENT_LIST_DIR}/*.hpp ${CMAKE_CURRENT_LIST_DIR}/*.h)

# Adds a common test executable linked to one copy of common. The prefix
# keeps its test names apart from the other copy's.
function(fiftyone_add_common_tests name suffix prefix)
	add_executable(${name} ${COM_TEST_SRC} ${COM_TEST_H})
	if (MSVC)
		target_compile_options(${name} PRIVATE "/W4" ${_51DEGREES_WX})
		target_link_options(${name} PRIVATE ${_51DEGREES_WX})
	else ()
		target_compile_options(${name} PRIVATE ${COMPILE_OPTION_DEBUG} "-Wall" "-Wextra" ${_51DEGREES_WERROR})
		# The AddressSanitizer runtime can't be loaded beside the
		# ThreadSanitizer one.
		if (NOT MINGW AND NOT _51DEGREES_WITH_TSAN)
			target_link_options(${name} PRIVATE "-fsanitize=address")
		endif()
		if (lower_CMAKE_BUILD_TYPE STREQUAL "debug")
			target_link_options(${name} PRIVATE "-fprofile-arcs" "-ftest-coverage")
		endif()
	endif()

	if (TESTCOVERAGE_ENABLED)
		target_link_libraries(${name} fiftyone-common-cxx${suffix}-cov gtest_main)
	else()
		target_link_libraries(${name} fiftyone-common-cxx${suffix} gtest_main)
	endif()

	# DISCOVERY_TIMEOUT must stay outside PROPERTIES; anything after that
	# keyword is parsed as a test property. The 5 second default is too tight
	# for Windows CI.
	gtest_discover_tests(${name} DISCOVERY_TIMEOUT 600 DISCOVERY_MODE PRE_TEST
		TEST_PREFIX "${prefix}" PROPERTIES LABELS common)
	set_target_properties(${name} PROPERTIES FOLDER "Tests")
endfunction()

fiftyone_add_common_tests(CommonTests "" "")
if (_51DEGREES_COMMON_CXX_BUILD_TESTING_IPI)
	fiftyone_add_common_tests(CommonTestsIpi -ipi "Ipi.")
endif()

# A program that leaks one allocation made with the tracking allocator, and a
# test that the leak sanitizer reports it. The leak checker runs on Linux, and
# not beside the thread sanitizer.
if (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT _51DEGREES_WITH_TSAN)
	add_executable(TrackedLeak ${CMAKE_CURRENT_LIST_DIR}/leak/TrackedLeak.c)
	target_compile_options(TrackedLeak PRIVATE ${COMPILE_OPTION_DEBUG}
		"-Wall" "-Wextra" ${_51DEGREES_WERROR})
	target_link_options(TrackedLeak PRIVATE "-fsanitize=address")
	target_link_libraries(TrackedLeak fiftyone-common-c)
	set_target_properties(TrackedLeak PROPERTIES FOLDER "Tests")
	add_test(NAME TrackedLeakIsReported COMMAND ${CMAKE_COMMAND}
		-DPROGRAM=$<TARGET_FILE:TrackedLeak>
		-DLOG=${CMAKE_CURRENT_BINARY_DIR}/tracked-leak
		-P ${CMAKE_CURRENT_LIST_DIR}/leak/TrackedLeakTests.cmake)
	set_tests_properties(TrackedLeakIsReported PROPERTIES LABELS common)
	add_dependencies(CommonTests TrackedLeak)
endif()

# A program that leaves the memory tracker no memory for its record of an
# allocation, and checks the allocation then gives no memory. It replaces
# malloc with the GNU linker's --wrap, so it is built on Linux, and only where
# the common library is linked into the program. The leak sanitizer reports memory
# the tracker doesn't free, and doesn't run beside the thread sanitizer.
if (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT BUILD_SHARED_LIBS)
	add_executable(TrackerNoMemory
		${CMAKE_CURRENT_LIST_DIR}/tracker/TrackerNoMemory.c)
	target_compile_options(TrackerNoMemory PRIVATE ${COMPILE_OPTION_DEBUG}
		"-Wall" "-Wextra" ${_51DEGREES_WERROR})
	target_link_options(TrackerNoMemory PRIVATE "-Wl,--wrap=malloc")
	if (NOT _51DEGREES_WITH_TSAN)
		target_link_options(TrackerNoMemory PRIVATE "-fsanitize=address")
	endif()
	target_link_libraries(TrackerNoMemory fiftyone-common-c)
	set_target_properties(TrackerNoMemory PROPERTIES FOLDER "Tests")
	add_test(NAME TrackerRecordNoMemory COMMAND TrackerNoMemory)
	set_tests_properties(TrackerRecordNoMemory PROPERTIES LABELS common)
	add_dependencies(CommonTests TrackerNoMemory)
endif()

# A program that holds one thread inside the tracking malloc until another has
# ended its measurement, in the same way and on the same systems.
if (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT BUILD_SHARED_LIBS)
	add_executable(TrackerLateThread
		${CMAKE_CURRENT_LIST_DIR}/tracker/TrackerLateThread.c)
	target_compile_options(TrackerLateThread PRIVATE ${COMPILE_OPTION_DEBUG}
		"-Wall" "-Wextra" ${_51DEGREES_WERROR})
	target_link_options(TrackerLateThread PRIVATE "-Wl,--wrap=malloc")
	if (NOT _51DEGREES_WITH_TSAN)
		target_link_options(TrackerLateThread PRIVATE "-fsanitize=address")
	endif()
	target_link_libraries(TrackerLateThread fiftyone-common-c)
	set_target_properties(TrackerLateThread PROPERTIES FOLDER "Tests")
	add_test(NAME TrackerLateThread COMMAND TrackerLateThread)
	set_tests_properties(TrackerLateThread PROPERTIES LABELS common)
	add_dependencies(CommonTests TrackerLateThread)
endif()
