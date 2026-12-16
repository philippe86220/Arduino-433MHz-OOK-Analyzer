[English version](README.md)

# Analyseur OOK 433,92 MHz avec Arduino

Ce projet étudie les signaux des boutons de deux sonnettes personnelles TECKNET et SilverCrest à l'aide d'un Arduino UNO R3 et d'un récepteur MX-RM-5V. Il complète le [projet PIR-carillon](https://github.com/philippe86220/pir-carillon-433), initialement étudié avec RTL-SDR et rtl_433.

L'objectif est de comprendre l'acquisition et le décodage sans bibliothèque spécialisée.

## Matériel et câblage

| Matériel | Rôle |
|---|---|
| UNO R3, ATmega328P, 16 MHz | Mesure et décodage |
| MX-RM-5V | Réception ASK/OOK à 433 MHz |
| Fil de cuivre de 17,3 cm | Antenne externe |
| USB | Alimentation et liaison série |
| Boutons TECKNET et SilverCrest | Sources des signaux |

| MX-RM-5V | UNO R3 |
|---|---|
| VCC | 5 V |
| GND | GND |
| DATA | D2 (INT0) |

L'autre sortie DATA reste libre. Vérifier le brochage de son exemplaire hors tension.

L'antenne est soudée au point RF du module ; les photos ne permettent pas de certifier son emplacement sur toutes les variantes. Ne pas modifier le réglage du circuit accordé.

La longueur théorique quart d'onde dans l'air est L = c/(4f) = 299792458/(4 × 433920000) = 0,1727 m. L'environnement et le plan de masse influencent l'accord réel.

## De la radio aux bits

La superréaction utilise un oscillateur à rétroaction positive dont les oscillations sont périodiquement interrompues. Le signal reçu influence leur établissement ; le circuit détecte l'enveloppe et restitue un niveau logique.

Cette architecture économique est généralement moins sélective qu'un superhétérodyne, qui transpose le signal vers une fréquence intermédiaire. La sortie DATA n'est pas la porteuse RF : l'Arduino mesure les durées de ses états logiques.

En l'absence de signal, le bruit peut produire des transitions.

OOK (On-Off Keying) est une forme d'ASK : la porteuse est présente ou absente. Pour les deux émetteurs étudiés, le format compatible EV1527 est constitué de 24 bits, interprétés comme 20 bits d'adresse et 4 bits de touche.

TE (ou T dans le code) est le temps élémentaire ; GT désigne ici le LOW de garde.

| Élément | HIGH | LOW | Total |
|---|---:|---:|---:|
| 0 | TE | 3 TE | 4 TE |
| 1 | 3 TE | TE | 4 TE |
| Synchronisation | TE | ~31 TE | ~32 TE |

Les 24 bits et le séparateur représentent environ 128 TE. La répétition facilite la reconnaissance.

Le décodeur ne suppose pas une valeur fixe de TE, mais utilise des seuils et la structure EV1527. Ce n'est pas un décodeur universel.

## Utilisation

Ouvrir `Arduino/OOK_Analyzer/OOK_Analyzer.ino`, sélectionner Arduino UNO et son port, téléverser, ouvrir le moniteur série à 115200 bauds, envoyer `c`, puis actionner le bouton. Le programme attend 300 états acceptés consécutivement, affiche 150 couples et tente le décodage.

Aucun délai maximal n'est prévu. Les lignes `;ook` à `;end` peuvent être sauvegardées en texte `.ook` ; les messages de décodage sont distincts.

## Principe de fonctionnement de l'acquisition

La sortie DATA du récepteur 433 MHz est reliée à la broche D2 de l'Arduino.

Lors de la réception d'un signal OOK, cette sortie présente une succession d'états logiques HIGH et LOW dont nous souhaitons mesurer les durées.

Pour effectuer ces mesures, nous utilisons le mécanisme des interruptions matérielles de l'Arduino.

### Détection des changements d'état

L'instruction suivante permet de déclencher automatiquement l'exécution de la routine d'interruption `changementEtat()` à chaque changement d'état de la broche D2 :

```cpp
attachInterrupt(digitalPinToInterrupt(RX_PIN), changementEtat, CHANGE);
```

Le paramètre `CHANGE` permet de détecter les deux types de changements d'état :

- Un **front montant** : passage de LOW à HIGH.
- Un **front descendant** : passage de HIGH à LOW.

### Identification du type de front

Pour distinguer ces deux types de fronts, le programme mémorise le dernier état connu de la broche dans la variable `niveauPrecedent`.

À chaque interruption, il lit le nouvel état de la broche à l'aide de la fonction `digitalRead()` :

```cpp
uint8_t niveau = digitalRead(RX_PIN);
```

Puis il sauvegarde l'ancien état avant d'actualiser la variable qui servira lors de la prochaine interruption :

```cpp
uint8_t ancienNiveau = niveauPrecedent;
niveauPrecedent = niveau;
```

Il dispose donc de deux informations :

- L'état de la broche avant le changement (`ancienNiveau`).
- L'état de la broche après le changement (`niveau`).

Si l'ancien état était LOW et que le nouvel état est HIGH, il s'agit d'un front montant.

Inversement, si l'ancien état était HIGH et que le nouvel état est LOW, il s'agit d'un front descendant.

### Mesure des durées

À chaque changement d'état, la routine d'interruption relève l'instant courant à l'aide de la fonction `micros()`.

En soustrayant l'instant du changement d'état précédent, mémorisé dans la variable `dernierFront`, on obtient le temps écoulé entre les deux fronts :

```cpp
uint32_t maintenant = micros();
uint32_t duree = maintenant - dernierFront;
dernierFront = maintenant;
```

Il est important de comprendre que la durée ainsi calculée correspond à **l'état qui vient de se terminer**, et non au nouvel état de la broche.

Par conséquent :

- Un front descendant permet de mesurer la durée de l'état HIGH qui vient de se terminer.
- Un front montant permet de mesurer la durée de l'état LOW qui vient de se terminer.

### Enregistrement des durées dans le tableau

Les durées acceptées, exprimées en microsecondes, sont enregistrées successivement dans le tableau `durees[]`.

Le programme impose que l'enregistrement commence par une durée HIGH et contrôle ensuite l'alternance des états HIGH et LOW.

L'indexation d'un tableau en C++ commençant à zéro, nous obtenons l'organisation suivante :

| Indice du tableau | État correspondant |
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

Les **indices pairs** contiennent donc les durées HIGH et les **indices impairs** les durées LOW.

Le tableau pouvant contenir 300 durées, nous disposons au terme de l'acquisition de 150 couples HIGH/LOW.

### Exploitation des durées enregistrées

Une fois le tableau rempli, l'acquisition est arrêtée.

Le programme peut alors parcourir le tableau en avançant de deux indices à chaque itération (extrait simplifié) :

```cpp
for (uint16_t i = 0; i + 1 < n; i += 2) {
    uint16_t h = durees[i];
    uint16_t l = durees[i + 1];
}
```

À chaque itération :

- `h` contient la durée de l'état HIGH.
- `l` contient la durée de l'état LOW qui lui succède.

Cette organisation permet de comparer les deux durées afin de déterminer, conformément au principe de codage EV1527 et aux seuils du programme, si le couple représente un bit à 0, un bit à 1 ou un séparateur de synchronisation.

Nous sommes ainsi passés d'une succession de changements d'état électriques sur une broche de l'Arduino à un ensemble de données numériques exploitables par notre programme de décodage.

## Analyse du programme, dans l'ordre du source

Les extraits suivants reprennent les instructions de la V1.2 (commentaires d'origine et espacements abrégés). Chaque bloc est expliqué dans l'ordre d'exécution ou de déclaration.

La conversion explicite en uint32_t dans le calcul de la synchronisation corrige un risque de débordement.

### 1. Constantes

```cpp
#define RX_PIN        2
#define MAX_PULSES    300
#define MIN_PULSE_US  100
#define SYNC_MIN_US   2000
#define SYNC_RATIO    10
#define NB_BITS_TRAME 24
```

- `#define` crée une macro remplacée par le préprocesseur, sans réserver de variable en SRAM.
- `RX_PIN` désigne D2 (INT0 sur UNO R3).
- `MAX_PULSES` compte les états individuels, soit 150 couples.
- `MIN_PULSE_US` fixe le seuil de rejet à 100 µs.
- `SYNC_MIN_US` impose un seuil absolu au LOW de synchronisation ; `SYNC_RATIO` impose un rapport strictement supérieur à 10.
- `NB_BITS_TRAME` fixe la longueur attendue à 24 bits.
- Ces seuils sont des choix logiciels, pas des constantes universelles de la radio.

### 2. Variables partagées

```cpp
volatile uint16_t durees[MAX_PULSES];
volatile uint16_t compteur = 0;
volatile uint32_t dernierFront = 0;
volatile uint8_t niveauPrecedent = LOW;
volatile bool acquisition = false;
volatile bool captureTerminee = false;
```

- `durees` réserve 300 × 2 = 600 octets sur les 2048 octets de SRAM.
- `uint16_t` représente 0 à 65535 ; `uint32_t` représente 0 à 4294967295 ; `uint8_t` représente 0 à 255.
- `compteur` est le prochain indice libre, `dernierFront` l'instant du dernier changement, `niveauPrecedent` le niveau qui sera terminé au prochain front.
- Les deux booléens commandent et signalent la capture.
- `volatile` impose des accès observables à ces objets partagés avec l'ISR ; il ne rend pas atomique une opération multioctet sur AVR 8 bits.
- Les indices pairs représentent HIGH, les impairs LOW.

### 3. Routine d’interruption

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

- `void` indique une fonction sans résultat.
- `micros()` fournit l'instant courant en microsecondes (pas de 4 µs sur UNO R3 à 16 MHz).
- `digitalRead` lit le nouveau niveau.
- La soustraction non signée mesure la durée écoulée, même lors d'un débordement du compteur temporel, si l'intervalle est inférieur à un cycle complet (~71,6 min).
- On actualise immédiatement `dernierFront`, puis on sauvegarde l'ancien niveau avant de le remplacer : la durée appartient à l'ancien état, non au nouveau.
- `!` inverse un booléen ; `||` signifie OU logique.
- Le premier `return` quitte l'ISR si la capture est inactive ou terminée.
- Une durée inférieure à 100 µs invalide tout le préfixe acquis : remettre le compteur à zéro suffit, sans effacer le tableau.
- La saturation à 65535 évite un repliement lors de la conversion ; `UL` désigne un entier unsigned long.
- `compteur & 1` isole le bit de poids faible ; le ternaire `condition ?
- LOW : HIGH` sélectionne le niveau attendu.
- `!=` signifie différent.
- En cas de désalignement, on recommence seulement si l'état terminé est HIGH.
- Cela ne garantit pas la détection de tous les fronts manqués.
- L'affectation indexée écrit la durée convertie sur 16 bits ; `++` avance l'indice.
- À 300 états, on désactive la capture avant de signaler sa fin.
- Aucun affichage série dans l'ISR : il serait lent et pourrait bloquer.
- La latence et les fronts trop rapprochés limitent la fidélité.

### 4. Armement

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

- `noInterrupts()` ouvre une section critique : l'ISR ne peut pas intervenir pendant la réinitialisation.
- On remet l'indice à zéro et efface le signal de fin, puis on lit le niveau et l'instant de départ.
- `acquisition = true` arme le stockage.
- `interrupts()` réactive les interruptions.
- L'affichage est effectué après cette section.
- `F()` maintient la chaîne constante en Flash sur AVR ; `println` ajoute une fin de ligne.
- Si l'armement intervient au milieu d'un HIGH, la première durée peut être partielle.

### 5. Restitution brute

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

- `n` est transmis par valeur.
- `n / 2` donne le nombre de couples par division entière.
- Les lignes commençant par `;` décrivent le format texte inspiré de rtl_433.
- `for` initialise `i` à zéro, teste la présence de deux éléments (`i + 1 < n`), puis avance de deux (`i += 2`).
- `durees[i]` est HIGH, `durees[i+1]` LOW.
- `print` ne termine pas la ligne ; le caractère espace sépare les colonnes ; `println` termine le couple.
- `;end` marque la fin du bloc.

### 6. Affichage d’une trame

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

- La fonction retourne un booléen.
- Ses trois paramètres sont la valeur reconstruite, le nombre de bits et le numéro d'affichage.
- Le premier test refuse toute longueur différente de 24.
- Les appels `print` composent une ligne ; `HEX` demande la base 16, sans zéro initial automatique.
- Sans argument de base, la valeur est décimale.
- `code >> 4` élimine les quatre bits faibles ; `code & 0x0F` conserve ces quatre bits (masque binaire 00001111).
- `return true` signifie uniquement que la longueur attendue a été rencontrée, non que toutes les contraintes temporelles ont été validées.

### 7. Décodeur EV1527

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

- Les deux premiers affichages séparent le résultat du bloc brut.
- `code` accumule les bits ; `nbBits` compte les couples depuis la dernière synchronisation ; `nbTrames` compte les candidats de 24 bits acceptés.
- `premierCode` mémorise le premier candidat ; `identiques` reste vrai tant qu'aucune différence n'est rencontrée.
- `sommeSync` et `nbSync` accumulent les durées et le nombre des séparateurs.
- La boucle lit chaque couple dans `h` et `l`.
- `&&` exige les deux conditions et court-circuite la seconde si la première est fausse.
- La conversion de `h` en 32 bits précède la multiplication pour éviter un débordement sur AVR.
- Si le couple est un séparateur, `afficherTrame` examine le groupe précédent ; `nbTrames + 1` donne le numéro suivant.
- Le premier code est enregistré, les suivants comparés ; une différence laisse `identiques` faux jusqu'à la fin.
- Le compteur de trames n'avance que pour un groupe accepté.
- `sommeSync += (uint32_t)h + l` ajoute la durée totale du séparateur.
- La conversion de h avant l’addition impose un calcul sur 32 bits et évite le débordement intermédiaire sur AVR.
- `nbSync++` compte même les séparateurs qui ne bordent pas un groupe valide.
- Les deux remises à zéro préparent le groupe suivant ; `continue` saute le décodage du séparateur.
- Pour un bit ordinaire, `code <<= 1` décale la valeur à gauche et libère le bit faible ; `code |= 1` le met à 1 si HIGH > LOW.
- Sinon il reste à zéro, y compris en cas d'égalité.
- Exemple : 0,1,0,1 donne successivement 0,1,2,5.
- Le compteur de bits est saturé à 255 ; le tampon actuel ne contient que 150 couples.
- Les décalages d'un entier non signé de 32 bits éliminent les bits sortants ; les groupes trop longs sont refusés par leur longueur.
- Après la boucle, le même test accepte un dernier groupe de 24 bits sans séparateur final.
- Il peut aussi accepter un groupe initial sans synchronisation préalable.
- Si aucun groupe n'est accepté, `return` évite de présenter un résultat.
- Le ternaire choisit le message de concordance.
- Si des séparateurs existent, la division entière calcule leur durée moyenne puis la divise par 32 ; les fractions sont perdues.
- Enfin le code retenu est affiché uniquement si tous les candidats acceptés concordent.
- Un seul candidat suffit à cette condition ; elle n'est pas une garantie d'intégrité.

### 8. Initialisation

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

- `setup` est appelée une fois par le cœur Arduino.
- `Serial.begin` configure le débit série à 115200 bauds.
- `pinMode` configure D2 en entrée sans pull-up interne.
- Les deux affectations initialisent le niveau et l'instant de référence.
- `digitalPinToInterrupt` convertit la broche en numéro d'interruption ; `changementEtat` sans parenthèses désigne la fonction à appeler, et non son exécution immédiate.
- `CHANGE` déclenche sur les deux fronts.
- Les deux dernières lignes affichent les instructions.

### 9. Boucle principale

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

- `loop` est répétée par le cœur Arduino.
- `Serial.available()` indique le nombre d'octets reçus ; une valeur non nulle est vraie.
- `Serial.read()` lit un octet, ici converti en `char`.
- `==` compare au caractère `c` (contrairement à `=` qui affecte).
- Les autres caractères sont ignorés.
- Une nouvelle commande peut réarmer une capture en cours ou remplacer une capture terminée avant affichage.
- Si le drapeau de fin est vrai, la section critique copie le compteur 16 bits dans une variable locale `n`.
- Les interruptions sont réactivées avant l'affichage.
- Le tampon est stable puisque l'ISR a désactivé `acquisition` ; l'ISR continue seulement à suivre les fronts.
- On affiche le brut puis le décodage, les instructions, et on efface le drapeau.
- Les accolades délimitent les blocs et les points-virgules terminent les instructions.

## Résultats expérimentaux

Les deux acquisitions ont été réalisées à **10 mètres**, avec le récepteur MX-RM-5V équipé de son antenne filaire quart d'onde et le programme V1.2 corrigé. Chaque capture contient 150 couples HIGH/LOW.

L'orientation des antennes et les conditions de propagation ne sont pas documentées.

| Paramètre | TECKNET | SilverCrest |
|---|---:|---:|
| Distance | 10 m | 10 m |
| Code sur 24 bits | `0x5EAD22` | `0x053C81` |
| Décimal | 6204706 | 343169 |
| Adresse | `0x5EAD2` | `0x053C8` |
| Touche | `0x2` | `0x1` |
| Trames complètes identiques | 6/6 | 5/5 |
| Synchronisations | 6 | 6 |
| TE affiché | 475 µs | 209 µs |
| TE calculé sur les bits complets | 476,35 µs | 207,96 µs |
| TE calculé sur les synchronisations | 475,79 µs | 209,38 µs |
| GT min–max | 14816–14952 µs | 6540–6556 µs |
| HIGH minimal | 252 µs | 100 µs |
| TE RTL-SDR (étude précédente) | ~476 µs | ~207 µs |

Les codes concordent avec ceux de l'étude RTL-SDR. Les estimations de TE ont été recalculées à partir des fichiers bruts : somme des périodes HIGH + LOW des bits appartenant aux trames complètes, divisée par quatre fois leur nombre ; somme des périodes des six synchronisations, divisée par 32 × 6.

Le programme utilise uniquement cette seconde méthode, avec division entière. Le découpage de rtl_433 peut tronquer certains LOW de garde : ne pas comparer naïvement tous les GT.

### Délimitation des trames

Pour TECKNET, le tampon contient six groupes de 24 bits, chacun suivi d'une synchronisation : 6 × (24 + 1) = 150 couples.

Pour SilverCrest, il contient deux bits initiaux, une synchronisation, cinq groupes complets de 24 bits chacun suivi d'une synchronisation, puis 22 bits finaux : 2 + 1 + 5 × 25 + 22 = 150 couples. Les deux groupes partiels sont écartés par le test `nbBits != NB_BITS_TRAME`.

La différence du nombre de trames complètes résulte ici de l'alignement du tampon, et non d'une erreur de décodage constatée.

### Exemple de décodage

TECKNET : `340 14816` est un séparateur, `324 1588` donne 0, `1276 656` donne 1. SilverCrest : `148 6552` est un séparateur, `120 708` donne 0, `536 256` donne 1.

Le code SilverCrest affiché `0x53C81` est bien `0x053C81` sur 24 bits. Les représentations binaires sont `0101 1110 1010 1101 0010 0010` et `0000 0101 0011 1100 1000 0001`.

### Déformation des impulsions

| Émetteur | Exemple de bit 0 (HIGH / LOW) | Période | TE déduit |
|---|---:|---:|---:|
| TECKNET | 252 / 1656 µs | 1908 µs | 477 µs |
| SilverCrest | 100 / 732 µs | 832 µs | 208 µs |

Les rapports HIGH/LOW mesurés s'écartent du rapport théorique 1:3, alors que les périodes restent proches des valeurs attendues. Un seuil de démodulation variable pourrait contribuer à cette déformation, sans preuve de causalité.

Le calcul TE = (HIGH + LOW)/4 est moins sensible au déplacement du front intermédiaire si les fronts de début et de fin restent stables. La comparaison HIGH > LOW reste utilisable tant que l'ordre des durées n'est pas inversé.

## Limites et conclusion

Le pas de 4 µs de `micros()` n'est pas une garantie de précision absolue. La latence ISR, le bruit, la saturation à 65535 µs et le rejet sous 100 µs affectent les données.

SilverCrest atteint exactement 100 µs : cette durée est acceptée car le test utilise une inégalité stricte. Une durée inférieure provoquerait une remise à zéro du compteur.

Le tampon peut être réinitialisé plusieurs fois avant une capture réussie : la concordance des groupes acceptés ne mesure pas le taux de réception global. Le décodeur valide la longueur et la concordance, pas toutes les contraintes temporelles.

Le risque de débordement intermédiaire de l'addition des durées de synchronisation est corrigé par une conversion préalable en `uint32_t` ; le programme ainsi corrigé a été testé avec succès à 10 mètres pour les deux sonnettes. Ce test ne provoque toutefois pas lui-même un débordement.

Les essais démontrent la faisabilité de l'acquisition et du décodage de ces deux signaux avec un récepteur économique, mais ne permettent pas de quantifier sa sensibilité, sa portée maximale ni l'effet propre de l'antenne.

## Références et remerciements

- [Projet PIR-carillon et étude RTL-SDR](https://github.com/philippe86220/pir-carillon-433)
- [Discussion initiale Arduino](https://forum.arduino.cc/t/arduino-et-carillon/1348649)
- [Référence Arduino : attachInterrupt](https://docs.arduino.cc/language-reference/en/functions/external-interrupts/attachInterrupt/)
- [rtl_433](https://github.com/merbanan/rtl_433)

Merci au membre du forum Arduino qui a suggéré l'utilisation d'un récepteur OOK économique et d'un Arduino. Documentation et analyse élaborées avec l'assistance de ChatGPT.
