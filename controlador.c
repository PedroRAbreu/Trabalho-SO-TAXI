//
// Created by pedro on 11/17/25.
//

#include "utils.h"

typedef struct {
    int id;
    int ocupado;
    int pipe;       // Pipe de leitura do pai
    pthread_t tid;  // Thread para cada carro
} VEICULO;

typedef struct {
    int id;
    pid_t pid_cli;
    int hora;
    int dist;
    int estado;
} SERVICO;


typedef struct {
    int continua;
    SERVICO *agenda;
    VEICULO *frota;
    int *total_serv;
    int *tempo;
    int *max_frota;
    pthread_mutex_t *ptrinco;
    int id_taxi;
} TDATA;


void *acompanha_veiculo(void *data) {
    TDATA *ptd = (TDATA *) data;
    int id = ptd->id_taxi;
    char buffer[TAM_STR];
    int n;

    while(ptd->continua) {
        n = read(ptd->frota[id].pipe, buffer, sizeof(buffer)-1);
        if (n <= 0)
            break;

        buffer[n] = '\0';
         printf("[TAXI %d] Progresso: %s%%\n", id+1, buffer);
    }


    pthread_mutex_lock(ptd->ptrinco);
    ptd->frota[id].ocupado = 0;
    close(ptd->frota[id].pipe);
    pthread_mutex_unlock(ptd->ptrinco);

    printf("Taxi %d terminou serviço e esta livre.\n", id+1);
    free(ptd);
    pthread_exit(NULL);
}


void lancar_veiculo(TDATA *ptd, int iserv, int itaxi) {
    int pfd[2];
    char s_dist[20], s_fifo[TAM_STR], s_pipe[20];

    if (pipe(pfd) == -1) return;

    if (fork() == 0) {
        close(pfd[0]);
        dup2(pfd[1],STDOUT_FILENO);//redireciona stdout ->pipe
        close(pfd[1]);

        sprintf(s_dist, "%d", ptd->agenda[iserv].dist);
        sprintf(s_fifo, CLIENT_FIFO, ptd->agenda[iserv].pid_cli);


        sprintf(s_pipe, "%d", pfd[1]);


        execl("./veiculo", "veiculo", s_dist, s_fifo, s_pipe, NULL);
        perror("execl");
        exit(1);
    } else {
        close(pfd[1]);
        ptd->frota[itaxi].ocupado = 1;
        ptd->frota[itaxi].pipe = pfd[0]; //leitura do pipe
        ptd->agenda[iserv].estado = 1; // guardar o pid do veiculo

        printf("Taxi %d saiu para servico %d (FD: %d)\n", itaxi+1, ptd->agenda[iserv].id, pfd[0]);


        TDATA *td_mon = malloc(sizeof(TDATA));
        *td_mon = *ptd;
        td_mon->id_taxi = itaxi;


        pthread_create(&ptd->frota[itaxi].tid, NULL, acompanha_veiculo, td_mon);
        pthread_detach(ptd->frota[itaxi].tid);
    }
}


void *gestao_tempo(void *data) {
    TDATA *ptd = (TDATA *) data;
    while (ptd->continua) {
        sleep(1);

        pthread_mutex_lock(ptd->ptrinco);
        (*(ptd->tempo))++;


        for(int i=0; i < *(ptd->total_serv); i++) {
            if (ptd->agenda[i].estado == 0 && ptd->agenda[i].hora <= *(ptd->tempo)) {
                for(int t=0; t < *(ptd->max_frota); t++) {
                    if (!ptd->frota[t].ocupado) {
                        lancar_veiculo(ptd, i, t);
                        break;
                    }
                }
            }
        }
        pthread_mutex_unlock(ptd->ptrinco);
    }
    pthread_exit(NULL);
}

void termina(int s, siginfo_t *si, void *uc) {}


void *recebe_pedidos(void *data) {
    int fd, n, fd_cli;
    char str[TAM_STR];
    PEDIDO_CLI p;
    RESPOSTA r;
    TDATA *ptd = (TDATA *) data;

    struct sigaction act;
    act.sa_flags = SA_SIGINFO;
    act.sa_sigaction = termina;
    sigaction(SIGUSR2, &act, NULL);

    mkfifo(SERVER_FIFO, 0666);
    fd = open(SERVER_FIFO, O_RDWR);

    while (ptd->continua) {
        n = read(fd, &p, sizeof(PEDIDO_CLI));
        if (n == sizeof(PEDIDO_CLI)) {
            pthread_mutex_lock(ptd->ptrinco);

            if (strcmp(p.cmd, "agendar") == 0) {
                int idx = *(ptd->total_serv);
                if (idx < MAX_UTILIZADORES) {
                    ptd->agenda[idx].id = idx + 1;
                    ptd->agenda[idx].pid_cli = p.pid;
                    ptd->agenda[idx].dist = p.dist;
                    ptd->agenda[idx].hora = p.hora;
                    ptd->agenda[idx].estado = 0;
                    (*(ptd->total_serv))++;
                    strcpy(r.str, "Agendado");
                } else {
                    strcpy(r.str, "Cheio");
                }
            } else {
                strcpy(r.str, "Desconhecido");
            }
            pthread_mutex_unlock(ptd->ptrinco);

            sprintf(str, CLIENT_FIFO, p.pid);
            fd_cli = open(str, O_WRONLY);
            if (fd_cli != -1) {
                write(fd_cli, &r, sizeof(RESPOSTA));
                close(fd_cli);
            }
        }
    }
    close(fd); unlink(SERVER_FIFO);
    pthread_exit(NULL);
}


int main() {
    char cmd[40];
    SERVICO agenda[MAX_UTILIZADORES];
    VEICULO frota[MAX_VEICULOS];
    int total=0, tempo=0, max=MAX_VEICULOS;

    TDATA td[2];
    pthread_t tid[2];
    pthread_mutex_t trinco;

    char *env = getenv("NVEICULOS"); // aquestao da variavel de ambiebnte, nao sei se é assim
    if(env) max = atoi(env);

    pthread_mutex_init(&trinco, NULL);
    for(int i=0; i<MAX_VEICULOS; i++) frota[i].ocupado=0;

    printf("INICIO CONTROLADOR (listar, terminar)...\n");


    td[0].continua=1;
    td[0].agenda=agenda;
    td[0].frota=frota;
    td[0].total_serv=&total;
    td[0].tempo=&tempo;
    td[0].max_frota=&max;
    td[0].ptrinco=&trinco;
    pthread_create(&tid[0], NULL, gestao_tempo, &td[0]);


    td[1] = td[0];
    pthread_create(&tid[1], NULL, recebe_pedidos, &td[1]);

    do {
        printf("CMD> ");
        scanf("%s", cmd);

        pthread_mutex_lock(&trinco);
        if (strcmp(cmd, "listar") == 0) {
            for(int i=0; i<total; i++)
                printf("ID %d | Estado %d\n", agenda[i].id, agenda[i].estado);
        } else if (strcmp(cmd, "hora") == 0) {
            printf("Tempo: %d\n", tempo);
        } else if (strcmp(cmd, "frota") == 0) {
            for(int i=0; i<max; i++)
                printf("Taxi %d: %s\n", i+1, frota[i].ocupado ? "OCUPADO" : "LIVRE");
        }
        pthread_mutex_unlock(&trinco);

    } while (strcmp(cmd, "sair") != 0 && strcmp(cmd, "terminar") != 0);

    td[0].continua=0; td[1].continua=0;
    pthread_kill(tid[0], SIGUSR2);
    pthread_kill(tid[1], SIGUSR2);

    pthread_join(tid[0], NULL);
    pthread_join(tid[1], NULL);

    for(int i=0; i<max; i++)
        if(frota[i].ocupado) kill(frota[i].pipe, SIGKILL);

    printf("FIM!\n");
    unlink(SERVER_FIFO);
    pthread_mutex_destroy(&trinco);
    return 0;
}