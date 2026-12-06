/*
 * Banker's algorithm with threads.
 * Build:  gcc -Wall -pthread -o banker banker.c
 * Run:    ./banker 10 5 7 8        (needs sample_in_bankers.txt in the same folder)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

#define MAX_N 50
#define MAX_M 20
#define INPUT_FILE "sample_in_bankers.txt"

static int n = 0;                       /* number of customers */
static int m = 0;                       /* number of resource types */
static int available[MAX_M];
static int maximum[MAX_N][MAX_M];
static int allocation[MAX_N][MAX_M];
static int need[MAX_N][MAX_M];

/* thread coordination for Run */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t turn_cv = PTHREAD_COND_INITIALIZER;
static int seq[MAX_N];
static int turn = 0;

static void print_vec(const int *v) {
    for (int j = 0; j < m; j++) printf(j ? " %d" : "%d", v[j]);
    printf("\n");
}

static void print_matrix(int a[MAX_N][MAX_M]) {
    for (int i = 0; i < n; i++) print_vec(a[i]);
}

/* Safety algorithm. Fills order[] (if not NULL) and returns 1 if safe. */
static int is_safe(int *order) {
    int work[MAX_M], finish[MAX_N] = {0};
    int count = 0;
    memcpy(work, available, sizeof(int) * m);

    int progress = 1;
    while (count < n && progress) {
        progress = 0;
        for (int i = 0; i < n; i++) {
            if (finish[i]) continue;
            int ok = 1;
            for (int j = 0; j < m; j++)
                if (need[i][j] > work[j]) { ok = 0; break; }
            if (!ok) continue;
            for (int j = 0; j < m; j++) work[j] += allocation[i][j];
            finish[i] = 1;
            if (order) order[count] = i;
            count++;
            progress = 1;
        }
    }
    return count == n;
}

static int request_resources(int c, const int *req) {
    for (int j = 0; j < m; j++) {
        if (req[j] > need[c][j]) {
            printf("Request exceeds the maximum claim of customer %d\n", c);
            return 0;
        }
    }
    for (int j = 0; j < m; j++) {
        if (req[j] > available[j]) {
            printf("Not enough resources available, request is denied\n");
            return 0;
        }
    }
    /* pretend to allocate */
    for (int j = 0; j < m; j++) {
        available[j] -= req[j];
        allocation[c][j] += req[j];
        need[c][j] -= req[j];
    }
    if (is_safe(NULL)) {
        printf("State is safe, and request is satisfied\n");
        return 1;
    }
    /* roll back */
    for (int j = 0; j < m; j++) {
        available[j] += req[j];
        allocation[c][j] -= req[j];
        need[c][j] += req[j];
    }
    printf("State is not safe, request is denied\n");
    return 0;
}

static int release_resources(int c, const int *rel) {
    for (int j = 0; j < m; j++) {
        if (rel[j] > allocation[c][j]) {
            printf("Customer %d cannot release more than it holds\n", c);
            return 0;
        }
    }
    for (int j = 0; j < m; j++) {
        available[j] += rel[j];
        allocation[c][j] -= rel[j];
        need[c][j] += rel[j];
    }
    printf("The resources have been released successfully\n");
    return 1;
}

static void print_status(void) {
    printf("Available Resources:\n");
    print_vec(available);
    printf("Maximum Resources:\n");
    print_matrix(maximum);
    printf("Allocated Resources:\n");
    print_matrix(allocation);
    printf("Need Resources:\n");
    print_matrix(need);
}

/* Every customer thread runs this same function. */
static void *customer(void *arg) {
    int pos = (int)(long)arg;
    int c = seq[pos];

    pthread_mutex_lock(&lock);
    while (turn != pos) pthread_cond_wait(&turn_cv, &lock);

    printf("--> Customer/Thread %d\n", c);
    printf("    Allocated resources:  "); print_vec(allocation[c]);
    printf("    Needed: ");              print_vec(need[c]);
    printf("    Available:  ");          print_vec(available);

    /* request the rest of what the customer needs (safe by construction) */
    for (int j = 0; j < m; j++) {
        available[j] -= need[c][j];
        allocation[c][j] += need[c][j];
        need[c][j] = 0;
    }
    printf("    Thread has started\n");
    printf("    Thread has finished\n");
    printf("    Thread is releasing resources\n");
    for (int j = 0; j < m; j++) {
        available[j] += allocation[c][j];
        need[c][j] = maximum[c][j];
        allocation[c][j] = 0;
    }
    printf("    New Available:  "); print_vec(available);

    turn++;
    pthread_cond_broadcast(&turn_cv);
    pthread_mutex_unlock(&lock);
    return NULL;
}

static void run_threads(void) {
    if (!is_safe(seq)) {
        printf("System is not in a safe state, cannot run\n");
        return;
    }
    printf("Safe Sequence is: ");
    for (int i = 0; i < n; i++) printf(i ? " %d" : "%d", seq[i]);
    printf("\n");

    pthread_t tid[MAX_N];
    turn = 0;
    for (int i = 0; i < n; i++)
        pthread_create(&tid[i], NULL, customer, (void *)(long)i);
    for (int i = 0; i < n; i++)
        pthread_join(tid[i], NULL);
}

/* Reads up to m ints from the remaining tokens. Returns 1 if exactly m were read. */
static int read_ints(int *out) {
    for (int j = 0; j < m; j++) {
        char *tok = strtok(NULL, " \t\n");
        char *end;
        if (!tok) return 0;
        long v = strtol(tok, &end, 10);
        if (*end != '\0' || v < 0) return 0;
        out[j] = (int)v;
    }
    return strtok(NULL, " \t\n") == NULL;   /* no extra values */
}

static int load_maximum(void) {
    /* try the expected name first, then the other spellings */
    const char *names[] = { INPUT_FILE, "sample_in_banker.txt", "sample_in_banker" };
    FILE *f = NULL;
    for (int k = 0; k < 3 && !f; k++) f = fopen(names[k], "r");
    if (!f) {
        printf("Cannot open %s (also tried sample_in_banker.txt and sample_in_banker)\n", INPUT_FILE);
        return 0;
    }
    char line[512];
    while (fgets(line, sizeof line, f) && n < MAX_N) {
        char *p = line;
        int j = 0, v, used;
        for (char *q = line; *q; q++)         /* accept "6,4,7,3" as well as "6 4 7 3" */
            if (*q == ',') *q = ' ';
        while (j < m && sscanf(p, "%d%n", &v, &used) == 1) {
            maximum[n][j++] = v;
            p += used;
        }
        if (j == 0) continue;                 /* blank line */
        if (j != m) {
            printf("Line %d of %s does not have %d values\n", n + 1, INPUT_FILE, m);
            fclose(f);
            return 0;
        }
        n++;
    }
    fclose(f);
    return n > 0;
}

int main(int argc, char *argv[]) {
    if (argc < 2 || argc - 1 > MAX_M) {
        printf("Usage: %s <resource 1> <resource 2> ... \n", argv[0]);
        return 1;
    }
    m = argc - 1;
    for (int j = 0; j < m; j++) {
        char *end;
        long v = strtol(argv[j + 1], &end, 10);
        if (*end != '\0' || v < 0) {
            printf("Invalid resource amount: %s\n", argv[j + 1]);
            return 1;
        }
        available[j] = (int)v;
    }
    if (!load_maximum()) return 1;

    for (int i = 0; i < n; i++)
        for (int j = 0; j < m; j++) {
            allocation[i][j] = 0;
            need[i][j] = maximum[i][j];
        }

    printf("Number of Customers: %d\n", n);
    printf("Currently Available resources: "); print_vec(available);
    printf("Maximum resources from file:\n");
    print_matrix(maximum);

    char line[256];
    for (;;) {
        printf("Enter Command: ");
        fflush(stdout);
        if (!fgets(line, sizeof line, stdin)) break;

        char *cmd = strtok(line, " \t\n");
        if (!cmd) continue;

        if (strcmp(cmd, "Exit") == 0) {
            break;
        } else if (strcmp(cmd, "Status") == 0) {
            print_status();
        } else if (strcmp(cmd, "Run") == 0) {
            run_threads();
        } else if (strcmp(cmd, "RQ") == 0 || strcmp(cmd, "RL") == 0) {
            int is_rq = (cmd[1] == 'Q');
            char *tok = strtok(NULL, " \t\n");
            char *end;
            int vals[MAX_M];
            long c = tok ? strtol(tok, &end, 10) : -1;
            if (!tok || *end != '\0' || c < 0 || c >= n || !read_ints(vals)) {
                printf("Invalid input, use: %s <customer 0-%d> and %d resource amounts\n",
                       cmd, n - 1, m);
                continue;
            }
            if (is_rq) request_resources((int)c, vals);
            else       release_resources((int)c, vals);
        } else {
            printf("Invalid input, use one of RQ, RL, Status, Run, Exit\n");
        }
    }
    return 0;
}