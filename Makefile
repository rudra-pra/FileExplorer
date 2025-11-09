CXX = g++
CXXFLAGS = -std=c++17 -O2 -Wall
SRC = src/main.cpp
OUT = file-explorer

all: $(OUT)

$(OUT): $(SRC)
	$(CXX) $(CXXFLAGS) $(SRC) -o $(OUT)

clean:
	rm -f $(OUT)

.PHONY: all clean

