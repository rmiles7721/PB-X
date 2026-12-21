# Run a 16-bit test program on run86 and compare with the expected output
execute_process(COMMAND ${RUN86} ${PROG} OUTPUT_VARIABLE out RESULT_VARIABLE rc ERROR_QUIET)
string(REPLACE "\r" "" out "${out}")
file(READ ${EXPECTED} want)
if(NOT rc EQUAL 0 OR NOT out STREQUAL want)
   message(FATAL_ERROR "run86 ${PROG}: exit ${rc}\n--- got ---\n${out}\n--- expected ---\n${want}")
endif()
