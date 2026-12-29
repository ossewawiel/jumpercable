# Passes when the compiler refuses the file, with the words in its first line. A warning with those words is not enough.
file(STRINGS ${file} words LIMIT_COUNT 1)
string(REGEX REPLACE "^// *" "" words "${words}")
execute_process(COMMAND ${compiler} ${flags} ${file} RESULT_VARIABLE code OUTPUT_VARIABLE said ERROR_VARIABLE said)
if(code EQUAL 0)
    message(FATAL_ERROR "it compiles:\n${said}")
elseif(NOT said MATCHES "${words}")
    message(FATAL_ERROR "refused, but not with '${words}':\n${said}")
endif()
