#!/bin/bash

mkdir -p results

CSV="results/benchmark.csv"
echo "implementare,N,pasi,procese,timp_secunde,celule_negre,speedup,eficienta_procente" > "$CSV"

run_seq() {
    N=$1
    T=$2

    echo "Rulez secvential: N=$N, T=$T"
    OUT=$(./langton_seq "$N" "$T" results/tmp_seq.ppm)

    TIME=$(echo "$OUT" | grep "Timp executie" | sed 's/.*=//; s/ secunde//')
    BLACK=$(echo "$OUT" | grep "Celule negre" | sed 's/.*=//')

    echo "Secvential,$N,$T,1,$TIME,$BLACK,1.0000,100.00" >> "$CSV"

    echo "$TIME"
}

run_mpi() {
    N=$1
    T=$2
    P=$3
    T1=$4

    echo "Rulez MPI: N=$N, T=$T, P=$P"
    OUT=$(mpirun --oversubscribe -np "$P" ./langton_mpi "$N" "$T" results/tmp_mpi.ppm)

    TIME=$(echo "$OUT" | grep "Timp executie" | sed 's/.*=//; s/ secunde//')
    BLACK=$(echo "$OUT" | grep "Celule negre" | sed 's/.*=//')

    SPEEDUP=$(awk -v t1="$T1" -v tp="$TIME" 'BEGIN { if (tp > 0) printf "%.4f", t1 / tp; else print "0.0000" }')
    EFF=$(awk -v s="$SPEEDUP" -v p="$P" 'BEGIN { printf "%.2f", (s / p) * 100 }')

    echo "MPI,$N,$T,$P,$TIME,$BLACK,$SPEEDUP,$EFF" >> "$CSV"
}

make

echo "===== Benchmark 1: N=500, T=1000000 ====="
T1=$(run_seq 500 1000000 | tail -n 1)
run_mpi 500 1000000 1 "$T1"
run_mpi 500 1000000 2 "$T1"
run_mpi 500 1000000 4 "$T1"

echo "===== Benchmark 2: N=1000, T=1000000 ====="
T1=$(run_seq 1000 1000000 | tail -n 1)
run_mpi 1000 1000000 1 "$T1"
run_mpi 1000 1000000 2 "$T1"
run_mpi 1000 1000000 4 "$T1"

echo "Benchmark terminat. Rezultatele sunt in $CSV"
