# Online Voting System - integrated local application
# Usage:  make          build everything
#         make test     build and run the four test programs
#         make demo     run the combined demo
#         make clean

CXX      ?= g++
CC       = gcc
CXXFLAGS ?= -std=c++17 -Wall -Wextra -O2
INCLUDES  = -Isrc -Itests -Ithird_party
LDLIBS   ?= -lsqlite3 -pthread -lws2_32

# No system SQLite? Put sqlite3.c and sqlite3.h (from the official "amalgamation"
# download at sqlite.org) into third_party/ and they are compiled automatically.
ifneq ($(wildcard third_party/sqlite3.c),)
INCLUDES  += -Ithird_party
SQLITE_OBJ = build/sqlite3.o
LDLIBS     = -pthread -lws2_32
endif

BUILD  = build
DB_OBJ = $(BUILD)/database.o $(SQLITE_OBJ)
TESTS  = $(BUILD)/test_database $(BUILD)/test_validator $(BUILD)/test_duplicate $(BUILD)/test_results $(BUILD)/test_password_hasher

all: $(TESTS) $(BUILD)/demo $(BUILD)/voting_server

$(BUILD)/server.o: server.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(BUILD)/voting_server: $(BUILD)/server.o $(BUILD)/password_hasher.o $(BUILD)/vote_validator.o $(BUILD)/duplicate_checker.o $(BUILD)/result_calculator.o $(DB_OBJ)
	$(CXX) $^ -o $@ $(LDLIBS)

server: $(BUILD)/voting_server
	./$(BUILD)/voting_server

$(BUILD):
	cmd /C if not exist "$(BUILD)" mkdir "$(BUILD)"

$(BUILD)/sqlite3.o: third_party/sqlite3.c | $(BUILD)
	$(CC) -O0 -DSQLITE_OMIT_LOAD_EXTENSION -c $< -o $@

$(BUILD)/%.o: src/%.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(BUILD)/%.o: tests/%.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(BUILD)/demo.o: demo.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

# Each test links ONLY the module it tests plus the shared database layer.
# That is what makes the modules isolated.
$(BUILD)/test_database: $(BUILD)/test_database.o $(DB_OBJ)
	$(CXX) $^ -o $@ $(LDLIBS)

$(BUILD)/test_validator: $(BUILD)/test_validator.o $(BUILD)/vote_validator.o $(DB_OBJ)
	$(CXX) $^ -o $@ $(LDLIBS)

$(BUILD)/test_duplicate: $(BUILD)/test_duplicate.o $(BUILD)/duplicate_checker.o $(DB_OBJ)
	$(CXX) $^ -o $@ $(LDLIBS)

$(BUILD)/test_results: $(BUILD)/test_results.o $(BUILD)/result_calculator.o $(DB_OBJ)
	$(CXX) $^ -o $@ $(LDLIBS)

$(BUILD)/test_password_hasher: $(BUILD)/test_password_hasher.o $(BUILD)/password_hasher.o
	$(CXX) $^ -o $@ $(LDLIBS)

$(BUILD)/demo: $(BUILD)/demo.o $(BUILD)/vote_validator.o $(BUILD)/duplicate_checker.o \
               $(BUILD)/result_calculator.o $(DB_OBJ)
	$(CXX) $^ -o $@ $(LDLIBS)

test: $(TESTS)
	./$(BUILD)/test_database
	./$(BUILD)/test_validator
	./$(BUILD)/test_duplicate
	./$(BUILD)/test_results
	./$(BUILD)/test_password_hasher

demo: $(BUILD)/demo
	./$(BUILD)/demo

clean:
	cmd /C if exist "$(BUILD)" rmdir /S /Q "$(BUILD)"

.PHONY: all test demo server clean
