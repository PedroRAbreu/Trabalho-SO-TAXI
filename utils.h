//
// Created by leops on 24/11/2025.
//

#ifndef TRABALHO_SO_TAXI_UTILS_H
#define TRABALHO_SO_TAXI_UTILS_H


#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <ctype.h>
#include <sys/select.h>
#include <pthread.h>
#include <signal.h>

#define MAX_UTILIZADORES 30
#define MAX_VEICULOS 10
#define TAM_STR 100
#define SERVER_FIFO "/tmp/fifo_serv"
#define CLIENT_FIFO "/tmp/fifo_cli_%d"

typedef struct {
    pid_t pid;
    char nome[TAM_STR];
    char cmd[TAM_STR];
    int hora;
    int dist;
    int id_serv;
} PEDIDO_CLI;


typedef struct {
    int tipo;  // 1=Info, 2=Erro, 3=TaxiChegou
    char str[TAM_STR];
    pid_t pid;
    int pid_vec;
} RESPOSTA;


#endif //TRABALHO_SO_TAXI_UTILS_H
