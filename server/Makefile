CXX       ?= g++
MINGW_CXX ?= x86_64-w64-mingw32-g++
CXXFLAGS  := -std=c++17 -O2 -Wall -Wextra
SRC       := src/main.cpp
OUT_DIR   ?= ../dist

.PHONY: all linux windows clean

all: linux windows

linux:
	mkdir -p $(OUT_DIR)
	$(CXX) $(CXXFLAGS) $(SRC) -o $(OUT_DIR)/vcpe-server-linux-x86_64

windows:
	mkdir -p $(OUT_DIR)
	$(MINGW_CXX) $(CXXFLAGS) -static -static-libgcc -static-libstdc++ $(SRC) -lws2_32 -o $(OUT_DIR)/vcpe-server-windows-x86_64.exe

clean:
	rm -f $(OUT_DIR)/vcpe-server-linux-x86_64 $(OUT_DIR)/vcpe-server-windows-x86_64.exe
