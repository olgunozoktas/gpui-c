cmake_minimum_required(VERSION 3.25)
# Do not inherit the enclosing repository when building a vendored archive.
set(revision unknown)
if(EXISTS "${ROOT}/.git")
    execute_process(COMMAND git -C "${ROOT}" rev-parse --verify "HEAD^{commit}"
        OUTPUT_VARIABLE revision OUTPUT_STRIP_TRAILING_WHITESPACE
        COMMAND_ERROR_IS_FATAL ANY)
endif()
# Only advance the link dependency timestamp when its contents change.
file(CONFIGURE OUTPUT "${STAMP}" CONTENT "@revision@\n" @ONLY)
