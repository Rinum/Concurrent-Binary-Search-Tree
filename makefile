#----------------------------------------------------
# makefile
#----------------------------------------------------
CXX = g++
FLAGS = -std=c++11 -O2 -Wall -Wextra -pthread
HEADERS = tree.h tree.cpp ctree.h ctree.cpp locked_tree.h

all: run test
run: main.cpp $(HEADERS)
	$(CXX) $(FLAGS) -o run main.cpp
test: test.cpp $(HEADERS)
	$(CXX) $(FLAGS) -o test test.cpp
check: test
	./test
clean:
	rm -f *.o *~ run test run.exe test.exe

.PHONY: all check clean
