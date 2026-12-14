# Comunicação Ethernet entre MCUs

> **Resumo:** Este repositório contém o firmware da comunicação **Ethernet/UDP** entre os **MCUs** (MSP432E401Y) dos agentes da microrrede do Laboratório de Microrredes da Unioeste, desenvolvido em pesquisa de Iniciação Científica. Cada MCU usa a pilha lwIP, sem sistema operacional, e envia a cada 1 ms uma mensagem em broadcast UDP pela porta 5000, através de um switch. Os nós trocam valores, devolvem o que recebem (eco) e medem o tempo de ida e volta entre si.

---

## 📑 Sumário

- [Como funciona](#-como-funciona)
- [Estrutura do repositório](#-estrutura-do-repositório)
- [Hardware e ferramentas](#-hardware-e-ferramentas)
- [Como usar](#-como-usar)
- [LEDs](#-leds)
- [Protocolo](#-protocolo)
- [Código de terceiros](#-código-de-terceiros)

---

## 🔄 Como funciona

```
MCU nó 1 ──UDP 5000──► switch ──► MCU nó 2
MCU nó 1 ◄──UDP 5000── switch ◄── MCU nó 2
```

1. Cada MCU envia um número, o `meu_valor`.
2. O outro nó recebe esse número e o mostra em `valor_do_outro`.
3. O outro nó devolve o número, e quem enviou o vê em `meu_valor_voltou`.
4. Cada MCU também mede o **tempo de ida e volta**, com um ping a cada 10 ms.

---

## 📁 Estrutura do repositório

```
Comunicação MCU-MCU/
├── MCU_No1/     → MCU do nó 1 (IP 192.168.1.11)
└── MCU_No2/     → MCU do nó 2 (IP 192.168.1.12)
```

Cada pasta é um projeto do Code Composer Studio (CCS).

| Arquivo | Função |
|---|---|
| `main.c` | Envia o valor, devolve o eco e mede o ping (a cada 1 ms) |
| `rede_udp.c` / `.h` | Envio e recepção UDP com lwIP; estado de cada nó |
| `rede_config.h` | Número do nó, IP e tempos |
| `rede_protocolo.h` | Formato da mensagem e do datagrama UDP |
| `lwipopts.h` | Configuração da lwIP (sem RTOS, IP fixo, temporizador de 1 ms) |
| `zzWatch_*.txt` | Variáveis para importar na janela Watch do CCS |

**O que muda entre o nó 1 e o nó 2:** só o `rede_config.h`.

| Projeto | `REDE_MEU_NO` | `REDE_OUTRO_NO` | IP |
|---|:---:|:---:|---|
| `MCU_No1` | 1 | 2 | 192.168.1.11 |
| `MCU_No2` | 2 | 1 | 192.168.1.12 |

---

## 🧰 Hardware e ferramentas

| Item | Uso |
|---|---|
| **MSP-EXP432E401Y** (2 placas) | Um MCU por nó. O programa fica gravado na flash. |
| **Switch Ethernet** e 2 cabos de rede | Ligam os MCUs. |
| **Code Composer Studio 21** | IDE para compilar e gravar. |
| **SimpleLink MSP432E4 SDK 4.20.00.12** | Bibliotecas e lwIP do MCU. |

---

## ▶️ Como usar

1. **Ligue os dois MCUs no switch** com os cabos de rede. Use um switch separado de outros equipamentos que usem os mesmos IPs.
2. **Importe os dois projetos no CCS** em *File → Import Projects*.
3. **Grave cada MCU** com o seu projeto (*Debug → Resume*).
4. **Importe o `zzWatch_*.txt`** de cada projeto na janela Watch.
5. **Teste:**
   - no nó 1, escreva `meu_valor = 3.25`;
   - no nó 2, deve aparecer `valor_do_outro = 3.25`;
   - no nó 1, deve aparecer `meu_valor_voltou = 3.25`.

   Depois faça o contrário, a partir do nó 2.

> 💬 Pela porta serial da placa (115200 bps), cada MCU mostra o número do nó e o IP ao ligar.

---

## 💡 LEDs

| LED | O que significa |
|---|---|
| **D1** | Pisca a 1 Hz quando o outro nó está conversando, e a 5 Hz sem ele |
| **D2** | Aceso quando o cabo de rede está ligado |
| **D3 / D4** | Link e atividade da Ethernet (feitos pelo hardware) |

---

## 📦 Protocolo

<details>
<summary><b>Mensagem de um nó</b> (14 palavras de 16 bits)</summary>

```
seq | flags | estado | aux | f[0] f[1] f[2] f[3] f[4]
```

| Campo | Uso |
|---|---|
| `seq` | Muda a cada publicação (1 ms). Se ficar parado por 10 ms, o nó é considerado caído. |
| `f[0]` | `meu_valor` |
| `f[1]` | Eco do valor recebido do outro nó |
| `aux` | Número do ping deste nó |
| `estado` | Eco do ping recebido do outro nó |

</details>

<details>
<summary><b>Datagrama UDP</b> (36 bytes, broadcast 192.168.1.255, porta 5000)</summary>

```
byte 0 'R' | 1 'D' | 2 versão | 3 nó | 4 flags | 5 0 | 6-7 seq | 8-35 mensagem
```

- Os valores de 16 bits vão com o byte menos significativo primeiro.
- A integridade é conferida pelo checksum do próprio UDP.
- Datagramas com tamanho, marca `'R' 'D'` ou versão diferentes são descartados.

</details>

Os detalhes estão nos comentários de `rede_protocolo.h`.

---

## 📄 Código de terceiros

Alguns arquivos são da **Texas Instruments** e mantêm as licenças originais nos cabeçalhos:

- `system_msp432e401y.c`, `gcc/startup_msp432e401y_gcc.c` e `msp432e401y.lds` (SimpleLink MSP432E4 SDK, licença BSD).
- `uartstdio`, `ustdlib`, `pinout` e `lwipopts.h` (licença TI para microcontroladores TI).
- A pilha **lwIP não está incluída**: o projeto usa a lwIP instalada com o SimpleLink SDK.
