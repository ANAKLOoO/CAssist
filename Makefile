
CC = gcc

TARGET = build/CAssist

SRC = \
    src/main.c \
    src/core/common.c \
    src/ui/theme.c \
    src/ui/tab_telescope.c \
    src/ui/tab_camera.c \
    src/ui/tab_collimation.c \
    src/algos/star_select_finder.c

OBJ = $(SRC:src/%.c=build/obj/%.o)

PKG = gtk+-3.0 gdk-pixbuf-2.0

CFLAGS = -Wall -Wextra -O2 \
	$(shell pkg-config --cflags $(PKG))

LDFLAGS = $(shell pkg-config --libs $(PKG)) -lm

.PHONY: all clean run

all: $(TARGET)

$(TARGET): $(OBJ)
	@mkdir -p $(dir $@)
	$(CC) $(OBJ) -o $@ $(LDFLAGS)
	@echo "Compilation terminée : $(TARGET)"

build/obj/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

run: all
	./$(TARGET)

clean:
	rm -rf build/obj build/CAssist
