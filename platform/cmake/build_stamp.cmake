# Writes a C++ source holding this build's stamp: the commit, whether the tree
# was edited, and the time, so a log read on the console says which binary
# wrote it. Run from the build: cmake -DREPO=<source dir> -DOUT=<file> -P this.

execute_process(COMMAND git -C "${REPO}" rev-parse --short HEAD
    OUTPUT_VARIABLE commit OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT commit)
    set(commit "unknown")
endif()
execute_process(COMMAND git -C "${REPO}" status --porcelain
    OUTPUT_VARIABLE dirty OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT dirty STREQUAL "")
    string(APPEND commit "-dirty")
endif()
string(TIMESTAMP now "%Y-%m-%d %H:%M:%S" UTC)
file(WRITE "${OUT}" "// Generated at build time by cmake/build_stamp.cmake; do not edit.
extern const char rac_build_stamp[];
const char rac_build_stamp[] = \"${commit} ${now} UTC\";
")
