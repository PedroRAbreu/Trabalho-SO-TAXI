

#include "utils.h"

int main(int argc, char *argv[]) {
    int fd, fd_cli, n, res;
    char str[TAM_STR]; // Nome do fifo cli
    RESPOSTA r;
    PEDIDO_CLI p;
    fd_set fds;
    char cmd_buf[TAM_STR];
    int pid_taxi_atribuido;

    if (argc != 2) {
        printf("Exemplo: ./cliente <nome>\n");
        exit(1);
    }


    if (access(SERVER_FIFO, F_OK) != 0) {
        printf("[ERRO] O servidor ainda nao existe\n");
        exit(3);
    }



    p.pid = getpid();
    strcpy(p.nome, argv[1]);
    sprintf(str, CLIENT_FIFO, p.pid);
    mkfifo(str, 0640);


    fd = open(SERVER_FIFO, O_WRONLY);
    fd_cli = open(str, O_RDWR);

    printf("A contactar o servidor...\n");


    strcpy(p.cmd, "LOGIN");
    write(fd, &p, sizeof(PEDIDO_CLI));


    n = read(fd_cli, &r, sizeof(RESPOSTA));

    if (n == sizeof(RESPOSTA)) {
        if (r.flag == 2) {
            printf("[CONTROLADOR] %s\n", r.str);
            close(fd);
            close(fd_cli);
            unlink(str);
            exit(1);
        } else {
            printf("[CONTROLADOR] %s\n", r.str);
        }
    } else {
        printf("[ERRO] Sem resposta do servidor.\n");
        close(fd);
        close(fd_cli);
        unlink(str);
        exit(1);
    }
        printf("Bem-vindo %s! (agendar <hora> <dist> | sair)\n", p.nome);
    do {
        FD_ZERO(&fds);
        FD_SET(0, &fds);
        FD_SET(fd_cli, &fds);

        res = select(fd_cli + 1, &fds, NULL, NULL, NULL);

        if (res > 0) {
            if (FD_ISSET(0, &fds)) {
                scanf("%s", cmd_buf);

                if (strcmp(cmd_buf, "agendar") == 0) {
                    strcpy(p.cmd, "agendar");
                    scanf("%d %d", &p.hora, &p.dist);

                    n = write(fd, &p, sizeof(PEDIDO_CLI ));
                    if (n == sizeof(PEDIDO_CLI )) printf("Pedido enviado.\n");
                } else if (strcmp(cmd_buf, "sair") == 0) {
                    strcpy(p.cmd, "sair");
                } else {
                    printf("Comando invalido.\n");
                }
            }


            if (FD_ISSET(fd_cli, &fds)) {
                n = read(fd_cli, &r, sizeof(RESPOSTA));
                if (n == sizeof(RESPOSTA)) {
                    printf("%s\n", r.str);
                    if (r.flag == 3)
                        printf("Escreva 'entrar'...\n");
                }
            }
        }
    } while (strcmp(p.cmd, "sair") != 0 && strcmp(p.cmd, "terminar") != 0);

    close(fd);
    close(fd_cli);
    unlink(str);
    exit(0);
}