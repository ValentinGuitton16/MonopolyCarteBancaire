#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <MFRC522.h>

#define RST_PIN 22
#define SS_PIN 5

class RFIDManager {
public:
    RFIDManager();
    void begin();
    String readCard(); // Retourne l'UID en String Hexa si une carte est lue, sinon String vide ("")

private:
    MFRC522 mfrc522;
    unsigned long lastReadTime = 0;
};
