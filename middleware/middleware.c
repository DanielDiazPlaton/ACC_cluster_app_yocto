#include "middleware.h"
#include "spi_bus.h"
#include "cluster_protocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SPI_DEV_PATH        "/dev/spidev0.0"
#define SPI_CLOCK_HZ        500000U   /* Cambia a 500000U si usas cables largos */
#define SPI_POLL_PERIOD_US  50000U     /* 50 ms (20 Hz) */

static int ipc_bsw_init(void)
{
    int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK, 0);
    if (fd < 0) {
        perror("[IPC-BSW] Error creando socket UNIX");
        return -1;
    }

    struct sockaddr_un bsw_addr;
    memset(&bsw_addr, 0, sizeof(bsw_addr));
    bsw_addr.sun_family = AF_UNIX;
    strncpy(bsw_addr.sun_path, CLUSTER_IPC_BSW_SOCK, sizeof(bsw_addr.sun_path) - 1);

    unlink(CLUSTER_IPC_BSW_SOCK);
    if (bind(fd, (struct sockaddr *)&bsw_addr, sizeof(bsw_addr)) < 0) {
        perror("[IPC-BSW] Error en bind");
        close(fd);
        return -1;
    }

    return fd;
}

void *Ostask_app(void *arg)
{
    char *input_arg = (char *)arg;

    while (1) {
        /* Aquí puedes añadir diagnósticos, watchdog o lógica de aplicación BSW */
        (void)input_arg;
        sleep(1);
    }

    return NULL;
}

void *Ostask_comm(void *arg)
{
    char *input_arg = (char *)arg;
    printf("[BSW-COMM] Iniciando hilo SPI-IPC: %s\n", input_arg);

    int spi_fd = -1;
    while ((spi_fd = spi_bus_init(SPI_DEV_PATH, SPI_CLOCK_HZ)) < 0) {
        fprintf(stderr, "[BSW-COMM] Esperando %s...\n", SPI_DEV_PATH);
        sleep(2);
    }

    int ipc_fd = ipc_bsw_init();

    /* Dirección destino de Cluster_GUI */
    struct sockaddr_un gui_addr;
    memset(&gui_addr, 0, sizeof(gui_addr));
    gui_addr.sun_family = AF_UNIX;
    strncpy(gui_addr.sun_path, CLUSTER_IPC_GUI_SOCK, sizeof(gui_addr.sun_path) - 1);

    /* Valores iniciales enviados hacia la N947 */
    Spi_FromCluster_Packet_t tx_pkt;
    memset(&tx_pkt, 0, sizeof(tx_pkt));
    tx_pkt.acc_enable_req    = 0U;
    tx_pkt.set_speed_req_kmh = 60U;
    tx_pkt.gap_level_req     = 2U;

    Spi_ToCluster_Packet_t rx_pkt;

    while (1) {
        /* 1. Recibir posibles comandos actualizados desde la GUI (no bloqueante) */
        if (ipc_fd >= 0) {
            Spi_FromCluster_Packet_t gui_cmd;
            while (recv(ipc_fd, &gui_cmd, sizeof(gui_cmd), 0) == (ssize_t)sizeof(gui_cmd)) {
                tx_pkt.acc_enable_req    = gui_cmd.acc_enable_req;
                tx_pkt.set_speed_req_kmh = gui_cmd.set_speed_req_kmh;
                tx_pkt.gap_level_req     = gui_cmd.gap_level_req;
            }
        }

        /* 2. Transacción SPI full-duplex de 20 bytes con la FRDM-MCXN947 */
        int ret = spi_bus_transfer(spi_fd, SPI_CLOCK_HZ, &tx_pkt, &rx_pkt);

        if (ret == 0) {
            /* 3. Enviar telemetría validada a Cluster_GUI (si la GUI no está lista, se ignora sin bloquear) */
            if (ipc_fd >= 0) {
                (void)sendto(ipc_fd, &rx_pkt, sizeof(rx_pkt), 0,
                             (const struct sockaddr *)&gui_addr, sizeof(gui_addr));
            }
        } else if (ret == -2) {
            const uint8_t *raw = (const uint8_t *)&rx_pkt;
            fprintf(stderr, "[SPI] Paquete inválido: %02X %02X %02X %02X %02X %02X (cs=%02X)\n",
                raw[0], raw[1], raw[2], raw[3], raw[4], raw[5], rx_pkt.checksum_xor);
        }

        /* 4. Periodo de sondeo de 50 ms */
        usleep(SPI_POLL_PERIOD_US);
    }

    if (ipc_fd >= 0) close(ipc_fd);
    spi_bus_close(spi_fd);
    return NULL;
}

void Ostask_create(void)
{
    pthread_t app_thread;
    static char *pApp = "Funciones";

    pthread_t comm_thread;
    static char *pComm = "Comunicacion SPI N947";

    if (pthread_create(&app_thread, NULL, Ostask_app, (void *)pApp) != 0) {
        perror("[BSW] Error creando Ostask_app");
        exit(EXIT_FAILURE);
    }

    if (pthread_create(&comm_thread, NULL, Ostask_comm, (void *)pComm) != 0) {
        perror("[BSW] Error creando Ostask_comm");
        exit(EXIT_FAILURE);
    }

    pthread_join(app_thread, NULL);
    pthread_join(comm_thread, NULL);
}