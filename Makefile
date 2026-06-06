.RECIPEPREFIX := >

CC=gcc
MPICC=mpicc
CFLAGS=-O2 -Wall -Wextra -std=c11

SEQ=langton_seq
MPI=langton_mpi

all: $(SEQ) $(MPI)

$(SEQ): src/langton_seq.c
>$(CC) $(CFLAGS) src/langton_seq.c -o $(SEQ)

$(MPI): src/langton_mpi.c
>$(MPICC) $(CFLAGS) src/langton_mpi.c -o $(MPI)

run-seq:
>./$(SEQ) 500 10000 results/seq_500_10000.ppm

run-mpi:
>mpirun -np 4 ./$(MPI) 500 10000 results/mpi_500_10000.ppm

clean:
>rm -f $(SEQ) $(MPI) results/*.ppm
