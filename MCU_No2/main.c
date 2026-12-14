//*****************************************************************************
//
// main.c  -  MCU (MSP-EXP432E401Y)
// Comunicacao Ethernet entre MCUs - Microrrede (Unioeste, Iniciacao Cientifica)
//
//   MCU no 1 --UDP 5000--> switch --> MCU no 2
//   MCU no 1 <--UDP 5000-- switch <-- MCU no 2
//
// O main.c do no 1 e do no 2 sao IGUAIS; o que muda fica em rede_config.h.
//
// O QUE CADA MCU FAZ (a cada 1 ms):
//
//   1) MANDA um numero ao outro no:   meu_valor  (edite na Watch)
//      O outro no mostra em:           valor_do_outro
//
//   2) DEVOLVE o numero que recebeu:  o outro no mostra em meu_valor_voltou
//      (= ida e volta: se meu_valor_voltou == meu_valor, o caminho esta ok)
//
//   3) MEDE O TEMPO DE IDA E VOLTA ("ping"):
//      - este MCU manda um numero de ping (campo aux) e anota a hora;
//      - o outro MCU devolve o ultimo ping que recebeu (campo estado);
//      - quando o ping volta, tempo_ida_volta_ms = agora - hora do envio.
//      Um ping por vez, a cada PING_PERIODO_MS. Sem resposta em
//      PING_TIMEOUT_MS -> conta como perdido e manda outro.
//
// Campos da mensagem usados (rede_protocolo.h):
//   f[0] = meu_valor          f[1] = eco do valor recebido do outro no
//   aux  = meu ping           estado = eco do ping recebido do outro no
//
// Quem roda onde:
//   - SysTick, 1 kHz, prioridade 0x80: conta o tempo (g_ms) e avisa o lwIP.
//   - ISR da Ethernet (EMAC0), prioridade 0xC0: todo o lwIP. Recebe os
//     datagramas e, a cada 1 ms, roda lwIPHostTimerHandler (logo abaixo):
//     atualiza o estado, le a mensagem do outro no e envia a deste no.
//   - main: so pisca os LEDs.
//
// JANELA WATCH (CCS): importe o zzWatch_*.txt deste projeto
//
// LEDs da placa:
//   D1 (PN1): pisca devagar (1 Hz) = outro no conversando | rapido (5 Hz) = sem o outro no
//   D2 (PN0): aceso = cabo de rede ligado (link)
//   D3/D4 (PF4/PF0): link e atividade da Ethernet (feitos pelo hardware)
//
//*****************************************************************************

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "ti/devices/msp432e4/driverlib/driverlib.h"
#include "ti/devices/msp432e4/inc/msp.h"
#include "uartstdio.h"
#include "pinout.h"
#include "lwiplib.h"
#include "rede_protocolo.h"
#include "rede_config.h"
#include "rede_udp.h"

//*****************************************************************************
// Configuracao
//*****************************************************************************
#define SYSTICKHZ               1000
#define SYSTICK_INT_PRIORITY    0x80
#define ETHERNET_INT_PRIORITY   0xC0

#define PING_PERIODO_MS         10U     // manda um ping novo a cada 10 ms (se o anterior voltou)
#define PING_TIMEOUT_MS         100U    // ping sem resposta em 100 ms = perdido

//*****************************************************************************
// Variaveis para a Watch
//*****************************************************************************
// Valores
volatile float    meu_valor        = 0.5f + (float)REDE_MEU_NO;  // <<< EDITE NA WATCH
volatile float    valor_do_outro   = 0.0f;  // o meu_valor do outro no (chegou pela rede)
volatile float    meu_valor_voltou = 0.0f;  // meu_valor que foi ao outro no e voltou
volatile uint8_t  outro_ok         = 0U;    // 1 = outro no vivo (seq novo ha menos de 10 ms)
volatile uint32_t msgs_novas       = 0U;    // mensagens novas recebidas do outro no

// Tempo de ida e volta (ping)
volatile float    tempo_ida_volta_ms = 0.0f;    // ultimo ping
volatile float    tempo_min_ms       = 0.0f;
volatile float    tempo_max_ms       = 0.0f;
volatile float    tempo_medio_ms     = 0.0f;
volatile uint32_t pings_enviados     = 0U;
volatile uint32_t pings_respondidos  = 0U;
volatile uint32_t pings_perdidos     = 0U;
volatile uint16_t zerar_tempos       = 0U;      // <<< escreva 1 na Watch para zerar min/max/media

uint32_t g_ui32SysClock;
static volatile uint32_t g_ms = 0;      // relogio em ms (SysTick)

// Internas
static st_Rede_Msg s_tx;                // mensagem deste no
static uint16_t ping_numero   = 0U;     // numero do ping que esta no ar
static uint16_t ping_no_ar    = 0U;     // 1 = esperando a resposta
static uint32_t ping_ms       = 0U;     // hora em que o ping foi mandado
static uint16_t ping_do_outro = 0U;     // ultimo ping que chegou do outro no (devolvido no estado)
static float    soma_ms       = 0.0f;   // para a media

#ifdef DEBUG
void __error__(char *pcFilename, uint32_t ui32Line) { }
#endif

//*****************************************************************************
// Ping: chegou a resposta?
//*****************************************************************************
static void ping_confere_resposta(const st_Rede_Msg *m, uint32_t agora)
{
    float t;

    if (!ping_no_ar || m->estado != ping_numero) return;    // ainda nao voltou

    t = (float)(agora - ping_ms);
    ping_no_ar = 0U;
    pings_respondidos++;
    tempo_ida_volta_ms = t;

    if (pings_respondidos == 1U || t < tempo_min_ms) tempo_min_ms = t;
    if (pings_respondidos == 1U || t > tempo_max_ms) tempo_max_ms = t;
    soma_ms += t;
    tempo_medio_ms = soma_ms / (float)pings_respondidos;
}

// Ping: hora de mandar outro?
static void ping_manda_se_preciso(uint32_t agora)
{
    uint32_t idade_ms = agora - ping_ms;

    if (zerar_tempos)
    {
        zerar_tempos = 0U;
        pings_enviados = pings_respondidos = pings_perdidos = 0U;
        soma_ms = 0.0f;
        tempo_min_ms = tempo_max_ms = tempo_medio_ms = 0.0f;
    }

    if (ping_no_ar && idade_ms >= PING_TIMEOUT_MS)
    {
        ping_no_ar = 0U;                        // desiste: ping perdido
        pings_perdidos++;
    }

    if (!ping_no_ar && idade_ms >= PING_PERIODO_MS)
    {
        ping_numero++;
        if (ping_numero == 0U) ping_numero = 1U;    // 0 = "nenhum ping"
        ping_ms    = agora;
        ping_no_ar = 1U;
        pings_enviados++;
    }
}

//*****************************************************************************
// Chamada pelo lwiplib a cada 1 ms (HOST_TMR_INTERVAL = 1 no lwipopts.h),
// no contexto da Ethernet
//*****************************************************************************
void lwIPHostTimerHandler(void)
{
    const st_Rede_Msg *m;
    uint32_t agora = g_ms;

    Rede_atualiza(agora);

    // 1) RECEBE: chegou mensagem nova do outro no?
    m = Rede_recebe(REDE_OUTRO_NO);
    if (m != 0)
    {
        valor_do_outro   = m->f[0];         // o numero do outro no
        meu_valor_voltou = m->f[1];         // o meu numero, devolvido por ele
        ping_do_outro    = m->aux;          // ping do outro: vou devolver
        ping_confere_resposta(m, agora);    // o meu ping voltou?
        msgs_novas++;
    }
    outro_ok = g_no[REDE_OUTRO_NO].ok;

    // 2) MANDA: a mensagem deste no (seq novo a cada 1 ms)
    ping_manda_se_preciso(agora);
    s_tx.seq++;
    s_tx.f[0]   = meu_valor;                // meu numero
    s_tx.f[1]   = valor_do_outro;           // devolve o numero do outro (eco)
    s_tx.aux    = ping_numero;              // meu ping
    s_tx.estado = ping_do_outro;            // devolve o ping do outro
    Rede_envia(&s_tx);
}

//*****************************************************************************
// SysTick 1 kHz: relogio do MCU
//*****************************************************************************
void SysTick_Handler(void)
{
    g_ms++;
    lwIPTimer(1);
}

//*****************************************************************************
// main
//*****************************************************************************
int main(void)
{
    uint32_t ui32User0, ui32User1, t_led = 0;
    uint8_t pui8MACArray[8];

    memset(&s_tx, 0, sizeof(s_tx));

    // Relogio: cristal de 25 MHz (o PHY da Ethernet precisa dele) e PLL a 120 MHz
    SysCtlMOSCConfigSet(SYSCTL_MOSC_HIGHFREQ);
    g_ui32SysClock = MAP_SysCtlClockFreqSet((SYSCTL_XTAL_25MHZ | SYSCTL_OSC_MAIN |
                                             SYSCTL_USE_PLL | SYSCTL_CFG_VCO_480), 120000000);

    PinoutSet(true, false);             // UART0 + LEDs da Ethernet + LEDs D1..D4

    // Mensagem no terminal serial (porta COM da placa, 115200 bps)
    UARTStdioConfig(0, 115200, g_ui32SysClock);
    UARTprintf("\033[2J\033[H");
    UARTprintf("Comunicacao Ethernet MCU-MCU - no %d - IP 192.168.1.%d\n",
               REDE_MEU_NO, (int)(10 + REDE_MEU_NO));

    // Endereco MAC gravado de fabrica (USER0/USER1)
    MAP_FlashUserGet(&ui32User0, &ui32User1);
    if ((ui32User0 == 0xffffffff) || (ui32User1 == 0xffffffff))
    {
        UARTprintf("Sem MAC gravado!\n");
        while (1) {}
    }
    pui8MACArray[0] = ((ui32User0 >>  0) & 0xff);
    pui8MACArray[1] = ((ui32User0 >>  8) & 0xff);
    pui8MACArray[2] = ((ui32User0 >> 16) & 0xff);
    pui8MACArray[3] = ((ui32User1 >>  0) & 0xff);
    pui8MACArray[4] = ((ui32User1 >>  8) & 0xff);
    pui8MACArray[5] = ((ui32User1 >> 16) & 0xff);

    // lwIP com IP fixo (DHCP desligado no lwipopts.h)
    lwIPInit(g_ui32SysClock, pui8MACArray, REDE_IP_ADDR, REDE_NETMASK,
             REDE_GATEWAY, IPADDR_USE_STATIC);

    Rede_udpInit();                     // UDP na porta 5000

    // Prioridades: SysTick (0x80) > Ethernet (0xC0)
    MAP_IntPrioritySet(INT_EMAC0, ETHERNET_INT_PRIORITY);
    MAP_IntPrioritySet(FAULT_SYSTICK, SYSTICK_INT_PRIORITY);

    MAP_SysTickPeriodSet(g_ui32SysClock / SYSTICKHZ);
    MAP_SysTickEnable();
    MAP_SysTickIntEnable();

    // Laco principal: so LEDs. Todo o trabalho e feito nas interrupcoes.
    while (1)
    {
        uint32_t now = g_ms;
        uint32_t meio_periodo = outro_ok ? 500U : 100U;

        // D1: 1 Hz com o outro no, 5 Hz sem ele
        if ((now - t_led) >= meio_periodo)
        {
            t_led = now;
            MAP_GPIOPinWrite(GPIO_PORTN_BASE, GPIO_PIN_1,
                             MAP_GPIOPinRead(GPIO_PORTN_BASE, GPIO_PIN_1) ^ GPIO_PIN_1);
        }
        // D2: aceso com o cabo ligado
        MAP_GPIOPinWrite(GPIO_PORTN_BASE, GPIO_PIN_0, g_rede.eth_up ? GPIO_PIN_0 : 0);
    }
}
