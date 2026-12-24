# Hair simulation - macOS build (clang + SDL3 from Homebrew: `brew install sdl3`)
CXX      ?= clang++
SDL_DIR  ?= $(shell brew --prefix sdl3 2>/dev/null || echo /opt/homebrew/opt/sdl3)
CXXFLAGS := -std=c++17 -O3 -ffast-math -Wall -Wextra -DGL_SILENCE_DEPRECATION -I$(SDL_DIR)/include
LDFLAGS  := -L$(SDL_DIR)/lib -lSDL3 -Wl,-rpath,$(SDL_DIR)/lib \
            -framework OpenGL -framework CoreText -framework CoreGraphics -framework CoreFoundation

SRC := $(wildcard src/*.cpp)
OBJ := $(SRC:src/%.cpp=build/%.o)
BIN := hairsim

# The fighting game: its own sources plus the hair physics.
GAME     := robotrumble
GAME_OBJ := $(patsubst game/%.cpp,build/game/%.o,$(wildcard game/*.cpp)) build/hair_sim.o

$(BIN): $(OBJ)
	$(CXX) $(OBJ) -o $@ $(LDFLAGS)

build/%.o: src/%.cpp $(wildcard src/*.h) | build/game
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(GAME): $(GAME_OBJ)
	$(CXX) $(GAME_OBJ) -o $@ $(LDFLAGS)

# Rules test: scripted inputs, no window.
test: build/fight_test
	./build/fight_test

build/fight_test: game/tests/fight_test.cpp game/fight.cpp game/skeleton.cpp $(wildcard game/*.h) $(wildcard src/*.h) | build/game
	$(CXX) $(CXXFLAGS) game/tests/fight_test.cpp game/fight.cpp game/skeleton.cpp -o $@

build/game/%.o: game/%.cpp $(wildcard game/*.h) $(wildcard src/*.h) | build/game
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/game:
	mkdir -p build/game

run: $(BIN)
	./$(BIN)

fight: $(GAME)
	./$(GAME)

# Web build: the same physics compiled to WebAssembly (needs Emscripten: `brew install emscripten`),
# embedded into web/template.html to give one self-contained page, web/index.html.
build/hair.wasm: web/wasm_api.cpp src/hair_sim.cpp $(wildcard src/*.h) | build/game
	em++ -std=c++17 -O3 -ffast-math -fno-exceptions -fno-rtti --no-entry \
	    -sSTANDALONE_WASM -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=33554432 \
	    web/wasm_api.cpp src/hair_sim.cpp -o $@

web/index.html: web/template.html build/hair.wasm
	python3 -c "import base64; t=open('web/template.html').read(); w=base64.b64encode(open('build/hair.wasm','rb').read()).decode(); open('web/index.html','w').write(t.replace('@@WASM_BASE64@@', w))"

web: web/index.html

# The game for the browser, twice: with threads, and without for browsers that refuse them.
WEB_GAME_SRC := $(wildcard game/*.cpp) src/hair_sim.cpp
WEB_GAME_DEP := $(WEB_GAME_SRC) $(wildcard game/*.h) $(wildcard src/*.h)
WEB_GAME_OPT := -std=c++17 -O3 -ffast-math -msimd128 --use-port=sdl3 -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 \
    -sFULL_ES3=0 -sINITIAL_MEMORY=256MB -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=1MB -sENVIRONMENT=web,worker \
    -sMODULARIZE=1 -sEXPORT_NAME=RobotRumble -sINVOKE_RUN=0 -sEXIT_RUNTIME=0 -sEXPORTED_RUNTIME_METHODS=callMain \
    -Wno-pthreads-mem-growth

fight/robotrumble.js: $(WEB_GAME_DEP)
	em++ $(WEB_GAME_OPT) -pthread -sDEFAULT_PTHREAD_STACK_SIZE=512KB \
	    '-sPTHREAD_POOL_SIZE=Math.max(2,Math.min(navigator.hardwareConcurrency||4,8))' $(WEB_GAME_SRC) -o $@

fight/robotrumble-single.js: $(WEB_GAME_DEP)
	em++ $(WEB_GAME_OPT) $(WEB_GAME_SRC) -o $@

web-fight: fight/robotrumble.js fight/robotrumble-single.js

clean:
	rm -rf build $(BIN) $(GAME)

.PHONY: run fight web-fight test clean web
