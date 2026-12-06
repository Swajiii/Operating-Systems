/*
 * page_rep.c - compare FIFO, LRU and Second Chance page replacement
 *
 * Build:  gcc -std=gnu99 -o page_rep page_rep.c
 * Run:    ./page_rep RS_len nr_pages nr_frames ext pp trans seed [trace]
 * e.g.    ./page_rep 10000 10000 10 10 20 10 42
 *
 * The reference string is generated with gen_RS() (the provided pseudocode),
 * written to the file RS.txt, read back, and then processed by each algorithm
 * starting from freshly initialised physical memory.
 * Adding the optional last argument "trace" prints memory after every reference.
 */
#include <stdio.h>
#include <stdlib.h>

#define RS_FILE "RS.txt"
#define EMPTY   (-1)

static int RS_len, nr_pages, nr_frames, ext, pp, trans, seed;
static int trace = 0;

static int *m;   /* physical memory: m[f] = page in frame f           */
static int *q;   /* LRU queue: q[0] least recently used ... newest at end */
static int *rb;  /* second chance reference bits, one per frame       */

/* uniform random integer in [lo, hi] */
static int random_integer(int lo, int hi) {
    return lo + rand() % (hi - lo + 1);
}

/* ---------- reference string generation (given pseudocode) ---------- */
static void gen_RS(const char *filename) {
    int loc = 0, count = 0;
    FILE *fp = fopen(filename, "w");
    if (!fp) { perror(filename); exit(1); }
    while (count < RS_len) {
        for (int j = 0; j <= ext * pp - 1; j++) {
            int page = random_integer(0, ext) + loc;
            fprintf(fp, "%d\n", page);
            count++;
            if (count == RS_len) break;
        }
        if (random_integer(0, 99) < trans) {
            loc = random_integer(0, nr_pages - ext - 1);
        } else {
            loc++;
            if (loc + ext == nr_pages) loc = 0;
        }
    }
    fclose(fp);
}

static int *read_RS(const char *filename) {
    int *rs = malloc(sizeof(int) * RS_len);
    FILE *fp = fopen(filename, "r");
    if (!rs || !fp) { perror(filename); exit(1); }
    for (int i = 0; i < RS_len; i++)
        if (fscanf(fp, "%d", &rs[i]) != 1) { fprintf(stderr, "bad %s\n", filename); exit(1); }
    fclose(fp);
    return rs;
}

/* ---------- memory helpers ---------- */
static void init_m(void) {
    for (int f = 0; f < nr_frames; f++) {
        m[f] = EMPTY;
        q[f] = EMPTY;
        rb[f] = 0;
    }
}

/* index of the frame holding page p, or -1 if not resident */
static int resident(int p) {
    for (int f = 0; f < nr_frames; f++)
        if (m[f] == p) return f;
    return -1;
}

static void print_m(void) {
    printf("  M : ");
    for (int f = 0; f < nr_frames; f++) {
        if (m[f] == EMPTY) printf("  . ");
        else printf("%3d ", m[f]);
    }
    printf("\n");
}

static void print_q(void) {
    printf("  Q : ");
    for (int f = 0; f < nr_frames; f++) {
        if (q[f] == EMPTY) printf("  . ");
        else printf("%3d ", q[f]);
    }
    printf("\n");
}

static void print_rb(void) {
    printf("  RB: ");
    for (int f = 0; f < nr_frames; f++) printf("%3d ", rb[f]);
    printf("\n");
}

/* ---------- FIFO ---------- */
static int FIFO_rep1(const int *rs) {
    int faults = 0, next = 0;          /* next = frame holding the oldest page */
    init_m();
    for (int i = 0; i < RS_len; i++) {
        int p = rs[i];
        if (resident(p) < 0) {
            faults++;
            m[next] = p;
            next = (next + 1) % nr_frames;
        }
        if (trace) { printf("ref %d\n", p); print_m(); }
    }
    return faults;
}

/* ---------- LRU (q[] keeps pages in order of use, oldest first) ---------- */
static int LRU_rep1(const int *rs) {
    int faults = 0, used = 0;
    init_m();
    for (int i = 0; i < RS_len; i++) {
        int p = rs[i];
        int f = resident(p);
        if (f >= 0) {
            /* hit: move p to the most recently used end of the queue */
            int pos = 0;
            while (q[pos] != p) pos++;
            for (int k = pos; k < used - 1; k++) q[k] = q[k + 1];
            q[used - 1] = p;
        } else {
            faults++;
            if (used < nr_frames) {
                m[used] = p;
                q[used++] = p;
            } else {
                int victim = q[0];     /* least recently used page */
                int vf = resident(victim);
                m[vf] = p;
                for (int k = 0; k < used - 1; k++) q[k] = q[k + 1];
                q[used - 1] = p;
            }
        }
        if (trace) { printf("ref %d\n", p); print_m(); print_q(); }
    }
    return faults;
}

/* ---------- Second chance (clock) ---------- */
static int SCH_rep1(const int *rs) {
    int faults = 0, hand = 0;
    init_m();
    for (int i = 0; i < RS_len; i++) {
        int p = rs[i];
        int f = resident(p);
        if (f >= 0) {
            rb[f] = 1;                 /* referenced again */
        } else {
            faults++;
            /* a free frame is used first; otherwise advance the hand,
               clearing reference bits, until a page with bit 0 is found */
            while (m[hand] != EMPTY && rb[hand] == 1) {
                rb[hand] = 0;
                hand = (hand + 1) % nr_frames;
            }
            m[hand] = p;
            rb[hand] = 1;
            hand = (hand + 1) % nr_frames;
        }
        if (trace) { printf("ref %d\n", p); print_m(); print_rb(); }
    }
    return faults;
}

int main(int argc, char *argv[]) {
    if (argc != 8 && argc != 9) {
        fprintf(stderr, "Usage: %s RS_len nr_pages nr_frames ext pp trans seed [trace]\n", argv[0]);
        return 1;
    }
    RS_len    = atoi(argv[1]);
    nr_pages  = atoi(argv[2]);
    nr_frames = atoi(argv[3]);
    ext       = atoi(argv[4]);
    pp        = atoi(argv[5]);
    trans     = atoi(argv[6]);
    seed      = atoi(argv[7]);
    trace     = (argc == 9);

    if (RS_len <= 0 || nr_pages <= 0 || nr_frames <= 0 || ext < 0 || pp <= 0 ||
        trans < 0 || trans > 100 || ext >= nr_pages) {
        fprintf(stderr, "Invalid parameters (need ext < nr_pages, 0 <= trans <= 100, others > 0)\n");
        return 1;
    }

    m  = malloc(sizeof(int) * nr_frames);
    q  = malloc(sizeof(int) * nr_frames);
    rb = malloc(sizeof(int) * nr_frames);
    if (!m || !q || !rb) { perror("malloc"); return 1; }

    srand(seed);
    gen_RS(RS_FILE);
    int *rs = read_RS(RS_FILE);

    printf("Parameters: RS_len=%d nr_pages=%d nr_frames=%d ext=%d pp=%d trans=%d seed=%d\n",
           RS_len, nr_pages, nr_frames, ext, pp, trans, seed);
    printf("Number of page faults using FIFO = %d\n", FIFO_rep1(rs));
    printf("Number of page faults using LRU = %d\n", LRU_rep1(rs));
    printf("Number of page faults using 2nd chance = %d\n", SCH_rep1(rs));

    free(rs); free(m); free(q); free(rb);
    return 0;
}