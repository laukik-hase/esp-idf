#!/bin/sh

in="$1"
out="$2"

emit() {
	_total="$1"
	_nr="$2"
	_entry="$3"
    _nargs="$4"

	#while [ $_total -lt $_nr ]; do
	#	printf "__SECURE_SERVICE(%s, NULL, )\n" "${_total}"
	#	_total=$((_total+1))
	#done
	printf "__SECURE_SERVICE(%s, %s, %s)\n" "${_nr}" "${_entry}" "${_nargs}"
}

dup=$(grep -wo "^[0-9]\+" "$in" | sort | uniq -d)
if [ $dup ]
then
    echo "********************************************************"
    echo "   ERROR: Found duplicate secure service numbers, exiting..."
    echo "********************************************************"
    exit 1
fi

grep -E "^[0-9A-Fa-fXx]+[[:space:]]" "$in" | sort -n | (
	total=0

	while read nr api name nargs ; do
		emit $((total)) $((nr)) $name $nargs
		total=$((nr+1))
	done
) > "$out"
