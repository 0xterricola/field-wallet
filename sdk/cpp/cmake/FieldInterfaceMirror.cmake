# Generates a mirror of Field's provider interface from Field's own module
# header, in the call shape the Logos module builder generates for a
# dependency: the same arguments, then a trailing CallError*, returning
# std::string. Nothing here is written by hand: a provider_* method that is
# renamed, removed or given different arguments in field_wallet_module.h
# changes the mirror, and test_field_interface stops compiling.
#
# Only provider_* methods are mirrored. approval_* and wallet_* methods are
# for Field's own trusted UI; an app's SDK must not be able to call them, so
# the mirror leaves them out and an SDK call to one fails to compile.
#
#   field_interface_mirror(<module-header> <output-header>)

function(field_interface_mirror header output)
    file(READ "${header}" text)

    # Drop comments, then collapse whitespace so declarations sit on one line.
    string(REGEX REPLACE "/\\*([^*]|\\*+[^*/])*\\*+/" " " text "${text}")
    string(REGEX REPLACE "//[^\n]*" " " text "${text}")
    string(REGEX REPLACE "[ \t\r\n]+" " " text "${text}")
    # ';' separates CMake list items; mark statement ends with '@' instead.
    string(REPLACE ";" "@" text "${text}")

    string(REGEX MATCHALL
        "std::string provider_[a-z0-9_]+ ?\\([^)]*\\) ?@" declarations "${text}")

    list(LENGTH declarations count)
    if(count EQUAL 0)
        message(FATAL_ERROR
            "No provider_* declarations found in ${header}; "
            "the interface mirror cannot be generated.")
    endif()

    set(body "")
    set(names "")
    foreach(declaration IN LISTS declarations)
        string(REGEX REPLACE
            "^std::string (provider_[a-z0-9_]+) ?\\(([^)]*)\\) ?@$" "\\1"
            name "${declaration}")
        string(REGEX REPLACE
            "^std::string (provider_[a-z0-9_]+) ?\\(([^)]*)\\) ?@$" "\\2"
            params "${declaration}")
        string(STRIP "${params}" params)

        # Parameter names are kept only to forward them for recording.
        set(forward "")
        if(params STREQUAL "")
            set(signature "CallError* error")
        else()
            set(signature "${params}, CallError* error")
            string(REPLACE "," ";" param_list "${params}")
            foreach(param IN LISTS param_list)
                string(STRIP "${param}" param)
                string(REGEX REPLACE "^.*[ &*]([A-Za-z_][A-Za-z0-9_]*)$" "\\1"
                    param_name "${param}")
                list(APPEND forward "${param_name}")
            endforeach()
        endif()
        list(JOIN forward ", " forward_args)

        string(APPEND body
            "    std::string ${name}(${signature})\n"
            "    {\n"
            "        return recorder.record(\"${name}\", error")
        if(NOT forward_args STREQUAL "")
            string(APPEND body ", ${forward_args}")
        endif()
        string(APPEND body ");\n    }\n\n")
        list(APPEND names "\"${name}\"")
    endforeach()

    list(JOIN names ",\n    " name_list)

    file(WRITE "${output}.tmp"
"// Generated at configure time from
// ${header}
// by cmake/FieldInterfaceMirror.cmake. Do not edit.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace field_interface_mirror {

inline constexpr std::array<std::string_view, ${count}> providerMethods{
    ${name_list}
};

template<typename Recorder, typename CallError>
struct FieldWallet {
    Recorder recorder;

${body}};

} // namespace field_interface_mirror
")
    # Rewrite only on change, so an unchanged header does not force a rebuild.
    # (configure_file COPYONLY keeps CMake 3.16 support.)
    configure_file("${output}.tmp" "${output}" COPYONLY)
    file(REMOVE "${output}.tmp")
endfunction()
