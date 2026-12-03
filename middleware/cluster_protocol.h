#ifndef CLUSTER_PROTOCOL_H
#define CLUSTER_PROTOCOL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CLUSTER_IPC_GUI_SOCK  "/tmp/cluster_gui.sock"
#define CLUSTER_IPC_BSW_SOCK  "/tmp/cluster_bsw.sock"

#define SPI_TX_HDR_0          0x55U
#define SPI_TX_HDR_1          0xAAU
#define SPI_RX_HDR_0          0xAAU
#define SPI_RX_HDR_1          0x55U

#define SPI_STATUS_180_OK     (1U << 0)
#define SPI_STATUS_181_OK     (1U << 1)

typedef struct __attribute__((packed)) {
    uint8_t acc_state;          /* 0=OFF, 1=STANDBY, 2=ACTIVE, 3=FOLLOWING, 4=AEB, 5=FAULT */
    uint8_t vehicle_speed_kmh;
    uint8_t set_speed_kmh;
    uint8_t target_distance_m;
    uint8_t time_gap_level;     /* 1, 2, 3 */
    uint8_t motor_pwm_duty;     /* 0..100 % */
    uint8_t warning_flags;
    uint8_t alive_crc;          /* Bits 0..3: alive (0..15), Bits 4..7: CRC4 */
} Acc_ClusterSignals_t;

typedef struct __attribute__((packed)) {
    uint16_t lidar_dist_cm;       /* 0xFFFF = sin lectura */
    uint16_t ultrasonic_dist_cm;  /* 0xFFFF = sin lectura */
    int16_t  rel_speed_cms;
    uint8_t  throttle_cmd_pct;    /* 0..100 % */
    uint8_t  brake_cmd_pct;       /* 0..100 % */
} Acc_Sensor_Telemetry_Msg_t;

/* Recibido por MISO (N947 -> RPi) y enviado por IPC (BSW -> GUI): 20 bytes */
typedef struct __attribute__((packed)) {
    uint8_t                    header[2];     /* 0xAA, 0x55 */
    Acc_ClusterSignals_t       status_180;    /* 8 bytes */
    Acc_Sensor_Telemetry_Msg_t telem_181;     /* 8 bytes */
    uint8_t                    status_flags;  /* Bit 0: 0x180 OK, Bit 1: 0x181 OK */
    uint8_t                    checksum_xor;  /* XOR bytes 0..18 */
} Spi_ToCluster_Packet_t;

/* Enviado por MOSI (RPi -> N947) y recibido por IPC (GUI -> BSW): 20 bytes */
typedef struct __attribute__((packed)) {
    uint8_t header[2];          /* 0x55, 0xAA */
    uint8_t acc_enable_req;     /* 0/1 */
    uint8_t set_speed_req_kmh;  /* 30..160 km/h */
    uint8_t gap_level_req;      /* 1, 2, 3 */
    uint8_t reserved[14];       /* 0x00 */
    uint8_t checksum_xor;       /* XOR bytes 0..18 */
} Spi_FromCluster_Packet_t;

#ifdef __cplusplus
static_assert(sizeof(Spi_ToCluster_Packet_t) == 20, "Spi_ToCluster_Packet_t debe medir 20 bytes");
static_assert(sizeof(Spi_FromCluster_Packet_t) == 20, "Spi_FromCluster_Packet_t debe medir 20 bytes");
}
#else
_Static_assert(sizeof(Spi_ToCluster_Packet_t) == 20, "Spi_ToCluster_Packet_t debe medir 20 bytes");
_Static_assert(sizeof(Spi_FromCluster_Packet_t) == 20, "Spi_FromCluster_Packet_t debe medir 20 bytes");
#endif

#endif /* CLUSTER_PROTOCOL_H */