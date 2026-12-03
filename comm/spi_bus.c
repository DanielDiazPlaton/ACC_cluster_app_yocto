#include "spi_bus.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <linux/spi/spidev.h>

#define SPI_PKT_LEN 20U

static uint8_t calc_xor_checksum(const uint8_t *data, size_t len)
{
    uint8_t acc = 0U;
    for (size_t i = 0U; i < len; i++) {
        acc ^= data[i];
    }
    return acc;
}

static void spi_clock_resync_bytes(int spi_fd, uint32_t speed_hz, size_t count)
{
    uint8_t dummy_tx = 0x00U;
    uint8_t dummy_rx = 0x00U;

    struct spi_ioc_transfer tr;
    memset(&tr, 0, sizeof(tr));
    tr.tx_buf        = (uintptr_t)&dummy_tx;
    tr.rx_buf        = (uintptr_t)&dummy_rx;
    tr.len           = 1U;
    tr.speed_hz      = speed_hz;
    tr.bits_per_word = 8U;
    tr.delay_usecs   = 20U;
    tr.cs_change     = 0U;

    for (size_t i = 0U; i < count; i++) {
        (void)ioctl(spi_fd, SPI_IOC_MESSAGE(1), &tr);
        usleep(20);
    }
}

int spi_bus_init(const char *dev_path, uint32_t speed_hz)
{
    int fd = open(dev_path, O_RDWR);
    if (fd < 0) {
        perror("[SPI] Error abriendo dispositivo spidev");
        return -1;
    }

    uint8_t mode = SPI_MODE_1;   /* CPOL=0, CPHA=1 (debe coincidir con N947) */
    uint8_t bits = 8U;
    uint8_t lsb_first = 0U;

    if (ioctl(fd, SPI_IOC_WR_MODE, &mode) < 0) {
        perror("[SPI] Error configurando SPI_MODE_1");
        close(fd);
        return -1;
    }

    if (ioctl(fd, SPI_IOC_WR_LSB_FIRST, &lsb_first) < 0) {
        perror("[SPI] Error configurando MSB first");
        close(fd);
        return -1;
    }

    if (ioctl(fd, SPI_IOC_WR_BITS_PER_WORD, &bits) < 0) {
        perror("[SPI] Error configurando 8 bits por palabra");
        close(fd);
        return -1;
    }

    if (ioctl(fd, SPI_IOC_WR_MAX_SPEED_HZ, &speed_hz) < 0) {
        perror("[SPI] Error configurando frecuencia SPI");
        close(fd);
        return -1;
    }

    printf("[SPI] %s inicializado (Mode 1, 8b, %u Hz, CS por byte)\n", dev_path, speed_hz);
    return fd;
}

int spi_bus_transfer(int spi_fd,
                     uint32_t speed_hz,
                     Spi_FromCluster_Packet_t *tx_pkt,
                     Spi_ToCluster_Packet_t *rx_pkt)
{
    if (spi_fd < 0 || !tx_pkt || !rx_pkt) {
        return -1;
    }

    /* Preparar cabecera fija, relleno y checksum XOR de bytes 0..18 */
    tx_pkt->header[0] = SPI_TX_HDR_0;
    tx_pkt->header[1] = SPI_TX_HDR_1;
    memset(tx_pkt->reserved, 0x00, sizeof(tx_pkt->reserved));
    tx_pkt->checksum_xor = calc_xor_checksum((const uint8_t *)tx_pkt, SPI_PKT_LEN - 1U);

    memset(rx_pkt, 0x00, sizeof(Spi_ToCluster_Packet_t));

    const uint8_t *tx_raw = (const uint8_t *)tx_pkt;
    uint8_t *rx_raw       = (uint8_t *)rx_pkt;

    /* 20 transferencias de 1 byte alternando CS entre cada palabra para el LPSPI Slave */
    struct spi_ioc_transfer tr[SPI_PKT_LEN];
    memset(tr, 0, sizeof(tr));

    for (size_t i = 0U; i < SPI_PKT_LEN; i++) {
        tr[i].tx_buf        = (uintptr_t)&tx_raw[i];
        tr[i].rx_buf        = (uintptr_t)&rx_raw[i];
        tr[i].len           = 1U;
        tr[i].speed_hz      = speed_hz;
        tr[i].bits_per_word = 8U;
        tr[i].delay_usecs   = 20U;
        tr[i].cs_change     = (i + 1U < SPI_PKT_LEN) ? 1U : 0U;
    }

    if (ioctl(spi_fd, SPI_IOC_MESSAGE(SPI_PKT_LEN), tr) < 0) {
        perror("[SPI] Error en SPI_IOC_MESSAGE(20)");
        return -1;
    }

    /* Validar cabecera MISO (0xAA, 0x55) y auto-resincronizar si arrancaron desfasados */
    if (rx_raw[0] != SPI_RX_HDR_0 || rx_raw[1] != SPI_RX_HDR_1) {
        size_t resync = 0U;
        for (size_t k = 1U; k < SPI_PKT_LEN; k++) {
            if (rx_raw[k] == SPI_RX_HDR_0 && rx_raw[(k + 1U) % SPI_PKT_LEN] == SPI_RX_HDR_1) {
                resync = k;
                break;
            }
        }
        if (resync > 0U) {
            spi_clock_resync_bytes(spi_fd, speed_hz, resync);
        }
        return -2;
    }

    /* Validar checksum XOR de bytes 0..18 */
    uint8_t expected_xor = calc_xor_checksum(rx_raw, SPI_PKT_LEN - 1U);
    if (rx_pkt->checksum_xor != expected_xor) {
        return -2;
    }

    return 0;
}

void spi_bus_close(int spi_fd)
{
    if (spi_fd >= 0) {
        close(spi_fd);
    }
}