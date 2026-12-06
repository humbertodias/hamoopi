# Console SDKs compile these sources alongside the generated ROM catalog data.
ROM_SOURCES = "$(REPO)"/src/core/combat/*.c "$(REPO)"/src/presentation/*.c "$(REPO)"/platforms/rom/roster.c
ROM_INCLUDES = -I"$(REPO)/src" -I"$(REPO)/src/core/combat" -I"$(REPO)/src/presentation" -I"$(REPO)/platforms/rom"
