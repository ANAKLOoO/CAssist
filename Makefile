
CC = gcc

TARGET = build/CAssist

PKG = gtk+-3.0 gdk-pixbuf-2.0

SRC = \
	src/main.c \
	src/core/common.c \
	src/ui/theme.c \
	src/ui/tab_telescope.c \
	src/ui/tab_camera.c \
	src/ui/tab_collimation.c \
	src/algos/star_select_finder.c \
	src/algos/star_select.c \
	src/algos/tribat/star_spikes_detector.c \
	src/algos/tribat/star_spikes_tracer.c

OBJ = $(patsubst src/%.c,build/obj/%.o,$(SRC))

DEP = $(OBJ:.o=.d)

CFLAGS = -Wall -Wextra -O2 \
	-MMD -MP \
	$(shell pkg-config --cflags $(PKG))

LDLIBS = $(shell pkg-config --libs $(PKG)) -lm

.PHONY: all clean run check-deps

all: check-deps $(TARGET)

check-deps:
	@pkg-config --exists $(PKG) || \
	(echo "Erreur : GTK3 ou GdkPixbuf manquant."; exit 1)

$(TARGET): $(OBJ)
	@mkdir -p $(dir $@)
	$(CC) $(OBJ) -o $@ $(LDLIBS)
	@echo "Compilation terminée : $@"

build/obj/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

-include $(DEP)

run: all
	./$(TARGET)

clean:
	rm -rf build
