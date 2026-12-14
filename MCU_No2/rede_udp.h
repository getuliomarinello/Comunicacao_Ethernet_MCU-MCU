/*
 * rede_udp.h
 * Comunicacao Ethernet entre MCUs - Microrrede (Unioeste, Iniciacao Cientifica)
 *
 * Envio e recepcao das mensagens dos nos por UDP (lwIP, sem RTOS).
 * Formato em rede_protocolo.h.
 *
 * COMO USAR (tudo no contexto da Ethernet, onde o lwIP roda):
 *
 *   Rede_udpInit();                       // uma vez, depois do lwIPInit
 *
 *   a cada 1 ms (lwIPHostTimerHandler):
 *     Rede_atualiza(agora_ms);            // quem esta vivo, link, idade
 *     m = Rede_recebe(REDE_OUTRO_NO);     // != 0 se chegou mensagem nova
 *     Rede_envia(&minha_msg);             // broadcast para os outros nos
 *
 * WATCH:
 *   g_rede     estado do MCU e contadores
 *   g_no[n]    o que chegou do no n
 */

#ifndef REDE_UDP_H_
#define REDE_UDP_H_

#include <stdint.h>
#include "rede_protocolo.h"

// Situacao de cada no (indice = numero do no)
typedef struct
{
    st_Rede_Msg msg;                // ultima mensagem recebida
    uint32_t ultimo_ms;             // hora do ultimo datagrama (0 = nunca)
    uint32_t datagramas;            // datagramas recebidos desse no
    uint32_t udp_perdidos;          // seq do datagrama pulou (datagrama perdido)
    uint16_t udp_seq;               // seq do ultimo datagrama
    uint16_t idade_ms;              // ms desde a ultima mensagem nova (seq novo)
    uint8_t  novo;                  // mensagem nova ainda nao lida por Rede_recebe
    uint8_t  tem_dado;              // ja recebeu alguma mensagem
    uint8_t  vivo;                  // ouvido nos ultimos REDE_PEER_TIMEOUT_MS
    uint8_t  ok;                    // seq novo ha menos de REDE_MSG_TIMEOUT_MS
} st_Rede_No;

// Estado geral
typedef struct
{
    uint32_t ip;                    // IP atual
    uint8_t  no;                    // REDE_MEU_NO
    uint8_t  eth_up;                // 1 = cabo ligado no switch
    uint8_t  no_duplicado;          // 1 = outro MCU usando o mesmo numero de no
    uint16_t mcus;                  // bit n = MCU do no n ouvido
    uint32_t udp_tx;                // datagramas enviados
    uint32_t udp_tx_err;            // falhas de envio
    uint32_t udp_rx;                // datagramas validos recebidos
    uint32_t udp_rx_bad;            // datagramas invalidos
    uint32_t udp_rx_dup;            // datagramas com o NOSSO numero de no vindos de outro IP
} st_Rede;

extern volatile st_Rede    g_rede;
extern volatile st_Rede_No g_no[REDE_MAX_NOS + 1U];

void               Rede_udpInit(void);
void               Rede_atualiza(uint32_t agora_ms);
const st_Rede_Msg *Rede_recebe(uint8_t no);
void               Rede_envia(const st_Rede_Msg *m);

#endif /* REDE_UDP_H_ */
