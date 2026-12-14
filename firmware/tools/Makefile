# Host builds of the firmware's shared code.
# SPDX-License-Identifier: MIT

SANDGEN := ../libraries/sandgen/src
CXX ?= g++

genpts: genpts.cpp $(SANDGEN)/sandgen.cpp $(SANDGEN)/sandgen.h
	$(CXX) -std=c++17 -O2 -Wall -Wextra -I $(SANDGEN) -o $@ genpts.cpp $(SANDGEN)/sandgen.cpp

clean:
	rm -f genpts

.PHONY: clean
