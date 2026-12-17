.DEFAULT_GOAL := all
LUA_DIR := ../Third_Party/lua
LUA_CONFIG := ../../lua-versions.conf
LUA_SETTINGS := $(OBJ_DIR)/lua-versions.mk

lua-windows:
	@awk 'BEGIN { print "abi,wireshark,battery" } \
		{ sub(/\r$$/, ""); sub(/#.*/, "") } \
		index("," $$3 ",", ",windows,") { \
			gsub(/\./, "", $$1); \
			printf "lua%s,%s,%s\n", $$1, $$4, ($$6 == "-" ? "false" : "true"); \
		}' "$(LUA_CONFIG)"

lua-package:
	@sh ../../scripts/package-wireshark.sh "$(LUA_PLATFORM)"

# Standalone tooling and cleaning do not need the generated Make settings.
ifneq ($(filter-out clean clean-obj lua-windows lua-package,$(or $(MAKECMDGOALS),all)),)
include $(LUA_SETTINGS)

$(LUA_SETTINGS): $(LUA_CONFIG) lua.mk
	@$(MKDIR) $(dir $@)
	@set -e; tmp=$$(mktemp "$@.XXXXXX"); trap 'rm -f "$$tmp"' EXIT; \
		awk '{ sub(/\r$$/, ""); sub(/#.*/, "") } \
			NF == 0 { next } \
			$$1 == "default" { gsub(/\./, "", $$2); print "LUA_ABI ?= " $$2; next } \
			{ \
				abi = $$1; gsub(/\./, "", abi); \
				count = split($$3, platforms, ","); \
				for (i = 1; i <= count; i++) abis[platforms[i]] = abis[platforms[i]] " " abi; \
				if (index("," $$3 ",", ",windows,")) \
					printf "LUA_DLL_%s := %s\nLUA_VERSION_%s := %s\n", abi, $$5, abi, $$1; \
			} \
			END { \
				print "LUA_ABIS_windows :=" abis["windows"]; \
				print "LUA_ABIS_linux :=" abis["linux"]; \
				print "LUA_ABIS_macos :=" abis["macos"]; \
			}' "$<" > "$$tmp"; mv -f "$$tmp" "$@"

IFLAGS_LUA ?= -I"$(LUA_DIR)/lua-$(LUA_ABI)/include"
BINARY_OUT_NAME ?= v2gLib_$(LUA_ABI).$(if $(filter windows,$(LUA_PLATFORM)),dll,so)

# ABI builds share the object directory and must run sequentially.
all-abis: $(LUA_SETTINGS)
	@set -e; for abi in $(LUA_ABIS_$(LUA_PLATFORM)); do \
		$(MAKE) -f $(firstword $(MAKEFILE_LIST)) LUA_ABI=$$abi all; \
	done

# Make cannot detect changes to the Lua include path. Only this object uses it.
$(OBJ_DIR)/$(SRC_DIR)/LuaLibV2G.o: force-lua
force-lua: $(LUA_SETTINGS)
	$(if $(filter $(LUA_ABIS_$(LUA_PLATFORM)),$(LUA_ABI)),,$(error Unsupported Lua ABI $(LUA_ABI) for $(LUA_PLATFORM)))

prepare_dirs:
	$(MKDIR) $(BINARY_DIR_OUT)
endif

.PHONY: lua-windows lua-package all-abis force-lua prepare_dirs
