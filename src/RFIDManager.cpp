#include "RFIDManager.h"

RFIDManager::RFIDManager() : mfrc522(SS_PIN, RST_PIN) {}

void RFIDManager::begin() {
    SPI.begin();
    mfrc522.PCD_Init();
}

String RFIDManager::readCard() {
    // Éviter de spammer la lecture (debounce)
    if (millis() - lastReadTime < 1000) {
        return "";
    }

    if (!mfrc522.PICC_IsNewCardPresent()) {
        return "";
    }
    
    if (!mfrc522.PICC_ReadCardSerial()) {
        return "";
    }
    
    String uid = "";
    for (byte i = 0; i < mfrc522.uid.size; i++) {
        uid += String(mfrc522.uid.uidByte[i] < 0x10 ? "0" : "");
        uid += String(mfrc522.uid.uidByte[i], HEX);
    }
    
    uid.toUpperCase();
    
    // Halt PICC
    mfrc522.PICC_HaltA();
    // Stop encryption on PCD
    mfrc522.PCD_StopCrypto1();
    
    lastReadTime = millis();
    return uid;
}
