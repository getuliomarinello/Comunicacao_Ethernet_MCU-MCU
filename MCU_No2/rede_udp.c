//*****************************************************************************
//
// rede_udp.c
// Comunicacao Ethernet entre MCUs - Microrrede (Unioeste, Iniciacao Cientifica)
//
// Envio e recepcao das mensagens dos nos por UDP broadcast (porta 5000).
// Ver rede_udp.h.
//
// O lwIP (a pilha TCP/IP) NAO pode ser chamado de dois lugares ao mesmo
// tempo. Aqui tudo roda no contexto da Ethernet (ISR do EMAC0): a recepcao
// (UDPReceiveCallback) e o lwIPHostTimerHandler do main.c, que chama
// Rede_atualiza, Rede_recebe e Rede_envia.
//
//*****************************************************************************

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "ti/devices/msp432e4/driverlib/driverlib.h"
#include "ti/devices/msp432e4/inc/msp.h"
#include "lwiplib.h"
#include "lwip/udp.h"
#include "lwip/ip.h"
#include "rede_protocolo.h"
#include "rede_config.h"
#include "rede_udp.h"

// A mensagem tem que ocupar exatamente REDE_MSG_WORDS palavras de 16 bits
typedef char rede_confere_tamanho[(sizeof(st_Rede_Msg) == 2U * REDE_MSG_WORDS) ? 1 : -1];

volatile st_Rede    g_rede;
volatile st_Rede_No g_no[REDE_MAX_NOS + 1U];        // indice = numero do no (0 nao usado)

static struct udp_pcb *g_pcb;
static uint32_t s_agora   = 0;          // hora da ultima chamada de Rede_atualiza
static uint32_t s_dupLastMs = 0;
static uint16_t s_udpSeq  = 0;

//*****************************************************************************
// Chegou um datagrama UDP na porta 5000
//*****************************************************************************
static void UDPReceiveCallback(void *arg, struct udp_pcb *pcb, struct pbuf *p,
                               const ip_addr_t *addr, u16_t port)
{
    uint8_t  buf[REDE_UDP_LEN];
    uint16_t len, seq, dif, w[REDE_MSG_WORDS];
    uint8_t  src, k;
    volatile st_Rede_No *no;

    if (p == NULL) return;

    len = pbuf_copy_partial(p, buf, sizeof(buf), 0);
    pbuf_free(p);                       // OBRIGATORIO: senao a memoria do lwIP acaba

    // Confere o formato: 36 bytes, comeca com 'R' 'D' e versao certa
    if (len != REDE_UDP_LEN || buf[0] != 'R' || buf[1] != 'D' || buf[2] != REDE_UDP_VERSAO)
    {
        g_rede.udp_rx_bad++;
        return;
    }
    src = buf[3];                       // numero do no que mandou
    if (src == 0U || src > REDE_MAX_NOS)
    {
        g_rede.udp_rx_bad++;
        return;
    }
    if (src == REDE_MEU_NO)
    {
        // O broadcast tambem volta para quem mandou? Se veio de OUTRO IP,
        // existem dois MCUs gravados com o mesmo numero de no.
        if (ip4_addr_get_u32(addr) != lwIPLocalIPAddrGet())
        {
            g_rede.udp_rx_dup++;
            s_dupLastMs = s_agora | 1U;
        }
        return;
    }

    g_rede.udp_rx++;
    seq = (uint16_t)(buf[6] | ((uint16_t)buf[7] << 8));
    for (k = 0; k < REDE_MSG_WORDS; k++)
    {
        w[k] = (uint16_t)(buf[8U + 2U * k] | ((uint16_t)buf[9U + 2U * k] << 8));
    }

    no  = &g_no[src];
    dif = (uint16_t)(seq - no->udp_seq);
    if (no->ultimo_ms != 0U && dif > 1U && dif < 100U) no->udp_perdidos += dif - 1U;
    no->udp_seq   = seq;
    no->ultimo_ms = s_agora | 1U;       // |1: o valor 0 fica reservado para "nunca"
    no->datagramas++;

    // seq da mensagem mudou = o no publicou mensagem nova
    if (!no->tem_dado || w[REDE_M_SEQ] != no->msg.seq)
    {
        memcpy((void *)&no->msg, w, sizeof(w));
        no->tem_dado = 1U;
        no->novo     = 1U;
        no->idade_ms = 0U;
    }
}

//*****************************************************************************
// Abre o "socket" UDP na porta 5000 (chamar depois do lwIPInit)
//*****************************************************************************
void Rede_udpInit(void)
{
    uint8_t n;

    memset((void *)&g_rede, 0, sizeof(g_rede));
    memset((void *)g_no, 0, sizeof(g_no));
    for (n = 0; n <= REDE_MAX_NOS; n++) g_no[n].idade_ms = 0xFFFFU;
    g_rede.no = REDE_MEU_NO;

    MAP_IntDisable(INT_EMAC0);          // o lwIP nao pode ser interrompido por ele mesmo
    g_pcb = udp_new();
    if (g_pcb != NULL)
    {
        ip_set_option(g_pcb, SOF_BROADCAST);
        udp_bind(g_pcb, IP_ADDR_ANY, REDE_UDP_PORT);
        udp_recv(g_pcb, UDPReceiveCallback, NULL);
    }
    MAP_IntEnable(INT_EMAC0);
}

//*****************************************************************************
// A cada 1 ms: link, quem esta vivo, idade das mensagens
//*****************************************************************************
void Rede_atualiza(uint32_t agora_ms)
{
    uint16_t mcus = 0;
    uint8_t  k;

    s_agora     = agora_ms;
    g_rede.ip   = lwIPLocalIPAddrGet();
    // Cabo ligado? (bit LINKSTAT do PHY interno, endereco 0)
    g_rede.eth_up = (MAP_EMACPHYRead(EMAC0_BASE, 0, EPHY_BMSR) & EPHY_BMSR_LINKSTAT) ? 1U : 0U;
    g_rede.no_duplicado = (s_dupLastMs != 0U && (agora_ms - s_dupLastMs) < 1000U) ? 1U : 0U;

    for (k = 1; k <= REDE_MAX_NOS; k++)
    {
        volatile st_Rede_No *no = &g_no[k];

        if (k == REDE_MEU_NO)
        {
            no->vivo = g_rede.eth_up;
        }
        else
        {
            no->vivo = (no->ultimo_ms != 0U &&
                        (agora_ms - no->ultimo_ms) < REDE_PEER_TIMEOUT_MS) ? 1U : 0U;
            if (no->idade_ms < 0xFFFFU) no->idade_ms++;
            no->ok = (no->idade_ms < REDE_MSG_TIMEOUT_MS) ? 1U : 0U;
        }
        if (no->vivo) mcus |= (uint16_t)(1U << k);
    }
    g_rede.mcus = mcus;
}

//*****************************************************************************
// Mensagem nova do no? Devolve ponteiro para ela (e marca como lida) ou 0.
//*****************************************************************************
const st_Rede_Msg *Rede_recebe(uint8_t no)
{
    if (no == 0U || no > REDE_MAX_NOS || !g_no[no].novo) return 0;
    g_no[no].novo = 0U;
    return (const st_Rede_Msg *)&g_no[no].msg;
}

//*****************************************************************************
// Envia a mensagem deste no em broadcast (192.168.1.255:5000)
//*****************************************************************************
void Rede_envia(const st_Rede_Msg *m)
{
    uint8_t  buf[REDE_UDP_LEN];
    uint16_t w[REDE_MSG_WORDS];
    uint8_t  k;
    struct pbuf *p;
    ip_addr_t dst;

    if (g_pcb == NULL || !g_rede.eth_up) return;

    // Guarda a propria mensagem na tabela (g_no[meu no])
    memcpy((void *)&g_no[REDE_MEU_NO].msg, m, sizeof(*m));
    memcpy(w, m, sizeof(w));

    // Monta o datagrama de 36 bytes (rede_protocolo.h)
    s_udpSeq++;
    buf[0] = 'R';
    buf[1] = 'D';
    buf[2] = REDE_UDP_VERSAO;
    buf[3] = REDE_MEU_NO;
    buf[4] = 0;
    buf[5] = 0;
    buf[6] = (uint8_t)(s_udpSeq & 0xFFU);
    buf[7] = (uint8_t)(s_udpSeq >> 8);
    for (k = 0; k < REDE_MSG_WORDS; k++)
    {
        buf[8U + 2U * k] = (uint8_t)(w[k] & 0xFFU);
        buf[9U + 2U * k] = (uint8_t)(w[k] >> 8);
    }

    IP4_ADDR(&dst, 192, 168, 1, 255);   // broadcast: todos da rede recebem
    p = pbuf_alloc(PBUF_TRANSPORT, REDE_UDP_LEN, PBUF_RAM);
    if (p == NULL) { g_rede.udp_tx_err++; return; }
    memcpy(p->payload, buf, REDE_UDP_LEN);
    if (udp_sendto(g_pcb, p, &dst, REDE_UDP_PORT) == ERR_OK) g_rede.udp_tx++;
    else                                                     g_rede.udp_tx_err++;
    pbuf_free(p);                       // OBRIGATORIO
}
