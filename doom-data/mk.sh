# mk.sh OUT FLAGS...: build the PC version (run in the folder that holds doom/ and doom_data.h)
o=$1; shift; mkdir -p ob_$o; CCX=${CCX:-clang}
for f in doom/*.c $H/host.c; do $CCX -m32 -c -g -fno-pie -fno-common -fno-strict-aliasing -std=gnu11 -w -fms-extensions -DDOOM_SIM -include doom/doom_port.h -Idoom -I. "$@" $f -o ob_$o/$(basename $f .c).o || { echo FAILED $f; bad=1; }; done; [ -z "$bad" ] || exit 1
$CCX -m32 -no-pie ${LF} ob_$o/*.o -Wl,-Ttext-segment=0x0C000000 -Wl,-Tdata=${TD:-0x100000} -Wl,--section-start=.room=${ROOM:-0x41F220} -Wl,--section-start=.dchbss=0x374208 -o $o 2>&1 | grep -v warning | head -20
