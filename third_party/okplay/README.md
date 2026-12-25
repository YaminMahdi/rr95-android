`rr_fix.c` and `rr_fix.h` are okplay's Road Rash netcode fixes, unchanged
(https://github.com/Patrick-Working/okplay, `okplay/wsock/games/roadrash`, commit a586d439,
LGPL 2.1 or later, see LICENSE). okplay.dll carries them on Windows; the Android build compiles them
in, with `src/online/okp.h` standing in for okplay's own headers and `RRF_SIM` leaving out the code
that patches the 1996 and Steam/GOG programs.
