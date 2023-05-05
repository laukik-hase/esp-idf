#!/bin/sh

secure_service_tbl="$1"        # [in] Path to secure_service.tbl generated in build directory
secure_service_num_h="$2"      # [out] Path to secure_service_num.h header file
secure_service_dec_h="$3"      # [out] Path to secure_service_dec.h header file

grep -E "^[0-9A-Fa-fXx]+[[:space:]]" "$secure_service_tbl" | sort -n | (
    printf "/**\n"
    printf "  * This header file is used to generate secure service number macros.\n"
    printf "  *\n"
    printf "  * This is AUTO GENERATED header file, please do not MODIFY!\n"
    printf "  */\n\n"
    printf "#pragma once"
    printf "\n"

    total=0
    while read nr api name nargs ; do
        upper_name=$(echo $name | tr '[:lower:]' '[:upper:]')
        printf "#define SS_%s\t%s\n" \
            "${upper_name}" "${nr}"
        total=$((nr+1))
    done

    printf "\n"
    printf "#define MAX_SECURE_SERVICES\t%s\n" "${total}"
    printf "\n"
) > "$secure_service_num_h"

grep -E "^[0-9A-Fa-fXx]+[[:space:]]" "$secure_service_tbl" | sort -n | (
    printf "/**\n"
    printf "  * This header file is used to provide function declarations\n"
    printf "  * for compiling secure_service_table.c source file. Please do not\n"
    printf "  * use it in application.\n"
    printf "  *\n"
    printf "  * This is AUTO GENERATED header file, please do not MODIFY!\n"
    printf "  */\n\n"
    printf "#pragma once\n"
    printf "#ifdef __cplusplus\n"
    printf "extern \"C\" {\n"
    printf "#endif"
    printf "\n"

    while read nr api name nargs ; do
        printf "void %s(void);\n" \
            "_ss_${name}"
    done

    printf "\n"
    printf "#ifdef __cplusplus\n"
    printf "}\n"
    printf "#endif"
    printf "\n"
) > "$secure_service_dec_h"
