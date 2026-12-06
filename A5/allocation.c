/*
 * allocation.c - contiguous memory allocation (first fit, best fit, worst fit)
 *
 * Build:  gcc -std=gnu99 -o allocation allocation.c
 * Run:    ./allocation 1048576
 *
 * Commands:
 *   RQ <process> <size> <F|B|W>   request memory (first / best / worst fit)
 *   RL <process>                  release a process's memory
 *   C                             compact all holes into one hole
 *   Status                        show allocated partitions and holes
 *   Exit                          quit
 *
 * Approach implemented: all three (F, B, W). Best fit prints its search trace.
 * Memory is kept as one address-ordered list of segments, each either a
 * process partition or a hole. Adjacent holes are merged on release.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define MAX_SEGS 4096
#define NAME_LEN 32

typedef struct {
    long start;
    long len;
    int  is_hole;
    char name[NAME_LEN];
} Seg;

static Seg  segs[MAX_SEGS];
static int  nsegs = 0;
static long total_mem = 0;

static int count_holes(void) {
    int c = 0;
    for (int i = 0; i < nsegs; i++) if (segs[i].is_hole) c++;
    return c;
}

static int find_process(const char *name) {
    for (int i = 0; i < nsegs; i++)
        if (!segs[i].is_hole && strcmp(segs[i].name, name) == 0) return i;
    return -1;
}

static void insert_seg(int pos, Seg s) {
    for (int i = nsegs; i > pos; i--) segs[i] = segs[i - 1];
    segs[pos] = s;
    nsegs++;
}

static void remove_seg(int pos) {
    for (int i = pos; i < nsegs - 1; i++) segs[i] = segs[i + 1];
    nsegs--;
}

/* Carve `size` bytes for `name` out of the hole at segment index `si`. */
static void place(int si, const char *name, long size) {
    if (segs[si].len == size) {
        segs[si].is_hole = 0;
        snprintf(segs[si].name, NAME_LEN, "%s", name);
    } else {
        Seg p;
        p.start = segs[si].start;
        p.len = size;
        p.is_hole = 0;
        snprintf(p.name, NAME_LEN, "%s", name);
        segs[si].start += size;
        segs[si].len -= size;
        insert_seg(si, p);
    }
}

static void request(const char *name, long size, char flag) {
    if (find_process(name) >= 0) {
        printf("Process %s already has memory allocated\n", name);
        return;
    }
    if (nsegs >= MAX_SEGS - 1) {
        printf("Too many memory segments\n");
        return;
    }

    int chosen = -1;
    int hole_idx = 0;
    int nholes = count_holes();

    if (flag == 'F') {
        for (int i = 0; i < nsegs; i++)
            if (segs[i].is_hole && segs[i].len >= size) { chosen = i; break; }
    } else if (flag == 'B') {
        long best_delta = total_mem + 1;
        for (int i = 0; i < nsegs; i++) {
            if (!segs[i].is_hole) continue;
            if (segs[i].len >= size) {
                long delta = segs[i].len - size;
                if (nholes > 1)
                    printf("index = %d delta = %ld best delta = %ld\n",
                           hole_idx, delta, best_delta);
                if (delta < best_delta) { best_delta = delta; chosen = i; }
            }
            hole_idx++;
        }
    } else { /* 'W' */
        long worst = -1;
        for (int i = 0; i < nsegs; i++)
            if (segs[i].is_hole && segs[i].len >= size && segs[i].len > worst) {
                worst = segs[i].len;
                chosen = i;
            }
    }

    if (chosen < 0) {
        printf("No hole of sufficient size\n");
        return;
    }
    place(chosen, name, size);
    printf("Successfully allocated %ld to process %s\n", size, name);
}

static void release(const char *name) {
    int i = find_process(name);
    if (i < 0) {
        printf("No such process %s\n", name);
        return;
    }
    printf("releasing memory for process %s\n", name);
    segs[i].is_hole = 1;
    segs[i].name[0] = '\0';
    /* merge with the hole after, then the hole before */
    if (i + 1 < nsegs && segs[i + 1].is_hole) {
        segs[i].len += segs[i + 1].len;
        remove_seg(i + 1);
    }
    if (i > 0 && segs[i - 1].is_hole) {
        segs[i - 1].len += segs[i].len;
        remove_seg(i);
    }
    printf("Successfully released memory for process %s\n", name);
}

static void compact(void) {
    Seg out[MAX_SEGS];
    int n = 0;
    long addr = 0;
    for (int i = 0; i < nsegs; i++) {
        if (segs[i].is_hole) continue;
        out[n] = segs[i];
        out[n].start = addr;
        addr += out[n].len;
        n++;
    }
    if (addr < total_mem) {
        out[n].start = addr;
        out[n].len = total_mem - addr;
        out[n].is_hole = 1;
        out[n].name[0] = '\0';
        n++;
    }
    memcpy(segs, out, sizeof(Seg) * n);
    nsegs = n;
    printf("Compaction process is successful\n");
}

static void status(void) {
    long alloc = 0, freemem = 0;
    for (int i = 0; i < nsegs; i++) {
        if (segs[i].is_hole) freemem += segs[i].len;
        else alloc += segs[i].len;
    }
    printf("Partitions [Allocated memory = %ld]:\n", alloc);
    for (int i = 0; i < nsegs; i++)
        if (!segs[i].is_hole)
            printf("Address [%ld:%ld] Process %s\n",
                   segs[i].start, segs[i].start + segs[i].len - 1, segs[i].name);
    printf("Holes [Free memory = %ld]:\n", freemem);
    for (int i = 0; i < nsegs; i++)
        if (segs[i].is_hole)
            printf("Address [%ld:%ld] len = %ld\n",
                   segs[i].start, segs[i].start + segs[i].len - 1, segs[i].len);
}

int main(int argc, char *argv[]) {
    if (argc != 2) {
        printf("Usage: %s <memory size in bytes>\n", argv[0]);
        return 1;
    }
    char *end;
    total_mem = strtol(argv[1], &end, 10);
    if (*end != '\0' || total_mem <= 0) {
        printf("Invalid memory size: %s\n", argv[1]);
        return 1;
    }

    segs[0].start = 0;
    segs[0].len = total_mem;
    segs[0].is_hole = 1;
    segs[0].name[0] = '\0';
    nsegs = 1;

    printf("Here, the Best Fit approach has been implemented and the allocated %ld bytes of memory.\n",
           total_mem);

    char line[256];
    for (;;) {
        printf("allocator>");
        fflush(stdout);
        if (!fgets(line, sizeof line, stdin)) break;

        char *cmd = strtok(line, " \t\r\n");
        if (!cmd) continue;

        if (strcasecmp(cmd, "Exit") == 0) {
            break;
        } else if (strcasecmp(cmd, "Status") == 0) {
            status();
        } else if (strcasecmp(cmd, "C") == 0) {
            compact();
        } else if (strcasecmp(cmd, "RL") == 0) {
            char *name = strtok(NULL, " \t\r\n");
            if (!name) { printf("Usage: RL <process>\n"); continue; }
            release(name);
        } else if (strcasecmp(cmd, "RQ") == 0) {
            char *name = strtok(NULL, " \t\r\n");
            char *sz   = strtok(NULL, " \t\r\n");
            char *fl   = strtok(NULL, " \t\r\n");
            char *e;
            long size = sz ? strtol(sz, &e, 10) : 0;
            if (!name || !sz || !fl || *e != '\0' || size <= 0 || strlen(name) >= NAME_LEN ||
                strlen(fl) != 1 || !strchr("FBWfbw", fl[0])) {
                printf("Usage: RQ <process> <size> <F|B|W>\n");
                continue;
            }
            request(name, size, (char)(fl[0] & ~0x20));
        } else {
            printf("Invalid input, use one of RQ, RL, C, Status, Exit\n");
        }
    }
    return 0;
}