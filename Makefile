CXX := g++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -Wpedantic -Iinclude -DUNICODE -D_UNICODE
LDLIBS := -lcomctl32 -ladvapi32 -lws2_32 -lgdiplus -lgdi32 -lcomdlg32 -static-libgcc -static-libstdc++
APP := build/SocialPlatform.exe
TEST := build/SocialPlatformTests.exe
SOURCES := $(wildcard src/*/*.cpp)
OBJECTS := $(patsubst %.cpp,build/obj/%.o,$(SOURCES))

.PHONY: all run test clean
all: $(APP)

$(APP): $(OBJECTS)
	$(CXX) -municode -mwindows $^ -o $@ $(LDLIBS)

build/obj/%.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

run: all
	./$(APP)

ifneq ($(wildcard tests/SocialPlatformTests.cpp),)
test: $(TEST)
	./$(TEST)

$(TEST): $(filter-out build/obj/src/window/main.o,$(OBJECTS)) build/obj/tests/SocialPlatformTests.o
	$(CXX) $^ -o $@ $(LDLIBS)
else
test:
	@echo "Local tests/SocialPlatformTests.cpp is required for make test."
	@exit 1
endif

clean:
	$(RM) -r build/obj $(APP) $(TEST)

-include $(OBJECTS:.o=.d) build/obj/tests/SocialPlatformTests.d
