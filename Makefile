.PHONY: clean demo

# Mac and Linux: make
rogue: rogue.c
	cc rogue.c -o rogue -lncurses

# A quick demo with a new random dungeon every time.
# To play the same dungeon again, give it a seed, like ./rogue -s 2026
demo: rogue
	./rogue

# Windows (ncurses from MSYS2): mingw32-make rogue.exe
# MSYS2's gcc needs its bin folder on the PATH to find its DLL files, so on Windows I add it.
ifeq ($(OS),Windows_NT)
export PATH := C:\msys64\ucrt64\bin;$(PATH)
endif

rogue.exe: rogue.c
	C:/msys64/ucrt64/bin/gcc.exe rogue.c -o rogue.exe -IC:/msys64/ucrt64/include/ncursesw -DNCURSES_STATIC -lncursesw -static

clean:
	-rm -f rogue rogue.exe
