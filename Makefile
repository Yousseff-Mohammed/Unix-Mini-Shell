# Compiler and options
CXX      := g++
CXXFLAGS := -std=c++11 -Wall -g

# Project files
APP   := myshell
SRCS  := command.cpp tokenizer.cpp
OBJS  := $(SRCS:.cpp=.o)

# Default rule: build the executable
$(APP): $(OBJS)
	@echo "Linking $(APP)..."
	$(CXX) $(CXXFLAGS) -o $@ $^

# Compile .cpp files into .o files
%.o: %.cpp
	@echo "Compiling $<..."
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Remove compiled files and logs
clean:
	@echo "Cleaning up..."
	rm -f $(OBJS) $(APP) *.o log.txt

# Run the program
run: $(APP)
	./$(APP)

.PHONY: all clean run
all: $(APP)
