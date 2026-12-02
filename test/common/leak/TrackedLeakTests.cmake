# Runs TrackedLeak, which leaks one allocation made with the tracking
# allocator, and checks that the leak sanitizer reports it as it does any
# other leak. CTest passes PROGRAM, the program's path, and LOG, the path the
# sanitizer writes its report to, so the output of a passing test holds no
# report. The leak checker does not scan stacks or registers here, as an
# optimised build can leave a copy of the address in a stack slot no longer
# in use, which would hide the leak.
cmake_minimum_required(VERSION 3.24)

# The exit code the sanitizer ends the program with when it finds a leak.
set(leakExitCode 23)

file(GLOB oldLogs "${LOG}.*")
if (oldLogs)
	file(REMOVE ${oldLogs})
endif()
set(options "detect_leaks=1:exitcode=${leakExitCode}:log_path=${LOG}")
set(ENV{ASAN_OPTIONS} "${options}")
set(ENV{LSAN_OPTIONS} "${options}:use_stacks=0:use_registers=0")
execute_process(COMMAND "${PROGRAM}"
	RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)

set(report "")
file(GLOB logs "${LOG}.*")
foreach (log ${logs})
	file(READ "${log}" text)
	string(APPEND report "${text}")
endforeach()
if (logs)
	file(REMOVE ${logs})
endif()

string(FIND "${report}" "detected memory leaks" found)
if (NOT result STREQUAL leakExitCode OR found EQUAL -1)
	message(SEND_ERROR
		"The leak of tracked memory was not reported. Exit '${result}', "
		"expected ${leakExitCode}.\n${output}${report}")
endif()
