#!/bin/bash

mkdir -p results

CSV="results/benchmark_full.csv"
echo "implementare,N,pasi,furnici,procese,timp_secunde,celule_negre,conflicte,migrari,speedup,eficienta_procente" > "$CSV"

run_seq() {
    N=$1
    T=$2
    A=$3

    echo "Rulez secvential: N=$N, T=$T, ants=$A"
    OUT=$(./langton_seq -n "$N" -t "$T" -ants "$A" -o results/tmp_seq_full.ppm)

    TIME=$(echo "$OUT" | grep "Timp executie" | sed 's/.*=//; s/ secunde//')
    BLACK=$(echo "$OUT" | grep "Celule negre" | sed 's/.*=//')
    CONFLICTS=$(echo "$OUT" | grep "Conflicte rezolvate" | sed 's/.*=//')

    echo "Secvential,$N,$T,$A,1,$TIME,$BLACK,$CONFLICTS,0,1.0000,100.00" >> "$CSV"
    echo "$TIME"
}

run_mpi() {
    N=$1
    T=$2
    A=$3
    P=$4
    T1=$5

    echo "Rulez MPI: N=$N, T=$T, ants=$A, P=$P"
    OUT=$(mpirun --oversubscribe -np "$P" ./langton_mpi -n "$N" -t "$T" -ants "$A" -o results/tmp_mpi_full.ppm)

    TIME=$(echo "$OUT" | grep "Timp executie" | sed 's/.*=//; s/ secunde//')
    BLACK=$(echo "$OUT" | grep "Celule negre" | sed 's/.*=//')
    CONFLICTS=$(echo "$OUT" | grep "Conflicte rezolvate" | sed 's/.*=//')
    MIGRATIONS=$(echo "$OUT" | grep "Migrari intre procese" | sed 's/.*=//')

    SPEEDUP=$(awk -v t1="$T1" -v tp="$TIME" 'BEGIN { if (tp > 0) printf "%.4f", t1 / tp; else print "0.0000" }')
    EFF=$(awk -v s="$SPEEDUP" -v p="$P" 'BEGIN { printf "%.2f", (s / p) * 100 }')

    echo "MPI,$N,$T,$A,$P,$TIME,$BLACK,$CONFLICTS,$MIGRATIONS,$SPEEDUP,$EFF" >> "$CSV"
}

make clean
make

echo "===== Benchmark 1: N=500, T=100000, ants=100 ====="
T1=$(run_seq 500 100000 100 | tail -n 1)
run_mpi 500 100000 100 1 "$T1"
run_mpi 500 100000 100 2 "$T1"
run_mpi 500 100000 100 4 "$T1"

echo "===== Benchmark 2: N=1000, T=100000, ants=500 ====="
T1=$(run_seq 1000 100000 500 | tail -n 1)
run_mpi 1000 100000 500 1 "$T1"
run_mpi 1000 100000 500 2 "$T1"
run_mpi 1000 100000 500 4 "$T1"

echo "Benchmark complet terminat. Rezultatele sunt in $CSV"
