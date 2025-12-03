TARGET = sched_demo_314512057
SRC = sched_demo_314512057.c

CC = riscv64-linux-gnu-gcc

LDFLAGS = -lpthread -lrt -static
CFLAGS = -D_GNU_SOURCE

.PHONT: all clean

all: $(TARGET)

$(TARGET): $(SRC)
        $(CC) $(SRC) -o $@ $(CFLAGS) $(LDFLAGS)

clean:
        rm -f $(TARGET) *.O