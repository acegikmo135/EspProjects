#!/bin/bash
# Build the host-side screenshot simulator (real UI sources + stubbed hardware).  Usage: tools/sim_build.sh
set -e
R="$(cd "$(dirname "$0")/.." && pwd)"; O=/tmp/espsim; mkdir -p $O
CORE=~/.platformio/packages/framework-arduinoespressif32/cores/esp32
INC="-I$R/sim -I$R/src -I$R/include -I$R/lib/lua/src -I$CORE -I$R/.pio/libdeps/esp32s3_n16r8/ArduinoJson/src"
CXXF="-std=gnu++11 -O1 -w -DLUA_32BITS=1 -DLUA_USE_POSIX -DARDUINOJSON_ENABLE_STD_STRING=0 -DARDUINOJSON_ENABLE_ARDUINO_STRING=1 -DARDUINOJSON_ENABLE_ARDUINO_STREAM=0 -DARDUINOJSON_ENABLE_ARDUINO_PRINT=0 $INC"
SRC="apps_browser icon_data glide dict_data appstore gfx gfx_icons font_data ui ui_dialogs apps_home apps_settings apps_files apps_store apps_util apps_games luaapp settings"
OBJS=""
for f in $SRC; do
  if [ ! -f $O/$f.o ] || [ $R/src/$f.cpp -nt $O/$f.o ] || [ -n "$(find $R/src -name '*.h' -newer $O/$f.o | head -1)" ]; then g++ $CXXF -c $R/src/$f.cpp -o $O/$f.o & fi
  OBJS="$OBJS $O/$f.o"
done
mkdir -p $O/core; cp $CORE/WString.cpp $CORE/WString.h $O/core/
for f in $R/sim/stubs.cpp $R/sim/sim_main.cpp $O/core/WString.cpp; do
  b=$(basename $f .cpp); g++ $CXXF -c $f -o $O/$b.o & OBJS="$OBJS $O/$b.o"
done
if [ ! -f $O/lua.a ]; then for c in $R/lib/lua/src/*.c; do gcc -O1 -w -DLUA_32BITS=1 -DLUA_USE_POSIX -I$R/lib/lua/src -c $c -o $O/lua_$(basename $c .c).o & done; wait; ar rcs $O/lua.a $O/lua_*.o; fi
wait
g++ -o $O/sim $OBJS $O/lua.a -lm
echo built $O/sim
