# nfsu-lobby unter Linux ohne CMake (Dockerfile): make -C lobby_server. Statisch gelinkt, damit ins Image nur das
# Programm kommt. STATIC= baut dynamisch.
CXX ?= g++
CXXFLAGS ?= -O2
STATIC ?= -static
CXXFLAGS += -std=c++17 -Wall -Wextra -Werror -I../engine
SRC = main.cpp ../engine/net/lobby.cpp ../engine/net/lobby_protocol.cpp
HDR = ../engine/net/lobby.h ../engine/net/lobby_protocol.h ../engine/net/wire.h

nfsu-lobby: $(SRC) $(HDR)
	$(CXX) $(CXXFLAGS) $(STATIC) -o $@ $(SRC)

clean:
	rm -f nfsu-lobby

.PHONY: clean
