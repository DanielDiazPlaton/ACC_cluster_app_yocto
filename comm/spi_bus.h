#ifndef SPI_BUS_H
#define SPI_BUS_H

#include <stdint.h>
#include <stdbool.h>
#include "cluster_protocol.h"

/**
 * @brief Abre y configura el dispositivo SPI Master (Mode 0, 8 bits, MSB first).
 * @param dev_path Ruta del dispositivo (ej. "/dev/spidev0.0").
 * @param speed_hz Frecuencia en Hz (ej. 1000000 o 500000).
 * @return Descriptor de archivo (>= 0) o -1 si falla.
 */
int spi_bus_init(const char *dev_path, uint32_t speed_hz);

/**
 * @brief Ejecuta una transacción full-duplex de 20 bytes contra la FRDM-MCXN947.
 *        Llena automáticamente cabecera TX (0x55, 0xAA), relleno y checksum XOR.
 *        Valida cabecera RX (0xAA, 0x55) y checksum XOR del paquete recibido.
 * @return 0 si la transacción y la validación fueron exitosas,
 *         -1 error de ioctl/hardware,
 *         -2 cabecera o checksum RX inválido.
 */
int spi_bus_transfer(int spi_fd,
                     uint32_t speed_hz,
                     Spi_FromCluster_Packet_t *tx_pkt,
                     Spi_ToCluster_Packet_t *rx_pkt);

void spi_bus_close(int spi_fd);

#endif /* SPI_BUS_H */