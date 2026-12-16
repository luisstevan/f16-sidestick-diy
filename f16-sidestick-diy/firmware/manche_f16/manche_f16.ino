// Manche F-16 - firmware v1.2 para Pro Micro (ATmega32U4, 5 V / 16 MHz)
// Placa na IDE: "Arduino Leonardo"
// Biblioteca: Joystick (ArduinoJoystickLibrary, Matthew Heironimus)
//
// HARDWARE (como foi soldado, dez/2026)
//   Eixos: 2 modulos Hall SS49E, saida AO
//          arfagem (pitch, frente/tras)      -> A1  = eixo Y
//          rolagem (roll, esquerda/direita)  -> A0  = eixo X
//          A calibracao (c) tambem "desmistura" os eixos: se mexer o pitch
//          mexe um pouco o sensor do roll (geometria do gimbal), o codigo corrige.
//   Botoes: 1 x MCP23017 no punho, endereco 0x20 (A0-A2 no GND, RESET no VCC)
//           SDA -> pino 2, SCL -> pino 3
//           Matriz 6 x 5 com diodos (lado do diodo com a faixa virado para o GPA)
//           Linhas = GPA0..GPA5, colunas = GPB0..GPB4
//
// Comandos no Monitor Serial (115200), digite a letra e Enter:
//   t  liga/desliga o modo teste (mostra o nome do botao apertado) - comeca LIGADO
//   c  calibracao guiada dos eixos (centro, frente, tras, direita, esquerda) e salvar
//   r  liga/desliga a leitura dos eixos na tela
//   s  verifica se o MCP23017 responde
//   z  zera so o centro (solte o manche) e salva. O centro tambem e acertado sozinho ao ligar.
//   h  ajuda

#include <Wire.h>
#include <EEPROM.h>
#include <Joystick.h>

// ================= Eixos =================
// Os sensores ficaram trocados na montagem: o de arfagem esta no A1.
const uint8_t PIN_PITCH = A1;   // Y (frente/tras)
const uint8_t PIN_ROLL  = A0;   // X (esquerda/direita)
const bool INVERT_X = false;    // troque para true se o eixo andar ao contrario no DCS
const bool INVERT_Y = false;

const uint8_t OVERSAMPLE  = 16;    // soma 16 leituras: 0..16368, menos ruido
const float   DEADZONE    = 0.05;  // zona morta no centro (5% do curso). Se o centro "escapar", aumente
const float   EDGE        = 0.03;  // ultimos 3% ja contam como 100% (garante chegar no fim)
const float   FILTER      = 0.35;  // 0..1, menor = mais suave e mais lento
const int16_t AXIS_MAX    = 4095;  // saida para o PC: 0..4095
const int16_t AXIS_CENTER = 2048;

// ================= Botoes (MCP23017) =================
const uint8_t MCP_ADDR    = 0x20;
const uint8_t NUM_ROWS    = 6;     // GPA0..GPA5
const uint8_t NUM_COLS    = 5;     // GPB0..GPB4
const uint8_t DEBOUNCE_MS = 5;

// Registradores do MCP23017 (modo BANK=0, o padrao)
const uint8_t REG_IODIRA = 0x00;
const uint8_t REG_IODIRB = 0x01;
const uint8_t REG_GPPUA  = 0x0C;
const uint8_t REG_GPPUB  = 0x0D;
const uint8_t REG_GPIOB  = 0x13;
const uint8_t REG_OLATA  = 0x14;

// ---- Fiacao REAL (como soldado) ----
// Linhas (GPA):  GPA0 = DMS   GPA1 = TMS   GPA2 = CMS
//                GPA3 = pickle/gatilho/paddle/pinky   GPA4 = missile step   GPA5 = Trim
// Colunas (GPB): GPB4 = cima   GPB1 = baixo   GPB2 = esquerda   GPB3 = direita   GPB0 = apertar
const uint8_t GPA_TMS = 1, GPA_DMS = 0, GPA_CMS = 2, GPA_MISC = 3, GPA_MSL = 4, GPA_TRIM = 5;
const uint8_t GPB_UP = 4, GPB_DOWN = 1, GPB_LEFT = 2, GPB_RIGHT = 3, GPB_PUSH = 0;

// ---- Numeracao dos botoes no PC / DCS ----
// A ordem desta lista = botao 1, 2, 3... no Windows e no DCS.
// Se trocar um fio de lugar, so mude o GPA_/GPB_ acima.
struct ButtonDef { uint8_t row, col; const char *name; };
const ButtonDef BUTTONS[] = {
  { GPA_TMS,  GPB_UP,    "TMS UP" },             //  1
  { GPA_TMS,  GPB_DOWN,  "TMS DOWN" },           //  2
  { GPA_TMS,  GPB_LEFT,  "TMS LEFT" },           //  3
  { GPA_TMS,  GPB_RIGHT, "TMS RIGHT" },          //  4
  { GPA_TMS,  GPB_PUSH,  "TMS PUSH" },           //  5
  { GPA_DMS,  GPB_UP,    "DMS UP" },             //  6
  { GPA_DMS,  GPB_DOWN,  "DMS DOWN" },           //  7
  { GPA_DMS,  GPB_LEFT,  "DMS LEFT" },           //  8
  { GPA_DMS,  GPB_RIGHT, "DMS RIGHT" },          //  9
  { GPA_DMS,  GPB_PUSH,  "DMS PUSH" },           // 10
  { GPA_CMS,  GPB_UP,    "CMS UP" },             // 11
  { GPA_CMS,  GPB_DOWN,  "CMS DOWN" },           // 12
  { GPA_CMS,  GPB_LEFT,  "CMS LEFT" },           // 13
  { GPA_CMS,  GPB_RIGHT, "CMS RIGHT" },          // 14
  { GPA_CMS,  GPB_PUSH,  "CMS PUSH" },           // 15
  { GPA_TRIM, GPB_UP,    "TRIM UP" },            // 16
  { GPA_TRIM, GPB_DOWN,  "TRIM DOWN" },          // 17
  { GPA_TRIM, GPB_LEFT,  "TRIM LEFT" },          // 18
  { GPA_TRIM, GPB_RIGHT, "TRIM RIGHT" },         // 19
  { GPA_TRIM, GPB_PUSH,  "TRIM PUSH" },          // 20
  { GPA_MISC, GPB_UP,    "WEAPON RELEASE" },     // 21 (pickle)
  { GPA_MISC, GPB_DOWN,  "TRIGGER STAGE 1" },    // 22
  { GPA_MISC, GPB_LEFT,  "TRIGGER STAGE 2" },    // 23
  { GPA_MISC, GPB_RIGHT, "PADDLE" },             // 24
  { GPA_MISC, GPB_PUSH,  "PINKY" },              // 25
  { GPA_MSL,  GPB_UP,    "MISSILE STEP" },       // 26
};
const uint8_t NUM_BUTTONS = sizeof(BUTTONS) / sizeof(BUTTONS[0]);

// ================= Joystick HID =================
Joystick_ Joystick(JOYSTICK_DEFAULT_REPORT_ID, JOYSTICK_TYPE_JOYSTICK,
                   NUM_BUTTONS, 0,          // botoes, hats (os hats vao como botoes)
                   true, true, false,       // X, Y, Z
                   false, false, false,     // Rx, Ry, Rz
                   false, false,            // rudder, throttle
                   false, false, false);    // accelerator, brake, steering

// ================= Calibracao (EEPROM) =================
// Guardamos o centro e 4 "setas": o quanto cada sensor muda quando o manche
// vai ate o batente em cada direcao. x = sensor do roll, y = sensor do pitch.
// Com isso o codigo separa os eixos mesmo que um sensor "veja" o outro movimento.
struct Vec { int16_t x, y; };
struct Cal { uint16_t magic; int16_t cx, cy; Vec fwd, back, right, left; };
const uint16_t CAL_MAGIC = 0xF019;   // mudou na v1.1: calibracao antiga e ignorada
Cal cal;
bool calibrated = false;

bool testMode = true;
bool printAxes = false;
bool mcpOk = false;
float filtX = 0, filtY = 0;

// ---------- Eixos ----------
int16_t readAxis(uint8_t pin) {
  uint16_t sum = 0;
  for (uint8_t i = 0; i < OVERSAMPLE; i++) sum += analogRead(pin);
  return sum;
}

// Resolve d = a*P + b*R (P = seta do pitch, R = seta do roll)
bool solve2(float dx, float dy, const Vec &p, const Vec &r, float &a, float &b) {
  float det = (float)p.x * r.y - (float)p.y * r.x;
  if (fabs(det) < 1.0) return false;
  a = (dx * r.y - dy * r.x) / det;
  b = ((float)p.x * dy - (float)p.y * dx) / det;
  return true;
}

// Transforma a leitura dos 2 sensores em pitch e roll separados.
// pitch: -1 = frente (batente), +1 = tras.  roll: -1 = esquerda, +1 = direita.
// Usa o "quadrante" certo (frente/tras x direita/esquerda), entao cada lado
// tem a sua propria escala e o batente sempre da 100%.
void unmix(float dx, float dy, float &pitch, float &roll) {
  const Vec *P[2] = { &cal.fwd, &cal.back };
  const Vec *R[2] = { &cal.right, &cal.left };
  float best = -1e9;
  pitch = roll = 0;
  for (uint8_t i = 0; i < 2; i++) {
    for (uint8_t j = 0; j < 2; j++) {
      float a, b;
      if (!solve2(dx, dy, *P[i], *R[j], a, b)) continue;
      float m = min(a, b);           // o quadrante certo e o que da a e b positivos
      if (m > best) {
        best = m;
        pitch = (i == 0) ? -a : a;
        roll  = (j == 0) ?  b : -b;
      }
    }
  }
}

// Zona morta no centro e garantia de chegar a 100%
float shape(float v) {
  float s = (v < 0) ? -1.0 : 1.0;
  v = fabs(v);
  v = (v - DEADZONE) / (1.0 - DEADZONE - EDGE);
  if (v < 0) v = 0;
  if (v > 1) v = 1;
  return s * v;
}

int16_t toAxis(float v, bool invert) {
  long out = (v < 0) ? AXIS_CENTER + (long)(v * AXIS_CENTER)
                     : AXIS_CENTER + (long)(v * (AXIS_MAX - AXIS_CENTER));
  out = constrain(out, 0, AXIS_MAX);
  return invert ? AXIS_MAX - out : out;
}

void averageBoth(int16_t &ax, int16_t &ay) {
  long sx = 0, sy = 0;
  for (uint8_t i = 0; i < 32; i++) {
    sx += readAxis(PIN_ROLL);
    sy += readAxis(PIN_PITCH);
    delay(5);
  }
  ax = sx / 32;
  ay = sy / 32;
}

void setDefaultCalibration() {
  // Ate a primeira calibracao: sem desmistura, centro ~2,5 V, curso estimado
  cal.cx = 8192; cal.cy = 8192;
  cal.fwd   = { 0, -3000 };
  cal.back  = { 0,  3000 };
  cal.right = {  3000, 0 };
  cal.left  = { -3000, 0 };
}

void loadCalibration() {
  EEPROM.get(0, cal);
  calibrated = (cal.magic == CAL_MAGIC);
  if (!calibrated) setDefaultCalibration();
}

void printPinName(uint8_t pin) {
  Serial.print(F("A")); Serial.print(pin - A0);
}

// Mostra a mensagem, conta 5 segundos e mede a posicao (relativa ao centro)
Vec holdAndMeasure(const __FlashStringHelper *msg) {
  Serial.println(msg);
  for (uint8_t s = 5; s > 0; s--) {
    Serial.print(s); Serial.print(F("... "));
    delay(1000);
  }
  int16_t ax, ay;
  averageBoth(ax, ay);
  Vec v = { (int16_t)(ax - cal.cx), (int16_t)(ay - cal.cy) };
  Serial.print(F("medido: sensor roll ")); Serial.print(v.x);
  Serial.print(F("   sensor pitch ")); Serial.println(v.y);
  return v;
}

float vlen(const Vec &v) { return sqrt((float)v.x * v.x + (float)v.y * v.y); }

// seno do angulo entre duas setas (0 = mesma direcao, 1 = 90 graus)
float sinAngle(const Vec &a, const Vec &b) {
  return fabs((float)a.x * b.y - (float)a.y * b.x) / (vlen(a) * vlen(b));
}

void printMix(const __FlashStringHelper *name, const Vec &v, bool pitchAxis) {
  int16_t mainv  = pitchAxis ? v.y : v.x;
  int16_t otherv = pitchAxis ? v.x : v.y;
  Serial.print(F("  ")); Serial.print(name);
  Serial.print(F(": sensor certo ")); Serial.print(mainv);
  Serial.print(F(", sensor do outro eixo ")); Serial.print(otherv);
  Serial.print(F("  (mistura "));
  Serial.print(mainv != 0 ? (long)abs(otherv) * 100 / abs(mainv) : 999);
  Serial.println(F("%)"));
}

// Mede o centro de novo sem mexer no resto da calibracao.
// save = true grava na EEPROM (comando z); false so usa ate desligar (ao ligar o USB).
bool recenter(bool save) {
  int16_t ax, ay;
  averageBoth(ax, ay);
  int16_t ox = ax - cal.cx, oy = ay - cal.cy;
  float lim = min(min(vlen(cal.fwd), vlen(cal.back)), min(vlen(cal.right), vlen(cal.left))) * 0.25;
  if (!save && sqrt((float)ox * ox + (float)oy * oy) > lim) return false;  // manche nao estava solto
  cal.cx = ax; cal.cy = ay;
  filtX = filtY = 0;
  if (save && calibrated) EEPROM.put(0, cal);
  return true;
}

void calibrate() {
  Cal old = cal;
  Serial.println(F("\n=== CALIBRACAO GUIADA (5 passos, ~30 s) ==="));
  Serial.println(F("Em cada passo voce tem 5 segundos. SEGURE parado ate aparecer 'medido'."));
  Serial.print(F("Sensor do roll = ")); printPinName(PIN_ROLL);
  Serial.print(F("   sensor do pitch = ")); printPinName(PIN_PITCH); Serial.println();

  Serial.println(F("\n1) SOLTE o manche no centro."));
  for (uint8_t s = 5; s > 0; s--) { Serial.print(s); Serial.print(F("... ")); delay(1000); }
  averageBoth(cal.cx, cal.cy);
  Serial.print(F("centro: roll ")); Serial.print(cal.cx);
  Serial.print(F("   pitch ")); Serial.println(cal.cy);

  cal.fwd   = holdAndMeasure(F("\n2) EMPURRE para FRENTE ate o batente e segure (SO frente, sem ir pro lado)."));
  cal.back  = holdAndMeasure(F("\n3) PUXE para TRAS ate o batente e segure."));
  cal.right = holdAndMeasure(F("\n4) Leve para a DIREITA ate o batente e segure (SO direita)."));
  cal.left  = holdAndMeasure(F("\n5) Leve para a ESQUERDA ate o batente e segure."));
  Serial.println(F("\nPode soltar."));

  // ---- Confere se deu certo ----
  const char *err = nullptr;
  const Vec *all[4] = { &cal.fwd, &cal.back, &cal.right, &cal.left };
  for (uint8_t i = 0; i < 4; i++) if (vlen(*all[i]) < 300) err = "um passo quase nao mexeu os sensores (fio solto, ima longe, ou nao segurou no batente).";
  if (!err) {
    long dotP = (long)cal.fwd.x * cal.back.x + (long)cal.fwd.y * cal.back.y;
    long dotR = (long)cal.right.x * cal.left.x + (long)cal.right.y * cal.left.y;
    if (dotP >= 0 || dotR >= 0) err = "frente/tras ou direita/esquerda deram parecido. Fez os passos na ordem certa?";
  }
  if (!err) {
    if (sinAngle(cal.fwd, cal.right) < 0.25 || sinAngle(cal.fwd, cal.left) < 0.25 ||
        sinAngle(cal.back, cal.right) < 0.25 || sinAngle(cal.back, cal.left) < 0.25)
      err = "os dois movimentos mexem os sensores quase igual. Nao da para separar so no codigo.";
  }
  if (err) {
    Serial.print(F("ERRO: ")); Serial.println(err);
    Serial.println(F("Calibracao NAO foi salva (continua a anterior). Digite 'c' para tentar de novo."));
    cal = old;
    return;
  }

  cal.magic = CAL_MAGIC;
  EEPROM.put(0, cal);
  calibrated = true;
  filtX = filtY = 0;
  Serial.println(F("OK! Calibracao salva (fica gravada mesmo desligando)."));
  Serial.println(F("Quanto um eixo mexia no outro (o codigo agora corrige isso):"));
  printMix(F("Frente  "), cal.fwd, true);
  printMix(F("Tras    "), cal.back, true);
  printMix(F("Direita "), cal.right, false);
  printMix(F("Esquerda"), cal.left, false);
  Serial.println(F("Digite 'r' e mexa so para frente: o X deve ficar perto de 50%."));
}

// ---------- MCP23017 ----------
bool mcpWrite(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(MCP_ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

bool mcpReadReg(uint8_t reg, uint8_t &val) {
  Wire.beginTransmission(MCP_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(MCP_ADDR, (uint8_t)1) != 1) return false;
  val = Wire.read();
  return true;
}

bool mcpInit() {
  // Tudo entrada com pull-up. A saida de GPA fica em 0: para "ligar" uma linha
  // basta transforma-la em saida (ela vai para LOW). As outras ficam soltas.
  return mcpWrite(REG_IODIRA, 0xFF) && mcpWrite(REG_IODIRB, 0xFF) &&
         mcpWrite(REG_GPPUA, 0xFF) && mcpWrite(REG_GPPUB, 0xFF) &&
         mcpWrite(REG_OLATA, 0x00);
}

// Le a matriz inteira. bit (row*8 + col) = 1 se apertado.
bool scanMatrix(uint64_t &pressed) {
  uint64_t p = 0;
  for (uint8_t r = 0; r < NUM_ROWS; r++) {
    if (!mcpWrite(REG_IODIRA, (uint8_t)~(1 << r))) return false;  // so a linha r em LOW
    delayMicroseconds(20);
    uint8_t b;
    if (!mcpReadReg(REG_GPIOB, b)) return false;
    uint8_t cols = (~b) & ((1 << NUM_COLS) - 1);                  // apertado = LOW
    p |= (uint64_t)cols << (r * 8);
  }
  mcpWrite(REG_IODIRA, 0xFF);
  pressed = p;
  return true;
}

inline bool isDown(uint64_t m, uint8_t row, uint8_t col) {
  return (m >> (row * 8 + col)) & 1;
}

const char *nameOf(uint8_t row, uint8_t col) {
  for (uint8_t i = 0; i < NUM_BUTTONS; i++)
    if (BUTTONS[i].row == row && BUTTONS[i].col == col) return BUTTONS[i].name;
  return nullptr;
}

void printButtonEvent(uint8_t row, uint8_t col, bool down) {
  Serial.print(down ? F("APERTOU  ") : F("  soltou "));
  int8_t num = -1;
  for (uint8_t i = 0; i < NUM_BUTTONS; i++)
    if (BUTTONS[i].row == row && BUTTONS[i].col == col) num = i + 1;
  if (num > 0) {
    Serial.print(F("#")); Serial.print(num); Serial.print(F(" "));
    Serial.print(nameOf(row, col));
  } else {
    Serial.print(F("(posicao sem botao definido)"));
  }
  Serial.print(F("   [GPA")); Serial.print(row);
  Serial.print(F(" + GPB")); Serial.print(col); Serial.println(F("]"));
}

void checkMcp() {
  mcpOk = mcpInit();
  Serial.println(mcpOk ? F("MCP23017 (0x20): OK, respondendo.")
                       : F("MCP23017 (0x20): NAO responde. Confira VCC, GND, SDA (pino 2) e SCL (pino 3)."));
}

void printHelp() {
  Serial.println(F("\n=== Manche F-16 v1.2 ==="));
  Serial.println(F("t = modo teste (nome do botao)   c = calibrar eixos (guiado)"));
  Serial.println(F("r = mostrar eixos                s = checar MCP23017"));
  Serial.println(F("z = zerar so o centro (manche solto)"));
  Serial.print(F("Modo teste: ")); Serial.println(testMode ? F("LIGADO") : F("desligado"));
  if (!calibrated) Serial.println(F("ATENCAO: eixos ainda NAO calibrados nesta versao. Digite 'c'."));
}

void handleSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 't') { testMode = !testMode; Serial.println(testMode ? F("Modo teste LIGADO") : F("Modo teste desligado")); }
    else if (c == 'c') calibrate();
    else if (c == 'z') {
      Serial.println(F("Zerar centro: SOLTE o manche. Lendo em 2 segundos..."));
      delay(2000);
      recenter(true);
      Serial.print(F("Centro novo salvo: roll ")); Serial.print(cal.cx);
      Serial.print(F("   pitch ")); Serial.println(cal.cy);
    }
    else if (c == 'r') printAxes = !printAxes;
    else if (c == 's') checkMcp();
    else if (c == 'h' || c == '?') printHelp();
  }
}

// ---------- Setup / loop ----------
void setup() {
  Serial.begin(115200);  // nao espera o Monitor Serial: o joystick funciona sem ele
  Wire.begin();
  Wire.setClock(100000);            // 100 kHz: mais tolerante ao cabo ate o punho
  Wire.setWireTimeout(3000, true);  // nao trava se o punho for desconectado
  mcpOk = mcpInit();

  loadCalibration();
  if (calibrated) { delay(300); recenter(false); }  // acerta o centro ao ligar, se o manche estiver solto

  Joystick.setXAxisRange(0, AXIS_MAX);
  Joystick.setYAxisRange(0, AXIS_MAX);
  Joystick.begin(false);  // envia so quando chamamos sendState()
}

void loop() {
  static uint64_t lastRaw = 0, stable = 0;
  static unsigned long tChange = 0, tPrint = 0, tHello = 0;
  static bool helloDone = false, mcpWarned = false;
  bool changed = false;

  handleSerial();

  // Mensagem de boas-vindas quando o Monitor Serial abre
  // (checa so a cada 0,5 s: "Serial" no Leonardo demora 10 ms para responder)
  static bool serialOpen = false;
  if (millis() - tHello > 500) {
    tHello = millis();
    serialOpen = Serial;
    if (serialOpen && !helloDone) { helloDone = true; printHelp(); checkMcp(); }
    if (!serialOpen) helloDone = false;
  }

  // ---- Botoes com debounce ----
  uint64_t raw;
  if (scanMatrix(raw)) {
    mcpOk = true; mcpWarned = false;
    if (raw != lastRaw) {
      lastRaw = raw;
      tChange = millis();
    } else if (raw != stable && millis() - tChange >= DEBOUNCE_MS) {
      uint64_t diff = raw ^ stable;
      for (uint8_t i = 0; i < NUM_BUTTONS; i++) {
        if (isDown(diff, BUTTONS[i].row, BUTTONS[i].col))
          Joystick.setButton(i, isDown(raw, BUTTONS[i].row, BUTTONS[i].col));
      }
      if (testMode) {
        for (uint8_t r = 0; r < NUM_ROWS; r++)
          for (uint8_t c = 0; c < NUM_COLS; c++)
            if (isDown(diff, r, c)) printButtonEvent(r, c, isDown(raw, r, c));
      }
      stable = raw;
      changed = true;
    }
  } else {
    // Punho desconectado ou fio do I2C com problema: tenta de novo
    if (mcpOk && serialOpen && !mcpWarned) {
      Serial.println(F("AVISO: perdi o contato com o MCP23017 (punho)."));
      mcpWarned = true;
    }
    mcpOk = false;
    mcpInit();
  }

  // ---- Eixos com filtro + desmistura ----
  int16_t rx = readAxis(PIN_ROLL);
  int16_t ry = readAxis(PIN_PITCH);
  filtX += ((rx - cal.cx) - filtX) * FILTER;
  filtY += ((ry - cal.cy) - filtY) * FILTER;

  float pitch, roll;
  unmix(filtX, filtY, pitch, roll);

  static int16_t lastX = -1, lastY = -1;
  int16_t ox = toAxis(shape(roll),  INVERT_X);   // direita = X maior
  int16_t oy = toAxis(shape(pitch), INVERT_Y);   // frente = Y menor (padrao de joystick)
  if (ox != lastX) { Joystick.setXAxis(ox); lastX = ox; changed = true; }
  if (oy != lastY) { Joystick.setYAxis(oy); lastY = oy; changed = true; }

  if (changed) Joystick.sendState();

  if (printAxes && millis() - tPrint > 200) {
    tPrint = millis();
    Serial.print(F("Roll(")); printPinName(PIN_ROLL); Serial.print(F(") bruto ")); Serial.print(rx);
    Serial.print(F("  Pitch(")); printPinName(PIN_PITCH); Serial.print(F(") bruto ")); Serial.print(ry);
    Serial.print(F("   ->  X ")); Serial.print((long)ox * 100 / AXIS_MAX); Serial.print(F("%"));
    Serial.print(F("  Y ")); Serial.print((long)oy * 100 / AXIS_MAX); Serial.println(F("%"));
  }

  delay(1);
}
