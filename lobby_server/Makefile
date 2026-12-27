# nfsu-lobby unter Linux ohne CMake (Dockerfile): make -C lobby_server. Das Dockerfile gibt
# CXXFLAGS="-Os ..." und LDFLAGS="-static ..." mit; ohne Angaben baut es normal und dynamisch. Der Lobby-Kern kommt
# aus anvil (ANVIL=<Checkout>, Vorgabe: der vom CMake-Bau geholte Stand).
CXX ?= g++
CXXFLAGS ?= -O2
ANVIL ?= ../.local/build/_deps/anvil-src
override CXXFLAGS += -std=c++17 -Wall -Wextra -Werror -I../engine -I$(ANVIL)/include
SRC = main.cpp ../engine/net/address.cpp ../engine/net/lobby.cpp ../engine/net/lobby_protocol.cpp $(ANVIL)/src/lobby_server.cpp
HDR = ../engine/net/address.h ../engine/net/clean_name.h ../engine/net/lobby.h ../engine/net/lobby_protocol.h ../engine/net/wire.h \
      $(ANVIL)/include/re/lobby.h $(ANVIL)/include/re/lobby_server.h

nfsu-lobby: $(SRC) $(HDR)
	$(CXX) $(CXXFLAGS) -o $@ $(SRC) $(LDFLAGS)

clean:
	rm -f nfsu-lobby

.PHONY: clean
