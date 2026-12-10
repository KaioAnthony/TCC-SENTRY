/**
 * ============================================================
 *  SENTRY — Sistema de Controle de Acesso IoT
 *  Firmware ESP32 — Arduino IDE
 * ============================================================
 *
 *  TCC SENAI — Desenvolvimento de Sistemas & Eletroeletrônica
 *
 *  Recursos integrados com o Banco de Dados (Firebase Cloud Firestore):
 *    1. Autorização Centralizada de Acesso RFID via API REST
 *    2. Confirmação Física de Abertura (/api/v1/device/confirm-open)
 *    3. Telemetria e Heartbeat periódico para monitoramento ONLINE (/heartbeat)
 *    4. Sincronização do histórico de acessos reais do banco no painel local
 *    5. Leitura de cartões RFID físicos via MFRC522 (RC522)
 *    6. Simulador de leitura via Monitor Serial e via Painel Web local
 *
 *  Bibliotecas necessárias (Instalar pelo Gerenciador da Arduino IDE):
 *    - "MFRC522" por GithubCommunity (para o leitor RFID RC522)
 *    - "ArduinoJson" por Benoit Blanchon (versão 6 ou 7)
 *    - "WiFi", "HTTPClient", "WebServer", "SPI" (já inclusas no ESP32 Core)
 *
 *  Placa: "ESP32 Dev Module"
 *  Velocidade do Serial Monitor: 115200 baud
 * ============================================================
 */

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <MFRC522.h>
#include <SPI.h>
#include <WebServer.h>
#include <WiFi.h>

// Tenta carregar o arquivo externo config.h (se estiver na mesma pasta).
// Caso o código tenha sido copiado para um sketch avulso, usa as configurações
// abaixo:
#if __has_include("config.h")
#include "config.h"
#else
  // ─── CONFIGURAÇÕES EMBARCADAS DE CONTINGÊNCIA ──────────────────────────────
#define WIFI_SSID "EDU914LAB2PC33 3151"
#define WIFI_PASSWORD "c20@7K46"
#define SERVER_URL "http://192.168.137.1:3000"
#define DEVICE_ID "ESP32-ELETRO-A"
#define DEVICE_LOCAL "Lab Eletro A"
#define DEVICE_API_KEY "sentry_esp32_secret_token_lab_a_2026"
#define FIRMWARE_VERSION "1.0.0"

  // Pinos do Hardware
#define PINO_RELE 33
#define PINO_LED_OK 25
#define PINO_LED_ERRO 32
#define PINO_BUZZER 26
#define RELE_NIVEL_LIGADO HIGH
#define RELE_NIVEL_DESLIGADO LOW

#define PINO_RFID_RST 5
#define PINO_RFID_MISO 12
#define PINO_RFID_MOSI 14
#define PINO_RFID_SCK 13
#define PINO_RFID_SS 27

  // Temporizadores
#define INTERVALO_CHECAGEM_PRESENCA_MS 250
#define MAX_FALHAS_PRESENCA 4
#define DEBOUNCE_NEGADO_MS 2500
#define HEARTBEAT_INTERVALO_MS 60000
#define HTTP_TIMEOUT_MS 5000
#endif

// ─── INSTÂNCIAS DE HARDWARE E SERVIDOR
// ─────────────────────────────────────────
WebServer server(80);
MFRC522 mfrc522(PINO_RFID_SS, PINO_RFID_RST);

// ─── CONTROLE DE ESTADO E TEMPORIZADORES
// ───────────────────────────────────────
unsigned long ultimoHeartbeatMs = 0;
unsigned long ultimoNegadoMs = 0;
unsigned long ultimaChecagemPresencaMs = 0;

bool energiaLigada = false;
bool cartaoFisicoInserido = false;
String uidAtivo = "";
String ultimoUidNegado = "";
int falhasConsecutivasLeitura = 0;

// Buffer em memória para registros recentes locais (fallback caso offline)
struct RegistroLocal {
  int id;
  String cartao;
  String usuario;
  String horario;
  String resultado;
};

#define MAX_LOGS_LOCAIS 10
RegistroLocal logsLocais[MAX_LOGS_LOCAIS];
int totalLogsLocais = 0;

// ─── INTERFACE WEB EMBARCADA (HTML/CSS/JS)
// ────────────────────────────────────
const char pagina_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="pt-BR">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>SENTRY — Dispositivo IoT ESP32</title>
  <style>
    * { box-sizing: border-box; margin: 0; padding: 0; font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif; }
    body { background-color: #f0f4f8; color: #1e293b; padding: 20px; }
    .container { max-width: 980px; margin: 0 auto; background: #fff; border-radius: 12px; padding: 28px; box-shadow: 0 4px 20px rgba(0,0,0,0.08); }
    .header { display: flex; justify-content: space-between; align-items: center; border-bottom: 2px solid #e2e8f0; padding-bottom: 16px; margin-bottom: 24px; flex-wrap: wrap; gap: 10px; }
    .header h1 { font-size: 1.35rem; color: #1e293b; display: flex; align-items: center; gap: 8px; }
    .header h1 span { color: #4f46e5; }
    .badges { display: flex; gap: 8px; align-items: center; }
    .badge { font-size: 0.75rem; padding: 5px 12px; border-radius: 20px; font-weight: 700; }
    .badge-primary { background: #ede9fe; color: #4338ca; }
    .badge-online { background: #d1fae5; color: #065f46; }
    .badge-offline { background: #fee2e2; color: #991b1b; }
    
    .cards { display: grid; grid-template-columns: repeat(auto-fit, minmax(180px, 1fr)); gap: 14px; margin-bottom: 24px; }
    .card { background: #f8fafc; border: 1px solid #e2e8f0; border-radius: 10px; padding: 14px 18px; }
    .card .label { font-size: 0.72rem; color: #64748b; text-transform: uppercase; font-weight: 600; letter-spacing: 0.5px; }
    .card .value { font-size: 1.25rem; font-weight: 700; color: #1e293b; margin-top: 4px; word-break: break-all; }
    .card .value.ok { color: #059669; }
    .card .value.negado { color: #dc2626; }

    /* Seção de Teste / Simulação */
    .sim-box { background: #f8fafc; border: 1px dashed #cbd5e1; border-radius: 10px; padding: 16px; margin-bottom: 24px; }
    .sim-box h3 { font-size: 0.9rem; color: #334155; margin-bottom: 8px; display: flex; align-items: center; gap: 6px; }
    .sim-form { display: flex; gap: 10px; flex-wrap: wrap; }
    .sim-form input { flex: 1; min-width: 200px; padding: 8px 12px; border: 1px solid #cbd5e1; border-radius: 6px; font-size: 0.88rem; text-transform: uppercase; }
    .sim-form button { background: #4f46e5; color: #fff; border: none; padding: 8px 16px; border-radius: 6px; font-size: 0.88rem; font-weight: 600; cursor: pointer; transition: 0.2s; }
    .sim-form button:hover { background: #4338ca; }
    .sim-feedback { margin-top: 8px; font-size: 0.82rem; font-weight: 600; }

    h2 { font-size: 1rem; color: #475569; margin-bottom: 12px; padding-bottom: 8px; border-bottom: 1px solid #e2e8f0; }
    table { width: 100%; border-collapse: collapse; margin-top: 6px; }
    th, td { text-align: left; padding: 10px 12px; border-bottom: 1px solid #f1f5f9; font-size: 0.85rem; }
    th { background: #f8fafc; color: #64748b; text-transform: uppercase; font-size: 0.75rem; letter-spacing: 0.4px; }
    tr:hover { background: #f8fafc; }
    .resultado { padding: 3px 10px; border-radius: 12px; font-size: 0.72rem; font-weight: 700; display: inline-block; }
    .resultado.permitido { background: #d1fae5; color: #065f46; }
    .resultado.negado    { background: #fee2e2; color: #991b1b; }

    .footer { margin-top: 24px; text-align: center; font-size: 0.78rem; color: #94a3b8; }
  </style>
</head>
<body>
  <div class="container">
    <div class="header">
      <h1>🛡️ <span>SENTRY</span> — Dispositivo IoT (ESP32)</h1>
      <div class="badges">
        <span class="badge badge-primary" id="device-id">Carregando...</span>
        <span class="badge badge-online" id="db-status">BANCO CONECTADO</span>
      </div>
    </div>

    <div class="cards">
      <div class="card">
        <div class="label">Sala Monitorada</div>
        <div class="value" id="device-local">—</div>
      </div>
      <div class="card">
        <div class="label">IP do ESP32</div>
        <div class="value" id="device-ip">—</div>
      </div>
      <div class="card">
        <div class="label">Servidor SENTRY (DB)</div>
        <div class="value" style="font-size:0.95rem; font-weight:600;" id="server-url">—</div>
      </div>
      <div class="card">
        <div class="label">Acessos Permitidos</div>
        <div class="value ok" id="total-permitidos">0</div>
      </div>
      <div class="card">
        <div class="label">Acessos Negados</div>
        <div class="value negado" id="total-negados">0</div>
      </div>
    </div>

    <!-- Simulador Rápido de Cartão RFID -->
    <div class="sim-box">
      <h3>💳 Testar Leitura de Cartão RFID no Banco de Dados</h3>
      <div class="sim-form">
        <input type="text" id="sim-uid" placeholder="Ex: 00A1B2C3D4 (José) ou 11E2F3A4B5 (Ronaldo)" value="00A1B2C3D4">
        <button onclick="simularLeitura()">Verificar Permissão no Banco</button>
      </div>
      <div class="sim-feedback" id="sim-msg"></div>
    </div>

    <h2>Histórico de Acessos Recentes (Sincronizado do Banco)</h2>
    <table>
      <thead>
        <tr>
          <th>#</th>
          <th>UID Cartão</th>
          <th>Usuário Vinculado</th>
          <th>Horário (Evento)</th>
          <th>Decisão</th>
        </tr>
      </thead>
      <tbody id="tabela-acessos">
        <tr><td colspan="5" style="text-align:center;">Carregando histórico do banco de dados...</td></tr>
      </tbody>
    </table>

    <div class="footer">
      SENTRY IoT Firmware 1.0 — Integração com Google Cloud Firestore & ESP32 © 2026
    </div>
  </div>

  <script>
    function carregarStatus() {
      fetch('/api/status')
        .then(res => res.json())
        .then(data => {
          document.getElementById('device-id').textContent    = data.device_id;
          document.getElementById('device-local').textContent = data.local;
          document.getElementById('device-ip').textContent    = data.ip;
          document.getElementById('server-url').textContent   = data.server_url;
          if (data.db_connected) {
            document.getElementById('db-status').className = 'badge badge-online';
            document.getElementById('db-status').textContent = 'BANCO CONECTADO';
          } else {
            document.getElementById('db-status').className = 'badge badge-offline';
            document.getElementById('db-status').textContent = 'SERVIDO OFFLINE';
          }
        })
        .catch(() => {
          document.getElementById('db-status').className = 'badge badge-offline';
          document.getElementById('db-status').textContent = 'FALHA DE COMUNICAÇÃO';
        });
    }

    function carregarAcessos() {
      fetch('/api/acessos')
        .then(res => res.json())
        .then(data => {
          const tbody = document.getElementById('tabela-acessos');
          tbody.innerHTML = '';
          if (!data || data.length === 0) {
            tbody.innerHTML = '<tr><td colspan="5" style="text-align:center;">Nenhum registro encontrado no banco de dados.</td></tr>';
            return;
          }

          let permitidos = 0;
          let negados = 0;

          data.forEach(reg => {
            const classe = (reg.resultado || '').toLowerCase() === 'permitido' ? 'permitido' : 'negado';
            if (classe === 'permitido') permitidos++;
            else negados++;

            const tr = document.createElement('tr');
            tr.innerHTML = `
              <td>#${reg.id}</td>
              <td><code>${reg.cartao}</code></td>
              <td><strong>${reg.usuario}</strong></td>
              <td>${reg.horario}</td>
              <td><span class="resultado ${classe}">${reg.resultado}</span></td>
            `;
            tbody.appendChild(tr);
          });

          document.getElementById('total-permitidos').textContent = permitidos;
          document.getElementById('total-negados').textContent    = negados;
        })
        .catch(() => {
          document.getElementById('tabela-acessos').innerHTML =
            '<tr><td colspan="5" style="text-align:center;color:#dc2626;">Erro ao sincronizar com o banco de dados.</td></tr>';
        });
    }

    function simularLeitura() {
      const uid = document.getElementById('sim-uid').value.trim();
      const msg = document.getElementById('sim-msg');
      if (!uid) return;

      msg.style.color = '#4f46e5';
      msg.textContent = 'Enviando UID para autorização no banco...';

      fetch('/api/simular-leitura?uid=' + encodeURIComponent(uid))
        .then(res => res.json())
        .then(res => {
          if (res.decision === 'APPROVED') {
            msg.style.color = '#059669';
            msg.textContent = '✅ Acesso APROVADO pelo Banco! Relé LIGADO (LED na porta D25 aceso). Motivo: ' + res.reason_code;
          } else {
            msg.style.color = '#dc2626';
            msg.textContent = '❌ Acesso NEGADO pelo Banco! Motivo: ' + res.reason_code;
          }
          setTimeout(carregarAcessos, 1500);
        })
        .catch(err => {
          msg.style.color = '#dc2626';
          msg.textContent = 'Erro ao se comunicar com o microcontrolador ESP32.';
        });
    }

    carregarStatus();
    carregarAcessos();
    setInterval(carregarAcessos, 10000); // Atualiza os logs a cada 10 segundos
  </script>
</body>
</html>
)rawliteral";

// ─────────────────────────────────────────────────────────────────────────────
//  FEEDBACK DE HARDWARE: SINALIZAÇÃO E ATUAÇÃO FÍSICA (RELÉ -> LED D25)
// ─────────────────────────────────────────────────────────────────────────────

void enviarFimSessao(const String &motivo);

void ligarEnergia(const String &uid, bool fisico) {
  bool estavaDesligada = !energiaLigada;

  digitalWrite(PINO_LED_OK, HIGH);
  digitalWrite(PINO_LED_ERRO, LOW);
  digitalWrite(PINO_RELE, RELE_NIVEL_LIGADO);

  energiaLigada = true;
  cartaoFisicoInserido = fisico;
  uidAtivo = uid;
  ultimoUidNegado = "";
  falhasConsecutivasLeitura = 0;
  ultimaChecagemPresencaMs = millis();

  if (estavaDesligada) {
    // Beep duplo de confirmação ao inserir cartão válido
    digitalWrite(PINO_BUZZER, HIGH);
    delay(80);
    digitalWrite(PINO_BUZZER, LOW);
    delay(60);
    digitalWrite(PINO_BUZZER, HIGH);
    delay(80);
    digitalWrite(PINO_BUZZER, LOW);
  }

  Serial.printf("[ATUADOR] Relé LIGADO (D%d) -> LED energizado! (Cartão: %s)\n",
                PINO_RELE, uid.c_str());
}

void desligarEnergia(const String &motivo) {
  bool estavaLigada = energiaLigada;

  digitalWrite(PINO_RELE, RELE_NIVEL_DESLIGADO);
  digitalWrite(PINO_LED_OK, LOW);

  energiaLigada = false;
  cartaoFisicoInserido = false;
  uidAtivo = "";
  falhasConsecutivasLeitura = 0;

  if (estavaLigada) {
    // Beep curto indicando corte de energia ao retirar o cartão
    digitalWrite(PINO_BUZZER, HIGH);
    delay(120);
    digitalWrite(PINO_BUZZER, LOW);
    Serial.printf("[ATUADOR] Relé DESLIGADO (D%d) -> LED desligado (%s).\n",
                  PINO_RELE, motivo.c_str());
    enviarFimSessao(motivo);
  }
}

void sinalizarNegado(const String &uid) {
  if (energiaLigada) {
    desligarEnergia("acesso negado");
  } else {
    digitalWrite(PINO_RELE, RELE_NIVEL_DESLIGADO);
    digitalWrite(PINO_LED_OK, LOW);
  }

  digitalWrite(PINO_LED_ERRO, HIGH);
  ultimoNegadoMs = millis();
  if (uid.length() > 0) {
    ultimoUidNegado = uid;
  }

  // Beep longo de recusa
  digitalWrite(PINO_BUZZER, HIGH);
  delay(600);
  digitalWrite(PINO_BUZZER, LOW);

  delay(600);
  digitalWrite(PINO_LED_ERRO, LOW);
  Serial.println("[ATUADOR] Acesso negado. Relé mantido DESLIGADO.");
}

// ─────────────────────────────────────────────────────────────────────────────
//  COMUNICAÇÃO COM O BACKEND / BANCO DE DADOS (CLOUD FIRESTORE)
// ─────────────────────────────────────────────────────────────────────────────

/**
 * Registra localmente no buffer a tentativa para caso de fallback
 */
void adicionarLogLocal(int id, String cartao, String usuario, String horario,
                       String resultado) {
  if (totalLogsLocais < MAX_LOGS_LOCAIS) {
    logsLocais[totalLogsLocais++] = {id, cartao, usuario, horario, resultado};
  } else {
    for (int i = 0; i < MAX_LOGS_LOCAIS - 1; i++) {
      logsLocais[i] = logsLocais[i + 1];
    }
    logsLocais[MAX_LOGS_LOCAIS - 1] = {id, cartao, usuario, horario, resultado};
  }
}

/**
 * Envia confirmação física de abertura após o relé disparar
 */
void enviarConfirmacaoAbertura(String requestId) {
  if (WiFi.status() != WL_CONNECTED)
    return;

  HTTPClient http;
  String url = String(SERVER_URL) + "/api/v1/device/confirm-open";
  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-Device-Api-Key", DEVICE_API_KEY);
  http.setTimeout(HTTP_TIMEOUT_MS);

  String payload = "{\"device_id\":\"" + String(DEVICE_ID) +
                   "\",\"request_id\":\"" + requestId + "\"}";
  int code = http.POST(payload);
  if (code == 200) {
    Serial.println(
        "[CONFIRM-OPEN] Abertura física confirmada no banco com sucesso!");
  } else {
    Serial.printf("[CONFIRM-OPEN] Aviso: Falha ao reportar confirmação física "
                  "(HTTP %d)\n",
                  code);
  }
  http.end();
}

/**
 * Notifica o servidor que o cartão foi retirado e a sala parou de ser usada
 */
void enviarFimSessao(const String &motivo) {
  if (WiFi.status() != WL_CONNECTED)
    return;

  HTTPClient http;
  String url = String(SERVER_URL) + "/api/v1/device/session-end";
  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-Device-Api-Key", DEVICE_API_KEY);
  http.setTimeout(HTTP_TIMEOUT_MS);

  String cleanReason = motivo;
  cleanReason.replace("\"", "'");
  String payload = "{\"device_id\":\"" + String(DEVICE_ID) +
                   "\",\"reason\":\"" + cleanReason + "\"}";
  int code = http.POST(payload);
  if (code == 200) {
    Serial.println("[SESSÃO] Encerramento de uso da sala registrado no banco.");
  } else {
    Serial.printf("[SESSÃO] Aviso ao encerrar uso da sala (HTTP %d)\n", code);
  }
  http.end();
}

/**
 * Envia o batimento periódico (heartbeat) para o banco de dados
 */
void enviarHeartbeat() {
  if (WiFi.status() != WL_CONNECTED)
    return;

  HTTPClient http;
  String url = String(SERVER_URL) + "/api/v1/device/heartbeat";
  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-Device-Api-Key", DEVICE_API_KEY);
  http.setTimeout(HTTP_TIMEOUT_MS);

  String payload = "{\"device_id\":\"" + String(DEVICE_ID) +
                   "\",\"firmware_version\":\"" + String(FIRMWARE_VERSION) +
                   "\"}";
  int code = http.POST(payload);
  if (code == 200) {
    Serial.println(
        "[HEARTBEAT] Pulso registrado no banco de dados. Status: ONLINE");
  } else {
    Serial.printf("[HEARTBEAT] Falha no registro do pulso de vida (HTTP %d)\n",
                  code);
  }
  http.end();
}

/**
 * Converte os bytes do UID atualmente lido pelo MFRC522 em String Hex maiúscula
 */
String lerUidHex() {
  String uidLido = "";
  for (byte i = 0; i < mfrc522.uid.size; i++) {
    if (mfrc522.uid.uidByte[i] < 0x10)
      uidLido += "0";
    uidLido += String(mfrc522.uid.uidByte[i], HEX);
  }
  uidLido.toUpperCase();
  return uidLido;
}

/**
 * Processa a leitura de uma credencial RFID consultando a regra de negócio e o
 * banco
 */
String processarAcesso(String uid, bool origemFisica) {
  uid.toUpperCase();
  uid.trim();

  Serial.println(
      "\n------------------------------------------------------------");
  Serial.printf("[RFID] Cartão detectado. UID: %s\n", uid.c_str());

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[SEGURANÇA] Sem conexão Wi-Fi. Política Fail-Secure: "
                   "Acesso RECUSADO.");
    sinalizarNegado(uid);
    return "{\"decision\":\"DENIED\",\"reason_code\":\"NETWORK_OFFLINE\"}";
  }

  // Gera identificador único da requisição (Idempotência e Auditoria)
  String requestId = String(DEVICE_ID) + "-" + String(millis()) + "-" +
                     String(random(1000, 9999));

  HTTPClient http;
  String url = String(SERVER_URL) + "/api/v1/device/access-requests";
  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-Device-Api-Key", DEVICE_API_KEY);
  http.setTimeout(HTTP_TIMEOUT_MS);

  String requestJson = "{\"device_id\":\"" + String(DEVICE_ID) +
                       "\",\"rfid_uid\":\"" + uid + "\",\"request_id\":\"" +
                       requestId + "\"}";

  Serial.printf("[HTTP POST] Enviando ao servidor: %s\n", url.c_str());
  int httpCode = http.POST(requestJson);
  String responseBody = http.getString();
  http.end();

  Serial.printf("[HTTP] Código de resposta: %d | Resposta: %s\n", httpCode,
                responseBody.c_str());

  if (httpCode == 200) {
    // Processamento do JSON retornado pelo backend
    DynamicJsonDocument doc(512);
    DeserializationError err = deserializeJson(doc, responseBody);

    const char *decision = doc["decision"] | "DENIED";
    const char *reasonCode = doc["reason_code"] | "UNKNOWN_RESPONSE";

    if (strcmp(decision, "APPROVED") == 0) {
      Serial.printf("[DECISÃO BANCO] ACESSO AUTORIZADO! Motivo: %s\n",
                    reasonCode);
      adicionarLogLocal(doc["log_id"] | (totalLogsLocais + 1), uid,
                        "Usuário Autorizado", "Agora", "Permitido");

      // Liga o relé da contatora (mantém ligado enquanto o cartão estiver inserido)
      ligarEnergia(uid, origemFisica);
      enviarConfirmacaoAbertura(requestId);
      return responseBody;
    } else {
      Serial.printf("[DECISÃO BANCO] ACESSO NEGADO! Motivo: %s\n", reasonCode);
      adicionarLogLocal(doc["log_id"] | (totalLogsLocais + 1), uid,
                        "Crachá Negado", "Agora", "Negado");
      sinalizarNegado(uid);
      return responseBody;
    }
  } else {
    Serial.printf("[AVISO] Servidor central inacessível (HTTP %d). Ativando "
                  "Modo de Contingência Offline...\n",
                  httpCode);

    // ─── MODO DE CONTINGÊNCIA OFFLINE (CACHE LOCAL DE SEGURANÇA)
    // ─────────────── Quando o servidor está temporariamente inacessível, o
    // ESP32 consulta as credenciais mestras em memória local para não travar o
    // acesso físico:
    if (uid == "00A1B2C3D4") {
      Serial.println(
          "[CONTINGÊNCIA] Cartão Autorizado: Prof. José Pereira (00A1B2C3D4)");
      adicionarLogLocal(totalLogsLocais + 1, uid, "Prof. José (Contingência)",
                        "Agora", "Permitido");
      ligarEnergia(uid, origemFisica);
      return "{\"decision\":\"APPROVED\",\"reason_code\":\"CONTINGENCY_ACCESS_"
             "GRANTED\",\"message\":\"Acesso Autorizado em Modo de "
             "Contingência (Servidor Offline)\"}";
    } else if (uid == "11E2F3A4B5") {
      Serial.println("[CONTINGÊNCIA] Cartão Autorizado: Prof. Ronaldo Garcia "
                     "(11E2F3A4B5)");
      adicionarLogLocal(totalLogsLocais + 1, uid,
                        "Prof. Ronaldo (Contingência)", "Agora", "Permitido");
      ligarEnergia(uid, origemFisica);
      return "{\"decision\":\"APPROVED\",\"reason_code\":\"CONTINGENCY_ACCESS_"
             "GRANTED\",\"message\":\"Acesso Autorizado em Modo de "
             "Contingência (Servidor Offline)\"}";
    } else {
      Serial.printf("[CONTINGÊNCIA] Cartão não autorizado no cache local: %s\n",
                    uid.c_str());
      adicionarLogLocal(totalLogsLocais + 1, uid, "Desconhecido", "Agora",
                        "Negado");
      sinalizarNegado(uid);
      return "{\"decision\":\"DENIED\",\"reason_code\":\"UNKNOWN_CARD_"
             "OFFLINE\",\"message\":\"Cartão não autorizado ou não cadastrado "
             "no cache local\"}";
    }
  }
}

// ─────────────────────────────────────────────────────────────────────────────
//  ROTAS DO SERVIDOR WEB LOCAL DO ESP32
// ─────────────────────────────────────────────────────────────────────────────

// GET / → Painel HTML
void handleRoot() { server.send(200, "text/html", pagina_html); }

// GET /api/status → Telemetria e diagnóstico do dispositivo
void handleApiStatus() {
  bool dbConnected = (WiFi.status() == WL_CONNECTED);

  String json = "{";
  json += "\"device_id\":\"" + String(DEVICE_ID) + "\",";
  json += "\"local\":\"" + String(DEVICE_LOCAL) + "\",";
  json += "\"ip\":\"" + WiFi.localIP().toString() + "\",";
  json += "\"server_url\":\"" + String(SERVER_URL) + "\",";
  json += "\"rssi\":" + String(WiFi.RSSI()) + ",";
  json += "\"energia_ligada\":" + String(energiaLigada ? "true" : "false") + ",";
  json += "\"uid_ativo\":\"" + uidAtivo + "\",";
  json += "\"db_connected\":" + String(dbConnected ? "true" : "false");
  json += "}";

  server.send(200, "application/json", json);
}

// GET /api/acessos → Consulta logs reais do banco de dados e repassa para o
// painel
void handleApiAcessos() {
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    String url = String(SERVER_URL) +
                 "/api/v1/device/recent-logs?device_id=" + String(DEVICE_ID);
    http.begin(url);
    http.addHeader("X-Device-Api-Key", DEVICE_API_KEY);
    http.setTimeout(HTTP_TIMEOUT_MS);

    int code = http.GET();
    if (code == 200) {
      String payload = http.getString();
      http.end();

      DynamicJsonDocument doc(4096);
      deserializeJson(doc, payload);

      if (doc["success"] && doc["data"]["device_logs"]) {
        String logsJson;
        serializeJson(doc["data"]["device_logs"], logsJson);
        server.send(200, "application/json", logsJson);
        return;
      }
    }
    http.end();
  }

  // Fallback caso o servidor esteja fora: retorna os logs locais
  String json = "[";
  for (int i = 0; i < totalLogsLocais; i++) {
    json += "{";
    json += "\"id\":" + String(logsLocais[i].id) + ",";
    json += "\"cartao\":\"" + logsLocais[i].cartao + "\",";
    json += "\"usuario\":\"" + logsLocais[i].usuario + "\",";
    json += "\"horario\":\"" + logsLocais[i].horario + "\",";
    json += "\"resultado\":\"" + logsLocais[i].resultado + "\"";
    json += "}";
    if (i < totalLogsLocais - 1)
      json += ",";
  }
  json += "]";
  server.send(200, "application/json", json);
}

// GET /api/simular-leitura?uid=00A1B2C3D4 → Teste de leitura via navegador
void handleSimularLeitura() {
  if (!server.hasArg("uid")) {
    server.send(400, "application/json",
                "{\"error\":\"Parâmetro 'uid' ausente.\"}");
    return;
  }
  String uid = server.arg("uid");
  String resultado = processarAcesso(uid, false);
  server.send(200, "application/json", resultado);
}

void handleNotFound() {
  server.send(404, "text/plain", "404: Rota não encontrada no ESP32.");
}

// ─────────────────────────────────────────────────────────────────────────────
//  SETUP
// ─────────────────────────────────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println(
      "\n============================================================");
  Serial.println("🛡️  SENTRY — INICIALIZANDO FIRMWARE IOT ESP32");
  Serial.println(
      "============================================================");

  // Configuração dos pinos de atuadores e sensores
  pinMode(PINO_RELE, OUTPUT);
  pinMode(PINO_LED_OK, OUTPUT);
  pinMode(PINO_LED_ERRO, OUTPUT);
  pinMode(PINO_BUZZER, OUTPUT);

  // Garante relé desligado e LEDs apagados no boot (Fail-Secure)
  digitalWrite(PINO_RELE, RELE_NIVEL_DESLIGADO);
  digitalWrite(PINO_LED_OK, LOW);
  digitalWrite(PINO_LED_ERRO, LOW);
  digitalWrite(PINO_BUZZER, LOW);
  Serial.printf("[HARDWARE] Relé do LED inicializado no GPIO %d (DESLIGADO).\n",
                PINO_RELE);

  // Inicializa barramento SPI com os pinos customizados e o leitor RFID RC522
  SPI.begin(PINO_RFID_SCK, PINO_RFID_MISO, PINO_RFID_MOSI, PINO_RFID_SS);
  mfrc522.PCD_Init();
  delay(50);
  byte rfidVersao = mfrc522.PCD_ReadRegister(MFRC522::VersionReg);
  if (rfidVersao == 0x00 || rfidVersao == 0xFF) {
    Serial.println("[HARDWARE] AVISO: Leitor RFID MFRC522 não respondeu no SPI "
                   "(verifique conexões e alimentação 3.3V).");
  } else {
    Serial.printf("[HARDWARE] Leitor RFID MFRC522 inicializado (Versão: 0x%02X).\n",
                  rfidVersao);
  }

  // Conexão Wi-Fi com as credenciais definidas em config.h
  Serial.printf("[WIFI] Conectando à rede: %s ", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  int tentativas = 0;
  while (WiFi.status() != WL_CONNECTED && tentativas < 25) {
    delay(500);
    Serial.print(".");
    tentativas++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n[WIFI] Conexão estabelecida com sucesso!");
    Serial.printf("[WIFI] Endereço IP atribuído: http://%s\n",
                  WiFi.localIP().toString().c_str());
    Serial.printf("[CONFIG] Servidor Backend SENTRY configurado em: %s\n",
                  SERVER_URL);
    Serial.printf("[CONFIG] Dispositivo ID: %s (%s)\n", DEVICE_ID,
                  DEVICE_LOCAL);

    // Envia o primeiro heartbeat e garante que sessões antigas após queda de energia sejam encerradas
    enviarHeartbeat();
    enviarFimSessao("DEVICE_REBOOT");
  } else {
    Serial.println("\n[WIFI] AVISO: Não foi possível conectar ao Wi-Fi. "
                   "Verifique config.h");
    Serial.println(
        "[MODO] O sistema continuará operando e tentará reconectar.");
  }

  // Configuração das rotas do Web Server local
  server.on("/", handleRoot);
  server.on("/api/status", handleApiStatus);
  server.on("/api/acessos", handleApiAcessos);
  server.on("/api/simular-leitura", handleSimularLeitura);
  server.onNotFound(handleNotFound);

  server.begin();
  Serial.println("[HTTP] Servidor local do ESP32 ativo na porta 80.");
  Serial.println("[PRONTO] Encaixe um cartão RFID no leitor para ligar a energia "
                 "(ou digite UID / REMOVER no Serial).");
  Serial.println(
      "============================================================\n");
}

// ─────────────────────────────────────────────────────────────────────────────
//  LOOP PRINCIPAL (MODO PORTA-CARTÃO CONTÍNUO DE HOTEL)
// ─────────────────────────────────────────────────────────────────────────────
void loop() {
  // Trata conexões HTTP de clientes ao painel local do ESP32
  server.handleClient();

  unsigned long agora = millis();

  // 1. Heartbeat periódico para manter o status ONLINE no banco de dados
  if (agora - ultimoHeartbeatMs >= HEARTBEAT_INTERVALO_MS) {
    ultimoHeartbeatMs = agora;
    enviarHeartbeat();
  }

  // 2. Leitura Contínua via Hardware Físico RFID (MFRC522)
  if (!cartaoFisicoInserido) {
    // Aguardando inserção de um cartão no leitor
    if (mfrc522.PICC_IsNewCardPresent() && mfrc522.PICC_ReadCardSerial()) {
      String uidLido = lerUidHex();
      mfrc522.PICC_HaltA();
      mfrc522.PCD_StopCrypto1();

      // Evita disparos repetidos caso um cartão negado fique apoiado no leitor
      if (uidLido != ultimoUidNegado ||
          (agora - ultimoNegadoMs >= DEBOUNCE_NEGADO_MS)) {
        processarAcesso(uidLido, true);
      }
    }
  } else {
    // Cartão autorizado inserido: monitora continuamente se continua encaixado
    if (agora - ultimaChecagemPresencaMs >= INTERVALO_CHECAGEM_PRESENCA_MS) {
      ultimaChecagemPresencaMs = agora;

      byte bufferATQA[2];
      byte bufferSize = sizeof(bufferATQA);
      MFRC522::StatusCode wakeStatus =
          mfrc522.PICC_WakeupA(bufferATQA, &bufferSize);

      if ((wakeStatus == MFRC522::STATUS_OK ||
           wakeStatus == MFRC522::STATUS_COLLISION) &&
          mfrc522.PICC_ReadCardSerial()) {
        String uidAtual = lerUidHex();
        mfrc522.PICC_HaltA();
        mfrc522.PCD_StopCrypto1();

        if (uidAtual == uidAtivo) {
          falhasConsecutivasLeitura = 0; // Cartão segue encaixado -> mantém ligado
        } else {
          // Outro cartão foi inserido diretamente no lugar do anterior
          desligarEnergia("cartão substituído");
          processarAcesso(uidAtual, true);
        }
      } else {
        falhasConsecutivasLeitura++;
        if (falhasConsecutivasLeitura >= MAX_FALHAS_PRESENCA) {
          desligarEnergia("cartão retirado do leitor");
        }
      }
    }
  }

  // 3. Leitura via Monitor Serial (Permite testar cartões ou simular retirada)
  if (Serial.available() > 0) {
    String comando = Serial.readStringUntil('\n');
    comando.trim();
    if (comando.length() > 0) {
      String cmdUpper = comando;
      cmdUpper.toUpperCase();
      if (cmdUpper == "REMOVER" || cmdUpper == "RETIRAR" || cmdUpper == "OFF") {
        Serial.println("[SERIAL] Simulando retirada do cartão...");
        desligarEnergia("comando manual Serial");
      } else {
        Serial.printf("[SERIAL] UID digitado para teste: %s\n",
                      comando.c_str());
        processarAcesso(comando, false);
      }
    }
  }
}
