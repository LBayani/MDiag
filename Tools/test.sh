# Проверка на ПК (Linux, gcc): sh Tools/test.sh ПАПКА_SDK ПАПКА_ФРЕЙМВОРКА [куда складывать снимки]
S=$(cd "$1" && pwd); F=$(cd "$2" && pwd); O=${3:-/tmp/mdiag_test}; M=$(cd "$(dirname "$0")/.." && pwd); mkdir -p "$O"; O=$(cd "$O" && pwd); cd "$M/Plugin" || exit 1
for t in test_car test_link; do
  gcc -g -fsanitize=address,undefined -std=gnu99 -Wall -DLV_CONF_INCLUDE_SIMPLE -I"$S/include" -I"$S/include/lvgl" -I. -I../Tools -I"$F/include" $(ls *.c | grep -v -e '^app.c' -e car_qnx) \
    "$F/src/diag/moip.c" ../Tools/$t.c "$S"/lib/linux/*.so.1 -Wl,-rpath,"$S/lib/linux" -lm -o "$O/$t" || exit 1
  ASAN_OPTIONS=detect_leaks=0 "$O/$t" assets "$O" | tail -1
done
