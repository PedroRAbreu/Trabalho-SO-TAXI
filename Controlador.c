//
// Created by pedro on 11/17/25.
//

#include "utils.h"

typedef struct {
    int id;
    int ocupado;
    int pipe;       // Pipe de leitura do pai
    pthread_t tid;  // Thread para cada carro
    pid_t pid_veiculo;
    int id_servico_atual;
} VEICULO;

typedef struct {
    int id;
    pid_t pid_cli;
    int hora;
    int dist;
    int estado;
} SERVICO;

typedef struct {
    char nome[TAM_STR];
    pid_t pid;
}UTILIZADOR;

typedef struct {
    int *continua;
    SERVICO *agenda;
    VEICULO *frota;
    UTILIZADOR *users;
    int *total_serv;
    int *tempo;
    int *max_frota;
    int *total_km;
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


void lancar_veiculo(TDATA *ptd, int pedido, int taxi) {
    int pfd[2];
    char str_dist[20], str_fifo[TAM_STR];

    if (pipe(pfd) == -1){
        printf("[ERRO]: Falha ao criar pipe\n");
        return;
    }

    pid_t pid = fork();

    if (pid == -1) {
        printf("[ERRO]: falha no fork\n");
        return;
    }

    if(pid == 0){
        close(pfd[0]);

        if (dup2(pfd[1], STDOUT_FILENO) == -1) {
            printf("[ERRO] Falha no dup2");
            exit(1);
        }

        close(pfd[1]);

        sprintf(str_dist, "%d", ptd->agenda[pedido].dist);
        sprintf(str_fifo, CLIENT_FIFO, ptd->agenda[pedido].pid_cli);


        execl("./veiculo", "veiculo", str_dist, str_fifo, NULL);
        exit(1);
    } else {
        close(pfd[1]);
        ptd->frota[taxi].ocupado = 1;
        ptd->frota[taxi].pipe = pfd[0];
        ptd->frota[taxi].pid_veiculo = pid;
        ptd->agenda[pedido].estado = 1;

        printf("[CONTROLADOR]:Taxi %d (PID %d) saiu para servico %d (FD: %d)\n", taxi+1,pid, ptd->agenda[pedido].id, pfd[0]);


        TDATA *td_mon = malloc(sizeof(TDATA));
        *td_mon = *ptd;
        td_mon->id_taxi = taxi;


        pthread_create(&ptd->frota[taxi].tid, NULL, acompanha_veiculo, td_mon);
        pthread_detach(ptd->frota[taxi].tid);
    }
}


void *gestao_tempo(void *data) {
    TDATA *ptd = (TDATA *) data;
    while ((*ptd->continua)) {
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

    while (*(ptd->continua)) {
        n = read(fd, &p, sizeof(PEDIDO_CLI));
        if (n == sizeof(PEDIDO_CLI)) {

            pthread_mutex_lock(ptd->ptrinco);
//a cena do nome nao poder ser repetido, mas acho ques esta demasiado extenso
            if (strcmp(p.cmd, "LOGIN") == 0) {
                int existe = 0;
                int livre = -1;


                for(int i=0; i<MAX_UTILIZADORES; i++) {
                    if (ptd->users[i].pid != 0) {
                        if (strcmp(ptd->users[i].nome, p.nome) == 0) {
                            existe = 1;
                            break;
                        }
                    } else {
                        if (livre == -1)
                            livre = i;
                    }
                }

                if (existe) {
                    r.flag = 2;
                    strcpy(r.str, "[ERRO]: O nome ja existe no sistema!");
                } else if (livre == -1) {
                    r.flag = 2;
                    strcpy(r.str, "[ERRO]: Limite maximo de utilizadores atingido!");
                } else {

                    ptd->users[livre].pid = p.pid;
                    strcpy(ptd->users[livre].nome, p.nome);
                    r.flag = 1;
                    strcpy(r.str, " Bem-vindo ao Sistema de taxis");
                    printf("[LOGIN] Novo utilizador: %s (PID %d)\n", p.nome, p.pid);
                }
            }

            else if (strcmp(p.cmd, "sair") == 0) {
                for(int i=0; i<MAX_UTILIZADORES; i++) {
                    if (ptd->users[i].pid == p.pid) {
                        ptd->users[i].pid = 0;
                        printf("[LOGOUT] O utilizador: %s, saiu!\n", p.nome);
                        break;
                    }
                }
            }
            else if (strcmp(p.cmd, "agendar") == 0) {
                int idx = *(ptd->total_serv);
                if (idx < MAX_UTILIZADORES) {
                    ptd->agenda[idx].id = idx + 1;
                    ptd->agenda[idx].pid_cli = p.pid;
                    ptd->agenda[idx].dist = p.dist;
                    ptd->agenda[idx].hora = p.hora;
                    ptd->agenda[idx].estado = 0;
                    (*(ptd->total_serv))++;

                    r.flag = 1;
                    strcpy(r.str, "[CONTROLADOR]Agendamento registado.");
                } else {
                    r.flag = 2;
                    strcpy(r.str, "[CONTROLADOR][ERRO]: Lista de servicos cheia.");
                }
            }
            else {
                r.flag = 2;
                strcpy(r.str, "[CONTROLADOR] Comando invalido.");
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
    close(fd);
    unlink(SERVER_FIFO);
    pthread_exit(NULL);
}



void cancelar_servico(TDATA *td, int idServico) {

    int cancelou_algum = 0;

    // 1. Verificar Veículos em Andamento
    for (int i=0; i < *(td->max_frota); i++) {
        if (td->frota[i].ocupado) {
            if (idServico == 0 || td->frota[i].id_servico_atual == idServico) {
                if (td->frota[i].pid_veiculo > 0) {
                    kill(td->frota[i].pid_veiculo, SIGUSR1);
                    printf("[INFO] Servico %d cancelado (Veiculo %d parado).\n",
                           td->frota[i].tid, i+1);
                    cancelou_algum = 1;
                }
            }
        }
    }
    for (int i=0; i < *(td->total_serv); i++) {
        if (td->agenda[i].estado == 0) { // Pendente
            if (idServico == 0 || td->agenda[i].id == idServico) {
                td->agenda[i].estado = 3; // 3 = Cancelado
                printf("[INFO] Agendamento %d cancelado (estava pendente).\n", td->agenda[i].id);
                cancelou_algum = 1;
            }
        }
    }

    if (!cancelou_algum) printf("Nenhum servico encontrado com ID %d.\n", idServico);
}


int main() {
    char cmd[40];
    SERVICO agenda[MAX_UTILIZADORES];
    VEICULO frota[MAX_VEICULOS];
    UTILIZADOR users[MAX_UTILIZADORES];
    int total=0, tempo=0, max=MAX_VEICULOS, continua=1,total_km=0;

    TDATA td[2];
    pthread_t tid[2];
    pthread_mutex_t trinco;

    // Configuração inicial
    char *env = getenv("NVEICULOS");
    if(env) max = atoi(env);
    if(max > MAX_VEICULOS) max = MAX_VEICULOS;

    pthread_mutex_init(&trinco, NULL);

    // 2. INICIALIZAÇÃO LIMPA DA FROTA (Com PID a 0)
    for(int i=0; i<MAX_VEICULOS; i++) {
        frota[i].id = i+1;
        frota[i].ocupado = 0;
        frota[i].pid_veiculo = 0; // Vital para o kill funcionar bem
        frota[i].pipe = 0;
    }
    // Inicialização de users
    for(int i=0; i<MAX_UTILIZADORES; i++) users[i].pid = 0;

    printf("INICIO CONTROLADOR\n");
    printf("[COMANDOS]: listar, utiliz, frota, cancelar <id>,km, hora, terminar\n");

    // 3. PASSAGEM DO ENDEREÇO DA VARIÁVEL 'CONTINUA'
    td[0].users = users;
    td[0].continua = &continua; // <--- O endereço da variável local
    td[0].agenda = agenda;
    td[0].frota = frota;
    td[0].total_serv = &total;
    td[0].total_km = &total_km;
    td[0].tempo = &tempo;
    td[0].max_frota = &max;
    td[0].ptrinco = &trinco;


    pthread_create(&tid[0], NULL, gestao_tempo, &td[0]);
    td[1] = td[0];
    pthread_create(&tid[1], NULL, recebe_pedidos, &td[1]);

    // 5. LOOP PRINCIPAL
    while (continua) {
        printf("CMD> ");
        char buffer[100];

        if (fgets(buffer, 100, stdin) == NULL) {
            continua = 0;
            break;
        }

        buffer[strcspn(buffer, "\n")] = 0; // Limpar o \n
        if (strlen(buffer) == 0) continue; // Ignora se for só Enter
        sscanf(buffer, "%s", cmd);

        //para o cancelar
        int idServico = -1;
        char comando[40];
        int num_args = sscanf(buffer, "%s %d", comando, &idServico);


        pthread_mutex_lock(&trinco);

        if (strcmp(cmd, "listar") == 0) {
            printf("--- Servicos Agendados ---\n");
            for(int i=0; i<total; i++) {
                char *estado_str;
                switch(agenda[i].estado) {
                    case 0: estado_str = "Pendente"; break;
                    case 1: estado_str = "Em Curso"; break;
                    case 2: estado_str = "Concluido"; break;
                    case 3: estado_str = "Cancelado"; break;
                    default: estado_str = "?";
                }
                printf("ID: %d | Cli: %d | Dist: %d | Hora: %d | Est: %s\n",
                       agenda[i].id, agenda[i].pid_cli, agenda[i].dist, agenda[i].hora, estado_str);
            }
        }
        else if (strcmp(cmd, "hora") == 0) {
            printf("Tempo do Sistema: %d\n", tempo);
        }
        else if (strcmp(cmd, "frota") == 0) {
            printf("--- Frota ---\n");
            for(int i=0; i<max; i++) {
                printf("Taxi %d: ", i + 1);
                if (frota[i].ocupado) {
                    printf("OCUPADO (PID: %d)\n", frota[i].pid_veiculo);
                } else {
                    printf("LIVRE\n");
                }
            }
        }
        else if (strcmp(cmd, "km") == 0) {
            printf("Total KMs percorridos pela frota: %d km\n", total_km);
        }
        else if (strcmp(cmd, "utiliz") == 0) {
            printf("--- Utilizadores Online ---\n");
            for(int i=0; i<MAX_UTILIZADORES; i++) {
                if (users[i].pid != 0) {
                    char *status = "Ligado";
                    for(int s=0; s<total; s++) {
                        if (agenda[s].pid_cli == users[i].pid) {
                            if (agenda[s].estado == 0) status = "A espera de carro";
                            if (agenda[s].estado == 1) status = "Em viagem";
                        }
                    }
                    printf("- %s (PID %d) [%s]\n", users[i].nome, users[i].pid, status);
                }
            }
        }
        else if (strcmp(cmd, "cancelar") == 0) {
            if (num_args < 2) printf("[ERRO]:Exemplo: cancelar <id> (0 para todos)\n");
            else cancelar_servico(&td[0], idServico);
        }
        else if (strcmp(cmd, "terminar") == 0) {
            continua = 0;
        }
        else {
            printf("Comando invalido!!\n");
        }

        pthread_mutex_unlock(&trinco);
    }


    printf("\nA encerrar o sistema...\n");

    // Parar threads
    pthread_kill(tid[0], SIGUSR2);
    pthread_kill(tid[1], SIGUSR2);
    pthread_join(tid[0], NULL);
    pthread_join(tid[1], NULL);

    // Parar veículos (CORRIGIDO com PID)
    pthread_mutex_lock(&trinco);
    for(int i=0; i<max; i++) {
        // Verifica se está ocupado E se o PID é válido (>0)
        if(frota[i].ocupado && frota[i].pid_veiculo > 0) {
            printf("[SISTEMA] A parar Taxi %d (PID %d)...\n", i+1, frota[i].pid_veiculo);

            kill(frota[i].pid_veiculo, SIGKILL); // Usa o PID para matar


            if (frota[i].pipe > 0) close(frota[i].pipe);
        }
    }
    pthread_mutex_unlock(&trinco);

    printf("FIM!\n");
    unlink(SERVER_FIFO);
    pthread_mutex_destroy(&trinco);
    return 0;
}