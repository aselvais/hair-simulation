# Hair simulation - macOS build (clang + SDL3 from Homebrew: `brew install sdl3`)
CXX      ?= clang++
SDL_DIR  ?= $(shell brew --prefix sdl3 2>/dev/null || echo /opt/homebrew/opt/sdl3)
CXXFLAGS := -std=c++17 -O3 -ffast-math -Wall -Wextra -DGL_SILENCE_DEPRECATION -I$(SDL_DIR)/include
LDFLAGS  := -L$(SDL_DIR)/lib -lSDL3 -Wl,-rpath,$(SDL_DIR)/lib \
            -framework OpenGL -framework CoreText -framework CoreGraphics -framework CoreFoundation

SRC := $(wildcard src/*.cpp)
OBJ := $(SRC:src/%.cpp=build/%.o)
BIN := hairsim

$(BIN): $(OBJ)
	$(CXX) $(OBJ) -o $@ $(LDFLAGS)

build/%.o: src/%.cpp $(wildcard src/*.h) | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build:
	mkdir -p build

run: $(BIN)
	./$(BIN)

# Web build: the same physics compiled to WebAssembly (needs Emscripten: `brew install emscripten`),
# embedded into web/template.html to give one self-contained page, web/index.html.
build/hair.wasm: web/wasm_api.cpp src/hair_sim.cpp $(wildcard src/*.h) | build
	em++ -std=c++17 -O3 -ffast-math -fno-exceptions -fno-rtti --no-entry \
	    -sSTANDALONE_WASM -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=33554432 \
	    web/wasm_api.cpp src/hair_sim.cpp -o $@

web/index.html: web/template.html build/hair.wasm
	python3 -c "import base64; t=open('web/template.html').read(); w=base64.b64encode(open('build/hair.wasm','rb').read()).decode(); open('web/index.html','w').write(t.replace('@@WASM_BASE64@@', w))"

web: web/index.html

clean:
	rm -rf build $(BIN)

.PHONY: run clean web
