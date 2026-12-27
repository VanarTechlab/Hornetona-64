# Hornetona 64. Hace falta libdragon (rama preview, commit 39d0d6096130836a65710da6730290701d060272) compilado con
# herramientas/libdragon.patch, y N64_INST apuntando a su carpeta. Los pasos completos estan en COMPILAR.md.
#   make                    -> hornetona64.z64
#   make PRUEBA=0|1|2       -> la misma ROM con piloto automatico en esa pista (DOS=1: a dos jugadores), para probar en un emulador
all: hornetona64.z64
include $(N64_INST)/include/n64.mk
BUILD_DIR = build$(if $(PRUEBA),_prueba$(PRUEBA)$(DOS))
H = hornet/src
# Los archivos de src/game sustituyen a los del mismo nombre de Hornet.
PROPIOS = $(wildcard src/game/*.cpp)
SRC = $(filter-out $(addprefix %/,$(notdir $(PROPIOS))),$(wildcard $(H)/game/*.cpp)) $(PROPIOS) $(H)/cd/iso9660.cpp \
      $(wildcard src/sat/*.cpp src/snd/*.cpp) src/gen/unported.cpp $(addprefix src/,main.cpp boot.cpp video.cpp campo.cpp guarda.cpp vibra.cpp letreros.cpp) \
      $(if $(PRUEBA),src/prueba.cpp $(H)/app/autodrive.cpp)
OBJ = $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(notdir $(SRC)))
VPATH = $(sort $(dir $(SRC)))
T3D = tiny3d/build/libt3d.a

BASE := $(filter-out -Werror -Wall -std=%,$(N64_CXXFLAGS)) -std=gnu++20 -U__INT32_TYPE__ -U__UINT32_TYPE__ -D__INT32_TYPE__=int "-D__UINT32_TYPE__=unsigned int" \
        -w -Isrc -Isrc/inc -Isrc/gen -I$(H) -Itiny3d/src $(if $(PRUEBA),-DPRUEBA=$(PRUEBA) -DPDOS=$(or $(DOS),0))
# Sin tablas de excepciones: son unos 90 KB de RAM.
SINEXC = -fno-math-errno -fno-exceptions -fno-unwind-tables -fno-asynchronous-unwind-tables
$(BUILD_DIR)/main.o $(BUILD_DIR)/lite.o $(BUILD_DIR)/boot.o: SINEXC =
# El codigo del juego se compila compacto (ahorra RAM), salvo lo que trabaja en cada imagen de carrera.
OPT = -O2
RAPIDO = $(addprefix $(BUILD_DIR)/,$(addsuffix .o,code_06005 code_06006 code_06007 code_0600b code_0600d code_06026 code_06027 code_0602a code_0602c code_06030 code_06031 code_06032 code_06034 code_06035))
$(filter-out $(RAPIDO),$(filter $(BUILD_DIR)/code_%.o $(BUILD_DIR)/unported.o,$(OBJ))): OPT = -Os
N64_CXXFLAGS = $(BASE) $(OPT) $(SINEXC)

hornetona64.z64: N64_ROM_TITLE = "Hornetona 64"
hornetona64.z64: N64_ROM_SAVETYPE = sram256k
hornetona64.z64: $(BUILD_DIR)/datos.dfs
N64_LDFLAGS := $(T3D) $(N64_LDFLAGS)
hornetona64.elf $(BUILD_DIR)/hornetona64.elf: $(OBJ) | $(T3D)
$(BUILD_DIR)/datos.dfs: $(wildcard datos/*) datos/disco.bin datos/toc.bin datos/music.bin
	@mkdir -p $(BUILD_DIR); $(N64_MKDFS) $@ datos >/dev/null
datos/disco.bin datos/toc.bin datos/music.bin:
	@echo "Faltan los datos del disco. En instalador/: go run . datos \"tu disco.chd\" ../datos"; exit 1
$(T3D): ; $(MAKE) -C tiny3d build/libt3d.a
$(BUILD_DIR)/%.o: %.cpp ; @mkdir -p $(BUILD_DIR); $(N64_CXX) -c $(N64_CXXFLAGS) -o $@ $<
clean: ; rm -rf build build_prueba* tiny3d/build hornetona64.z64 hornetona64.elf*
.PHONY: all clean
-include $(wildcard $(BUILD_DIR)/*.d)
