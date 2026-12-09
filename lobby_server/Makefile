# nfsu-lobby unter Linux ohne CMake (Dockerfile): make -C lobby_server. Das Dockerfile gibt
# CXXFLAGS="-Os ..." und LDFLAGS="-static ..." mit; ohne Angaben baut es normal und dynamisch.
CXX ?= g++
CXXFLAGS ?= -O2
override CXXFLAGS += -std=c++17 -Wall -Wextra -Werror -I../engine -I../common/include
SRC = main.cpp ../engine/net/lobby.cpp ../engine/net/lobby_protocol.cpp ../common/src/lobby_server.cpp
HDR = ../engine/net/lobby.h ../engine/net/lobby_protocol.h ../engine/net/wire.h \
      ../common/include/re/lobby.h ../common/include/re/lobby_server.h

nfsu-lobby: $(SRC) $(HDR)
	$(CXX) $(CXXFLAGS) -o $@ $(SRC) $(LDFLAGS)

clean:
	rm -f nfsu-lobby

.PHONY: clean
