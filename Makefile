CXX = g++
CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -pedantic

all: kvdb

kvdb: main.cpp
	$(CXX) $(CXXFLAGS) main.cpp -o kvdb

clean:
	rm -f kvdb
