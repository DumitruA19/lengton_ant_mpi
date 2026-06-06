#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mpi.h>

#define WHITE 0
#define BLACK 1

typedef struct {
    int id;
    int row;
    int col;
    int dir;
} Ant;

typedef struct {
    Ant *data;
    int count;
    int cap;
} AntVec;

typedef struct {
    int n;
    long steps;
    int ants;
    int gather_every;
    char output[256];
} Config;

static void vec_init(AntVec *v, int cap) {
    v->count = 0;
    v->cap = cap > 0 ? cap : 4;
    v->data = (Ant *)malloc((size_t)v->cap * sizeof(Ant));
    if (!v->data) {
        fprintf(stderr, "Eroare alocare vector furnici.\n");
        MPI_Abort(MPI_COMM_WORLD, 1);
    }
}

static void vec_clear(AntVec *v) {
    v->count = 0;
}

static void vec_push(AntVec *v, Ant a) {
    if (v->count >= v->cap) {
        v->cap *= 2;
        Ant *tmp = (Ant *)realloc(v->data, (size_t)v->cap * sizeof(Ant));
        if (!tmp) {
            fprintf(stderr, "Eroare realocare vector furnici.\n");
            MPI_Abort(MPI_COMM_WORLD, 1);
        }
        v->data = tmp;
    }
    v->data[v->count++] = a;
}

static void vec_free(AntVec *v) {
    free(v->data);
    v->data = NULL;
    v->count = 0;
    v->cap = 0;
}

static int cmp_ant_id(const void *a, const void *b) {
    const Ant *aa = (const Ant *)a;
    const Ant *bb = (const Ant *)b;
    return aa->id - bb->id;
}

static void default_config(Config *cfg) {
    cfg->n = 500;
    cfg->steps = 10000;
    cfg->ants = 1;
    cfg->gather_every = 0;
    snprintf(cfg->output, sizeof(cfg->output), "results/langton_mpi.ppm");
}

static void parse_args(int argc, char **argv, Config *cfg) {
    default_config(cfg);

    if (argc >= 3 && argv[1][0] != '-') {
        cfg->n = atoi(argv[1]);
        cfg->steps = atol(argv[2]);
        if (argc >= 4) snprintf(cfg->output, sizeof(cfg->output), "%s", argv[3]);
        if (argc >= 5) cfg->ants = atoi(argv[4]);
        if (argc >= 6) cfg->gather_every = atoi(argv[5]);
        return;
    }

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-n") == 0 && i + 1 < argc) cfg->n = atoi(argv[++i]);
        else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc) cfg->steps = atol(argv[++i]);
        else if (strcmp(argv[i], "-ants") == 0 && i + 1 < argc) cfg->ants = atoi(argv[++i]);
        else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) snprintf(cfg->output, sizeof(cfg->output), "%s", argv[++i]);
        else if (strcmp(argv[i], "-gather") == 0 && i + 1 < argc) cfg->gather_every = atoi(argv[++i]);
    }
}

static int rows_for_rank(int rank, int size, int n) {
    int base = n / size;
    int rem = n % size;
    return base + (rank < rem ? 1 : 0);
}

static int start_row_for_rank(int rank, int size, int n) {
    int base = n / size;
    int rem = n % size;
    return rank * base + (rank < rem ? rank : rem);
}

static int owner_of_row(int row, int size, int n) {
    int base = n / size;
    int rem = n % size;

    if (row < (base + 1) * rem) return row / (base + 1);
    return rem + (row - (base + 1) * rem) / base;
}

static void build_counts_displs(int size, int n, int **counts, int **displs) {
    *counts = (int *)malloc((size_t)size * sizeof(int));
    *displs = (int *)malloc((size_t)size * sizeof(int));

    if (!*counts || !*displs) {
        fprintf(stderr, "Eroare alocare counts/displs.\n");
        MPI_Abort(MPI_COMM_WORLD, 1);
    }

    int offset = 0;
    for (int p = 0; p < size; p++) {
        int rows = rows_for_rank(p, size, n);
        (*counts)[p] = rows * n;
        (*displs)[p] = offset;
        offset += (*counts)[p];
    }
}

static void write_ppm(const char *filename, unsigned char *grid, int n) {
    FILE *f = fopen(filename, "w");
    if (!f) {
        perror("Eroare deschidere fisier PPM");
        return;
    }

    fprintf(f, "P3\n%d %d\n255\n", n, n);

    for (int r = 0; r < n; r++) {
        for (int c = 0; c < n; c++) {
            unsigned char cell = grid[r * n + c];
            if (cell == WHITE) fprintf(f, "255 255 255 ");
            else fprintf(f, "0 0 0 ");
        }
        fprintf(f, "\n");
    }

    fclose(f);
}

static void write_ppm_with_ants(const char *filename, unsigned char *grid, int n, Ant *ants, int ant_count) {
    if (!ants || ant_count <= 0) {
        write_ppm(filename, grid, n);
        return;
    }

    unsigned char *ant_mask = (unsigned char *)calloc((size_t)n * (size_t)n, sizeof(unsigned char));
    if (!ant_mask) {
        fprintf(stderr, "Eroare alocare masca furnici.\n");
        return;
    }

    for (int i = 0; i < ant_count; i++) {
        int idx = ants[i].row * n + ants[i].col;
        if (idx >= 0 && idx < n * n) ant_mask[idx] = 1;
    }

    FILE *f = fopen(filename, "w");
    if (!f) {
        perror("Eroare deschidere fisier PPM");
        free(ant_mask);
        return;
    }

    fprintf(f, "P3\n%d %d\n255\n", n, n);

    for (int r = 0; r < n; r++) {
        for (int c = 0; c < n; c++) {
            int idx = r * n + c;
            if (ant_mask[idx]) fprintf(f, "255 0 0 ");
            else if (grid[idx] == WHITE) fprintf(f, "255 255 255 ");
            else fprintf(f, "0 0 0 ");
        }
        fprintf(f, "\n");
    }

    fclose(f);
    free(ant_mask);
}

static void frame_name(char *buffer, size_t size, const char *output, long step) {
    snprintf(buffer, size, "%s_step_%08ld.ppm", output, step);
}

static void exchange_ghost_rows(unsigned char *grid, int local_rows, int n, int rank, int size) {
    if (size == 1) {
        memcpy(&grid[0], &grid[(size_t)local_rows * n], (size_t)n);
        memcpy(&grid[(size_t)(local_rows + 1) * n], &grid[n], (size_t)n);
        return;
    }

    int top = (rank - 1 + size) % size;
    int bottom = (rank + 1) % size;

    MPI_Sendrecv(
        &grid[n], n, MPI_UNSIGNED_CHAR, top, 10,
        &grid[(size_t)(local_rows + 1) * n], n, MPI_UNSIGNED_CHAR, bottom, 10,
        MPI_COMM_WORLD, MPI_STATUS_IGNORE
    );

    MPI_Sendrecv(
        &grid[(size_t)local_rows * n], n, MPI_UNSIGNED_CHAR, bottom, 11,
        &grid[0], n, MPI_UNSIGNED_CHAR, top, 11,
        MPI_COMM_WORLD, MPI_STATUS_IGNORE
    );
}

static int *serialize_ants(AntVec *v) {
    if (v->count == 0) return NULL;

    int *buf = (int *)malloc((size_t)v->count * 4 * sizeof(int));
    if (!buf) {
        fprintf(stderr, "Eroare serializare furnici.\n");
        MPI_Abort(MPI_COMM_WORLD, 1);
    }

    for (int i = 0; i < v->count; i++) {
        buf[4 * i + 0] = v->data[i].id;
        buf[4 * i + 1] = v->data[i].row;
        buf[4 * i + 2] = v->data[i].col;
        buf[4 * i + 3] = v->data[i].dir;
    }

    return buf;
}

static void append_deserialized(AntVec *dst, int *buf, int count) {
    for (int i = 0; i < count; i++) {
        Ant a;
        a.id = buf[4 * i + 0];
        a.row = buf[4 * i + 1];
        a.col = buf[4 * i + 2];
        a.dir = buf[4 * i + 3];
        vec_push(dst, a);
    }
}

static void migrate_ants(
    AntVec *local,
    AntVec *send_up,
    AntVec *send_down,
    int rank,
    int size,
    long long *migration_count
) {
    if (size == 1) {
        return;
    }

    int top = (rank - 1 + size) % size;
    int bottom = (rank + 1) % size;

    int send_up_count = send_up->count;
    int send_down_count = send_down->count;
    int recv_from_bottom_count = 0;
    int recv_from_top_count = 0;

    MPI_Sendrecv(
        &send_up_count, 1, MPI_INT, top, 100,
        &recv_from_bottom_count, 1, MPI_INT, bottom, 100,
        MPI_COMM_WORLD, MPI_STATUS_IGNORE
    );

    MPI_Sendrecv(
        &send_down_count, 1, MPI_INT, bottom, 101,
        &recv_from_top_count, 1, MPI_INT, top, 101,
        MPI_COMM_WORLD, MPI_STATUS_IGNORE
    );

    int *send_up_buf = serialize_ants(send_up);
    int *send_down_buf = serialize_ants(send_down);
    int *recv_from_bottom_buf = NULL;
    int *recv_from_top_buf = NULL;

    if (recv_from_bottom_count > 0) {
        recv_from_bottom_buf = (int *)malloc((size_t)recv_from_bottom_count * 4 * sizeof(int));
    }
    if (recv_from_top_count > 0) {
        recv_from_top_buf = (int *)malloc((size_t)recv_from_top_count * 4 * sizeof(int));
    }

    MPI_Sendrecv(
        send_up_buf, send_up_count * 4, MPI_INT, top, 200,
        recv_from_bottom_buf, recv_from_bottom_count * 4, MPI_INT, bottom, 200,
        MPI_COMM_WORLD, MPI_STATUS_IGNORE
    );

    MPI_Sendrecv(
        send_down_buf, send_down_count * 4, MPI_INT, bottom, 201,
        recv_from_top_buf, recv_from_top_count * 4, MPI_INT, top, 201,
        MPI_COMM_WORLD, MPI_STATUS_IGNORE
    );

    append_deserialized(local, recv_from_bottom_buf, recv_from_bottom_count);
    append_deserialized(local, recv_from_top_buf, recv_from_top_count);

    *migration_count += send_up_count + send_down_count;

    free(send_up_buf);
    free(send_down_buf);
    free(recv_from_bottom_buf);
    free(recv_from_top_buf);
}

static unsigned char *gather_grid(unsigned char *local_grid, int local_rows, int n, int rank, int size) {
    int *counts = NULL;
    int *displs = NULL;
    unsigned char *full_grid = NULL;

    if (rank == 0) {
        build_counts_displs(size, n, &counts, &displs);
        full_grid = (unsigned char *)malloc((size_t)n * (size_t)n * sizeof(unsigned char));
        if (!full_grid) {
            fprintf(stderr, "Eroare alocare full_grid.\n");
            MPI_Abort(MPI_COMM_WORLD, 1);
        }
    }

    MPI_Gatherv(
        &local_grid[n],
        local_rows * n,
        MPI_UNSIGNED_CHAR,
        full_grid,
        counts,
        displs,
        MPI_UNSIGNED_CHAR,
        0,
        MPI_COMM_WORLD
    );

    free(counts);
    free(displs);

    return full_grid;
}

int main(int argc, char **argv) {
    int rank, size;

    MPI_Init(&argc, &argv);
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

    Config cfg;
    parse_args(argc, argv, &cfg);

    if (cfg.n <= 0 || cfg.steps <= 0 || cfg.ants <= 0) {
        if (rank == 0) {
            fprintf(stderr, "Utilizare: %s -n N -t pasi -ants nr_furnici -o fisier.ppm [-gather K]\n", argv[0]);
        }
        MPI_Finalize();
        return 1;
    }

    if (size > cfg.n) {
        if (rank == 0) fprintf(stderr, "Numarul de procese nu poate depasi numarul de randuri.\n");
        MPI_Finalize();
        return 1;
    }

    int n = cfg.n;
    int local_rows = rows_for_rank(rank, size, n);
    int start_row = start_row_for_rank(rank, size, n);
    int end_row = start_row + local_rows;

    unsigned char *local_grid = (unsigned char *)calloc((size_t)(local_rows + 2) * (size_t)n, sizeof(unsigned char));
    if (!local_grid) {
        fprintf(stderr, "Proces %d: eroare alocare local_grid.\n", rank);
        MPI_Abort(MPI_COMM_WORLD, 1);
    }

    unsigned char *initial_grid = NULL;
    int *scatter_counts = NULL;
    int *scatter_displs = NULL;

    if (rank == 0) {
        initial_grid = (unsigned char *)calloc((size_t)n * (size_t)n, sizeof(unsigned char));
        if (!initial_grid) {
            fprintf(stderr, "Proces 0: eroare alocare initial_grid.\n");
            MPI_Abort(MPI_COMM_WORLD, 1);
        }
        build_counts_displs(size, n, &scatter_counts, &scatter_displs);
    }

    MPI_Scatterv(
        initial_grid,
        scatter_counts,
        scatter_displs,
        MPI_UNSIGNED_CHAR,
        &local_grid[n],
        local_rows * n,
        MPI_UNSIGNED_CHAR,
        0,
        MPI_COMM_WORLD
    );

    free(initial_grid);
    free(scatter_counts);
    free(scatter_displs);

    AntVec ants;
    AntVec stay;
    AntVec send_up;
    AntVec send_down;

    vec_init(&ants, cfg.ants);
    vec_init(&stay, cfg.ants);
    vec_init(&send_up, 16);
    vec_init(&send_down, 16);

    for (int i = 0; i < cfg.ants; i++) {
        Ant a;
        a.id = i;
        a.row = (n / 2 + (i * 37) % n) % n;
        a.col = (n / 2 + (i * 53) % n) % n;
        a.dir = i % 4;

        if (owner_of_row(a.row, size, n) == rank) {
            vec_push(&ants, a);
        }
    }

    int drow[4] = {-1, 0, 1, 0};
    int dcol[4] = {0, 1, 0, -1};

    int aux_cap = cfg.ants > 0 ? cfg.ants : 1;
    int *lock = (int *)malloc((size_t)local_rows * (size_t)n * sizeof(int));
    int *touched = (int *)malloc((size_t)aux_cap * sizeof(int));
    int *old_color = (int *)malloc((size_t)aux_cap * sizeof(int));
    int *cell_idx = (int *)malloc((size_t)aux_cap * sizeof(int));

    if (!lock || !touched || !old_color || !cell_idx) {
        fprintf(stderr, "Proces %d: eroare alocare structuri auxiliare.\n", rank);
        MPI_Abort(MPI_COMM_WORLD, 1);
    }

    for (int i = 0; i < local_rows * n; i++) lock[i] = -1;

    long long local_conflicts = 0;
    long long local_migrations = 0;

    MPI_Barrier(MPI_COMM_WORLD);
    double start_time = MPI_Wtime();

    for (long step = 1; step <= cfg.steps; step++) {
        exchange_ghost_rows(local_grid, local_rows, n, rank, size);

        if (ants.count > aux_cap) {
            aux_cap = ants.count * 2;
            touched = (int *)realloc(touched, (size_t)aux_cap * sizeof(int));
            old_color = (int *)realloc(old_color, (size_t)aux_cap * sizeof(int));
            cell_idx = (int *)realloc(cell_idx, (size_t)aux_cap * sizeof(int));
            if (!touched || !old_color || !cell_idx) {
                fprintf(stderr, "Proces %d: eroare realocare auxiliare.\n", rank);
                MPI_Abort(MPI_COMM_WORLD, 1);
            }
        }

        qsort(ants.data, (size_t)ants.count, sizeof(Ant), cmp_ant_id);

        int touched_count = 0;

        for (int i = 0; i < ants.count; i++) {
            int local_r = ants.data[i].row - start_row + 1;
            int idx_local = (local_r - 1) * n + ants.data[i].col;
            int idx_grid = local_r * n + ants.data[i].col;

            cell_idx[i] = idx_local;
            old_color[i] = local_grid[idx_grid];
        }

        vec_clear(&stay);
        vec_clear(&send_up);
        vec_clear(&send_down);

        for (int i = 0; i < ants.count; i++) {
            Ant a = ants.data[i];
            int idx_local = cell_idx[i];
            int local_r = a.row - start_row + 1;
            int idx_grid = local_r * n + a.col;

            if (old_color[i] == WHITE) a.dir = (a.dir + 1) % 4;
            else a.dir = (a.dir + 3) % 4;

            if (lock[idx_local] == -1) {
                lock[idx_local] = a.id;
                touched[touched_count++] = idx_local;
                local_grid[idx_grid] = old_color[i] == WHITE ? BLACK : WHITE;
            } else {
                local_conflicts++;
            }

            a.row = (a.row + drow[a.dir] + n) % n;
            a.col = (a.col + dcol[a.dir] + n) % n;

            if (a.row >= start_row && a.row < end_row) {
                vec_push(&stay, a);
            } else {
                if (a.dir == 0) vec_push(&send_up, a);
                else if (a.dir == 2) vec_push(&send_down, a);
                else vec_push(&stay, a);
            }
        }

        for (int i = 0; i < touched_count; i++) lock[touched[i]] = -1;

        vec_clear(&ants);
        for (int i = 0; i < stay.count; i++) vec_push(&ants, stay.data[i]);

        migrate_ants(&ants, &send_up, &send_down, rank, size, &local_migrations);

        if (cfg.gather_every > 0 && step % cfg.gather_every == 0) {
            unsigned char *full_grid = gather_grid(local_grid, local_rows, n, rank, size);
            if (rank == 0) {
                char name[512];
                frame_name(name, sizeof(name), cfg.output, step);
                /* TODO: colecteaza lista globala de furnici si foloseste write_ppm_with_ants pentru overlay MPI. */
                write_ppm_with_ants(name, full_grid, n, NULL, 0);
                free(full_grid);
            }
        }
    }

    MPI_Barrier(MPI_COMM_WORLD);
    double end_time = MPI_Wtime();

    unsigned char *full_grid = gather_grid(local_grid, local_rows, n, rank, size);

    long long local_black = 0;
    for (int r = 1; r <= local_rows; r++) {
        for (int c = 0; c < n; c++) {
            if (local_grid[(size_t)r * n + c] == BLACK) local_black++;
        }
    }

    long long global_black = 0;
    long long global_conflicts = 0;
    long long global_migrations = 0;
    int local_ant_count = ants.count;
    int global_ant_count = 0;

    MPI_Reduce(&local_black, &global_black, 1, MPI_LONG_LONG, MPI_SUM, 0, MPI_COMM_WORLD);
    MPI_Reduce(&local_conflicts, &global_conflicts, 1, MPI_LONG_LONG, MPI_SUM, 0, MPI_COMM_WORLD);
    MPI_Reduce(&local_migrations, &global_migrations, 1, MPI_LONG_LONG, MPI_SUM, 0, MPI_COMM_WORLD);
    MPI_Reduce(&local_ant_count, &global_ant_count, 1, MPI_INT, MPI_SUM, 0, MPI_COMM_WORLD);

    if (rank == 0) {
        write_ppm_with_ants(cfg.output, full_grid, n, NULL, 0);

        printf("Versiune: MPI completa multi-ant\n");
        printf("Procese=%d\n", size);
        printf("N=%d, pasi=%ld, furnici=%d\n", cfg.n, cfg.steps, cfg.ants);
        printf("Furnici finale=%d\n", global_ant_count);
        printf("Celule negre=%lld\n", global_black);
        printf("Conflicte rezolvate=%lld\n", global_conflicts);
        printf("Migrari intre procese=%lld\n", global_migrations);
        printf("Timp executie=%.6f secunde\n", end_time - start_time);
        printf("Output PPM=%s\n", cfg.output);

        free(full_grid);
    }

    free(local_grid);
    free(lock);
    free(touched);
    free(old_color);
    free(cell_idx);

    vec_free(&ants);
    vec_free(&stay);
    vec_free(&send_up);
    vec_free(&send_down);

    MPI_Finalize();
    return 0;
}
