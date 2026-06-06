#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define WHITE 0
#define BLACK 1

typedef struct {
    int id;
    int row;
    int col;
    int dir; /* 0 sus, 1 dreapta, 2 jos, 3 stanga */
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
        exit(1);
    }
}

static void vec_push(AntVec *v, Ant a) {
    if (v->count >= v->cap) {
        v->cap *= 2;
        Ant *tmp = (Ant *)realloc(v->data, (size_t)v->cap * sizeof(Ant));
        if (!tmp) {
            fprintf(stderr, "Eroare realocare vector furnici.\n");
            exit(1);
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
    snprintf(cfg->output, sizeof(cfg->output), "results/langton_seq.ppm");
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

static void ant_output_name(char *buffer, size_t size, const char *output) {
    const char *ext = strrchr(output, '.');
    size_t base_len = ext ? (size_t)(ext - output) : strlen(output);
    snprintf(buffer, size, "%.*s_ants.ppm", (int)base_len, output);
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

static void ant_frame_name(char *buffer, size_t size, const char *output, long step) {
    const char *ext = strrchr(output, '.');
    size_t base_len = ext ? (size_t)(ext - output) : strlen(output);
    snprintf(buffer, size, "%.*s_ants.ppm_step_%08ld.ppm", (int)base_len, output, step);
}

static double now_seconds(void) {
    return (double)clock() / CLOCKS_PER_SEC;
}

int main(int argc, char **argv) {
    Config cfg;
    parse_args(argc, argv, &cfg);

    if (cfg.n <= 0 || cfg.steps <= 0 || cfg.ants <= 0) {
        fprintf(stderr, "Utilizare: %s -n N -t pasi -ants nr_furnici -o fisier.ppm [-gather K]\n", argv[0]);
        return 1;
    }

    int n = cfg.n;
    unsigned char *grid = (unsigned char *)calloc((size_t)n * (size_t)n, sizeof(unsigned char));
    int *lock = (int *)malloc((size_t)n * (size_t)n * sizeof(int));
    int *touched = (int *)malloc((size_t)cfg.ants * sizeof(int));
    int *old_color = (int *)malloc((size_t)cfg.ants * sizeof(int));
    int *cell_idx = (int *)malloc((size_t)cfg.ants * sizeof(int));

    if (!grid || !lock || !touched || !old_color || !cell_idx) {
        fprintf(stderr, "Eroare alocare memorie.\n");
        return 1;
    }

    for (int i = 0; i < n * n; i++) lock[i] = -1;

    AntVec ants;
    vec_init(&ants, cfg.ants);

    for (int i = 0; i < cfg.ants; i++) {
        Ant a;
        a.id = i;
        a.row = (n / 2 + (i * 37) % n) % n;
        a.col = (n / 2 + (i * 53) % n) % n;
        a.dir = i % 4;
        vec_push(&ants, a);
    }

    int drow[4] = {-1, 0, 1, 0};
    int dcol[4] = {0, 1, 0, -1};

    long long conflicts = 0;
    double start = now_seconds();

    for (long step = 1; step <= cfg.steps; step++) {
        qsort(ants.data, (size_t)ants.count, sizeof(Ant), cmp_ant_id);

        int touched_count = 0;

        for (int i = 0; i < ants.count; i++) {
            int idx = ants.data[i].row * n + ants.data[i].col;
            cell_idx[i] = idx;
            old_color[i] = grid[idx];
        }

        for (int i = 0; i < ants.count; i++) {
            Ant *a = &ants.data[i];
            int idx = cell_idx[i];

            if (old_color[i] == WHITE) a->dir = (a->dir + 1) % 4;
            else a->dir = (a->dir + 3) % 4;

            if (lock[idx] == -1) {
                lock[idx] = a->id;
                touched[touched_count++] = idx;
                grid[idx] = old_color[i] == WHITE ? BLACK : WHITE;
            } else {
                conflicts++;
            }

            a->row = (a->row + drow[a->dir] + n) % n;
            a->col = (a->col + dcol[a->dir] + n) % n;
        }

        for (int i = 0; i < touched_count; i++) lock[touched[i]] = -1;

        if (cfg.gather_every > 0 && step % cfg.gather_every == 0) {
            char name[512];
            char ants_name[1024];
            frame_name(name, sizeof(name), cfg.output, step);
            write_ppm(name, grid, n);
            ant_frame_name(ants_name, sizeof(ants_name), cfg.output, step);
            write_ppm_with_ants(ants_name, grid, n, ants.data, ants.count);
        }
    }

    double end = now_seconds();

    long long black_cells = 0;
    for (int i = 0; i < n * n; i++) {
        if (grid[i] == BLACK) black_cells++;
    }

    write_ppm(cfg.output, grid, n);
    char ants_output[1024];
    ant_output_name(ants_output, sizeof(ants_output), cfg.output);
    write_ppm_with_ants(ants_output, grid, n, ants.data, ants.count);

    printf("Versiune: Secventiala completa multi-ant\n");
    printf("N=%d, pasi=%ld, furnici=%d\n", cfg.n, cfg.steps, cfg.ants);
    printf("Celule negre=%lld\n", black_cells);
    printf("Conflicte rezolvate=%lld\n", conflicts);
    printf("Timp executie=%.6f secunde\n", end - start);
    printf("Output PPM=%s\n", cfg.output);

    vec_free(&ants);
    free(grid);
    free(lock);
    free(touched);
    free(old_color);
    free(cell_idx);

    return 0;
}
