//
// Created by pedro on 11/17/25.
//

#include "utils.h"

int andamento = 1;
void stop(int s) { andamento = 0; } // caso receba o SIGUSR1

int main(int argc, char *argv[]) {
    if (argc != 3) return 1;

    int dist = atoi(argv[1]);
    char fifo[TAM_STR];
    strcpy(fifo, argv[2]);

    signal(SIGUSR1, stop);
    signal(SIGINT, SIG_IGN);


    int fd = open(fifo, O_WRONLY);
    RESPOSTA r;
    r.flag = 3;
    strcpy(r.str, "TAXI CHEGOU!");
    write(fd, &r, sizeof(RESPOSTA));
    close(fd);


    int p = 0;
    while(p < 100 && andamento) {
        sleep(1);
        p += (100/dist);
        printf("%d", p);
        fflush(stdout);
    }


    fd = open(fifo, O_WRONLY);
    r.flag = 1;
    if (andamento == 1) {
        strcpy(r.str, "Viagem Concluida");
    } else {
        strcpy(r.str, "Cancelado");
    }
    write(fd, &r, sizeof(RESPOSTA));
    close(fd);

    return 0;
}