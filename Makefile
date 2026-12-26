# Build de LA CABAÑA para PS2 (ps2sdk).
# Sin Tyra:  make            -> compila con stubs de la capa gfx
# Con Tyra:  make USE_TYRA=1 TYRA_ROOT=/ruta/a/tyra

EE_BIN  = cabana.elf
EE_OBJS = main.o

EE_CXXFLAGS += -O2 -Wall

ifdef USE_TYRA
EE_CXXFLAGS += -DUSE_TYRA
EE_INCS     += -I$(TYRA_ROOT)/include
EE_LDFLAGS  += -L$(TYRA_ROOT)/lib
EE_LIBS     += -ltyra   # agregar las libs que pida el README de Tyra
endif

EE_LIBS += -ldraw -lgraph -ldma -lpacket -lgs -lpad -lmath3d \
           -lkernel -lcdvd -lc -lm

include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.eeglobal
