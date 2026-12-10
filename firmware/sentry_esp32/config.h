/**
 * ============================================================
 * SENTRY — Configurações do Firmware ESP32
 * ============================================================
 * Preencha as credenciais da sua rede e o IP do servidor
 * antes de gravar o código na placa ESP32.
 */

#ifndef CONFIG_H
#define CONFIG_H

// ─── REDE Wi-Fi (2.4 GHz) ───────────────────────────────────────────────────
// Insira o nome da sua rede Wi-Fi e a senha:
#define WIFI_SSID "SUA_REDE_WIFI"
#define WIFI_PASSWORD "SUA_SENHA_WIFI"

// ─── SERVIDOR SENTRY (API / BANCO DE DADOS) ──────────────────────────────────
// Endereço IP do computador onde o servidor SENTRY está rodando na mesma rede.
// Exemplo: "http://192.168.1.100:3000"
// Dica: No Windows, digite 'ipconfig' no terminal PowerShell/CMD para ver seu
// IPv4.
#define SERVER_URL "http://SEU_IP_LOCAL:3000"

// ─── IDENTIFICAÇÃO E AUTENTICAÇÃO DO DISPOSITIVO
// ────────────────────────────── Identificador cadastrado no banco de dados
// (coleção 'devices' no Firebase)
#define DEVICE_ID "ESP32-ELETRO-A"
#define DEVICE_LOCAL "Lab Eletro A"

// Chave Secreta de API (Token único do dispositivo no banco)
// Esta chave deve corresponder ao hash gravado no banco de dados.
// Token padrão demonstrativo para ESP32-ELETRO-A:
#define DEVICE_API_KEY "sentry_esp32_secret_token_lab_a_2026"

// Versão do firmware enviada nas mensagens de telemetria
#define FIRMWARE_VERSION "1.0.0"

// ─── MAPEAMENTO DE PINOS DO HARDWARE (GPIOs) ─────────────────────────────────
// Atuador de Energia (Relé IN1 na porta D33 + LED na porta D25) e Sinalizadores
#define PINO_RELE 33 // Relé IN1 (pino D33)
#define PINO_LED_OK                                                            \
  25 // LED indicador / carga na porta D25 (Cartão Autorizado / Energia Ligada)
#define PINO_LED_ERRO                                                          \
  32 // LED Vermelho (Acesso Negado / Falha — movido para D32 para liberar D33)
#define PINO_BUZZER 26 // Buzzer sonoro piezoelétrico (pino D26)

// Lógica de acionamento do módulo relé (troque HIGH/LOW se o seu módulo for
// Active-LOW)
#define RELE_NIVEL_LIGADO HIGH
#define RELE_NIVEL_DESLIGADO LOW

// Módulo Leitor RFID RC522 (Interface SPI customizada no ESP32)
#define PINO_RFID_RST 5   // RST  (pino D5)
#define PINO_RFID_MISO 12 // MISO / MI (pino D12)
#define PINO_RFID_MOSI 14 // MOSI / MDSI (pino D14)
#define PINO_RFID_SCK 13  // SCK  (pino D13)
#define PINO_RFID_SS 27   // SDA / SS (pino D27)

// ─── TEMPOS E INTERVALOS ─────────────────────────────────────────────────────
#define INTERVALO_CHECAGEM_PRESENCA_MS                                         \
  250 // Frequência de verificação contínua do cartão encaixado
#define MAX_FALHAS_PRESENCA                                                    \
  4 // Leituras falhas seguidas antes de desligar (~1s anti-oscilação)
#define DEBOUNCE_NEGADO_MS                                                     \
  2500 // Intervalo mínimo entre tentativas de cartão não autorizado
#define HEARTBEAT_INTERVALO_MS                                                 \
  60000                      // Envio de pulso de vida ao banco (a cada 60s)
#define HTTP_TIMEOUT_MS 5000 // Timeout máximo para resposta da API

#endif // CONFIG_H
