#!/bin/sh

secure_service_tbl="$1"    # Path to secure_service.tbl file

secure_service_wrap_list=$(grep -E "^[0-9A-Fa-fXx]+[[:space:]]" "$secure_service_tbl" | sort -n | (
	while read nr api name nargs ; do
        if [ "$api" = "IDF" ];
        then
            list="${list} -Wl,--wrap=${name} "
        fi
	done
    printf "%s" "${list}"
    ))

printf "%s" "${secure_service_wrap_list}"
