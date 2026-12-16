[Version française](README_FR.md)

# 433.92 MHz OOK analyzer with Arduino

This project investigates the signals from two personally owned TECKNET and SilverCrest doorbell buttons using an Arduino UNO R3 and MX-RM-5V receiver. It complements the [PIR doorbell project](https://github.com/philippe86220/pir-carillon-433), originally investigated using RTL-SDR and rtl_433.

The goal is to understand acquisition and decoding without a specialized library.

## Hardware and wiring

| Hardware | Role |
|---|---|
| UNO R3, ATmega328P, 16 MHz | Timing and decoding |
| MX-RM-5V | 433 MHz ASK/OOK reception |
| 17.3 cm copper wire | External antenna |
| USB | Power and serial link |
| TECKNET and SilverCrest buttons | Signal sources |

| MX-RM-5V | UNO R3 |
|---|---|
| VCC | 5 V |
| GND | GND |
| DATA | D2 (INT0) |

Leave the other DATA output unconnected. Verify the pinout of your unit with power off.

The antenna is soldered to the module RF point; photographs cannot certify its location on every variant. Do not adjust the tuned circuit.

The theoretical quarter wavelength in air is L = c/(4f) = 299792458/(4 × 433920000) = 0.1727 m. Surroundings and ground plane affect actual tuning.

## From radio to bits

Superregeneration uses a positive-feedback oscillator whose oscillations are periodically interrupted. The received signal influences their buildup; the circuit detects the envelope and outputs a logic level.

This inexpensive architecture is generally less selective than a superheterodyne receiver, which converts the signal to an intermediate frequency. DATA is not the RF carrier: Arduino measures its logic-state durations.

Noise may cause transitions when no signal is present.

OOK (On-Off Keying) is a form of ASK: the carrier is present or absent. For the two transmitters studied, the EV1527-compatible format consists of 24 bits, interpreted as 20 address bits and 4 button bits.

TE (T in the code) is the elementary time; GT here denotes the guard LOW.

| Element | HIGH | LOW | Total |
|---|---:|---:|---:|
| 0 | TE | 3 TE | 4 TE |
| 1 | 3 TE | TE | 4 TE |
| Synchronization | TE | ~31 TE | ~32 TE |

The 24 bits and separator represent approximately 128 TE. Repetition helps recognition. The decoder does not assume a fixed TE but uses thresholds and EV1527 structure. It is not a universal decoder.

## Usage

Open `Arduino/OOK_Analyzer/OOK_Analyzer.ino`, select Arduino UNO and its port, upload, open the serial monitor at 115200 baud, send `c`, then press the button. The program waits for 300 consecutively accepted states, prints 150 pairs and attempts decoding.

There is no timeout. Lines from `;ook` to `;end` can be saved as `.ook` text; decoding messages are separate.

## How signal acquisition works

The DATA output of the 433 MHz receiver is connected to pin D2 of the Arduino.

When an OOK signal is received, this output presents a succession of HIGH and LOW logic states whose durations we want to measure.

To perform these measurements, we use the Arduino's hardware interrupt mechanism.

### Detecting changes in logic state

The following instruction automatically triggers the interrupt service routine `changementEtat()` whenever the logic state of pin D2 changes:

```cpp
attachInterrupt(digitalPinToInterrupt(RX_PIN), changementEtat, CHANGE);
```

The `CHANGE` parameter detects both types of transitions:

- A **rising edge**: a transition from LOW to HIGH.
- A **falling edge**: a transition from HIGH to LOW.

### Identifying the type of edge

To distinguish these two types of edges, the program stores the last known state of the pin in the variable `niveauPrecedent`.

At each interrupt, it reads the new state of the pin using the `digitalRead()` function:

```cpp
uint8_t niveau = digitalRead(RX_PIN);
```

It then saves the old state before updating the variable that will be used at the next interrupt:

```cpp
uint8_t ancienNiveau = niveauPrecedent;
niveauPrecedent = niveau;
```

The program therefore has two pieces of information:

- The state of the pin before the transition (`ancienNiveau`).
- The state of the pin after the transition (`niveau`).

If the previous state was LOW and the new state is HIGH, this is a rising edge.

Conversely, if the previous state was HIGH and the new state is LOW, this is a falling edge.

### Measuring durations

At each transition, the interrupt service routine obtains the current timestamp using the `micros()` function.

By subtracting the timestamp of the previous transition, stored in the variable `dernierFront`, we obtain the elapsed time between the two edges:

```cpp
uint32_t maintenant = micros();
uint32_t duree = maintenant - dernierFront;
dernierFront = maintenant;
```

It is important to understand that the calculated duration belongs to **the state that has just ended**, not the new state of the pin.

Consequently:

- A falling edge allows us to measure the duration of the HIGH state that has just ended.
- A rising edge allows us to measure the duration of the LOW state that has just ended.

### Storing durations in the array

The accepted durations, expressed in microseconds, are stored sequentially in the `durees[]` array.

The program ensures that storage begins with a HIGH duration and then checks that HIGH and LOW states alternate.

Since array indexing in C++ starts at zero, the array is organized as follows:

| Array index | Corresponding state |
|---:|:---|
| 0 | HIGH |
| 1 | LOW |
| 2 | HIGH |
| 3 | LOW |
| 4 | HIGH |
| 5 | LOW |
| ... | ... |
| 298 | HIGH |
| 299 | LOW |

**Even indices** therefore contain HIGH durations, while **odd indices** contain LOW durations.

Since the array can hold 300 durations, we have 150 HIGH/LOW pairs at the end of acquisition.

### Processing the stored durations

Once the array is full, acquisition stops.

The program can then iterate through the array, advancing by two indices at each iteration (simplified excerpt):

```cpp
for (uint16_t i = 0; i + 1 < n; i += 2) {
    uint16_t h = durees[i];
    uint16_t l = durees[i + 1];
}
```

At each iteration:

- `h` contains the duration of the HIGH state.
- `l` contains the duration of the LOW state that follows it.

This organization allows the two durations to be compared to determine, according to the EV1527 encoding principle and the program's thresholds, whether the pair represents a 0 bit, a 1 bit or a synchronization separator.

We have thus converted a succession of electrical state changes on an Arduino pin into numerical data that our decoding program can process.

## Program analysis in source order

The following excerpts reproduce the V1.2 instructions (original comments and spacing abbreviated). Each block is explained in execution or declaration order.

An explicit uint32_t conversion in the synchronization calculation prevents intermediate overflow.

### 1. Constants

```cpp
#define RX_PIN        2
#define MAX_PULSES    300
#define MIN_PULSE_US  100
#define SYNC_MIN_US   2000
#define SYNC_RATIO    10
#define NB_BITS_TRAME 24
```

- `#define` creates a preprocessor macro, not a SRAM variable.
- `RX_PIN` selects D2 (INT0 on UNO R3).
- `MAX_PULSES` counts individual states, i.e. 150 pairs.
- `MIN_PULSE_US` sets the rejection threshold to 100 µs.
- `SYNC_MIN_US` sets an absolute synchronization LOW threshold; `SYNC_RATIO` requires a ratio strictly greater than 10.
- `NB_BITS_TRAME` specifies 24 bits.
- These thresholds are software choices, not universal radio constants.

### 2. Shared variables

```cpp
volatile uint16_t durees[MAX_PULSES];
volatile uint16_t compteur = 0;
volatile uint32_t dernierFront = 0;
volatile uint8_t niveauPrecedent = LOW;
volatile bool acquisition = false;
volatile bool captureTerminee = false;
```

- `durees` reserves 300 × 2 = 600 bytes out of 2048 bytes of SRAM.
- `uint16_t` ranges from 0 to 65535; `uint32_t` from 0 to 4294967295; `uint8_t` from 0 to 255.
- `compteur` is the next free index, `dernierFront` the previous edge timestamp, `niveauPrecedent` the level ending at the next edge.
- The two booleans control and signal capture.
- `volatile` requires observable accesses to objects shared with the ISR; it does not make multibyte operations atomic on an 8-bit AVR.
- Even indices represent HIGH, odd indices LOW.

### 3. Interrupt service routine

```cpp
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
```

- `void` denotes a function returning no value.
- `micros()` gives the current time in microseconds (4 µs increments on a 16 MHz UNO R3).
- `digitalRead` reads the new level.
- Unsigned subtraction measures elapsed time across timer rollover, provided the interval is shorter than one full cycle (~71.6 min).
- Update `dernierFront` immediately, then save the previous level before replacing it: the duration belongs to the old state.
- `!` negates a boolean; `||` is logical OR.
- The first `return` exits if capture is inactive or complete.
- A duration below 100 µs invalidates the entire captured prefix: resetting the counter suffices without clearing the array.
- Saturation at 65535 prevents wraparound during conversion; `UL` denotes unsigned long.
- `compteur & 1` isolates the least significant bit; the ternary `condition ?
- LOW : HIGH` selects the expected level.
- `!=` means unequal.
- On misalignment, restart only if the completed state is HIGH.
- This cannot detect every missed edge.
- Indexed assignment stores the converted 16-bit duration; `++` advances the index.
- At 300 states, capture is disabled before completion is signalled.
- No serial output in the ISR: it would be slow and could block.
- Latency and closely spaced edges limit fidelity.

### 4. Arming

```cpp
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
```

- `noInterrupts()` opens a critical section: the ISR cannot intervene during reset.
- Reset the index and completion flag, then read the starting level and timestamp.
- `acquisition = true` arms storage.
- `interrupts()` enables interrupts again.
- Printing occurs outside the critical section.
- `F()` keeps the constant string in Flash on AVR; `println` adds a line ending.
- If armed during a HIGH, the first duration may be partial.

### 5. Raw output

```cpp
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
```

- `n` is passed by value.
- `n / 2` gives the pair count by integer division.
- Lines starting with `;` describe a text format inspired by rtl_433.
- `for` initializes `i` to zero, checks that two elements exist (`i + 1 < n`), then advances by two (`i += 2`).
- `durees[i]` is HIGH, `durees[i+1]` LOW.
- `print` does not end the line; a space separates columns; `println` ends the pair.
- `;end` marks the block end.

### 6. Frame output

```cpp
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
```

- The function returns a boolean.
- Its three parameters are the reconstructed value, bit count and display number.
- The first test rejects lengths other than 24.
- The `print` calls compose a line; `HEX` selects base 16 without automatic leading zeros.
- Without a base argument the value is decimal.
- `code >> 4` discards the four low bits; `code & 0x0F` retains them (binary mask 00001111).
- `return true` means only that the expected length was encountered, not that every timing constraint was validated.

### 7. EV1527 decoder

```cpp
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
```

- The first two print calls separate the result from raw output.
- `code` accumulates bits; `nbBits` counts pairs since the last separator; `nbTrames` counts accepted 24-bit candidates.
- `premierCode` stores the first candidate; `identiques` remains true until a mismatch occurs.
- `sommeSync` and `nbSync` accumulate separator durations and count.
- The loop reads each pair into `h` and `l`.
- `&&` requires both conditions and short-circuits the second if the first is false.
- Casting `h` to 32 bits before multiplication prevents AVR overflow.
- On a separator, `afficherTrame` examines the preceding group; `nbTrames + 1` supplies the next number.
- Store the first code and compare subsequent ones; a mismatch leaves `identiques` false until the end.
- Increment the frame count only for accepted groups.
- `sommeSync += (uint32_t)h + l` adds the separator duration.
- Casting h before addition forces 32-bit arithmetic and prevents intermediate overflow on AVR.
- `nbSync++` counts even separators not bordering valid groups.
- Reset both accumulators for the next group; `continue` skips bit decoding for the separator.
- For an ordinary bit, `code <<= 1` shifts left and clears the low bit; `code |= 1` sets it if HIGH > LOW.
- Otherwise it stays zero, including ties.
- Example: 0,1,0,1 produces 0,1,2,5 successively.
- The bit counter saturates at 255; the current buffer holds only 150 pairs.
- Unsigned 32-bit shifts discard outgoing bits; oversized groups are rejected by length.
- After the loop, the same test accepts a final 24-bit group without a trailing separator.
- An initial group without a preceding separator may also be accepted.
- If no group is accepted, `return` avoids presenting a result.
- The ternary selects the agreement message.
- If separators exist, integer division computes their average duration and divides by 32, discarding fractions.
- Finally, the retained code is printed only if all accepted candidates agree.
- One candidate suffices; this is not an integrity guarantee.

### 8. Initialization

```cpp
void setup() {
  Serial.begin(115200);
  pinMode(RX_PIN, INPUT);
  niveauPrecedent = digitalRead(RX_PIN);
  dernierFront = micros();
  attachInterrupt(digitalPinToInterrupt(RX_PIN), changementEtat, CHANGE);
  Serial.println(F("Analyseur OOK 433 MHz - V1.2"));
  Serial.println(F("Envoyer c pour lancer une capture."));
}
```

- `setup` is called once by the Arduino core.
- `Serial.begin` configures serial at 115200 baud.
- `pinMode` configures D2 as input without internal pull-up.
- Both assignments initialize the reference level and time.
- `digitalPinToInterrupt` maps the pin to an interrupt number; `changementEtat` without parentheses designates the callback rather than calling it immediately.
- `CHANGE` triggers on both edges.
- The last two lines print instructions.

### 9. Main loop

```cpp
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
```

- `loop` is repeated by the Arduino core.
- `Serial.available()` gives the received byte count; nonzero is true.
- `Serial.read()` reads a byte, here converted to `char`.
- `==` compares against character `c` (unlike assignment `=`).
- Other characters are ignored.
- A new command may rearm an active capture or replace a completed one before output.
- If the completion flag is true, the critical section copies the 16-bit counter into local variable `n`.
- Interrupts are enabled before printing.
- The buffer is stable because the ISR disabled `acquisition`; the ISR only continues tracking edges.
- Print raw data, decoded results and instructions, then clear the flag.
- Braces delimit blocks and semicolons terminate statements.

## Experimental results

Both captures were made at **10 metres**, using the MX-RM-5V receiver fitted with its quarter-wave wire antenna and the corrected V1.2 program. Each capture contains 150 HIGH/LOW pairs.

Antenna orientation and propagation conditions are not documented.

| Parameter | TECKNET | SilverCrest |
|---|---:|---:|
| Distance | 10 m | 10 m |
| 24-bit code | `0x5EAD22` | `0x053C81` |
| Decimal | 6204706 | 343169 |
| Address | `0x5EAD2` | `0x053C8` |
| Button | `0x2` | `0x1` |
| Identical complete frames | 6/6 | 5/5 |
| Synchronization pairs | 6 | 6 |
| Displayed TE | 475 µs | 209 µs |
| TE calculated from complete-frame bits | 476.35 µs | 207.96 µs |
| TE calculated from synchronization pairs | 475.79 µs | 209.38 µs |
| GT min–max | 14816–14952 µs | 6540–6556 µs |
| Minimum HIGH | 252 µs | 100 µs |
| RTL-SDR TE (previous study) | ~476 µs | ~207 µs |

The codes agree with the RTL-SDR study. TE estimates were recalculated from the raw files: the sum of HIGH + LOW periods for bits belonging to complete frames, divided by four times their count; the sum of the six synchronization periods, divided by 32 × 6.

The program uses only the second method, with integer division. rtl_433 segmentation can truncate some guard LOWs: do not compare all GT values indiscriminately.

### Frame boundaries

For TECKNET, the buffer contains six groups of 24 bits, each followed by a synchronization pair: 6 × (24 + 1) = 150 pairs.

For SilverCrest, it contains two initial bits, a synchronization pair, five complete groups of 24 bits each followed by a synchronization pair, and 22 final bits: 2 + 1 + 5 × 25 + 22 = 150 pairs. Both partial groups are rejected by the `nbBits != NB_BITS_TRAME` test.

The difference in complete-frame counts is due to buffer alignment in these captures, not an observed decoding error.

### Decoding example

TECKNET: `340 14816` is a separator, `324 1588` gives 0, `1276 656` gives 1. SilverCrest: `148 6552` is a separator, `120 708` gives 0, `536 256` gives 1.

The displayed SilverCrest code `0x53C81` is `0x053C81` in 24-bit notation. Binary representations are `0101 1110 1010 1101 0010 0010` and `0000 0101 0011 1100 1000 0001`.

### Pulse distortion

| Transmitter | Example of bit 0 (HIGH / LOW) | Period | Derived TE |
|---|---:|---:|---:|
| TECKNET | 252 / 1656 µs | 1908 µs | 477 µs |
| SilverCrest | 100 / 732 µs | 832 µs | 208 µs |

Measured HIGH/LOW ratios differ from the theoretical 1:3 ratio, while periods remain close to expected values. A varying demodulation threshold might contribute to this distortion, but causality is unproven.

TE = (HIGH + LOW)/4 is less sensitive to displacement of the intermediate edge if the starting and ending edges remain stable. Comparing HIGH > LOW remains useful as long as their relative order is not reversed.

## Limitations and conclusion

The 4 µs increment of `micros()` does not guarantee absolute accuracy. ISR latency, noise, saturation at 65535 µs and rejection below 100 µs affect the data.

SilverCrest reaches exactly 100 µs: this duration is accepted because the test uses a strict inequality. A shorter duration would reset the counter.

The buffer may reset repeatedly before a successful capture: agreement among accepted groups does not measure overall reception rate. The decoder validates length and agreement, not all timing constraints.

The intermediate overflow risk when adding synchronization durations is corrected by casting to `uint32_t` before addition; the corrected program was successfully tested at 10 metres with both doorbells. However, this test does not itself trigger an overflow.

The experiments demonstrate that these two signals can be acquired and decoded using an inexpensive receiver, but do not quantify sensitivity, maximum range or the isolated effect of the antenna.

## References and acknowledgements

- [PIR doorbell project and RTL-SDR study](https://github.com/philippe86220/pir-carillon-433)
- [Original Arduino discussion](https://forum.arduino.cc/t/arduino-et-carillon/1348649)
- [Arduino reference: attachInterrupt](https://docs.arduino.cc/language-reference/en/functions/external-interrupts/attachInterrupt/)
- [rtl_433](https://github.com/merbanan/rtl_433)

Thanks to the Arduino forum member who suggested using an inexpensive OOK receiver and Arduino. Documentation and analysis prepared with assistance from ChatGPT.
