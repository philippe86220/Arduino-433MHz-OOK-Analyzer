#define RX_PIN        2
#define MAX_PULSES    300
#define MIN_PULSE_US  100
#define SYNC_MIN_US   2000
#define SYNC_RATIO    10
#define NB_BITS_TRAME 24

volatile uint16_t durees[MAX_PULSES];
volatile uint16_t compteur = 0;
volatile uint32_t dernierFront = 0;
volatile uint8_t niveauPrecedent = LOW;
volatile bool acquisition = false;
volatile bool captureTerminee = false;

void changementEtat() {
  uint32_t maintenant = micros();
  uint8_t niveau = digitalRead(RX_PIN);
  uint32_t duree = maintenant - dernierFront;
  dernierFront = maintenant;
  uint8_t ancienNiveau = niveauPrecedent;
  niveauPrecedent = niveau;
  if (!acquisition || captureTerminee) return;
  if (duree < MIN_PULSE_US) {
    compteur = 0;
    return;
  }
  if (duree > 65535UL) {
    duree = 65535UL;
  }
  uint8_t attendu = (compteur & 1) ? LOW : HIGH;
  if (ancienNiveau != attendu) {
    compteur = 0;
    if (ancienNiveau != HIGH) return;
  }
  durees[compteur] = (uint16_t)duree;
  compteur++;
  if (compteur >= MAX_PULSES) {
    acquisition = false;
    captureTerminee = true;
  }
}

void demarrerCapture() {
  noInterrupts();
  compteur = 0;
  captureTerminee = false;
  niveauPrecedent = digitalRead(RX_PIN);
  dernierFront = micros();
  acquisition = true;
  interrupts();
  Serial.println(F("Acquisition en cours... appuyez sur la sonnette."));
}

void afficherBrut(uint16_t n) {
  Serial.println();
  Serial.print(F(";ook "));
  Serial.print(n / 2);
  Serial.println(F(" pulses"));
  Serial.println(F(";high_us low_us"));
  for (uint16_t i = 0; i + 1 < n; i += 2) {
    Serial.print(durees[i]);
    Serial.print(' ');
    Serial.println(durees[i + 1]);
  }
  Serial.println(F(";end"));
}

bool afficherTrame(uint32_t code, uint8_t nbBits, uint8_t numero) {
  if (nbBits != NB_BITS_TRAME) return false;
  Serial.print(F("Trame "));
  Serial.print(numero);
  Serial.print(F(" : 0x"));
  Serial.print(code, HEX);
  Serial.print(F("  (dec "));
  Serial.print(code);
  Serial.print(F(")  adresse 0x"));
  Serial.print(code >> 4, HEX);
  Serial.print(F("  touche 0x"));
  Serial.println(code & 0x0F, HEX);
  return true;
}

void decoderEV1527(uint16_t n) {
  Serial.println();
  Serial.println(F("--- Decodage EV1527 ---"));
  uint32_t code = 0;
  uint8_t nbBits = 0;
  uint8_t nbTrames = 0;
  uint32_t premierCode = 0;
  bool identiques = true;
  uint32_t sommeSync = 0;
  uint8_t nbSync = 0;
  for (uint16_t i = 0; i + 1 < n; i += 2) {
    uint16_t h = durees[i];
    uint16_t l = durees[i + 1];
    if (l > SYNC_MIN_US && l > (uint32_t)h * SYNC_RATIO) {
      if (afficherTrame(code, nbBits, nbTrames + 1)) {
        if (nbTrames == 0) premierCode = code;
        else if (code != premierCode) identiques = false;
        nbTrames++;
      }
      sommeSync += (uint32_t)h + l;
      nbSync++;
      code = 0;
      nbBits = 0;
      continue;
    }
    code <<= 1;
    if (h > l) code |= 1;
    if (nbBits < 255) nbBits++;
  }
  if (afficherTrame(code, nbBits, nbTrames + 1)) {
    if (nbTrames == 0) premierCode = code;
    else if (code != premierCode) identiques = false;
    nbTrames++;
  }
  Serial.println();
  if (nbTrames == 0) {
    Serial.println(F("Aucune trame EV1527 complete reconnue."));
    return;
  }
  Serial.print(nbTrames);
  Serial.print(F(" trame(s) complete(s), "));
  Serial.println(identiques ? F("toutes identiques.")
                            : F("ATTENTION : trames differentes."));
  if (nbSync > 0) {
    Serial.print(F("Temps de base T estime : "));
    Serial.print((sommeSync / nbSync) / 32);
    Serial.println(F(" us"));
  }
  if (identiques) {
    Serial.print(F("Code retenu : 0x"));
    Serial.print(premierCode, HEX);
    Serial.print(F(" = "));
    Serial.print(premierCode);
    Serial.println(F(" sur 24 bits"));
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(RX_PIN, INPUT);
  niveauPrecedent = digitalRead(RX_PIN);
  dernierFront = micros();
  attachInterrupt(digitalPinToInterrupt(RX_PIN), changementEtat, CHANGE);
  Serial.println(F("Analyseur OOK 433 MHz - V1.2"));
  Serial.println(F("Envoyer c pour lancer une capture."));
}

void loop() {
  if (Serial.available()) {
    char commande = Serial.read();
    if (commande == 'c') {
      demarrerCapture();
    }
  }
  if (captureTerminee) {
    noInterrupts();
    uint16_t n = compteur;
    interrupts();
    afficherBrut(n);
    decoderEV1527(n);
    Serial.println();
    Serial.println(F("Envoyer c pour recommencer."));
    captureTerminee = false;
  }
}
