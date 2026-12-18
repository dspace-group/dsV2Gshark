CC = g++
MKDIR = mkdir -p
RM = rm -rf

LUA_PLATFORM = windows
WIRESHARK_DIR ?= C:/Program Files/Wireshark
LFLAGS_WIRESHARK_DIR ?= -L"$(WIRESHARK_DIR)"
LFLAGS_LUA ?= -l:$(LUA_DLL_$(LUA_ABI))

SRC_DIR = src
OBJ_DIR = obj
include lua.mk

SOURCE = $(wildcard $(SRC_DIR)/*.cpp)
OBJECTS = $(patsubst %.cpp,$(LUA_OBJ_DIR)/%.o,$(SOURCE))
DEPS = $(OBJECTS:.o=.d)

BINARY_DIR_OUT = bin
BINARY_OUT = $(BINARY_DIR_OUT)/$(BINARY_OUT_NAME)

FLAGS_COMMON = -Wall -O3 -MP -MD -fPIC
FLAGS_LIB = -shared -static-libstdc++ -static-libgcc

IFLAGS = $(IFLAGS_LUA) -DZLIB_DLL -I"../Third_Party/zlib/include" -I"../Third_Party/libxml2/include/libxml2" -I"../Third_Party/GnuTLS/include"
LFLAGS = $(LFLAGS_WIRESHARK_DIR) $(LFLAGS_LUA) -lzlib1 -lxml2 -lgnutls-30

# CBV2G
PATH_CBV2G = ../Third_Party/cbv2g
OBJECTS_CBV2G = $(wildcard $(PATH_CBV2G)/$(OBJ_DIR)/*/*.o)
INCLUDES_CBV2G = $(wildcard $(PATH_CBV2G)/*/.)
IFLAGS_CBV2G = $(foreach d, $(INCLUDES_CBV2G), -I"$(d)")

all: $(BINARY_OUT)

# Different Lua ABIs can ship under the same DLL name.
for-wireshark: $(LUA_SETTINGS)
	@set -e; found=no; \
	$(foreach abi,$(LUA_ABIS_windows),\
		dll="$(WIRESHARK_DIR)/$(LUA_DLL_$(abi))"; \
		if test -f "$$dll" && grep -aFq '$$LuaVersion: Lua $(LUA_VERSION_$(abi)).' "$$dll"; then \
			$(MAKE) LUA_ABI=$(abi) all; \
			found=yes; \
		fi;) \
	if test "$$found" = no; then echo "No configured Lua runtime in $(WIRESHARK_DIR)" >&2; exit 1; fi

$(BINARY_OUT): prepare_dirs cbv2g res.o $(OBJECTS)
	$(CC) $(FLAGS_COMMON) $(FLAGS_LIB) $(OBJECTS) $(OBJECTS_CBV2G) -o $(BINARY_OUT) $(IFLAGS) $(LFLAGS) res.o

$(LUA_OBJ_DIR)/%.o: %.cpp makefile lua.mk
	$(MKDIR) $(dir $@)
	$(CC) -c $(FLAGS_COMMON) $< -o $@ $(IFLAGS) $(IFLAGS_CBV2G)

res.o: main.rc
	windres main.rc -o res.o

cbv2g:
	make -C $(PATH_CBV2G) build

clean: clean-obj
	$(RM) $(BINARY_DIR_OUT)
	make -C $(PATH_CBV2G) clean

clean-obj:
	$(RM) $(OBJ_DIR) res.o

.PHONY: $(BINARY_OUT) for-wireshark resource cbv2g clean clean-obj
-include $(DEPS)