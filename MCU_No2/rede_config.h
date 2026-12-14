/*
 * rede_config.h
 * Comunicacao Ethernet entre MCUs - Microrrede (Unioeste, Iniciacao Cientifica)
 *
 * >>> UNICO arquivo que muda entre o no 1 e o no 2. <<<
 *
 *   REDE_MEU_NO   REDE_OUTRO_NO   IP
 *   1             2               192.168.1.11
 *   2             1               192.168.1.12
 */

#ifndef REDE_CONFIG_H_
#define REDE_CONFIG_H_

#define REDE_MEU_NO             2           // <<< este MCU: no 2
#define REDE_OUTRO_NO           1           // <<< o MCU com quem ele conversa

// IP fixo = 192.168.1.(10 + no). Mascara 255.255.255.0, sem gateway.
#define REDE_IP_ADDR            (0xC0A80100UL | (10UL + REDE_MEU_NO))
#define REDE_NETMASK            0xFFFFFF00UL
#define REDE_GATEWAY            0x00000000UL

#define REDE_PEER_TIMEOUT_MS    50U     // outro MCU sem datagrama ha 50 ms -> vivo = 0
#define REDE_MSG_TIMEOUT_MS     10U     // outro no sem seq novo ha 10 ms -> ok = 0

#endif /* REDE_CONFIG_H_ */
