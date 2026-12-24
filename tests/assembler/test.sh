
set -e

mkdir -p obj

rm -f obj/minimal.o obj/minimal

basin minimal.s -o obj/minimal.o
gcc obj/minimal.o -o obj/minimal

set +e
./obj/minimal
echo ExitCode: $?
