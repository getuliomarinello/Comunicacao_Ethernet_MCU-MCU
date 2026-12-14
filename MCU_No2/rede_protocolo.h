/*
 * rede_protocolo.h
 * Comunicacao Ethernet entre MCUs - Microrrede (Unioeste, Iniciacao Cientifica)
 *
 * Formato dos dados trocados pela Ethernet (UDP), igual em todos os MCUs.
 *
 * ---------------------------------------------------------------------------
 * MENSAGEM DE UM NO (14 palavras de 16 bits)
 * ---------------------------------------------------------------------------
 *   seq | flags | estado | aux | f[0] f[1] f[2] f[3] f[4]
 *
 *   seq     contador; o no soma 1 a cada publicacao (1 vez por ms).
 *           E ele que mostra que o no esta vivo: seq parado por 10 ms
 *           -> no caido.
 *   flags, estado, aux   palavras livres para a aplicacao
 *   f[0..4] 5 numeros float (cada um ocupa 2 palavras)
 *
 * ---------------------------------------------------------------------------
 * DATAGRAMA UDP (porta 5000, broadcast 192.168.1.255), 36 bytes
 * ---------------------------------------------------------------------------
 *   byte 0 'R'   1 'D'   2 versao   3 no   4 flags (livre)   5 0
 *   6-7    seq do datagrama (byte menos significativo primeiro)
 *   8-35   mensagem (14 palavras, byte menos significativo primeiro)
 *
 *   O UDP ja confere a integridade do datagrama (checksum do UDP); a
 *   marca 'R' 'D', a versao e o tamanho descartam qualquer outro trafego
 *   que chegue na porta 5000.
 * ---------------------------------------------------------------------------
 */

#ifndef REDE_PROTOCOLO_H_
#define REDE_PROTOCOLO_H_

#include <stdint.h>

#define REDE_MAX_NOS        4U          // nos 1..4
#define REDE_N_FLOATS       5U
#define REDE_MSG_WORDS      14U         // 4 palavras + 5 floats

// Posicoes dentro da mensagem
#define REDE_M_SEQ          0U
#define REDE_M_FLAGS        1U
#define REDE_M_ESTADO       2U
#define REDE_M_AUX          3U
#define REDE_M_F0           4U          // float k ocupa as palavras 4+2k e 5+2k

// UDP
#define REDE_UDP_PORT       5000U
#define REDE_UDP_VERSAO     1U
#define REDE_UDP_LEN        (8U + 2U * REDE_MSG_WORDS)

// Mensagem como estrutura (ARM: 28 bytes = 14 palavras)
typedef struct
{
    uint16_t seq;                   // contador de publicacoes (muda a cada ms)
    uint16_t flags;                 // livre
    uint16_t estado;                // livre
    uint16_t aux;                   // livre
    float    f[REDE_N_FLOATS];      // 5 numeros
} st_Rede_Msg;

#endif /* REDE_PROTOCOLO_H_ */
