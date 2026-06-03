#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_PROCESSOS 5
#define MAX_NOME 64
#define CICLOS_PADRAO 5
#define CMD_BUF 256

typedef struct {
    int pid;
    char nome[MAX_NOME];
    char estado[32];
    int ciclos_restantes;
    int prioridade;
    int ativo;
} PCB;

static PCB tabela_processos[MAX_PROCESSOS];
static int proximo_pid = 1;
static int indice_rr = 0;
#define RECURSO_IMPRESSORA 0
#define RECURSO_DISCO 1
#define NUM_RECURSOS 2

static const char *nomes_recursos[] = {"impressora", "disco"};
static int locks[NUM_RECURSOS] = {0, 0};

static void init_tabela(void) {
    for (int i = 0; i < MAX_PROCESSOS; i++) {
        tabela_processos[i].pid = -1;
        tabela_processos[i].nome[0] = '\0';
        strcpy(tabela_processos[i].estado, "");
        tabela_processos[i].ciclos_restantes = 0;
        tabela_processos[i].prioridade = 0;
        tabela_processos[i].ativo = 0;
    }
}

static int slot_livre(void) {
    for (int i = 0; i < MAX_PROCESSOS; i++) {
        if (!tabela_processos[i].ativo) {
            return i;
        }
    }
    return -1;
}

static PCB *buscar_por_pid(int pid) {
    for (int i = 0; i < MAX_PROCESSOS; i++) {
        if (tabela_processos[i].ativo && tabela_processos[i].pid == pid) {
            return &tabela_processos[i];
        }
    }
    return NULL;
}

static void remover_processo(int indice) {
    tabela_processos[indice].ativo = 0;
    tabela_processos[indice].pid = -1;
    tabela_processos[indice].nome[0] = '\0';
    strcpy(tabela_processos[indice].estado, "");
    tabela_processos[indice].ciclos_restantes = 0;
}

static void liberar_locks_do_pid(int pid) {
    for (int r = 0; r < NUM_RECURSOS; r++) {
        if (locks[r] == pid) {
            locks[r] = 0;
        }
    }
}

static int eh_pronto(const PCB *p) {
    return strcmp(p->estado, "PRONTO") == 0;
}

static int eh_bloqueado_semaforo(const PCB *p) {
    return strcmp(p->estado, "BLOQUEADO_SEMAFORO") == 0;
}

static int eh_bloqueado_io(const PCB *p);
static int eh_zumbi(const PCB *p);

static int encontrar_proximo_pronto(void) {
    int melhor_prioridade = -1;
    for (int i = 0; i < MAX_PROCESSOS; i++) {
        PCB *p = &tabela_processos[i];
        if (p->ativo && eh_pronto(p) && !eh_bloqueado_semaforo(p) && !eh_bloqueado_io(p)) {
            if (p->prioridade > melhor_prioridade) {
                melhor_prioridade = p->prioridade;
            }
        }
    }

    if (melhor_prioridade < 0) {
        return -1;
    }

    for (int passo = 0; passo < MAX_PROCESSOS; passo++) {
        int i = (indice_rr + passo) % MAX_PROCESSOS;
        PCB *p = &tabela_processos[i];
        if (p->ativo && eh_pronto(p) && !eh_bloqueado_semaforo(p) && !eh_bloqueado_io(p) && p->prioridade == melhor_prioridade) {
            return i;
        }
    }
    return -1;
}

static void desbloquear_esperando(void) {
    for (int i = 0; i < MAX_PROCESSOS; i++) {
        PCB *p = &tabela_processos[i];
        if (p->ativo && eh_bloqueado_semaforo(p)) {
            strcpy(p->estado, "PRONTO");
        }
    }
}

static void cmd_spawn(const char *nome, int prioridade) {
    if (nome == NULL || nome[0] == '\0') {
        printf("Uso: spawn <nome> [prioridade]\n");
        return;
    }

    if (prioridade < 0 || prioridade > 10) {
        printf("Prioridade invalida. Use valor entre 0 e 10\n");
        return;
    }

    int slot = slot_livre();
    if (slot < 0) {
        printf("Erro: Out of Memory (OOM)\n");
        return;
    }

    PCB *p = &tabela_processos[slot];
    p->ativo = 1;
    p->pid = proximo_pid++;
    strncpy(p->nome, nome, MAX_NOME - 1);
    p->nome[MAX_NOME - 1] = '\0';
    strcpy(p->estado, "PRONTO");
    p->ciclos_restantes = CICLOS_PADRAO;
    p->prioridade = prioridade;

    printf("Processo '%s' criado (PID %d, %d ciclos, prioridade %d)\n",
           p->nome, p->pid, p->ciclos_restantes, p->prioridade);
}

static void cmd_ps(void) {
    int count = 0;
    printf("PID\tNOME\t\tPRI\tESTADO\t\t\tCICLOS\n");
    printf("---\t----\t\t---\t------\t\t\t------\n");
    for (int i = 0; i < MAX_PROCESSOS; i++) {
        PCB *p = &tabela_processos[i];
        if (!p->ativo) {
            continue;
        }
        count++;
        printf("%d\t%s\t\t%d\t%s\t%d\n",
               p->pid, p->nome, p->prioridade, p->estado, p->ciclos_restantes);
    }
    if (count == 0) {
        printf("(nenhum processo ativo)\n");
    }
}

static void cmd_kill(int pid) {
    PCB *p = buscar_por_pid(pid);
    if (p == NULL) {
        printf("Erro: processo PID %d nao encontrado\n", pid);
        return;
    }
    liberar_locks_do_pid(pid);
    desbloquear_esperando();
    for (int i = 0; i < MAX_PROCESSOS; i++) {
        if (&tabela_processos[i] == p) {
            printf("Processo PID %d (%s) removido\n", pid, p->nome);
            remover_processo(i);
            return;
        }
    }
}

static void cmd_cpu(void) {
    int slot = encontrar_proximo_pronto();
    if (slot < 0) {
        printf("[CPU] Nenhum processo PRONTO. Tick ocioso.\n");
        return;
    }

    PCB *p = &tabela_processos[slot];
    strcpy(p->estado, "EXECUTANDO");
    printf("[CPU] Executando PID %d (%s)...\n", p->pid, p->nome);

    p->ciclos_restantes--;
    printf("       Ciclos restantes: %d\n", p->ciclos_restantes);

    if (p->ciclos_restantes <= 0) {
        liberar_locks_do_pid(p->pid);
        strcpy(p->estado, "ZUMBI");
        desbloquear_esperando();
        printf("       Processo PID %d ZUMBI (aguardando wait)\n", p->pid);
    } else {
        strcpy(p->estado, "PRONTO");
    }

    indice_rr = (slot + 1) % MAX_PROCESSOS;
}

static int existe_processo_ativo(void) {
    for (int i = 0; i < MAX_PROCESSOS; i++) {
        if (tabela_processos[i].ativo) {
            return 1;
        }
    }
    return 0;
}

static int eh_bloqueado_io(const PCB *p) {
    return strcmp(p->estado, "BLOQUEADO_IO") == 0;
}

static int eh_zumbi(const PCB *p) {
    return strcmp(p->estado, "ZUMBI") == 0;
}

static int existe_processo_pronto(void) {
    for (int i = 0; i < MAX_PROCESSOS; i++) {
        PCB *p = &tabela_processos[i];
        if (p->ativo && eh_pronto(p) && !eh_bloqueado_semaforo(p) && !eh_bloqueado_io(p)) {
            return 1;
        }
    }
    return 0;
}

static void cmd_run(void) {
    if (!existe_processo_ativo()) {
        printf("[RUN] Nenhum processo na RAM.\n");
        return;
    }

    printf("[RUN] Iniciando automacao de clock...\n");
    while (existe_processo_ativo()) {
        if (!existe_processo_pronto()) {
            printf("[RUN] Nenhum processo PRONTO. Parando automacao.\n");
            break;
        }
        cmd_cpu();
    }

    if (!existe_processo_ativo()) {
        printf("[RUN] RAM vazia. Automacao concluida.\n");
    }
}

static void cmd_block(int pid) {
    PCB *p = buscar_por_pid(pid);
    if (p == NULL) {
        printf("Erro: processo PID %d nao encontrado\n", pid);
        return;
    }

    if (eh_bloqueado_io(p) || eh_bloqueado_semaforo(p)) {
        printf("PID %d ja esta bloqueado\n", pid);
        return;
    }

    if (eh_zumbi(p)) {
        printf("Erro: processo PID %d ja terminou\n", pid);
        return;
    }

    strcpy(p->estado, "BLOQUEADO_IO");
    printf("PID %d bloqueado aguardando E/S\n", pid);
}

static void cmd_unblock(int pid) {
    PCB *p = buscar_por_pid(pid);
    if (p == NULL) {
        printf("Erro: processo PID %d nao encontrado\n", pid);
        return;
    }

    if (!eh_bloqueado_io(p)) {
        printf("PID %d nao esta bloqueado por E/S\n", pid);
        return;
    }

    strcpy(p->estado, "PRONTO");
    printf("PID %d liberado de E/S\n", pid);
}

static int parse_recurso(const char *nome) {
    if (nome == NULL || strcmp(nome, "impressora") == 0) {
        return RECURSO_IMPRESSORA;
    }
    if (strcmp(nome, "disco") == 0) {
        return RECURSO_DISCO;
    }
    return -1;
}

static void cmd_lock(int pid, const char *recurso_nome) {
    int recurso = parse_recurso(recurso_nome);
    if (recurso < 0) {
        printf("Recurso invalido. Use: impressora ou disco\n");
        return;
    }

    PCB *p = buscar_por_pid(pid);
    if (p == NULL) {
        printf("Erro: processo PID %d nao encontrado\n", pid);
        return;
    }

    if (locks[recurso] == 0) {
        locks[recurso] = pid;
        printf("PID %d adquiriu o lock de %s\n", pid, nomes_recursos[recurso]);
        return;
    }

    if (locks[recurso] == pid) {
        printf("PID %d ja possui o lock de %s\n", pid, nomes_recursos[recurso]);
        return;
    }

    strcpy(p->estado, "BLOQUEADO_SEMAFORO");
    printf("PID %d bloqueado aguardando %s (detido por PID %d)\n",
           pid, nomes_recursos[recurso], locks[recurso]);
}

static void cmd_unlock(int pid, const char *recurso_nome) {
    int recurso = parse_recurso(recurso_nome);
    if (recurso < 0) {
        printf("Recurso invalido. Use: impressora ou disco\n");
        return;
    }

    if (locks[recurso] != pid) {
        if (locks[recurso] == 0) {
            printf("Erro: %s livre, PID %d nao detem o lock\n",
                   nomes_recursos[recurso], pid);
        } else {
            printf("Erro: %s detido por PID %d, nao por PID %d\n",
                   nomes_recursos[recurso], locks[recurso], pid);
        }
        return;
    }

    locks[recurso] = 0;
    printf("PID %d liberou o lock de %s\n", pid, nomes_recursos[recurso]);
    desbloquear_esperando();
}

static void cmd_wait(int pid) {
    PCB *p = buscar_por_pid(pid);
    if (p == NULL) {
        printf("Erro: processo PID %d nao encontrado\n", pid);
        return;
    }

    if (!eh_zumbi(p)) {
        printf("Erro: processo PID %d nao esta em estado ZUMBI\n", pid);
        return;
    }

    liberar_locks_do_pid(pid);
    desbloquear_esperando();
    for (int i = 0; i < MAX_PROCESSOS; i++) {
        if (&tabela_processos[i] == p) {
            printf("Processo PID %d (%s) recolhido\n", pid, p->nome);
            remover_processo(i);
            return;
        }
    }
}

static void cmd_fork(int pid) {
    PCB *pai = buscar_por_pid(pid);
    if (pai == NULL) {
        printf("Erro: processo PID %d nao encontrado\n", pid);
        return;
    }

    if (eh_zumbi(pai)) {
        printf("Erro: nao e possivel clonar um zumbi\n");
        return;
    }

    int slot = slot_livre();
    if (slot < 0) {
        printf("Erro: Out of Memory (OOM)\n");
        return;
    }

    PCB *filho = &tabela_processos[slot];
    *filho = *pai;
    filho->pid = proximo_pid++;
    filho->ativo = 1;
    if (strcmp(filho->estado, "EXECUTANDO") == 0) {
        strcpy(filho->estado, "PRONTO");
    }

    printf("Processo PID %d (%s) clonado para PID %d\n",
           pai->pid, pai->nome, filho->pid);
}

static void processar_linha(char *linha) {
    char *cmd = strtok(linha, " \t\r\n");
    if (cmd == NULL) {
        return;
    }

    if (strcmp(cmd, "spawn") == 0) {
        char *nome = strtok(NULL, " \t\r\n");
        char *prio = strtok(NULL, " \t\r\n");
        int prioridade = 1;
        if (prio != NULL) {
            prioridade = atoi(prio);
        }
        cmd_spawn(nome, prioridade);
    } else if (strcmp(cmd, "ps") == 0) {
        cmd_ps();
    } else if (strcmp(cmd, "kill") == 0) {
        char *arg = strtok(NULL, " \t\r\n");
        if (arg == NULL) {
            printf("Uso: kill <pid>\n");
            return;
        }
        cmd_kill(atoi(arg));
    } else if (strcmp(cmd, "cpu") == 0) {
        cmd_cpu();
    } else if (strcmp(cmd, "run") == 0) {
        cmd_run();
    } else if (strcmp(cmd, "block") == 0) {
        char *arg = strtok(NULL, " \t\r\n");
        if (arg == NULL) {
            printf("Uso: block <pid>\n");
            return;
        }
        cmd_block(atoi(arg));
    } else if (strcmp(cmd, "unblock") == 0) {
        char *arg = strtok(NULL, " \t\r\n");
        if (arg == NULL) {
            printf("Uso: unblock <pid>\n");
            return;
        }
        cmd_unblock(atoi(arg));
    } else if (strcmp(cmd, "wait") == 0) {
        char *arg = strtok(NULL, " \t\r\n");
        if (arg == NULL) {
            printf("Uso: wait <pid>\n");
            return;
        }
        cmd_wait(atoi(arg));
    } else if (strcmp(cmd, "fork") == 0) {
        char *arg = strtok(NULL, " \t\r\n");
        if (arg == NULL) {
            printf("Uso: fork <pid>\n");
            return;
        }
        cmd_fork(atoi(arg));
    } else if (strcmp(cmd, "lock") == 0) {
        char *arg = strtok(NULL, " \t\r\n");
        char *rec = strtok(NULL, " \t\r\n");
        if (arg == NULL) {
            printf("Uso: lock <pid> [impressora|disco]\n");
            return;
        }
        cmd_lock(atoi(arg), rec);
    } else if (strcmp(cmd, "unlock") == 0) {
        char *arg = strtok(NULL, " \t\r\n");
        char *rec = strtok(NULL, " \t\r\n");
        if (arg == NULL) {
            printf("Uso: unlock <pid> [impressora|disco]\n");
            return;
        }
        cmd_unlock(atoi(arg), rec);
    } else if (strcmp(cmd, "exit") == 0) {
        printf("Encerrando simulador...\n");
        exit(0);
    } else if (strcmp(cmd, "help") == 0) {
        printf("Comandos: spawn <nome> [prioridade], ps, kill <pid>, cpu, run, block <pid>, unblock <pid>, wait <pid>, fork <pid>, lock <pid> [recurso], unlock <pid> [recurso], exit\n");
        printf("Prioridade: 0 (mais baixa) a 10 (mais alta), padrao 1\n");
        printf("Recursos: impressora (padrao), disco\n");
        printf("Deadlock (demo): spawn A; spawn B; lock 1 impressora; lock 2 disco;\n");
        printf("                 lock 1 disco; lock 2 impressora; cpu (repetir)\n");
    } else {
        printf("Comando desconhecido: %s (digite help)\n", cmd);
    }
}

int main(void) {
    char buffer[CMD_BUF];

    init_tabela();
    printf("=== Simulador de SO (Round Robin) ===\n");
    printf("Limite de multiprogramacao: %d processos\n", MAX_PROCESSOS);
    printf("Digite 'help' para ver os comandos.\n\n");

    while (1) {
        printf("so> ");
        fflush(stdout);

        if (fgets(buffer, sizeof(buffer), stdin) == NULL) {
            printf("\nEncerrando simulador...\n");
            break;
        }

        if (buffer[0] == '\n' || buffer[0] == '\r') {
            continue;
        }

        processar_linha(buffer);
    }

    return 0;
}
